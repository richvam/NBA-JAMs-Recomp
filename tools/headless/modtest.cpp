// modtest.cpp - load a T-unit program ROM, run the Lua mods in a folder on it and show
// what they changed. usage: modtest [--expect file] prog_lo prog_hi mods_dir game_id [frames] [opt=value...]
// --expect (roadmap 1.8): lines "expect <frame> <symbol or 0xaddress>[:8|:16|:32] <op> <value>",
// op one of == != < > <= >=; after that frame the value is read and compared. Other lines
// "log <text>": a line of the mods' log contains the text, at or after the line the previous
// log/once matched (so they check the order); "once <text>": the same, and exactly one line
// contains it; "nolog <text>": no line does. These are checked at the end of the run.
// A line may start with "<game id>:" or "<option>=<value>:" to apply only to that game, or
// to a run given that opt=value argument. The log also holds a line
// "listed <file>" for each script the mods folder lists.
// (game, frames, env, opt: read by tools/modtests/run_all.sh) and # comments are skipped.
// Exit code 4 when an expectation fails or its symbol is unknown.
#include "tunit.h"
#include "wunit.h"
#include <memory>
#include "mods.h"
#include "games.h"
#include "mod_draw.h"
#include "miniz.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

// CABINET=2: the two-player cabinet ("Four players" off). On Hangtime cabinet players 1 and 2 are
// then the game's player slots 1 and 2 instead of 0 and 1.
static dip_settings test_dips()
{
	dip_settings d;
	d.four_players = !(getenv("CABINET") && atoi(getenv("CABINET")) == 2);
	return d;
}

static std::vector<u8> load(const std::string &p)
{
	std::ifstream f(p, std::ios::binary);
	if (!f) { fprintf(stderr, "missing %s\n", p.c_str()); exit(1); }
	return std::vector<u8>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

struct expectation { int frame; std::string name, op; int bits; long long value; int line; bool done = false; };

static bool compare(long long a, const std::string &op, long long b)
{
	if (op == "==") return a == b;
	if (op == "!=") return a != b;
	if (op == "<") return a < b;
	if (op == ">") return a > b;
	if (op == "<=") return a <= b;
	return a >= b;
}

int main(int argc, char **argv)
{
	std::vector<expectation> expects;
	struct log_expectation { std::string kind, text; int line; };
	std::vector<log_expectation> log_expects;
	std::vector<std::string> log;
	std::vector<int> auto_shots;
	const char *expect_file = nullptr;
	if (argc > 2 && !strcmp(argv[1], "--expect"))
	{
		expect_file = argv[2];
		std::ifstream f(expect_file);
		if (!f) { fprintf(stderr, "missing %s\n", expect_file); return 1; }
		std::string l; int n = 0;
		while (std::getline(f, l))
		{
			n++;
			if (!l.empty() && l.back() == '\r') l.pop_back();
			std::istringstream is(l); std::string kw; is >> kw;
			bool skip = false;
			while (!skip && kw.size() > 1 && kw.back() == ':')
			{
				// "<game id>:" or "<option>=<value>:" (one of this run's opt=value arguments); may repeat
				std::string want = kw.substr(0, kw.size() - 1);
				bool match = argc > 6 && want == argv[6];   // argv[6]: game_id before the shift
				for (int k = 8; k < argc && !match; k++) match = want == argv[k];
				if (!match) skip = true;
				else is >> kw;
			}
			if (skip) continue;
			if (kw == "log" || kw == "once" || kw == "nolog")
			{
				std::string t; std::getline(is, t);
				t.erase(0, t.find_first_not_of(" \t"));
				log_expects.push_back({ kw, t, n });
				continue;
			}
			if (kw != "expect") continue;
			expectation e; std::string v; e.line = n; e.bits = 16;
			if (!(is >> e.frame >> e.name >> e.op >> v) || (e.op != "==" && e.op != "!=" && e.op != "<" && e.op != ">" && e.op != "<=" && e.op != ">="))
			{ fprintf(stderr, "%s:%d: expected \"expect <frame> <symbol>[:bits] <op> <value>\"\n", expect_file, n); return 1; }
			if (auto c = e.name.find(':'); c != std::string::npos) { e.bits = atoi(e.name.c_str() + c + 1); e.name.resize(c); }
			if (e.bits != 8 && e.bits != 16 && e.bits != 32) { fprintf(stderr, "%s:%d: width must be 8, 16 or 32\n", expect_file, n); return 1; }
			e.value = strtoll(v.c_str(), nullptr, 0);
			expects.push_back(e);
		}
		argv += 2; argc -= 2;
	}
	if (argc < 5) { fprintf(stderr, "usage: modtest [--expect file] prog_lo prog_hi mods_dir game_id [frames] [opt=value...]\n"); return 1; }
	auto lo = load(argv[1]), hi = load(argv[2]);
	std::vector<u8> prog(0x100000);
	for (size_t i = 0; i < 0x80000; i++) { prog[i * 2] = lo[i]; prog[i * 2 + 1] = hi[i]; }
	std::vector<u8> orig = prog;
	// Wolf-unit games (nbahangt / nbamht) get a Wolf-unit board; PIC=<n> as in headless_w
	std::string gid = argv[4];
	std::unique_ptr<arcade_machine> mp;
	// APP=<program folder>: the whole game from that folder's roms/ (graphics and sound too),
	// as the program loads it, so SHOT pictures show the game (roadmap 3.6); prog_lo/hi unused
	if (const char *app = getenv("APP"))
	{
		game_catalog cat(app);
		if (const char *mv = getenv("MHT_VERSION")) cat.set_mht_version(!strcmp(mv, "1.03") ? 1 : 0);   // as mht_version in the .ini
		std::string err;
		for (const game_info &g : game_list())
			if (gid == g.id) mp = cat.create(g, err);
		if (!mp) { fprintf(stderr, "APP=%s: cannot load %s: %s\n", app, gid.c_str(), err.c_str()); return 1; }
	}
	else if (gid == "nbahangt" || gid == "nbamht")
	{
		wunit_roms r;
		r.program = prog;
		r.gfx.assign(0x800000, 0);
		r.dcs.assign(0x700000, 0xff);
		mp = std::make_unique<wunit_machine>(std::move(r), getenv("PIC") ? atoi(getenv("PIC")) : 528);
	}
	else
	{
		tunit_roms r;
		r.program = prog;
		r.gfx.assign(0xc00000, 0);
		r.snd_u3.assign(0x20000, 0xff); r.snd_u12.assign(0x80000, 0xff); r.snd_u13.assign(0x80000, 0xff);
		mp = std::make_unique<tunit_machine>(std::move(r), gid == "nbajam" ? tunit_protection::nbajam : tunit_protection::nbajamte);
	}
	arcade_machine &m = *mp;
	// NVPREP=<frames>: first boot the unmodded game from a blank NVRAM for that many frames (it
	// restores factory settings and writes a valid NVRAM), then start the test from that NVRAM,
	// as a game that has been run before boots (roadmap Phase 6: fast_boot.lua)
	std::vector<u8> nvprep;
	if (const char *np = getenv("NVPREP"))
	{
		m.set_dips(test_dips());
		m.reset();
		for (int f = 0, n = atoi(np); f < n; f++) { m.set_inputs(cabinet_inputs{}); m.run_frame(); }
		nvprep = m.nvram();
	}
	mod_manager mods;
	mods.scan(argv[3], "");
	// nba.save writes into a folder of the test's own (never the app's stats/), emptied first;
	// what was saved goes into the log at the end
	mods.set_save_dir(std::string(argv[3]) + "/.modtest_stats");
	std::filesystem::remove_all(mods.save_dir());
	int frames = argc > 5 ? atoi(argv[5]) : 0;
	for (auto &s : mods.mods())
	{
		s.enabled = true;
		log.push_back("listed " + s.file);
		printf("mod %s: \"%s\" %s\n", s.file.c_str(), s.name.c_str(), s.error.empty() ? "" : ("ERROR " + s.error).c_str());
		for (int a = 6; a < argc; a++)
		{
			std::string kv = argv[a]; auto eq = kv.find('=');
			for (auto &o : s.options)
				if (o.id == kv.substr(0, eq))
					for (size_t i = 0; i < o.values.size(); i++) if (o.values[i] == atof(kv.c_str() + eq + 1)) s.opt[o.id] = int(i);
		}
	}
	// SOUND=1: each sound code the game sends its sound board, as a log line "sound 168"
	// (T-unit: an extended code is 7A then its low byte, logged as 1xx)
	bool ext = false;
	if (getenv("SOUND"))
		m.on_sound_command = [&](u8 b) {
			if (b == 0x7a && !ext) { ext = true; return; }
			char t[16]; snprintf(t, sizeof t, "sound %03x", (ext ? 0x100 : 0) | b); ext = false;
			log.push_back(t);
		};
	// with APP=, nba.other_game reads the other games' ROMs from that folder too
	std::unique_ptr<game_catalog> other_cat;
	if (const char *app = getenv("APP"))
	{
		other_cat = std::make_unique<game_catalog>(app);
		mods.set_other_roms([&other_cat](const std::string &id, std::vector<u8> &prog, std::vector<u8> &gfx, bool &wolf, std::string &why) {
			rom_art::roms r;
			for (const game_info &o : game_list())
				if (id == o.id && other_cat->art_roms(o, r) && !r.program.empty() && !r.gfx.empty())
				{ prog = std::move(r.program); gfx = std::move(r.gfx); wolf = r.wolf; return true; }
			why = id + ": ROMs not found";
			return false;
		});
	}
	mods.start(argv[4], m);
	for (auto &l : mods.take_log()) log.push_back(l);
	const std::vector<u8> &now = *m.program_rom();
	for (size_t w = 0; w < now.size() / 2; w++)
		if (now[w * 2] != orig[w * 2] || now[w * 2 + 1] != orig[w * 2 + 1])
			printf("  patched %08X: %04X -> %04X\n", 0xff800000u + u32(w << 4), orig[w * 2] | orig[w * 2 + 1] << 8, now[w * 2] | now[w * 2 + 1] << 8);
	m.set_dips(test_dips());
	m.reset();
	if (!nvprep.empty()) { m.set_nvram(nvprep); m.reset(); printf("  NVRAM from a %s-frame first boot\n", getenv("NVPREP")); }
	// optional: WATCH=<bit address> prints that long every 500 frames; PLAY=1 presses
	// start then shoot/pass periodically to get through the menus into a game
	const char *watch = getenv("WATCH");
	bool play = getenv("PLAY") != nullptr;
	int p0 = getenv("PLAYAT") ? atoi(getenv("PLAYAT")) : 400;   // first frame of the presses
	// LIVE=<frame>:<id>=<value> changes an option at that frame, as the pause menu does (roadmap 1.4)
	const char *live = getenv("LIVE");
	int live_at = live ? atoi(live) : -1;
	int failed = 0;
	std::vector<u8> nv0;   // NVRAM at frame 1 (NVHASH)
	// STATE=<a>:<b> (roadmap N1.2): save the machine and the scripts after frame a, play to
	// frame b, load, and play frames a+1..b again: every frame (main RAM, picture, the
	// scripts' draws) and every script message must be the same. The second time the
	// messages are not added to the log the expectations read.
	int st_a = -1, st_b = -1, st_phase = 0;
	if (const char *sv = getenv("STATE")) { st_a = atoi(sv); if (strchr(sv, ':')) st_b = atoi(strchr(sv, ':') + 1); }
	std::vector<u8> st_mach, st_mods;
	std::vector<u32> st_hash;
	std::vector<std::vector<std::string>> st_logs;
	bool st_load = false;
	// GFXDUMP=<file>: write the graphics ROMs as loaded (with APP=, the real ones) and go on
	if (const char *gd = getenv("GFXDUMP"); gd && m.gfx_rom())
		if (FILE *fo = fopen(gd, "wb")) { fwrite(m.gfx_rom()->data(), 1, m.gfx_rom()->size(), fo); fclose(fo); printf("GFXDUMP %zu bytes\n", m.gfx_rom()->size()); }
	if (const char *gd = getenv("GFXDUMP"); gd && m.program_rom())
		if (FILE *fo = fopen((std::string(gd) + ".prog").c_str(), "wb")) { fwrite(m.program_rom()->data(), 1, m.program_rom()->size(), fo); fclose(fo); }
	// TRACEAT=<hex pc>[:<n>]: from the first time the CPU reaches that address, record the next
	// n (at most 4096, default 4000) instruction addresses and print them once they are in
	static offs_t trace_buf[4096];
	bool trace_done = false;
	if (const char *ta = getenv("TRACEAT"); ta && m.maincpu())
	{
		u32 n = strchr(ta, ':') ? u32(atoi(strchr(ta, ':') + 1)) : 4000;
		if (n > 4096) n = 4096;
		m.watch_pc(u32(strtoul(ta, nullptr, 16)), [&m, n] {
			auto *c = m.maincpu();
			if (c->m_trace) return;
			c->m_trace = trace_buf; c->m_trace_pos = 0; c->m_trace_max = n; c->m_trace_stop = false; c->m_trace_lo = 0;
		});
	}
	for (int f = 0; f < frames; f++)
	{
		if (st_load)
		{
			st_load = false;
			std::string err;
			bool ok = mods.load_state(st_mods, err, [&] { if (m.load_state(st_mach)) return true; err = m.state_error(); return false; });
			printf("  frame %6d  %s\n", f, ok ? ("state of frame " + std::to_string(st_a) + " loaded").c_str() : ("FAIL loading the state: " + err).c_str());
			if (!ok) { failed++; st_phase = 3; }
			else { f = st_a + 1; st_phase = 2; }
		}
		cabinet_inputs in{};
		if (play && f > p0)
		{
			int t = f % 60;
			in.p[0].start = f < p0 + 800 && t < 4;
			in.p[0].shoot = getenv("NOPICK") == nullptr && f >= p0 + 800 && t >= 20 && t < 24;
		}
		mods.apply_presses(in);   // nba.press (roadmap 1.6)
		mods.take_inputs(in);     // nba.input / nba.hold (roadmap 6.F2)
		m.set_inputs(in);
		if (f == live_at)
		{
			std::string kv = strchr(live, ':') + 1;
			auto eq = kv.find('=');
			for (auto &sc : mods.mods())
				for (auto &o : sc.options)
					if (o.id == kv.substr(0, eq))
						for (size_t i = 0; i < o.values.size(); i++)
							if (o.values[i] == atof(kv.c_str() + eq + 1))
							{
								auto before = mod_manager::used_values(sc);
								sc.opt[o.id] = int(i);
								mods.options_changed(sc, before);
								printf("  frame %6d  option %s set to %g%s\n", f, o.id.c_str(), o.values[i], o.live ? " (live)" : " (next game)");
							}
		}
		m.run_frame();
		// PALDUMP=<frame>:<file>: write the 0x8000 colours (0xAARRGGBB) of that frame
		if (const char *pd = getenv("PALDUMP"); pd && strchr(pd, ':') && f == atoi(pd) && m.pens())
			if (FILE *fo = fopen(strchr(pd, ':') + 1, "wb")) { fwrite(m.pens(), 4, 0x8000, fo); fclose(fo); }
		if (auto *c = m.maincpu(); c && c->m_trace == trace_buf && c->m_trace_stop && !trace_done)
		{
			trace_done = true;
			printf("TRACE frame %d, %u instructions:", f, c->m_trace_pos);
			for (u32 i = 0; i < c->m_trace_pos && i < 4096; i++) printf(" %x", trace_buf[i]);
			printf("\n");
		}
		mods.frame();
		std::vector<std::string> frame_log = mods.take_log();
		if (st_phase != 2) for (auto &l : frame_log) log.push_back(l);
		// SHOTLOG=<text> (with SHOTPFX): pictures SHOTCOUNT (10) times, SHOTSTEP (5) frames apart, from the frame
		// a mod logs a line with that text, for events that happen at a frame nobody knows beforehand
		if (const char *sl = getenv("SHOTLOG"); sl && getenv("SHOTPFX"))
			for (auto &l : frame_log)
				if (l.find(sl) != std::string::npos)
				{
					int step = getenv("SHOTSTEP") ? atoi(getenv("SHOTSTEP")) : 5, cnt = getenv("SHOTCOUNT") ? atoi(getenv("SHOTCOUNT")) : 10;
					for (int i = 0; i < cnt; i++) auto_shots.push_back(f + i * step);
				}
		if (st_a >= 0 && st_b > st_a)
		{
			u32 h = fnv1a(m.frame(), size_t(m.width()) * m.height() * 4, m.state_hash());
			for (auto &d : mods.draws()) { int v[6] = { int(d.type), d.x, d.y, d.x2, d.y2, int(d.color) }; h = fnv1a(v, sizeof v, fnv1a(d.s.data(), d.s.size(), h)); }
			if (st_phase == 0 && f == st_a)
			{
				std::string err;
				st_mach = m.save_state();
				if (st_mach.empty()) err = m.state_error();
				else if (!mods.save_state(st_mods, err)) st_mach.clear();
				if (st_mach.empty()) { printf("FAIL saving the state at frame %d: %s\n", f, err.c_str()); failed++; st_phase = 3; }
				else { printf("  frame %6d  state saved: machine %zu bytes, scripts %zu bytes\n", f, st_mach.size(), st_mods.size()); st_phase = 1; }
			}
			else if (st_phase == 1)
			{
				st_hash.push_back(h);
				st_logs.push_back(frame_log);
				if (f == st_b) st_load = true;
			}
			else if (st_phase == 2)
			{
				size_t k = size_t(f - st_a - 1);
				bool same = k < st_hash.size() && st_hash[k] == h && st_logs[k] == frame_log;
				if (!same)
				{
					printf("FAIL after the load, frame %d differs (%s)\n", f, k < st_hash.size() && st_hash[k] != h ? "picture, RAM or draws" : "script messages");
					for (auto &l : frame_log) printf("    now:    %s\n", l.c_str());
					if (k < st_logs.size()) for (auto &l : st_logs[k]) printf("    before: %s\n", l.c_str());
					log.push_back("state FAIL after the load");
					failed++; st_phase = 3;
				}
				else if (f == st_b)
				{
					printf("PASS state: frames %d to %d the same after loading the state of frame %d\n", st_a + 1, st_b, st_a);
					log.push_back("state: frames " + std::to_string(st_a + 1) + " to " + std::to_string(st_b) + " the same after the load");
					st_phase = 3;
				}
			}
		}
		// SHOT=<frame>:<file.png>: the picture of that frame with the mods' overlay (roadmap 1.6)
		if (const char *shot = getenv("SHOT"); shot && f == atoi(shot) && strchr(shot, ':'))
		{
			int w = m.width(), h = m.height();
			canvas cv(w, h);
			std::memcpy(cv.px.data(), m.frame(), size_t(w) * h * 4);
			draw_mod_overlay(cv, mods.draws());
			std::vector<u8> rgb(size_t(w) * h * 3);
			for (size_t i = 0; i < size_t(w) * h; i++) { u32 c = cv.px[i]; rgb[i * 3] = u8(c >> 16); rgb[i * 3 + 1] = u8(c >> 8); rgb[i * 3 + 2] = u8(c); }
			size_t len = 0;
			void *png = tdefl_write_image_to_png_file_in_memory(rgb.data(), w, h, 3, &len);
			if (FILE *fp = fopen(strchr(shot, ':') + 1, "wb")) { fwrite(png, 1, len, fp); fclose(fp); printf("  frame %6d  picture with the overlay: %s (%d draws)\n", f, strchr(shot, ':') + 1, int(mods.draws().size())); log.push_back("picture with " + std::to_string(mods.draws().size()) + " draws"); }
			mz_free(png);
		}
		// SHOTS=<frame>[,<frame>...] and SHOTPFX=<path prefix>: the same for several frames, <prefix><frame>.png
		if (const char *shots = getenv("SHOTS"); getenv("SHOTPFX") && (shots || !auto_shots.empty()))
			for (const char *q = shots ? shots : "0"; *q; )
			{
				if ((shots && atoi(q) == f) || std::find(auto_shots.begin(), auto_shots.end(), f) != auto_shots.end())
				{
					int w = m.width(), h = m.height();
					canvas cv(w, h);
					std::memcpy(cv.px.data(), m.frame(), size_t(w) * h * 4);
					draw_mod_overlay(cv, mods.draws());
					std::vector<u8> rgb(size_t(w) * h * 3);
					for (size_t i = 0; i < size_t(w) * h; i++) { u32 c = cv.px[i]; rgb[i * 3] = u8(c >> 16); rgb[i * 3 + 1] = u8(c >> 8); rgb[i * 3 + 2] = u8(c); }
					size_t len = 0;
					void *png = tdefl_write_image_to_png_file_in_memory(rgb.data(), w, h, 3, &len);
					std::string fn = std::string(getenv("SHOTPFX")) + std::to_string(f) + ".png";
					if (FILE *fp = fopen(fn.c_str(), "wb")) { fwrite(png, 1, len, fp); fclose(fp); }
					mz_free(png);
				}
				const char *c = strchr(q, ','); if (!c) break; q = c + 1;
			}
		for (auto &e : expects)
			if (e.frame == f)
			{
				e.done = true;
				long long a = -1;
				if (e.name.rfind("0x", 0) == 0) a = (long long)strtoul(e.name.c_str(), nullptr, 0);
				else if (auto it = mods.symbols().find(e.name); it != mods.symbols().end()) a = it->second;
				if (a < 0) { printf("FAIL %s:%d: frame %d: %s is not a symbol of %s (%s)\n", expect_file, e.line, f, e.name.c_str(), gid.c_str(), mods.symbols_file().c_str()); failed++; continue; }
				u32 ad = u32(a);
				long long v = e.bits == 8 ? (m.peek16(ad & ~15u) >> (ad & 8)) & 0xff : e.bits == 16 ? m.peek16(ad) : (long long)(m.peek16(ad) | (u32(m.peek16(ad + 16)) << 16));
				bool ok = compare(v, e.op, e.value);
				printf("%s %s:%d: frame %d: %s = %lld (0x%llX), expected %s %lld\n", ok ? "PASS" : "FAIL", expect_file, e.line, f, e.name.c_str(), v, v, e.op.c_str(), e.value);
				if (!ok) failed++;
			}
		// HASH=<frame>[,<frame>...]: the main RAM hash after that frame (roadmap 3.1: a mod
		// with every option off must leave the game as unmodded), into the log as "hash <f> <h>"
		if (const char *hs = getenv("HASH"))
			for (const char *p = hs; *p; )
			{
				if (atoi(p) == f)
				{
					char b[48]; snprintf(b, sizeof b, "hash %d %08x", f, m.state_hash());
					printf("  %s\n", b); log.push_back(b);
				}
				const char *c = strchr(p, ','); if (!c) break; p = c + 1;
			}
		// NVHASH=<frame>[,...]: a hash of the NVRAM after that frame ("nvram <f> <h>"), and the
		// byte ranges that changed since the first of those frames ("nvram <f> changed a-b ..." or "... changed none"),
		// and "nvram <f> last <byte> where <hash of the set of changed bytes>"
		// (roadmap 4.4: a mod must not write NVRAM records)
		if (const char *ns = getenv("NVHASH"))
		{
			if (nv0.empty() && atoi(ns) == f) nv0 = m.nvram();   // the first NVHASH frame is the reference (boot fills a blank NVRAM)
			for (const char *p = ns; *p; )
			{
				if (atoi(p) == f)
				{
					std::vector<u8> nv = m.nvram();
					u32 h = 2166136261u;
					for (u8 x : nv) h = (h ^ x) * 16777619u;
					char b[64]; snprintf(b, sizeof b, "nvram %d %08x", f, h);
					printf("  %s\n", b); log.push_back(b);
					std::string ch = "nvram " + std::to_string(f) + " changed";
					size_t n = std::min(nv.size(), nv0.size()), i = 0; bool any = false;
					while (i < n)
					{
						if (nv[i] == nv0[i]) { i++; continue; }
						size_t j = i; while (j < n && (nv[j] != nv0[j] || (j + 8 < n && nv[j + 8] != nv0[j + 8]))) j++;
						char r[48]; snprintf(r, sizeof r, " %zx-%zx", i, j - 1); ch += r; any = true; i = j;
					}
					if (!any) ch += " none";
					size_t last = 0; for (size_t q = 0; q < n; q++) if (nv[q] != nv0[q]) last = q;
					u32 wh = 2166136261u; for (size_t q = 0; q < n; q++) if (nv[q] != nv0[q]) wh = (wh ^ u32(q)) * 16777619u;
					if (any) { char lb[64]; snprintf(lb, sizeof lb, "nvram %d last %zx where %08x", f, last, wh); printf("  %s\n", lb); log.push_back(lb); }
					printf("  %s\n", ch.c_str()); log.push_back(ch);
				}
				const char *c = strchr(p, ','); if (!c) break; p = c + 1;
			}
		}
		if (watch && f % 500 == 0)
		{
			u32 a = u32(strtoul(watch, nullptr, 0));
			printf("  frame %6d  [%08X] = %08X  pc=%08X\n", f, a, m.peek16(a) | (u32(m.peek16(a + 16)) << 16), m.pc());
		}
	}
	if (frames) printf("ran %d frames, pc=%08X\n", frames, m.pc());
	mods.stop();
	{
		std::error_code ec;
		std::vector<std::filesystem::path> saved;
		for (auto it = std::filesystem::directory_iterator(mods.save_dir(), ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) saved.push_back(it->path());
		std::sort(saved.begin(), saved.end());
		for (auto &p : saved)
		{
			std::ifstream f(p, std::ios::binary);
			std::string ln, n = p.filename().string();
			log.push_back("saved " + n + " " + std::to_string(std::filesystem::file_size(p, ec)) + " bytes");
			printf("  saved stats/%s\n", n.c_str());
			while (std::getline(f, ln)) { log.push_back(n + ": " + ln); printf("    %s\n", ln.c_str()); }
		}
	}
	for (auto &e : expects)
		if (!e.done) { printf("FAIL %s:%d: frame %d was not reached (ran %d frames)\n", expect_file, e.line, e.frame, frames); failed++; }
	for (auto &l : mods.take_log()) log.push_back(l);
	size_t from = 0;
	for (auto &e : log_expects)
	{
		int count = 0; size_t first = log.size();
		for (size_t i = 0; i < log.size(); i++)
			if (log[i].find(e.text) != std::string::npos) { count++; if (i >= from && first == log.size()) first = i; }
		bool ok;
		std::string why;
		if (e.kind == "nolog") { ok = count == 0; why = ok ? "not in the log" : "in the log " + std::to_string(count) + " times"; }
		else
		{
			ok = first < log.size() && (e.kind == "log" || count == 1);
			why = first == log.size() ? (count ? "only before the previous match" : "not in the log") : e.kind == "once" && count != 1 ? "in the log " + std::to_string(count) + " times" : "log line " + std::to_string(first + 1) + ": " + log[first];
			if (first < log.size()) from = first;   // the next one may match the same line
		}
		printf("%s %s:%d: %s \"%s\": %s\n", ok ? "PASS" : "FAIL", expect_file, e.line, e.kind.c_str(), e.text.c_str(), why.c_str());
		if (!ok) failed++;
	}
	int total = int(expects.size() + log_expects.size());
	if (expect_file) printf("%s: %d of %d expectations passed\n", expect_file, total - failed, total);
	return failed ? 4 : 0;
}
