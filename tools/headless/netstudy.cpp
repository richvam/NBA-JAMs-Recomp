// netstudy - lockstep against rollback over simulated networks (roadmap N9.1 / N9.2).
//
// A deterministic event simulation of an online game: every player runs its display loop
// at the boards' 54.71 Hz on its own (slightly drifting) clock, polls the network at the
// start of each loop, and sends its inputs, with redundant history, once per loop. The
// links between players are modelled from each end's end_kind (Ethernet, or Wi-Fi at
// 5 GHz / 2.4 GHz with a strong or weak signal) and the distance between them (same house
// to the other side of the world): latency, jitter, random and burst loss, and the
// periodic hold-ups of a Wi-Fi radio (background scans, power save, retries).
//
// Two netcodes run over the same packets and the same players' inputs:
//   lockstep  as shipped (netplay.cpp): frame f runs once every input for f is in; each
//             player's input is sampled `delay` frames ahead; packets go out at the next
//             poll; a peer that is behind runs two frames in one loop to catch up.
//   rollback  rollback_sync (rollback.h): the frame runs at once with guessed inputs,
//             wrong guesses are corrected by loading and running again; inputs are sent
//             right after they are sampled; GGPO-style time sync.
// The game is a stand-in with an 8-byte state (each frame mixes the inputs into it), so
// that thousands of minutes of play run in seconds; the CPU cost of the real game comes
// from FRAME_MS / LOAD_MS / SAVE_MS (measured with `netstudy --bench`). Every run checks
// that each player ends in exactly the state a run without a network gives.
//
// With a ROM, `netstudy --rom <base> <game> [frames] [profile]` runs the real emulator
// under rollback on two machines over one profile and checks they agree with a lockstep
// run on a third (the determinism proof); `--bench <base> <game>` measures the frame,
// save and load times.
//
// usage: netstudy [--seconds S] [--seeds N] [--players 2|4] [--csv file] [--md file]
#include "rollback.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>
#ifdef NETSTUDY_ROM
#include "games.h"
#include "netplay.h"
#endif

static constexpr double HZ = 54.7104;               // T-unit / Wolf-unit refresh
static constexpr double FRAME_US = 1e6 / HZ;        // 18 278 us
static double FRAME_MS = 2.2, SAVE_MS = 0.08, LOAD_MS = 0.12;   // overridden by --cost

// ---------------------------------------------------------------------------
// random numbers (splitmix64), the same on every platform
// ---------------------------------------------------------------------------
struct rng
{
	u64 s;
	explicit rng(u64 seed) : s(seed * 0x9e3779b97f4a7c15ull + 1) {}
	u64 next() { u64 z = (s += 0x9e3779b97f4a7c15ull); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull; z = (z ^ (z >> 27)) * 0x94d049bb133111ebull; return z ^ (z >> 31); }
	double uni() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }
	double expo(double mean) { return mean <= 0 ? 0 : -mean * std::log(1.0 - uni()); }
	bool chance(double p) { return uni() < p; }
};

// ---------------------------------------------------------------------------
// players' inputs: a model of a person playing (held directions, turbo, taps)
// ---------------------------------------------------------------------------
static std::vector<u16> make_trace(u64 seed, int frames)
{
	rng r(seed);
	std::vector<u16> t(static_cast<size_t>(frames));
	int dir = 0, shoot = 0, pass = 0;
	bool turbo = false;
	for (int f = 0; f < frames; f++)
	{
		if (r.chance(1.0 / 14)) dir = int(r.next() % 9);           // a direction held ~250 ms on average
		if (r.chance(1.0 / 40)) turbo = !turbo;
		if (shoot > 0) shoot--; else if (r.chance(1.0 / 45)) shoot = 6 + int(r.next() % 15);   // jump shot: hold, release
		if (pass > 0) pass--; else if (r.chance(1.0 / 90)) pass = 3 + int(r.next() % 4);
		static const u8 dirs[9] = { 0, 1, 2, 4, 8, 5, 6, 9, 10 };   // none, U, D, L, R, diagonals
		t[size_t(f)] = u16(dirs[dir] | (shoot ? 0x10 : 0) | (pass ? 0x20 : 0) | (turbo ? 0x40 : 0));
	}
	return t;
}

// ---------------------------------------------------------------------------
// the stand-in game
// ---------------------------------------------------------------------------
static u64 mix(u64 st, u64 in) { st ^= in + 0x9e3779b97f4a7c15ull + (st << 6) + (st >> 2); st *= 0xff51afd7ed558ccdull; return st ^ (st >> 33); }

struct toy_game : rollback_game
{
	u64 st = 0x1234;
	u32 runs = 0, resims = 0, loads = 0, saves = 0;
	u32 fail_save = ~0u, fail_load = ~0u;              // the save or load (counted from 0) that fails
	bool save(rollback_state &out) override { if (saves == fail_save) return false; out.machine.resize(8); std::memcpy(out.machine.data(), &st, 8); saves++; return true; }
	bool load(const rollback_state &in) override { if (loads == fail_load) return false; std::memcpy(&st, in.machine.data(), 8); loads++; return true; }
	void advance(u64 in, bool resim) override { st = mix(st, in); runs++; if (resim) resims++; }
	u32 hash() override { return u32(st ^ (st >> 32)); }
};

// ---------------------------------------------------------------------------
// networks
// ---------------------------------------------------------------------------
struct end_kind
{
	const char *id, *name;
	double lat_ms;        // one way, this end's share (radio or wire, the home router)
	double jit_ms;        // mean extra delay per packet (exponential): queues, retries
	double loss;          // random loss per packet
	double burst_p;       // chance per packet that a burst of losses starts
	double burst_len;     // mean packets lost in a burst
	double spike_every_s; // mean seconds between radio hold-ups (0: none)
	double spike_ms;      // mean length of one (packets in flight wait, then arrive together)
};

// Figures from typical home measurements (ping to the router under light load); see docs/ROLLBACK.md.
static const end_kind ENDS[] = {
	{ "eth",       "Ethernet",                 0.3,  0.1, 0.0000, 0.0000, 0, 0,   0 },
	{ "wifi5s",    "Wi-Fi 5 GHz, strong",      1.5,  1.5, 0.0020, 0.0005, 3, 10,  25 },
	{ "wifi5w",    "Wi-Fi 5 GHz, weak",        3.0,  5.0, 0.0150, 0.0030, 5, 5,   60 },
	{ "wifi24s",   "Wi-Fi 2.4 GHz, strong",    2.5,  3.0, 0.0050, 0.0010, 4, 8,   45 },
	{ "wifi24w",   "Wi-Fi 2.4 GHz, weak/busy", 6.0, 12.0, 0.0400, 0.0060, 8, 3,  120 },
};

struct distance
{
	const char *id, *name;
	double one_way_ms;    // propagation and routing between the two homes
	double jit_ms;        // the internet's own jitter
	double loss;
};
static const distance DISTANCE[] = {
	{ "lan",      "same home network",              0.0, 0.0, 0.0 },
	{ "city",     "same city (~20 km)",             4.0, 0.5, 0.0005 },
	{ "region",   "same region (~500 km)",          9.0, 0.8, 0.0005 },
	{ "country",  "across a country (~2 000 km)",  20.0, 1.2, 0.0010 },
	{ "coast",    "coast to coast (~4 500 km)",    36.0, 1.5, 0.0010 },
	{ "atlantic", "across the Atlantic (~6 000 km)", 42.0, 1.8, 0.0015 },
	{ "pacific",  "across the Pacific (~9 000 km)", 58.0, 2.5, 0.0020 },
	{ "antipode", "other side of the world (~17 000 km)", 140.0, 4.0, 0.0030 },
};

// one end's radio: when it is held up (a scan, a power-save doze), nothing goes in or out
struct radio
{
	std::vector<std::pair<double, double>> holds;   // [start, end) in us
	bool held(double t, double &until) const
	{
		auto it = std::upper_bound(holds.begin(), holds.end(), std::make_pair(t, 1e300));
		if (it == holds.begin()) return false;
		--it;
		if (t < it->second) { until = it->second; return true; }
		return false;
	}
	void make(const end_kind &a, rng &r, double end_us)
	{
		holds.clear();
		if (a.spike_every_s <= 0) return;
		double t = r.expo(a.spike_every_s * 1e6);
		while (t < end_us)
		{
			double len = std::max(5.0, r.expo(a.spike_ms)) * 1000;
			holds.push_back({ t, t + len });
			t += len + r.expo(a.spike_every_s * 1e6);
		}
	}
};

struct path
{
	const end_kind *a, *b;      // sender's and receiver's ends
	const distance *d;
	const radio *ra, *rb;
	rng r{ 1 };
	int burst_left = 0;
	double last_arrival = 0;
	// arrival time in us, or < 0 when lost
	double send(double t)
	{
		if (burst_left > 0) { burst_left--; return -1; }
		for (const end_kind *x : { a, b })
			if (x->burst_p > 0 && r.chance(x->burst_p)) { burst_left = int(r.expo(x->burst_len)); return -1; }
		double keep = (1 - a->loss) * (1 - b->loss) * (1 - d->loss);
		if (!r.chance(keep)) return -1;
		double until;
		if (ra->held(t, until)) t = until;                          // waits in the sender's radio
		double at = t + 1000 * (a->lat_ms + b->lat_ms + d->one_way_ms + r.expo(a->jit_ms) + r.expo(b->jit_ms) + r.expo(d->jit_ms));
		if (rb->held(at, until)) at = until + r.uni() * 300;         // waits in the receiver's end_kind point
		at = std::max(at, last_arrival);                             // one path, in order
		last_arrival = at;
		return at;
	}
	double mean_one_way_ms() const { return a->lat_ms + b->lat_ms + d->one_way_ms + a->jit_ms + b->jit_ms + d->jit_ms; }
};

struct packet { double at; int from; u32 first; std::vector<u16> in; };

// ---------------------------------------------------------------------------
// one simulated game
// ---------------------------------------------------------------------------
struct result
{
	// per player, then averaged
	double stall_pct = 0, freezes_per_min = 0, lat_ms = 0, lat_p99_ms = 0;
	double rollbacks_per_s = 0, depth_mean = 0, depth_p99 = 0, depth_max = 0, resim_pct = 0, mispredict_pct = 0;
	double wait_pct = 0, cpu_worst_ms = 0, over_budget_pct = 0, deep_per_min = 0;
	double rtt_ms = 0;
	bool in_sync = true;
	int unfinished = 0;     // runs stopped at the time limit (too slow to play; not counted as out of sync)
};

struct scenario
{
	std::string name;
	std::vector<const end_kind *> ends;   // one per player
	const distance *dist;
};

enum class netcode { lockstep, rollback };

static result simulate(const scenario &sc, netcode nc, int delay, int seconds, u64 seed)
{
	const int n = int(sc.ends.size());
	const int frames = int(seconds * HZ);
	const double end_us = (frames + 600) * FRAME_US * 1.05;
	std::vector<std::vector<u16>> trace;
	for (int s = 0; s < n; s++) trace.push_back(make_trace(seed * 31 + u64(s) * 7 + 1, frames + 64));

	// the reference: the same inputs without a network
	toy_game ref;
	for (int f = 0; f < frames; f++)
	{
		u64 m = 0;
		for (int s = 0; s < n; s++) m |= u64(f < delay ? 0 : trace[size_t(s)][size_t(f)]) << (16 * s);
		ref.advance(m, false);
	}

	rng r(seed * 977 + 13);
	std::vector<radio> radios(static_cast<size_t>(n));
	for (int s = 0; s < n; s++) radios[size_t(s)].make(*sc.ends[size_t(s)], r, end_us);
	std::vector<std::vector<path>> links(static_cast<size_t>(n), std::vector<path>(static_cast<size_t>(n)));
	double rtt = 0;
	for (int i = 0; i < n; i++)
		for (int j = 0; j < n; j++)
		{
			path &l = links[size_t(i)][size_t(j)];
			l.a = sc.ends[size_t(i)]; l.b = sc.ends[size_t(j)]; l.d = sc.dist;
			l.ra = &radios[size_t(i)]; l.rb = &radios[size_t(j)];
			l.r = rng(seed * 1000003 + u64(i) * 17 + u64(j) * 101);
			if (i != j) rtt = std::max(rtt, 2 * l.mean_one_way_ms());
		}

	struct peer
	{
		double next_tick = 0, period = FRAME_US;
		std::deque<packet> inbox;          // sorted by arrival
		// lockstep
		std::map<u32, u16> in[4];
		u32 frame = 0;
		toy_game game;
		// rollback
		rollback_sync rb;
		u32 sent_upto = 0;
		// measures
		u32 ticks = 0, stalls = 0, freezes = 0, waits = 0, over = 0;
		bool stalled = false;
		double cpu_worst = 0;
		std::map<u32, double> sampled_at;  // own input frame -> when it was sampled
		std::vector<double> lat;
		bool done = false;
	};
	std::vector<peer> ps(static_cast<size_t>(n));
	for (int s = 0; s < n; s++)
	{
		peer &p = ps[size_t(s)];
		p.period = FRAME_US * (1 + (r.uni() - 0.5) * 1e-4);   // +-50 ppm clocks
		p.next_tick = r.uni() * FRAME_US + (s ? r.uni() * 3000 : 0);
		for (int t = 0; t < n; t++) for (int f = 0; f < delay; f++) p.in[t][u32(f)] = 0;
		p.rb.start(n, s, rollback_sync::MAX_PREDICT, 0);
		for (int t = 0; t < n; t++) for (int f = 0; f < delay; f++) p.rb.set_input(t, u32(f), 0);
	}
	auto own_upto = [&](peer &p, int s) -> u32 {
		if (nc == netcode::lockstep) return p.in[s].empty() ? 0 : p.in[s].rbegin()->first + 1;
		u32 f = p.rb.confirmed(); while (p.rb.has_input(s, f)) f++; return f;
	};
	auto own_input = [&](int s, u32 f) -> u16 { return f < u32(delay) ? 0 : trace[size_t(s)][f]; };
	auto send_all = [&](int s, double t) {
		peer &p = ps[size_t(s)];
		u32 last = own_upto(p, s);
		u32 first = last > 32 ? last - 32 : 0;
		packet pk{ 0, s, first, {} };
		for (u32 f = first; f < last; f++) pk.in.push_back(own_input(s, f));
		for (int j = 0; j < n; j++)
		{
			if (j == s) continue;
			double at = links[size_t(s)][size_t(j)].send(t);
			if (at < 0) continue;
			pk.at = at;
			auto &ib = ps[size_t(j)].inbox;
			ib.insert(std::upper_bound(ib.begin(), ib.end(), pk, [](const packet &a, const packet &b) { return a.at < b.at; }), pk);
		}
	};

	int finished = 0;
	while (finished < n)
	{
		int s = 0;
		for (int k = 1; k < n; k++) if (ps[size_t(k)].next_tick < ps[size_t(s)].next_tick) s = k;
		peer &p = ps[size_t(s)];
		double t = p.next_tick;
		p.next_tick += p.period;
		if (p.done)
		{
			// finished: keep sending, in case the others lost the last packets
			send_all(s, t);
			if (t > end_us * 40) break;
			continue;
		}
		p.ticks++;
		// poll: everything that has arrived
		while (!p.inbox.empty() && p.inbox.front().at <= t)
		{
			packet &pk = p.inbox.front();
			for (size_t k = 0; k < pk.in.size(); k++)
			{
				u32 f = pk.first + u32(k);
				if (nc == netcode::lockstep) { if (f >= u32(delay) && f >= p.frame) p.in[pk.from].emplace(f, pk.in[k]); }
				else p.rb.set_input(pk.from, f, pk.in[k]);
			}
			p.inbox.pop_front();
		}
		double cpu = 0;
		if (nc == netcode::lockstep)
		{
			send_all(s, t);   // as shipped: poll sends what was recorded on the loop before
			int ran = 0;
			for (;;)
			{
				bool all = true;
				for (int k = 0; k < n && all; k++) all = p.in[k].count(p.frame) != 0;
				if (!all) break;
				u32 tf = p.frame + u32(delay);
				if (!p.in[s].count(tf)) { p.in[s][tf] = own_input(s, tf); p.sampled_at[tf] = t; }
				u64 m = 0;
				for (int k = 0; k < n; k++) m |= u64(p.in[k][p.frame]) << (16 * k);
				p.game.advance(m, false);
				auto it = p.sampled_at.find(p.frame);
				if (it != p.sampled_at.end()) { p.lat.push_back((t - it->second) / 1000); p.sampled_at.erase(it); }
				p.frame++;
				ran++;
				cpu += FRAME_MS;
				// behind (more merged frames waiting than the delay): the loop does not wait
				int buffered = 0;
				for (;; buffered++)
				{
					bool a2 = true;
					for (int k = 0; k < n && a2; k++) a2 = p.in[k].count(p.frame + u32(buffered)) != 0;
					if (!a2) break;
				}
				if (ran >= 2 || buffered <= delay + 1) break;
			}
			if (!ran) { p.stalls++; if (!p.stalled) p.freezes++; p.stalled = true; }
			else p.stalled = false;
			for (auto &mp : p.in) while (!mp.empty() && mp.begin()->first + 64 < p.frame) mp.erase(mp.begin());
			if (p.frame >= u32(frames)) { p.done = true; finished++; }
		}
		else
		{
			// time sync: a player ahead of the others lets a frame pass
			int half = int(std::lround(rtt / 2 / (FRAME_US / 1000)));
			bool wait = p.rb.frame_advantage(half) >= 2 && p.ticks % 2 == 0;
			u32 tf = p.rb.head() + u32(delay);
			if (!wait && !p.rb.has_input(s, tf) && tf < u32(frames) + 64) { p.rb.set_input(s, tf, own_input(s, tf)); p.sampled_at[tf] = t; }
			u32 rb0 = p.rb.stats().resim_frames, rl0 = p.rb.stats().rollbacks;
			bool ran = false;
			if (wait) { p.waits++; p.rb.correct(p.game); }
			else
			{
				ran = p.rb.advance(p.game);
				if (!ran) { p.stalls++; if (!p.stalled) p.freezes++; }
				p.stalled = !ran;
			}
			if (ran)
			{
				auto it = p.sampled_at.find(p.rb.head() - 1);
				if (it != p.sampled_at.end()) { p.lat.push_back((t - it->second) / 1000); p.sampled_at.erase(it); }
			}
			u32 re = p.rb.stats().resim_frames - rb0, rl = p.rb.stats().rollbacks - rl0;
			cpu = (re + (ran ? 1 : 0)) * (FRAME_MS + SAVE_MS) + rl * LOAD_MS;
			send_all(s, t);   // the new input goes out at once
			if (p.rb.confirmed() >= u32(frames)) { p.done = true; finished++; }
		}
		p.cpu_worst = std::max(p.cpu_worst, cpu);
		if (cpu > FRAME_US / 1000) p.over++;
		if (t > end_us * 40) break;
	}

	// state at the last frame: lockstep ran exactly `frames`; rollback has confirmed them
	result res;
	res.rtt_ms = rtt;
	for (int s = 0; s < n; s++)
	{
		peer &p = ps[size_t(s)];
		if (!p.done) res.unfinished = 1;
		else
		{
			bool same;
			if (nc == netcode::rollback) same = p.rb.hash_of(u32(frames) - 1) == ref.hash();
			else
			{
				// it may have run a catch-up frame past the end: run the reference as far
				toy_game r2 = ref;
				for (u32 f = u32(frames); f < p.frame; f++) { u64 m = 0; for (int k = 0; k < n; k++) m |= u64(trace[size_t(k)][f]) << (16 * k); r2.advance(m, false); }
				same = p.game.hash() == r2.hash();
			}
			res.in_sync = res.in_sync && same;
		}
		double secs = p.ticks / HZ;
		res.stall_pct += 100.0 * p.stalls / std::max(1u, p.ticks) / n;
		res.freezes_per_min += p.freezes / (secs / 60) / n;
		res.wait_pct += 100.0 * p.waits / std::max(1u, p.ticks) / n;
		std::vector<double> l = p.lat;
		std::sort(l.begin(), l.end());
		if (!l.empty())
		{
			double sum = 0; for (double v : l) sum += v;
			res.lat_ms += sum / double(l.size()) / n;
			res.lat_p99_ms += l[size_t(double(l.size() - 1) * 0.99)] / n;
		}
		res.cpu_worst_ms = std::max(res.cpu_worst_ms, p.cpu_worst);
		res.over_budget_pct += 100.0 * p.over / std::max(1u, p.ticks) / n;
		if (nc == netcode::rollback)
		{
			const auto &st = p.rb.stats();
			res.rollbacks_per_s += st.rollbacks / secs / n;
			res.depth_mean += (st.rollbacks ? double(st.resim_frames) / st.rollbacks : 0) / n;
			res.depth_max = std::max(res.depth_max, double(st.max_depth));
			u32 total = 0, acc = 0, p99 = 0;
			for (u32 c : st.depth_hist) total += c;
			for (int d = 0; d < rollback_sync::MAX_PREDICT + 2; d++) { acc += st.depth_hist[d]; if (total && acc * 100 >= total * 99) { p99 = u32(d); break; } }
			res.depth_p99 = std::max(res.depth_p99, double(p99));
			u32 deep = 0;
			for (int d = 5; d < rollback_sync::MAX_PREDICT + 2; d++) deep += st.depth_hist[d];
			res.deep_per_min += deep / (secs / 60) / n;
			res.resim_pct += 100.0 * st.resim_frames / std::max(1u, st.frames) / n;
			res.mispredict_pct += 100.0 * st.mispredicted / std::max(1u, st.predicted) / n;
		}
	}
	return res;
}

// a save or load that fails must stop the game, not carry on from a wrong state
static bool failures_stop()
{
	auto play = [](toy_game &g, rollback_sync &rb) {
		rb.start(2, 0);
		for (u32 f = 0; f < 60; f++)
		{
			rb.set_input(0, f, u16(f));
			if (f >= 3) rb.set_input(1, f - 3, u16((f - 3) * 7));   // three frames late and always guessed wrong
			rb.advance(g);
		}
	};
	toy_game ok, s, l;
	s.fail_save = 40; l.fail_load = 5;
	rollback_sync a, b, c;
	play(ok, a); play(s, b); play(l, c);
	const u32 runs = s.runs, head = b.head();
	b.advance(s); b.correct(s);
	return !a.failed() && a.head() == 60 && ok.loads > 10 && b.failed() && s.saves == 40 && s.runs == runs && b.head() == head && c.failed() && l.loads == 5 && c.head() < 60;
}

static result average(const std::vector<result> &v)
{
	result a;
	a.in_sync = true;
	for (const result &r : v)
	{
		double k = 1.0 / double(v.size());
		a.stall_pct += r.stall_pct * k; a.freezes_per_min += r.freezes_per_min * k; a.lat_ms += r.lat_ms * k; a.lat_p99_ms += r.lat_p99_ms * k;
		a.rollbacks_per_s += r.rollbacks_per_s * k; a.depth_mean += r.depth_mean * k; a.resim_pct += r.resim_pct * k; a.mispredict_pct += r.mispredict_pct * k;
		a.wait_pct += r.wait_pct * k; a.over_budget_pct += r.over_budget_pct * k; a.deep_per_min += r.deep_per_min * k; a.rtt_ms += r.rtt_ms * k;
		a.depth_p99 = std::max(a.depth_p99, r.depth_p99); a.depth_max = std::max(a.depth_max, r.depth_max); a.cpu_worst_ms = std::max(a.cpu_worst_ms, r.cpu_worst_ms);
		a.in_sync = a.in_sync && r.in_sync;
		a.unfinished += r.unfinished;
	}
	return a;
}

static result run(const scenario &sc, netcode nc, int delay, int seconds, int seeds)
{
	std::vector<result> v;
	for (int k = 0; k < seeds; k++) v.push_back(simulate(sc, nc, delay, seconds, u64(k) + 1));
	return average(v);
}

#ifdef NETSTUDY_ROM
// ---------------------------------------------------------------------------
// the real game
// ---------------------------------------------------------------------------
struct machine_game : rollback_game
{
	std::unique_ptr<arcade_machine> m;
	std::vector<float> scratch;
	bool save(rollback_state &out) override { return m->save_state_to(out.machine); }
	bool load(const rollback_state &in) override { return m->load_state(in.machine); }
	void advance(u64 in, bool resim) override
	{
		cabinet_inputs ci{};
		for (int s = 0; s < 4; s++) net_unpack_input(u16(in >> (16 * s)), ci.p[s]);
		m->set_inputs(ci);
		m->run_frame();
		scratch.clear();
		m->take_audio(scratch);   // the app plays it unless resim; here it is dropped either way
		(void)resim;
	}
	u32 hash() override { return m->state_hash(); }
};

static std::unique_ptr<arcade_machine> boot(const std::string &base, const std::string &id)
{
	static std::unique_ptr<game_catalog> cat;
	if (!cat) cat = std::make_unique<game_catalog>(base);
	const game_info *gi = nullptr;
	for (auto &g : game_list()) if (id == g.id) gi = &g;
	if (!gi) { std::fprintf(stderr, "unknown game %s\n", id.c_str()); return nullptr; }
	std::string err;
	auto m = cat->create(*gi, err);
	if (!m) { std::fprintf(stderr, "%s\n", err.c_str()); return nullptr; }
	dip_settings d;
	m->set_dips(d);
	m->reset();
	return m;
}

// a person's trace, as cabinet inputs (packed like netplay): the stand-in's bits mapped to buttons
static u16 to_cabinet(u16 t, int f)
{
	cabinet_inputs::player p{};
	p.up = t & 1; p.down = (t & 2) != 0; p.left = (t & 4) != 0; p.right = (t & 8) != 0;
	p.shoot = (t & 0x10) != 0; p.pass = (t & 0x20) != 0; p.turbo = (t & 0x40) != 0;
	int g = f % 1200;
	p.start = g >= 300 && g < 306;   // free play: start joins and keeps the game going
	return net_pack_input(p);
}

static int rom_bench(const std::string &base, const std::string &id)
{
	auto m = boot(base, id);
	if (!m) return 2;
	auto tr = make_trace(5, 4000);
	cabinet_inputs ci{};
	std::vector<float> a;
	std::vector<u8> st;
	std::vector<double> fr, sv, ld;
	using clk = std::chrono::steady_clock;
	for (int f = 0; f < 4000; f++)
	{
		for (int s = 0; s < 2; s++) net_unpack_input(to_cabinet(tr[size_t(f)], f + s * 7), ci.p[s]);
		m->set_inputs(ci);
		auto t0 = clk::now();
		m->run_frame();
		auto t1 = clk::now();
		m->take_audio(a);
		if (f >= 1500)
		{
			fr.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
			auto t2 = clk::now(); m->save_state_to(st); auto t3 = clk::now();
			if (f % 10 == 0) { auto t4 = clk::now(); m->load_state(st); auto t5 = clk::now(); ld.push_back(std::chrono::duration<double, std::milli>(t5 - t4).count()); }
			sv.push_back(std::chrono::duration<double, std::milli>(t3 - t2).count());
		}
	}
	auto q = [](std::vector<double> v, double p) { std::sort(v.begin(), v.end()); return v[size_t(double(v.size() - 1) * p)]; };
	std::printf("%s: frame %.2f ms median, %.2f ms p99 | save %.3f ms | load %.3f ms | budget %.2f ms -> up to %d frames run again inside one frame\n",
		id.c_str(), q(fr, 0.5), q(fr, 0.99), q(sv, 0.5), q(ld, 0.5), FRAME_US / 1000,
		int((FRAME_US / 1000 - q(fr, 0.5) - q(sv, 0.5)) / (q(fr, 0.5) + q(sv, 0.5))));
	return 0;
}

// two real machines under rollback over a simulated profile, checked against lockstep
static int rom_sync(const std::string &base, const std::string &id, int frames, const scenario &sc)
{
	const int n = 2, delay = 2;
	std::vector<std::vector<u16>> trace;
	for (int s = 0; s < n; s++) { auto t = make_trace(u64(s) * 7 + 3, frames + 64); for (int f = 0; f < frames + 64; f++) t[size_t(f)] = to_cabinet(t[size_t(f)], f + s * 7); trace.push_back(t); }
	machine_game ref; ref.m = boot(base, id);
	if (!ref.m) return 2;
	std::vector<u32> ref_hash;
	for (int f = 0; f < frames; f++)
	{
		u64 m = 0;
		for (int s = 0; s < n; s++) m |= u64(f < delay ? 0 : trace[size_t(s)][size_t(f)]) << (16 * s);
		ref.advance(m, false);
		ref_hash.push_back(ref.hash());
	}
	machine_game g[2];
	rollback_sync rb[2];
	for (int s = 0; s < n; s++)
	{
		g[s].m = boot(base, id);
		rb[s].start(n, s);
		for (int t = 0; t < n; t++) for (int f = 0; f < delay; f++) rb[s].set_input(t, u32(f), 0);
	}
	// the network: the scenario's path, one packet per tick each way
	rng r(99);
	radio ra[2];
	for (int s = 0; s < 2; s++) ra[s].make(*sc.ends[size_t(s)], r, frames * FRAME_US * 2);
	path l[2];
	for (int s = 0; s < 2; s++) { l[s].a = sc.ends[size_t(s)]; l[s].b = sc.ends[size_t(1 - s)]; l[s].d = sc.dist; l[s].ra = &ra[s]; l[s].rb = &ra[1 - s]; l[s].r = rng(u64(s) + 5); }
	std::deque<packet> inbox[2];
	double t = 0;
	u32 mism = 0, checked = 0;
	auto t0 = std::chrono::steady_clock::now();
	while (rb[0].confirmed() < u32(frames) || rb[1].confirmed() < u32(frames))
	{
		t += FRAME_US;
		for (int s = 0; s < n; s++)
		{
			while (!inbox[s].empty() && inbox[s].front().at <= t)
			{
				for (size_t k = 0; k < inbox[s].front().in.size(); k++) rb[s].set_input(1 - s, inbox[s].front().first + u32(k), inbox[s].front().in[k]);
				inbox[s].pop_front();
			}
			u32 c0 = rb[s].confirmed();
			u32 tf = rb[s].head() + delay;
			if (tf < u32(frames) + 60) rb[s].set_input(s, tf, trace[size_t(s)][tf]);
			if (rb[s].head() < u32(frames) + 8) rb[s].advance(g[s]); else rb[s].correct(g[s]);
			for (u32 f = c0; f < rb[s].confirmed() && f < u32(frames); f++) { checked++; if (rb[s].hash_of(f) != ref_hash[f]) mism++; }
			u32 last = tf + 1, first = last > 32 ? last - 32 : 0;
			packet pk{ 0, s, first, {} };
			for (u32 f = first; f < last; f++) pk.in.push_back(rb[s].has_input(s, f) ? trace[size_t(s)][f] * (f >= u32(delay)) : 0);
			double at = l[s].send(t);
			if (at >= 0) { pk.at = at; inbox[1 - s].push_back(pk); std::sort(inbox[1 - s].begin(), inbox[1 - s].end(), [](const packet &a, const packet &b) { return a.at < b.at; }); }
		}
	}
	double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	for (int s = 0; s < n; s++)
	{
		const auto &st = rb[s].stats();
		std::printf("P%d: %u frames, %u rollbacks (max %u deep), %u frames run again, %u stalls\n", s + 1, st.frames, st.rollbacks, st.max_depth, st.resim_frames, st.stalls);
	}
	std::printf("%s over %s: %u confirmed frames checked against lockstep, %u differ (%.1f s)\n", id.c_str(), sc.name.c_str(), checked, mism, secs);
	return mism == 0 && checked > 0 ? 0 : 1;
}
#endif

// ---------------------------------------------------------------------------
int main(int argc, char **argv)
{
	int seconds = 180, seeds = 3, players = 2;
	std::string csv, md;
	std::vector<std::string> pos;
	for (int i = 1; i < argc; i++)
	{
		std::string a = argv[i];
		auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
		if (a == "--seconds") seconds = atoi(next().c_str());
		else if (a == "--seeds") seeds = atoi(next().c_str());
		else if (a == "--players") players = std::clamp(atoi(next().c_str()), 2, 4);
		else if (a == "--csv") csv = next();
		else if (a == "--md") md = next();
		else if (a == "--cost") { FRAME_MS = atof(next().c_str()); SAVE_MS = atof(next().c_str()); LOAD_MS = atof(next().c_str()); }
		else pos.push_back(a);
	}
	auto find_access = [](const std::string &id) -> const end_kind * { for (auto &a : ENDS) if (id == a.id) return &a; return nullptr; };
	auto find_dist = [](const std::string &id) -> const distance * { for (auto &d : DISTANCE) if (id == d.id) return &d; return nullptr; };
	(void)find_access; (void)find_dist;
#ifdef NETSTUDY_ROM
	if (!pos.empty() && pos[0] == "--bench" && pos.size() >= 3) return rom_bench(pos[1], pos[2]);
	if (!pos.empty() && pos[0] == "--rom" && pos.size() >= 3)
	{
		int frames = pos.size() > 3 ? atoi(pos[3].c_str()) : 3000;
		std::string prof = pos.size() > 4 ? pos[4] : "wifi24w:pacific";
		size_t c = prof.find(':');
		const end_kind *a = find_access(prof.substr(0, c));
		const distance *d = find_dist(c == std::string::npos ? "city" : prof.substr(c + 1));
		if (!a || !d) { std::fprintf(stderr, "profile: <end_kind>:<distance>\n"); return 2; }
		scenario sc{ prof, { a, a }, d };
		return rom_sync(pos[1], pos[2], frames, sc);
	}
#endif

	// the grid: both ends on the same kind of end_kind, at every distance, then mixed ends
	std::vector<scenario> grid;
	for (auto &d : DISTANCE)
		for (auto &a : ENDS)
			grid.push_back({ std::string(a.id) + ":" + d.id, std::vector<const end_kind *>(size_t(players), &a), &d });
	const char *mixed[][2] = { { "eth", "wifi5s" }, { "eth", "wifi24w" }, { "wifi5s", "wifi24w" } };
	for (auto &d : DISTANCE)
		if (std::string(d.id) == "city" || std::string(d.id) == "coast" || std::string(d.id) == "pacific")
			for (auto &mx : mixed)
			{
				std::vector<const end_kind *> e;
				for (int k = 0; k < players; k++) e.push_back(find_access(mx[k % 2]));
				grid.push_back({ std::string(mx[0]) + "+" + mx[1] + ":" + d.id, e, &d });
			}

	FILE *fc = csv.empty() ? nullptr : std::fopen(csv.c_str(), "w");
	FILE *fm = md.empty() ? nullptr : std::fopen(md.c_str(), "w");
	if (fc) std::fprintf(fc, "scenario,rtt_ms,netcode,delay,in_sync,stall_pct,freezes_per_min,input_lat_ms,input_lat_p99_ms,rollbacks_per_s,depth_mean,depth_p99,depth_max,deep_rollbacks_per_min,resim_pct,mispredict_pct,timesync_wait_pct,cpu_worst_ms,over_budget_pct\n");
	if (fm)
	{
		std::fprintf(fm, "| Link | RTT ms | Lockstep d=4: stall %% / freezes/min / input ms | Lockstep best d: d / stall %% / input ms | Rollback d=2: input ms / rollbacks/s / mean depth / p99 / max / deep(5+)/min / stall %% | Rollback CPU worst ms |\n");
		std::fprintf(fm, "|---|---:|---|---|---|---:|\n");
	}
	bool all_sync = true;
	std::printf("%-26s %6s | %-24s | %-22s | %s\n", "path", "rtt", "lockstep d=4 stall/frz/lat", "lockstep best d", "rollback d=2 lat/rb/s/depth/p99/max/stall");
	for (const scenario &sc : grid)
	{
		auto emit = [&](netcode nc, int d, const result &r) {
			all_sync = all_sync && r.in_sync;
			if (fc) std::fprintf(fc, "%s,%.1f,%s,%d,%d,%.3f,%.2f,%.1f,%.1f,%.2f,%.2f,%.0f,%.0f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f\n", sc.name.c_str(), r.rtt_ms,
				nc == netcode::lockstep ? "lockstep" : "rollback", d, r.in_sync ? 1 : 0, r.stall_pct, r.freezes_per_min, r.lat_ms, r.lat_p99_ms,
				r.rollbacks_per_s, r.depth_mean, r.depth_p99, r.depth_max, r.deep_per_min, r.resim_pct, r.mispredict_pct, r.wait_pct, r.cpu_worst_ms, r.over_budget_pct);
		};
		result ls4 = run(sc, netcode::lockstep, 4, seconds, seeds);
		emit(netcode::lockstep, 4, ls4);
		// lockstep's best delay: the smallest with stalls under 1 % of frames
		int best = 15;
		result lsb;
		for (int d = 1; d <= 15; d++)
		{
			result r = d == 4 ? ls4 : run(sc, netcode::lockstep, d, seconds, seeds);
			if (d != 4) emit(netcode::lockstep, d, r);
			if (r.stall_pct < 1.0) { best = d; lsb = r; break; }
			if (d == 15) lsb = r;
		}
		result rb[4];
		for (int d = 0; d <= 3; d++) { rb[d] = run(sc, netcode::rollback, d, seconds, seeds); emit(netcode::rollback, d, rb[d]); }
		const result &r2 = rb[2];
		std::printf("%-26s %6.0f | %5.2f%% %5.1f %5.0fms | d=%2d %5.2f%% %5.0fms | %4.0fms %5.2f %4.2f %2.0f %2.0f %5.2f%%%s\n", sc.name.c_str(), r2.rtt_ms,
			ls4.stall_pct, ls4.freezes_per_min, ls4.lat_ms, best, lsb.stall_pct, lsb.lat_ms,
			r2.lat_ms, r2.rollbacks_per_s, r2.depth_mean, r2.depth_p99, r2.depth_max, r2.stall_pct, r2.in_sync && ls4.in_sync ? "" : "  OUT OF SYNC");
		if (fm) std::fprintf(fm, "| %s | %.0f | %.2f %% / %.1f / %.0f | %d / %.2f %% / %.0f | %.0f / %.2f / %.2f / %.0f / %.0f / %.2f / %.2f %% | %.1f |\n", sc.name.c_str(), r2.rtt_ms,
			ls4.stall_pct, ls4.freezes_per_min, ls4.lat_ms, best, lsb.stall_pct, lsb.lat_ms,
			r2.lat_ms, r2.rollbacks_per_s, r2.depth_mean, r2.depth_p99, r2.depth_max, r2.deep_per_min, r2.stall_pct, r2.cpu_worst_ms);
		std::fflush(stdout);
	}
	if (fc) std::fclose(fc);
	if (fm) std::fclose(fm);
	const bool stops = failures_stop();
	std::printf(stops ? "a save or load that fails stops the game\n" : "A FAILED SAVE OR LOAD WENT UNNOTICED\n");
	all_sync = all_sync && stops;
	std::printf(all_sync ? "every player of every run ended in the reference state\n" : "SOME RUNS ENDED OUT OF SYNC\n");
	return all_sync ? 0 : 1;
}
