// replay.h - a recorded session (roadmap N5.4): what it started with and what every frame got.
//
// A replay holds no save state and no game data. It is what the game was given: the cabinet
// switches and memory (NVRAM) at power-on, each frame's inputs, and the few things a Lua mod
// asked the outside world (its random seed, the date, its saved files). Given the same again,
// with the same ROMs and mods, the game runs the same way, as it does on every computer of an
// online game. So a file is small, and it also plays on another version of the program as
// long as the emulation has not changed; the state hashes in it tell when it has.
//
// replay         the recording and its file (.njr)
// replay_player  runs one on a machine: any speed is up to the caller, seeking both ways
//                with save states made on the way (in memory only)
//
// No SDL here, so all of it is tested without a display (tools/headless/replaytest).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "machine.h"
#include "mods.h"

struct replay
{
	static constexpr int kFrameBytes = 9;         // four players (16 bits each), then the cabinet's own switches
	static constexpr uint32_t kCheckEvery = 300;  // frames between two state hashes
	static constexpr size_t kMaxFile = 64u << 20;

	// the part a list shows, readable without unpacking the rest
	std::string build;                       // the program version that recorded it (version.h)
	std::string game;                        // game id (games.h)
	std::string mods;                        // the Lua mods and options it ran with (mod_manager::net_description)
	int64_t started_at = 0;                  // seconds since 1970
	uint8_t players = 1;                     // computers in the game (1 offline)
	bool online = false;
	uint32_t length = 0;                     // frames (count() once the whole file is read)
	// what the game started with
	uint32_t fingerprint = 0;                // the ROMs, as the mods patched them
	uint32_t seed = 0;                       // of the mods' math.random (offline)
	dip_settings dips;
	std::vector<uint8_t> nvram;
	// what it was given
	std::vector<uint8_t> frames;             // kFrameBytes a frame
	std::vector<mod_answer> answers;         // to the mods, in the order they asked
	// online: who had which seat, each change with the frame it was seen at ("" nobody any more).
	// Only to be shown. Written at the end of the file when there are any, so a replay without
	// names is the same file as before
	struct seat_name { uint32_t frame = 0; uint8_t seat = 0; std::string name; };
	std::vector<seat_name> names;
	void note_name(int seat, const std::string &name);         // while recording: noted when it changed
	std::string name_at(int seat, uint32_t frame) const;
	// how it went
	std::vector<uint32_t> checks;            // the state hash before frame 0, kCheckEvery, 2 * kCheckEvery...
	uint32_t end_hash = 0;                   // and after the last one

	uint32_t count() const { return uint32_t(frames.size() / kFrameBytes); }
	// while recording: the frame about to run on m, with the inputs it gets (before
	// mod_manager::take_inputs); reset: the game was reset just before it (F3)
	void record(const cabinet_inputs &in, bool reset, const arcade_machine &m);
	void record(const cabinet_inputs &in, bool reset, uint32_t hash_before);   // the same, with the state's hash at hand (rollback)
	void add(const cabinet_inputs &in, bool reset);
	cabinet_inputs at(uint32_t frame, bool &reset) const;
	void cut(uint32_t frames_kept, size_t answers_kept);
	// What a controller (0-3) held up to a frame, newest first: each row one stick position and
	// set of buttons, and for how many frames. Opposite directions cancel out. Start and coin
	// are left out. At most max_rows, looking at most ten minutes back.
	struct held { uint32_t frames = 0; int x = 0, y = 0; bool shoot = false, pass = false, turbo = false; };
	std::vector<held> history(int pad, uint32_t before, size_t max_rows) const;

	// the file: "NJRP", a format number, the list's part, the rest compressed (zlib), a CRC-32
	std::vector<uint8_t> encode() const;
	static bool decode(const std::vector<uint8_t> &file, replay &out, std::string &err, bool header_only = false);
};

class replay_player
{
public:
	// The machine and the mods are started (the replay's NVRAM, switches, seed and answers in
	// place, machine reset) and nothing has run yet. False, with why, when the game does not
	// start as it did for the recording.
	bool begin(replay rp, arcade_machine &m, mod_manager &mods, size_t max_marks);
	void end();
	bool active() const { return m_mach != nullptr; }

	const replay &recording() const { return m_rp; }
	uint32_t pos() const { return m_pos; }
	uint32_t count() const { return m_rp.count(); }
	bool at_end() const { return m_pos >= count(); }
	bool step();                             // one frame; false at the end

	// Goes to a frame: backwards from the nearest save state before it. The frames up to it
	// are then run by seek_step() until seeking() is false. False (with why) when there is
	// no way back, which only a mod whose state cannot be saved causes.
	bool seek(uint32_t frame, std::string &why);
	bool seeking() const { return m_seeking; }
	uint32_t heading() const { return m_seeking ? m_target : m_pos; }   // where it is, or is going
	bool seek_step();                        // one frame towards it

	// the first check that did not match the recording (its frame), or -1
	int64_t drift() const { return m_drift; }

	// The recording up to here, as it ran on this machine, for the player who goes on from here
	replay up_to_here() const;

	// Taking over for a while: the game is kept exactly as it is here, outside code then runs
	// the machine with other inputs, and back_to_held() puts everything back as it was, so the
	// replay can be tried again from the same frame or watched on. Seeking forgets nothing.
	bool hold(std::string &why);
	bool back_to_held(std::string &why);

private:
	struct mark { uint32_t frame; size_t answers; std::vector<uint8_t> mach, scripts; };
	void add_mark();
	void check();
	replay m_rp;
	arcade_machine *m_mach = nullptr;
	mod_manager *m_mods = nullptr;
	uint32_t m_pos = 0, m_target = 0;
	bool m_seeking = false;
	int64_t m_drift = -1;
	std::vector<uint32_t> m_seen;            // the checks as they came out here
	mark m_held;                             // where it was taken over
	bool m_has_held = false;
	std::vector<mark> m_marks;               // by frame; close together near the position, sparse far away
	size_t m_max_marks = 0;
	std::string m_no_marks;                  // why no save state can be made
};
