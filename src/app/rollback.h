// rollback.h - GGPO-style rollback for online play (roadmap N9.2).
//
// Lockstep (netplay.h) runs frame f only once every player's input for f has arrived, so
// the input delay has to cover the trip across the network or the game stalls. Rollback
// runs the frame at once with a guess for the inputs still missing (each player keeps
// doing what they did last), saves the machine every frame, and when a real input arrives
// that differs from the guess it loads the state from before that frame and runs the
// frames again with the right inputs, all inside one displayed frame. The players then
// feel only the small input delay chosen for the table; the network shows as the odd
// correction ("rollback") instead of as a stall.
//
// This class is the bookkeeping only and knows nothing of sockets: the caller gives it
// every input it learns (its own and the others', in any order, more than once is fine)
// and a rollback_game that can save, load and run the machine. netplay.h moves the
// inputs; tools/headless/netstudy runs it over a simulated network.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;

// one saved frame, in buffers that are kept: the machine, and what else the game has (Lua mods)
struct rollback_state { std::vector<u8> machine, scripts; };

class rollback_game
{
public:
	virtual ~rollback_game() = default;
	virtual bool save(rollback_state &out) = 0;            // the whole state; false: it cannot be saved
	virtual bool load(const rollback_state &in) = 0;
	// run one frame with these inputs (16 bits per player, player n in bits 16n..16n+15).
	// resim: a frame being run again after a correction; its sound was already played,
	// so the caller drops it, and nothing should be shown for it.
	virtual void advance(u64 inputs, bool resim) = 0;
	virtual u32 hash() = 0;                                // after advance: for the desync check
};

class rollback_sync
{
public:
	static constexpr int MAX_PREDICT = 8;                  // the furthest a peer may run ahead of the confirmed inputs
	static constexpr int RING = 64;                        // frames of inputs kept (power of two)

	struct stats_t
	{
		u32 frames = 0;           // frames shown (advance calls that ran)
		u32 stalls = 0;           // advance calls refused: the prediction window was full
		u32 rollbacks = 0;        // corrections
		u32 resim_frames = 0;     // frames run again
		u32 max_depth = 0;        // deepest correction, frames
		u32 depth_hist[MAX_PREDICT + 2] = {};   // corrections by depth (1..MAX_PREDICT+1)
		u32 predicted = 0;        // remote inputs that were guesses when used
		u32 mispredicted = 0;     // of those, guesses that turned out wrong
	};

	// first: the first frame the game will run (inputs before it count as neutral)
	void start(int nplayers, int local_slot, int max_predict = MAX_PREDICT, u32 first = 0);

	// an input of player `slot` for frame f, once known for sure. Inputs for frames already
	// run that differ from what was used are corrected by the next correct() or advance().
	void set_input(int slot, u32 f, u16 v);
	bool has_input(int slot, u32 f) const;

	// Seats change during a game (netplay.h). This computer's own: -1 while it only watches, and
	// then nothing is guessed, a frame runs once every input is known. forget(): the seat has a
	// player from that frame on, so what was taken for granted about it is not known any more.
	// vacant: seats nobody plays, which are not waited for (time sync).
	void set_local(int slot) { m_local = slot; }
	void forget(int slot, u32 from);
	void set_vacant(u8 mask) { m_vacant = mask; }
	int seats() const { return m_n; }

	// the next frame to run; frames below it have been run (some with guesses)
	u32 head() const { return m_head; }
	// every input below this frame is known and every frame below it was run with the real
	// inputs (after correct()); hashes of these frames are final
	u32 confirmed() const { return m_confirmed; }
	// may another frame run without guessing further ahead than max_predict?
	bool can_advance() const
	{
		if (m_local < 0) for (int s = 0; s < m_n; s++) if (!has_input(s, m_head)) return false;
		return m_head - m_confirmed < u32(m_max_predict);
	}
	// the game as it stands before frame confirmed(), for somebody who joins: done runs with
	// that state loaded; then the game is put back where it was. False: it could not be.
	bool at_confirmed(rollback_game &g, const std::function<bool()> &done);

	// load and run again from the first frame whose inputs were guessed wrong; then move the
	// confirmed frontier over frames whose inputs are now all known. Returns the frames run again.
	int correct(rollback_game &g);
	// correct(), then run frame head() (saving the state before it) if the window allows.
	// Returns false when it did not run a frame (a stall).
	bool advance(rollback_game &g);

	// the inputs frame f ran with last (or will run with, guessed now), and the state hash
	// after it (valid for frames in the ring: head - RING < f < head)
	u64 used_inputs(u32 f) const { return m_used[f % RING]; }
	u32 hash_of(u32 f) const { return m_hash[f % RING]; }
	u64 predict(u32 f) const;

	// frame advantage (GGPO's time sync): how many frames this peer is ahead of the slowest
	// other player, from the newest input heard from each (latest_remote) and the half
	// round-trip in frames. Above 1 the caller should let a display frame pass without
	// running one, so neither side keeps running ahead and rolling back.
	int frame_advantage(int half_rtt_frames) const;
	u32 latest_remote() const;

	// a save or load failed: the state is not to be trusted, no frame runs any more, and the
	// caller ends the game
	bool failed() const { return m_failed; }

	const stats_t &stats() const { return m_stats; }

private:
	int m_n = 2, m_local = 0, m_max_predict = MAX_PREDICT;
	u32 m_head = 0, m_confirmed = 0, m_first = 0;
	u32 m_dirty = ~0u;                       // earliest frame below head whose input changed
	u16 m_in[4][RING] = {};
	u32 m_in_frame[4][RING];                 // the frame each slot of m_in holds (~0 = none)
	u32 m_latest[4] = {};                    // newest frame known per player, +1 (0: none)
	u64 m_used[RING] = {};
	u32 m_hash[RING] = {};
	rollback_state m_state[MAX_PREDICT + 2];
	bool m_failed = false;
	u8 m_vacant = 0;
	stats_t m_stats;
	void run(rollback_game &g, u32 f, bool resim);
	rollback_state &state_before(u32 f) { return m_state[f % u32(m_max_predict + 2)]; }
};
