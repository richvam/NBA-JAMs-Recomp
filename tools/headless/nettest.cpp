// nettest - run one side of a netplay session headless with scripted inputs.
// MODS=<dir> loads the scripts in <dir>, as the app does with the user's mods. This peer's own
// settings: MODS_ON=<file,file> (default: every script) and MODOPT=<file>:<id>=<index>. The host
// sends its set with the game start; the client runs exactly that set (roadmap 1.7) or stops
// with exit code 3 and names the file that differs.
// WIDE=<columns> (roadmap W3.5): this peer also draws the wide gameplay picture (wide_view, T.E.
// games), with the symbol file from WIDE_SYMS=<dir>, as the app does with Widescreen on. The two
// peers must stay in sync whatever each one shows.
// NETCODE=rollback (host; roadmap N9.2): the table plays rollback, each peer paced at the
// game's refresh rate as the app is; LAG=<ms> and JITTER=<ms> hold this peer's sends that
// long (plus up to JITTER, random). The hashes printed are those of confirmed frames, the
// same in both netcodes for the same script.
// REPLAY=1 (rollback): the final frames are recorded as the app does, and the recording is
// then played on a new machine; exit code 4 when it does not run as the game did.
// LEAVE=<frame>: this peer quits at that frame, as from the pause menu; VANISH=<frame>: it stops
// without a word. The others must go on with the same hashes.
// With MODS=<dir> (MODS_ON=none for no scripts) a line per seat says, for the frames in play, how
// many the computer played it for a player who left, how many of those the game still took for a
// person's (none), how far the player then ran, and how many a person was in the game after it.
// usage: nettest <base> <game> host <port> <frames> <delay> [loss]
//        nettest <base> <game> client <ip> <port> <frames> [loss]
#include "state_file.h"
#include "games.h"
#include "netplay.h"
#include "replay.h"
#include "rollback_machine.h"
#include "mods.h"
#include "romload.h"
#include "wide_view.h"
#include <fstream>
#include <memory>
#include <sstream>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

static cabinet_inputs::player script(int slot, u32 f)
{
	cabinet_inputs::player p{};
	u32 h = (u32(slot) * 2654435761u) ^ ((f / 12) * 40503u);
	h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
	p.up = (h & 3) == 0; p.down = (h & 3) == 1; p.left = (h >> 2 & 3) == 0; p.right = (h >> 2 & 3) == 1;
	p.shoot = (h >> 4 & 7) == 0; p.pass = (h >> 7 & 7) == 0; p.turbo = (h >> 10 & 1);
	u32 g = f % 600;
	p.coin = g >= 60u + u32(slot) * 8 && g < 64u + u32(slot) * 8;
	p.start = g >= 120u + u32(slot) * 8 && g < 126u + u32(slot) * 8;
	return p;
}

// "  NAME = 0x01234567," from a symbol file
static u32 symbol(const std::string &file, const std::string &name)
{
	std::ifstream in(file);
	std::string l;
	while (std::getline(in, l))
	{
		std::istringstream w(l);
		std::string n, eq, v;
		if (!(w >> n >> eq >> v) || n != name || eq != "=") continue;
		if (v.rfind("0x", 0) == 0) return u32(strtoul(v.c_str(), nullptr, 16));
		// NAME = { addr = 0x..., pattern = {...} }: the address (the app also checks the pattern
		// against the ROM; these tests only run the owner's revisions the files were made from)
		size_t const a = l.find("addr = 0x");
		if (v == "{" && a != std::string::npos) return u32(strtoul(l.c_str() + a + 7, nullptr, 16));
	}
	return 0;
}

// The game as it stands for somebody who comes in while it runs (as app::net_give_state), and
// their side of it (as app::net_load)
static bool pack_now(arcade_machine &m, mod_manager &mods, std::vector<u8> &file, std::string &err)
{
	std::vector<u8> mach, scripts;
	if (!m.save_state_to(mach)) { err = m.state_error(); return false; }
	if (!mods.save_state(scripts, err)) return false;
	state_file::header h;
	h.build = "nettest"; h.hash = m.state_hash();
	return state_file::pack(h, mach, scripts, file);
}
static bool load_now(arcade_machine &m, mod_manager &mods, const std::vector<u8> &file, std::string &err)
{
	std::vector<u8> mach, scripts;
	state_file::header h;
	if (!state_file::unpack(file, h, mach, scripts, err)) return false;
	if (!mods.load_state(scripts, err, [&] { return m.load_state(mach); })) return false;
	if (m.state_hash() != h.hash) { err = "another state than was sent"; return false; }
	return true;
}
// SEATAT=<frame>: who watches asks for an open seat then
static void seat_now(netplay &np)
{
	static const char *at = getenv("SEATAT");
	static bool asked = false;
	if (at && !asked && np.watching() && np.frame() >= u32(atoi(at))) { np.want_place(netplay::ANY_SEAT); asked = true; }
}

static bool leave_now(netplay &np, const std::string &role)
{
	static const char *l = getenv("LEAVE"), *v = getenv("VANISH");
	for (const std::string &s : np.take_notices()) fprintf(stderr, "%s: frame %u: %s\n", role.c_str(), np.frame(), s.c_str());
	if (v && np.frame() >= u32(atoi(v))) { fflush(stdout); _Exit(0); }
	if (!l || np.frame() < u32(atoi(l))) return false;
	np.stop();
	fprintf(stderr, "%s: left at frame %u\n", role.c_str(), np.frame());
	return true;
}

// what became of each seat, read from the running game after each frame
struct seat_watch
{
	u32 gamstate = 0, pstatus = 0, objs = 0;
	struct { u32 cpu = 0, wrong = 0, ran = 0, back = 0; int x = 0; bool have = false; } s[4];
	void start(mod_manager &mods)
	{
		const auto &sy = mods.symbols();
		auto at = [&](const char *n) { auto i = sy.find(n); return i == sy.end() ? 0u : i->second; };
		gamstate = at("GAMSTATE"); pstatus = at("PSTATUS"); objs = at("plyrobj_t");
	}
	void frame(arcade_machine &m, const cabinet_inputs &in)
	{
		if (!gamstate || !pstatus || m.peek16(gamstate) != 3) return;
		const u16 people = m.peek16(pstatus);
		for (int k = 0; k < 4; k++)
		{
			auto &w = s[k];
			if (!in.p[k].cpu) { if (w.cpu && people >> k & 1) w.back++; w.have = false; continue; }
			w.cpu++; w.wrong += people >> k & 1;
			if (!objs) continue;
			const u32 o = m.peek16(objs + u32(k) * 32) | u32(m.peek16(objs + u32(k) * 32 + 16)) << 16;
			if (!o) continue;
			const int x = s16(m.peek16(o + 0x80 + 16));
			if (w.have) w.ran += u32(std::abs(x - w.x));
			w.x = x; w.have = true;
		}
	}
	void say(const std::string &role) const
	{
		for (int k = 0; k < 4; k++) if (s[k].cpu) fprintf(stderr, "%s: seat %d: computer %u frames, %u as a person, ran %u, person again %u\n", role.c_str(), k + 1, s[k].cpu, s[k].wrong, s[k].ran, s[k].back);
	}
};

static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main(int argc, char **argv)
{
	if (argc < 6) { fprintf(stderr, "usage\n"); return 1; }
	std::string base = argv[1], id = argv[2], role = argv[3];
	bool host = role == "host";
	mod_manager mods;
	if (const char *md = getenv("MODS"))
	{
		mods.scan(md, "");
		std::string on = getenv("MODS_ON") ? getenv("MODS_ON") : "";
		for (auto &s : mods.mods()) s.enabled = on.empty() || ("," + on + ",").find("," + s.file + ",") != std::string::npos;
		if (const char *mo = getenv("MODOPT"))
		{
			std::string kv = mo;
			size_t c = kv.find(':'), e = kv.find('=');
			for (auto &s : mods.mods())
				if (c != std::string::npos && e != std::string::npos && s.file == kv.substr(0, c)) s.opt[kv.substr(c + 1, e - c - 1)] = atoi(kv.c_str() + e + 1);
		}
		std::string names;
		for (auto &n : mods.active_names(id)) names += (names.empty() ? "" : ", ") + n;
		fprintf(stderr, "%s: own Lua mods on: %s\n", role.c_str(), names.empty() ? "none" : names.c_str());
		mods.set_netplay(true);
	}
	netplay np;
	std::string err;
	const bool want_rb = getenv("NETCODE") && std::string(getenv("NETCODE")) == "rollback";
	int frames, delay = 4;
	double loss = 0;
	if (host)
	{
		frames = atoi(argv[5]); delay = atoi(argv[6]); if (argc > 7) loss = atof(argv[7]);
		if (!np.host(u16(atoi(argv[4])), err)) { fprintf(stderr, "host: %s\n", err.c_str()); return 1; }
	}
	else
	{
		frames = atoi(argv[6]); if (argc > 7) loss = atof(argv[7]);
		if (!np.join(argv[4], u16(atoi(argv[5])), err)) { fprintf(stderr, "join: %s\n", err.c_str()); return 1; }
	}
	np.socket().loss = loss;
	if (getenv("LAG")) np.socket().lag_ms = atoi(getenv("LAG"));
	if (getenv("JITTER")) np.socket().jitter_ms = atoi(getenv("JITTER"));
	int want_players = getenv("PLAYERS") ? atoi(getenv("PLAYERS")) : 2;

	game_catalog cat(base);
	const game_info *gi = nullptr;
	for (auto &g : game_list()) if (id == g.id) gi = &g;
	if (!gi) { fprintf(stderr, "unknown game\n"); return 1; }
	std::unique_ptr<arcade_machine> m;

	auto t0 = net_now_ms();
	if (host)
	{
		while (np.players() < want_players)
		{
			np.poll(); sleep_ms(5);
			if (net_now_ms() - t0 > 30000) { fprintf(stderr, "no client\n"); return 1; }
		}
		m = cat.create(*gi, err);
		if (!m) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
		dip_settings d;
		m->set_dips(d);
		mods.set_rollback(want_rb);
		mods.start(id, *m);
		m->reset();
		const std::string ds = mods.net_description(id);
		np.host_start(id, mods.net_fingerprint(m->fingerprint()), d, m->nvram(), delay, want_rb ? mod_manager::rollback_description(ds) : ds, want_rb ? netplay::netcode::rollback : netplay::netcode::lockstep);
	}
	else
	{
		while (!np.start_received())
		{
			np.poll(); sleep_ms(5);
			if (!np.active()) { fprintf(stderr, "client: %s\n", np.error().c_str()); return 1; }
		}
		m = cat.create(*gi, err);
		if (!m) { np.client_ready(false, err); return 1; }
		// NOSYNC=1 (a control for the test): keep this peer's own mods instead of the host's
		if (!getenv("NOSYNC") && !mods.net_apply(id, np.start_mods(), err)) { np.client_ready(false, err); np.poll(); fprintf(stderr, "client: refused: %s\n", err.c_str()); return 3; }
		std::string names;
		for (auto &n : mods.active_names(id)) names += (names.empty() ? "" : ", ") + n;
		fprintf(stderr, "client: running the host's Lua mods: %s\n", names.empty() ? "none" : names.c_str());
		mods.set_rollback(np.code() == netplay::netcode::rollback);
		mods.start(id, *m);
		if (mods.net_fingerprint(m->fingerprint()) != np.start_fingerprint()) { np.client_ready(false, "different ROMs"); np.poll(); fprintf(stderr, "fingerprint mismatch\n"); return 1; }
		m->set_nvram(np.start_nvram());
		m->set_dips(np.start_dips());
		m->reset();
		if (!np.start_state().empty() && !load_now(*m, mods, np.start_state(), err)) { np.client_ready(false, err); np.poll(); fprintf(stderr, "client: the running game did not load: %s\n", err.c_str()); return 1; }
		if (np.start_frame()) fprintf(stderr, "client: came in at frame %u, %zu bytes\n", np.start_frame(), np.start_state().size());
		np.client_ready(true, "");
	}
	std::unique_ptr<wide_view> wide;
	long wide_frames = 0;
	if (const char *wc = getenv("WIDE"))
	{
		std::vector<u8> *prog = m->program_rom();
		char fp[16];
		snprintf(fp, sizeof fp, "%08x", prog ? crc32_of(prog->data(), prog->size()) : 0u);
		std::string const f = std::string(getenv("WIDE_SYMS") ? getenv("WIDE_SYMS") : "mods/sym") + "/" + id + "_" + fp + ".lua";
		wide_symbols ws;
		ws.display = symbol(f, "DISPLAY"); ws.objlst = symbol(f, "OBJLST"); ws.worldtlx = symbol(f, "WORLDTLX");
		ws.worldtly = symbol(f, "WORLDTLY"); ws.gndx = symbol(f, "gndx"); ws.gndpos_t = symbol(f, "gndpos_t");
		ws.dtype = symbol(f, "dtype"); ws.dpage = symbol(f, "dpage"); ws.pcnt = symbol(f, "PCNT"); ws.scrntl = symbol(f, "SCRNTL"); ws.scrnlr = symbol(f, "SCRNLR");
		if (!ws.complete()) { fprintf(stderr, "%s: WIDE: no symbols in %s\n", role.c_str(), f.c_str()); return 1; }
		const wide_game *wg = wide_game_for(id.c_str());
		if (!wg) { fprintf(stderr, "%s: WIDE: no wide view for %s\n", role.c_str(), id.c_str()); return 1; }
		wide = std::make_unique<wide_view>(*m, ws, atoi(wc), *wg);
		fprintf(stderr, "%s: drawing the wide view, %d columns\n", role.c_str(), wide->columns());
	}
	fprintf(stderr, "%s: slot %d, players %d, start\n", role.c_str(), np.local_slot(), np.players());
	u32 stalls = 0;
	seat_watch seats;
	seats.start(mods);
	auto tstart = net_now_ms();
	if (np.code() == netplay::netcode::rollback)
	{
		// as app::step_rollback, one display frame per tick of the game's clock
		replay rec;
		rec.game = id; rec.online = true; rec.players = u8(np.here());
		rec.mods = mods.net_description(id);
		if (!host) rec.dips = np.start_dips();
		rec.nvram = m->nvram();
		rec.fingerprint = m->fingerprint();
		mods.outside() = { mod_outside::record, mods.outside().list, 0 };
		rollback_machine g;
		const u32 first = np.start_frame();
		g.start(*m, mods, first);
		std::vector<float> sound;
		double worst = 0, busy = 0;
		const int n = netplay::SEATS, dl = np.delay();
		int me = np.seated() ? np.local_slot() : -1;
		rollback_sync rb;
		rb.start(n, me, rollback_sync::MAX_PREDICT, first);
		if (!first) for (int s = 0; s < n; s++) for (int f = 0; f < dl; f++) rb.set_input(s, u32(f), 0);
		const double tick = 1000.0 / m->refresh_hz();
		u32 ticks = 0, waits = 0, wrong = 0, pressed[4] = {};
		const u32 t0 = net_now_ms();
		while (np.frame() < u32(frames))
		{
			np.poll();
			if (leave_now(np, role)) return 0;
			if (!np.active()) { fprintf(stderr, "%s: ended: %s at frame %u\n", role.c_str(), np.error().c_str(), np.frame()); return 1; }
			if (np.stage() != netplay::phase::running) { sleep_ms(1); continue; }
			const u32 due = t0 + u32(ticks * tick);
			if (int(net_now_ms() - due) < 0 && np.buffered() <= dl + 1) { sleep_ms(1); continue; }
			ticks++;
			seat_now(np);
			if (np.wants_state() && np.frame() == rb.confirmed())
			{
				std::vector<u8> file;
				if (rb.at_confirmed(g, [&] { return pack_now(*m, mods, file, err); })) np.give_state(np.frame(), file);
				else { fprintf(stderr, "%s: no state: %s\n", role.c_str(), err.c_str()); np.refuse_state(err); }
			}
			me = np.seated() ? np.local_slot() : -1;
			rb.set_local(me);
			for (auto &c : np.take_seat_changes()) rb.forget(c.slot, c.from);
			u8 empty = 0;
			for (int s = 0; s < n; s++) if (np.gone(s)) empty |= u8(1u << s);
			rb.set_vacant(empty);
			u16 v;
			for (u32 f = rb.confirmed(); f < rb.confirmed() + u32(rollback_sync::RING) - 4; f++)
				for (int s = 0; s < n; s++) if (!rb.has_input(s, f) && np.slot_input(s, f, v)) rb.set_input(s, f, v);
			const auto w0 = std::chrono::steady_clock::now();
			const int half = int(np.rtt_ms() / 2.0 / tick + 0.5);
			if ((rb.frame_advantage(half) >= 2 && (ticks & 1)) || (me >= 0 && np.held(rb.head() + u32(dl)))) { waits++; rb.correct(g); }
			else
			{
				const u32 tf = rb.head() + u32(dl);
				cabinet_inputs::player local = me >= 0 ? script(me, tf - u32(dl)) : cabinet_inputs::player{};   // lockstep samples script(frame) for frame + delay
				if (me >= 0 && !rb.has_input(me, tf)) { np.set_local_input(tf, local); rb.set_input(me, tf, net_pack_input(local)); }
				if (!rb.advance(g)) stalls++;
				else
				{
					sound.clear(); m->take_audio(sound);
					cabinet_inputs now{};
					for (int s = 0; s < 4; s++) net_unpack_input(u16(rb.used_inputs(rb.head() - 1) >> (16 * s)), now.p[s]);
					seats.frame(*m, now);
				}
			}
			if (rb.failed()) { fprintf(stderr, "%s: rollback failed: %s\n", role.c_str(), g.why().c_str()); return 1; }
			g.confirm(rb, &rec);
			const double w = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - w0).count();
			worst = std::max(worst, w); busy += w;
			np.flush();
			while (np.frame() < rb.confirmed() && np.frame() < u32(frames) && np.can_run())
			{
				const u32 f = np.frame();
				if (np.merged_input(f) != rb.used_inputs(f)) wrong++;
				for (int s = 0; s < 4; s++) if (np.merged_input(f) >> (16 * s) & 0x1ff) pressed[s]++;
				if (f % 300 == 0) printf("%u %08x\n", f, rb.hash_of(f));
				np.frame_done(rb.hash_of(f));
			}
		}
		auto te = net_now_ms();
		while (net_now_ms() - te < 1500) { np.poll(); sleep_ms(2); }
		const auto &st = rb.stats();
		fprintf(stderr, "%s: rollback: done %d frames in %u ms, %u rollbacks (max %u deep), %u frames run again, %u stalls, %u time-sync waits, %u frames merged differently, desync=%d ping=%d\n",
			role.c_str(), frames, net_now_ms() - tstart, st.rollbacks, st.max_depth, st.resim_frames, stalls, waits, wrong, np.desynced(), np.ping_ms());
		fprintf(stderr, "%s: a tick took %.2f ms on average, %.2f at worst\n", role.c_str(), busy / ticks, worst);
		fprintf(stderr, "%s: frames with something pressed, per seat: %u %u %u %u\n", role.c_str(), pressed[0], pressed[1], pressed[2], pressed[3]);
		seats.say(role);
		const bool late = first != 0;
		np.stop();
		if (np.desynced() || wrong) return 2;
		if (getenv("REPLAY") && !late)
		{
			// as app::watch_replay: from the file, on a new machine with the scripts started again
			rec.end_hash = g.final_hash();
			rec.answers = mods.outside().list;
			replay rp;
			if (!replay::decode(rec.encode(), rp, err)) { fprintf(stderr, "%s: replay: %s\n", role.c_str(), err.c_str()); return 4; }
			mods.stop();
			mod_manager pm;
			if (getenv("MODS")) pm.scan(getenv("MODS"), "");
			if (!pm.net_apply(id, rp.mods, err, "the replay")) { fprintf(stderr, "%s: replay: %s\n", role.c_str(), err.c_str()); return 4; }
			auto m2 = cat.create(*gi, err);
			if (!m2) { fprintf(stderr, "%s\n", err.c_str()); return 4; }
			m2->set_nvram(rp.nvram); m2->set_dips(rp.dips);
			pm.set_netplay(true);
			pm.outside() = { mod_outside::play, rp.answers, 0 };
			pm.start(id, *m2);
			m2->set_nvram(rp.nvram);
			m2->reset();
			replay_player pl;
			const u32 fc = rp.count();
			const bool same = pl.begin(std::move(rp), *m2, pm, 4);
			while (pl.step()) { sound.clear(); m2->take_audio(sound); }
			fprintf(stderr, "%s: replay: %u frames, start %s, drift %lld, end %08x (game %08x)\n", role.c_str(), fc, same ? "same" : "DIFFERENT", (long long)pl.drift(), m2->state_hash(), rec.end_hash);
			if (!same || pl.drift() >= 0) return 4;
		}
		return 0;
	}
	while (np.frame() < u32(frames))
	{
		np.poll();
		if (leave_now(np, role)) return 0;
		if (!np.active()) { fprintf(stderr, "%s: ended: %s at frame %u\n", role.c_str(), np.error().c_str(), np.frame()); return 1; }
		if (!np.can_run()) { stalls++; sleep_ms(1); continue; }
		seat_now(np);
		if (np.wants_state())
		{
			std::vector<u8> file;
			if (pack_now(*m, mods, file, err)) np.give_state(np.frame(), file);
			else { fprintf(stderr, "%s: no state: %s\n", role.c_str(), err.c_str()); np.refuse_state(err); }
		}
		cabinet_inputs::player local = np.seated() ? script(np.local_slot(), np.frame()) : cabinet_inputs::player{};
		// MENU=<frame>: this peer has the pause menu open for 600 frames from that frame. The
		// app then sends nothing pressed (app::menu_inputs) and the game goes on (U5.3).
		if (const char *mf = getenv("MENU"))
			if (np.frame() >= u32(atoi(mf)) && np.frame() < u32(atoi(mf)) + 600) local = cabinet_inputs::player{};
		// as the app does online (app::step_game): nba.press for this peer's own player, sent like
		// the pad; then nba.input / nba.hold on the merged inputs
		cabinet_inputs li{};
		li.p[0] = local;
		if (np.seated()) mods.apply_presses(li, np.local_slot());
		local = li.p[0];
		cabinet_inputs in = np.frame_inputs(local);
		mods.take_inputs(in);
		if (getenv("CHEAT") && np.frame() >= 400 && np.frame() < 460) in.p[0].left = true;
		m->set_inputs(in);
		m->run_frame();
		std::vector<float> a; m->take_audio(a);
		mods.frame();
		seats.frame(*m, in);
		if (wide && wide->show_wide()) wide_frames++;
		u32 h = m->state_hash();
		if (np.frame() % 300 == 0) printf("%u %08x\n", np.frame(), h);
		np.frame_done(h);
	}
	// keep serving the peer for a moment so it can finish too
	auto te = net_now_ms();
	while (net_now_ms() - te < 1500) { np.poll(); sleep_ms(2); }
	fprintf(stderr, "%s: done %d frames in %u ms, stall polls %u, desync=%d ping=%d\n", role.c_str(), frames, net_now_ms() - tstart, stalls, np.desynced(), np.ping_ms());
	seats.say(role);
	if (wide) fprintf(stderr, "%s: the wide view was shown in %ld frames\n", role.c_str(), wide_frames);
	np.stop();
	return np.desynced() ? 2 : 0;
}
