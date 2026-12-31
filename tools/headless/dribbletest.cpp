// dribbletest.cpp - the dribble move button (W7.5) in the real games.
//
//   dribbletest <base> <sym_dir> <frames> [games...]
//
// Player 1 joins a game and plays with one scripted stick. When he has the ball and dribbles, the
// dribble button is pressed for a frame, as the app does it (double_tap), once with turbo let go
// and once with turbo held. Checked: his sequence number becomes the elbows' (ELBO2; or Hangtime's spin's)
// within 20 frames of a press in each game, and never without a press (the quicker
// elbows, ELBO, are the game's own after a rebound). Needs the ROMs.
#include "games.h"
#include "romload.h"
#include "double_tap.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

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
		size_t const a = l.find("addr = 0x");
		if (v == "{" && a != std::string::npos) return u32(strtoul(l.c_str() + a + 7, nullptr, 16));
	}
	return 0;
}

// the sequence numbers, by counting PLYR.EQU's list (the ROMs' own: one more than the
// source's in T.E. and Hangtime; nbajam as in tools/modtests/spin_force.lua)
struct seqs { const char *game; int elbow2, spin; };
static const seqs kSeqs[] = { { "nbajam", 50, -1 }, { "nbajamte", 58, -1 }, { "nbajamse", 58, -1 }, { "nbahangt", 54, 58 }, { "nbamht", 54, 58 } };

int main(int argc, char **argv)
{
	if (argc < 4) { fprintf(stderr, "usage: dribbletest <base> <sym_dir> <frames> [games...]\n"); return 2; }
	const int frames = atoi(argv[3]);
	const std::vector<std::string> want(argv + 4, argv + argc);
	game_catalog cat(argv[1]);
	int failed = 0;
	for (auto &g : game_list())
	{
		if (!want.empty() && std::find(want.begin(), want.end(), g.id) == want.end()) continue;
		std::string why, err;
		if (!cat.available(g, why)) { printf("SKIP %s: %s\n", g.id, why.c_str()); continue; }
		auto m = cat.create(g, err);
		if (!m) { printf("FAIL %s: %s\n", g.id, err.c_str()); failed++; continue; }
		char fp[16];
		snprintf(fp, sizeof fp, "%08x", crc32_of(m->program_rom()->data(), m->program_rom()->size()));
		const std::string sym = std::string(argv[2]) + "/" + g.id + "_" + fp + ".lua";
		const u32 procs = symbol(sym, "plyrproc_t"), gs = symbol(sym, "GAMSTATE");
		const seqs *sq = nullptr;
		for (const seqs &s : kSeqs) if (!strcmp(s.game, g.id)) sq = &s;
		if (!procs || !sq) { printf("FAIL %s: no symbols\n", g.id); failed++; continue; }
		constexpr u32 SEQ = 0x170, OWN = 0x260;
		
		m->set_dips(dip_settings()); m->reset();
		double_tap tap;
		int presses[2] = {}, moves[2] = {}, spins = 0, stray = 0, dribbling = 0, since = 1000, held = 0, was = -1, ready = 0, lost = 0;
		bool latch = false;
		std::vector<float> dropped;
		for (int f = 1; f <= frames; f++)
		{
			cabinet_inputs in{};
			if (f >= 600 && f < 606) in.p[0].shoot = true;
			if (f >= 900 && f < 906) in.p[0].coin = true;
			if (f >= 960 && f < 966) in.p[0].start = true;
			const u32 r = u32(m->peek16(procs)) | u32(m->peek16(procs + 16)) << 16;
			const bool play = gs && m->peek16(gs) == 3 && r;
			const int seq = play ? m->peek16(r + SEQ) : -1, own = play ? s16(m->peek16(r + OWN)) : 0;
			// in the menus and to get the ball: the buttons; with it: right and left, no other button
			if (own != 1) { if (f > 1000 && f % 50 < 4) (play ? in.p[0].pass : in.p[0].shoot) = true; }
			const bool ball = own == 1 && ((seq >= 4 && seq <= 7) || seq == 15);
			ready = ball ? ready + 1 : 0;
			dribbling += ball;
			lost = own == 1 ? 0 : lost + 1;
			if (own == 1 && f % 160 < 110) (f / 160 % 2 ? in.p[0].left : in.p[0].right) = true;
			if (play && own != 1) (f / 90 % 2 ? in.p[0].left : in.p[0].right) = true;
			const int with_turbo = (presses[0] + presses[1]) & 1;
			bool press = false;
			if (since < 1000) since++;
			if (ready >= 12 && since > 160) { press = true; held = with_turbo; presses[held]++; since = 0; }
			// turbo held from before the press to after it, or not at all
			in.p[0].turbo = with_turbo && own == 1 && since > 150;     // held on when the ball is only fumbled
			if (latch && since > 150 && lost < 30) in.p[0].turbo = true;
			latch = in.p[0].turbo;
			if (since < 12 && held) in.p[0].turbo = true;
			in.p[0].turbo = tap.step(press, in.p[0].turbo);
			if (getenv("DRIBBLE_SEQS") && seq != was && since <= 20) printf("     %s frame %d: %d after %d, %d frames after a press%s, own %d\n", g.id, f, seq, was, since, held ? " with turbo held" : "", own);
			const bool move = seq == sq->elbow2 || seq == sq->spin;
			if (move && seq != was)
			{
				if (since <= 20) { moves[held]++; spins += seq == sq->spin; }
				else if (was != sq->elbow2 && was != sq->spin) { stray++; if (getenv("DRIBBLE_SEQS")) printf("     %s frame %d: %d after %d without a press (%d)\n", g.id, f, seq, was, since); }
			}
			was = seq;
			m->set_inputs(in);
			m->run_frame();
			dropped.clear();
			m->take_audio(dropped);
		}
		const bool spin = sq->spin < 0 || spins > 0;
		const bool ok = spin && moves[0] > 0 && moves[1] > 0 && !stray;
		failed += !ok;
		printf("%s %s: %d frames with the ball; the button pressed %d times made %d moves, and with turbo held %d times %d moves (%d spins); %d without a press\n",
		       ok ? "ok  " : "FAIL", g.id, dribbling, presses[0], moves[0], presses[1], moves[1], spins, stray);
		fflush(stdout);
	}
	return failed ? 1 : 0;
}
