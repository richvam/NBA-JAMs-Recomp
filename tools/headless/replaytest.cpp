// replaytest.cpp - replays (roadmap N5.4, src/app/replay.h).
//
//   replaytest                          the file: no ROM needed (CI)
//   replaytest <base> <game> [frames]   with the user's ROMs: a game is recorded with scripted
//                                       inputs, a reset and a Lua mod that asks for the date, a
//                                       saved file and random numbers; the file is played on a new
//                                       machine, sought back and forward, and taken over
#include "replay.h"
#include "games.h"
#include "miniz.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

static int g_ok = 0, g_bad = 0;
static void check(bool ok, const std::string &what)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
	(ok ? g_ok : g_bad)++;
}

static cabinet_inputs inputs_for(int f)
{
	cabinet_inputs in{};
	if (f >= 600 && f < 606) in.p[0].shoot = true;            // past an error screen
	if (f >= 900 && f < 906) { in.p[0].start = true; in.p[1].start = true; }
	if (f > 960 && (f % 50) < 4) { in.p[0].shoot = true; in.p[1].shoot = true; }
	if (f > 1400 && (f % 200) < 60) in.p[0].right = true;
	if (f > 1400 && (f % 170) < 50) in.p[1].left = true;
	if (f > 1400 && (f % 90) < 5) in.p[0].turbo = true;
	if (f > 1400 && (f % 130) < 3) in.p[1].pass = true;
	return in;
}

static void file_tests()
{
	{
		// what a controller held, newest first
		replay h;
		auto put = [&](int n, auto set) { cabinet_inputs in; set(in.p[2]); in.p[0].up = true; for (int i = 0; i < n; i++) h.add(in, false); };
		put(30, [](auto &) {});
		put(5, [](auto &p) { p.right = p.turbo = true; });
		put(3, [](auto &p) { p.right = p.down = p.turbo = p.shoot = true; });
		put(2, [](auto &p) { p.left = p.right = true; p.start = true; });
		put(4, [](auto &p) { p.pass = true; });
		const auto r = h.history(2, h.count(), 10), early = h.history(2, 33, 10), two = h.history(2, h.count(), 2);
		check(r.size() == 5 && r[0].frames == 4 && r[0].pass && !r[0].x && r[1].frames == 2 && !r[1].x && !r[1].pass && r[2].frames == 3 && r[2].x == 1 && r[2].y == 1 && r[2].shoot && r[2].turbo &&
		      r[3].frames == 5 && !r[3].y && r[4].frames == 30, "the inputs of a player as rows, newest first, with how long each was held");
		check(early.size() == 2 && early[0].frames == 3 && early[1].frames == 30 && two.size() == 2 && h.history(2, 0, 10).empty() && h.history(0, 99, 10).size() == 1,
		      "the same from an earlier place, for another player and cut to a number of rows");
	}
	replay a;
	a.build = "1.2.3"; a.game = "nbajamte"; a.mods = "x.lua\t00000000\ta=1\n";
	a.started_at = 1766000000; a.players = 2; a.online = true; a.fingerprint = 0xdeadbeef; a.seed = 77; a.end_hash = 5;
	a.dips.free_play = false; a.dips.country = 2; a.dips.video_clips = false;
	a.nvram = { 1, 2, 3 };
	a.answers = { { true, std::string("a\0b", 3) }, { false, "no stats/x.txt" } };
	const uint32_t n = 30000;
	std::vector<uint32_t> want;
	uint32_t x = 1;
	for (uint32_t f = 0; f < n; f++)
	{
		if (f % 7 == 0) x = x * 1664525 + 1013904223;
		cabinet_inputs in{};
		for (int p = 0; p < 4; p++)
		{
			auto &q = in.p[p];
			bool *b[9] = { &q.up, &q.down, &q.left, &q.right, &q.shoot, &q.pass, &q.turbo, &q.start, &q.coin };
			for (int k = 0; k < 9; k++) *b[k] = x >> ((p * 9 + k) % 32) & 1;
		}
		in.service = x >> 3 & 1; in.test = x >> 4 & 1; in.volume_up = x >> 5 & 1; in.volume_down = x >> 6 & 1;
		if (f % replay::kCheckEvery == 0) a.checks.push_back(f);
		a.add(in, f == 1234);
	}
	const size_t plain = a.encode().size();
	{ replay e = a; e.note_name(1, ""); check(e.names.empty() && e.encode() == a.encode(), "a replay without names is the file it always was"); }
	a.names = { { 0, 0, "Rich" }, { 0, 2, "KingKong" }, { 900, 2, "" }, { 1200, 2, "Dana" } };
	const std::vector<uint8_t> file = a.encode();
	replay b;
	std::string err;
	check(replay::decode(file, b, err), "a file reads back " + err);
	check(b.build == a.build && b.game == a.game && b.mods == a.mods && b.started_at == a.started_at && b.players == 2 && b.online && b.fingerprint == a.fingerprint &&
	      b.seed == 77 && b.end_hash == 5 && b.nvram == a.nvram && b.checks == a.checks && b.length == n, "its header, NVRAM, seed and hashes are the same");
	check(!b.dips.free_play && b.dips.country == 2 && !b.dips.video_clips && b.dips.four_players, "its cabinet switches are the same");
	check(plain < file.size() && b.names.size() == 4 && b.name_at(0, 5) == "Rich" && b.name_at(2, 899) == "KingKong" && b.name_at(2, 1000).empty() && b.name_at(2, 1200) == "Dana" && b.name_at(1, 9999).empty(),
	      "the players' names are kept, with when each took a seat or left it");
	check(b.answers.size() == 2 && b.answers[0].ok && b.answers[0].text == a.answers[0].text && !b.answers[1].ok, "the mods' answers are the same");
	bool same = b.count() == n, resets = true;
	for (uint32_t f = 0; f < n && same; f++)
	{
		bool ra, rb;
		cabinet_inputs p = a.at(f, ra), q = b.at(f, rb);
		same = !std::memcmp(&p, &q, sizeof p) && ra == rb;
		resets = resets && ra == (f == 1234);
	}
	check(same && b.frames == a.frames, "every input of 30000 frames is the same");
	check(resets, "the reset is on its own frame only");
	printf("      %zu bytes for %u frames of changing inputs\n", file.size(), n);

	replay h;
	check(replay::decode(file, h, err, true) && h.game == a.game && h.length == n && h.frames.empty(), "the list's part reads alone");
	bool refused = true, crashed = false;
	for (size_t cut : { size_t(0), size_t(3), size_t(11), size_t(40), file.size() / 2, file.size() - 1 })
		refused = refused && !replay::decode(std::vector<uint8_t>(file.begin(), file.begin() + long(cut)), h, err);
	check(refused, "an incomplete file is refused");
	refused = true;
	for (size_t at = 0; at < file.size(); at += 97) { auto d = file; d[at] ^= 0x40; refused = refused && !replay::decode(d, h, err); }
	check(refused, "a changed byte anywhere is refused");
	// a file made to do harm has a right CRC: every length in it is still checked
	uint32_t r = 12345;
	for (int i = 0; i < 3000; i++)
	{
		auto d = file;
		for (int k = 0; k < 3; k++) { r = r * 1664525 + 1013904223; d[8 + (r >> 8) % (i % 2 ? 120 : d.size() - 12)] = uint8_t(r >> 24); }
		const uint32_t c = uint32_t(mz_crc32(MZ_CRC32_INIT, d.data(), d.size() - 4));
		for (int k = 0; k < 4; k++) d[d.size() - 4 + size_t(k)] = uint8_t(c >> (8 * k));
		if (replay::decode(d, h, err) && (h.count() != h.length || h.frames.size() % replay::kFrameBytes)) crashed = true;
	}
	check(!crashed, "3000 forged files with a right CRC are refused or whole");
	check(!replay::decode(std::vector<uint8_t>(2000, 7), h, err) && err == "it is not a replay file", "another file is refused by name");

	replay c = a;
	c.cut(601, 1);
	check(c.count() == 601 && c.checks.size() == 3 && c.answers.size() == 1, "cut keeps the frames, checks and answers up to there");
}

// ---------------------------------------------------------------- with ROMs
struct session { std::unique_ptr<arcade_machine> m; std::unique_ptr<mod_manager> mods; };

static const char *kMod = R"(mod = { name = "Replay test", description = "x" }
local t, last, seen = {}, "", 0
function on_load() last = nba.load("replaytest.txt") or "none"; nba.log("load " .. last) end
function on_frame(n)
  if n % 400 == 0 then t[#t + 1] = nba.date(); seen = seen + #t end
  if n % 250 == 0 then nba.press(math.random(1, 2), math.random(2) == 1 and "shoot" or "turbo", 6) end
  if n == 700 then nba.save("replaytest.txt", "written at " .. math.random(1000000)) end
  if n == 900 then last = nba.load("replaytest.txt") end
end
)";

// views (mod_manager::set_view): one that draws, one that tries to change the game by names the
// text scan does not see
static const char *kShow = R"(mod = { name = "Show" }
local since = 0
function on_frame(n) since = since + 1; nba.text(2, 2, "since " .. since); nba.rect(0, 0, 4, 4, 0xffffff) end
)";
static const char *kCheat = R"(mod = { name = "Cheat" }
local api = nba
local tried, refused = 0, 0
local function try(f, ...) tried = tried + 1; if not pcall(api[f], ...) then refused = refused + 1 end end
function on_frame(n)
  try("wri" .. "te16", 0x01000000, n & 0xffff); try("wri" .. "te8", 0x01000100, 1); try("wri" .. "te32", 0x01000200, 1)
  try("rom_wri" .. "te16", 0xff800000, 1); try("press", 1, "start", 5); try("hold", 1, 5); try("date"); try("load", "replaytest.txt")
  try("save", "cheat.txt", "x"); math.random()
  nba.text(9, 9, tried == refused and "refused" or "CHANGED")
end
)";

// as the program starts a game: NVRAM and switches, the mods, the NVRAM again for a replay, a reset
static bool begin(game_catalog &cat, const game_info &g, const std::string &dir, const replay *from, session &s)
{
	std::string err;
	s.mods = std::make_unique<mod_manager>();
	s.m = cat.create(g, err);
	if (!s.m) { printf("%s\n", err.c_str()); return false; }
	s.mods->scan(dir, "");
	for (auto &m : s.mods->mods()) m.enabled = true;
	if (from)
	{
		if (!s.mods->net_apply(g.id, from->mods, err, "the replay")) { printf("%s\n", err.c_str()); return false; }
		s.m->set_nvram(from->nvram);
	}
	s.m->set_dips(from ? from->dips : dip_settings{});
	s.mods->set_seed(from ? from->seed : 4242);
	s.mods->outside() = { from ? mod_outside::play : mod_outside::record, from ? from->answers : std::vector<mod_answer>{}, 0 };
	s.mods->start(g.id, *s.m);
	if (from) s.m->set_nvram(from->nvram);
	s.m->reset();
	return true;
}

static void rom_tests(const std::string &base, const game_info &g, int frames)
{
	namespace fs = std::filesystem;
	game_catalog cat(base);
	std::string why;
	if (!cat.available(g, why)) { printf("SKIP %s: %s\n", g.id, why.c_str()); return; }
	const fs::path dir = fs::temp_directory_path() / (std::string("nbaj_replaytest_") + g.id);
	std::error_code ec;
	fs::remove_all(dir, ec);
	fs::create_directories(dir / "mods");
	std::ofstream(dir / "mods" / "replaytest.lua") << kMod;
	const std::string mods = (dir / "mods").string(), stats = (dir / "stats" / "replaytest.txt").string();
	auto text = [](const std::string &p) { std::ifstream f(p); return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); };

	std::vector<float> a;
	replay rec;
	std::vector<u32> ref;
	{
		session s;
		if (!begin(cat, g, mods, nullptr, s)) { check(false, "the game starts"); return; }
		rec.game = g.id; rec.build = "test"; rec.mods = s.mods->net_description(g.id);
		rec.nvram = s.m->nvram(); rec.seed = 4242; rec.fingerprint = s.m->fingerprint();
		for (int f = 0; f < frames; f++)
		{
			const bool reset = f == 500;
			if (reset) s.m->reset();
			ref.push_back(s.m->state_hash());
			cabinet_inputs in = inputs_for(f);
			s.mods->apply_presses(in);
			rec.record(in, reset, *s.m);
			s.mods->take_inputs(in);
			s.m->set_inputs(in); s.m->run_frame(); s.mods->frame();
			a.clear(); s.m->take_audio(a);
		}
		rec.end_hash = s.m->state_hash();
		rec.answers = s.mods->outside().list;
		for (auto &l : s.mods->take_log()) printf("      log: %s\n", l.c_str());
	}
	const std::string written = text(stats);
	check(rec.answers.size() >= 4 && !written.empty(), "the mod asked for the date and its file, and wrote it (" + std::to_string(rec.answers.size()) + " answers)");
	const std::vector<uint8_t> file = rec.encode();
	printf("      %s: %zu bytes for %d frames (%.0f s of game)\n", g.id, file.size(), frames, frames / 54.7);
	std::ofstream(stats, std::ios::trunc) << "changed since";

	replay rp;
	std::string err;
	check(replay::decode(file, rp, err), "the file reads " + err);
	std::ofstream(dir / "mods" / "a_show.lua") << kShow;           // not there when it was recorded
	std::ofstream(dir / "mods" / "z_cheat.lua") << kCheat;
	session s;
	if (!begin(cat, g, mods, &rp, s)) { check(false, "the replay starts"); return; }
	check(s.m->fingerprint() == rp.fingerprint, "the ROMs and mods are the same");
	replay_player p;
	check(p.begin(rp, *s.m, *s.mods, 8), "it starts in the same state");
	const bool views = s.mods->set_view("a_show.lua", true) && s.mods->set_view("z_cheat.lua", true);
	auto shown = [&](const char *t) { int n = 0; for (const mod_draw &d : s.mods->draws()) n += d.type == mod_draw::text && d.s.find(t) != std::string::npos; return n; };
	check(views && !s.mods->set_view("replaytest.lua", true) && !s.mods->set_view("none.lua", true), "two mods that only show something are added, one that it was recorded with is not");
	auto run_to_end = [&](const char *what) {
		int bad = -1;
		while (!p.at_end())
		{
			const uint32_t f = p.pos();
			bool reset; rp.at(f, reset);
			if (!reset && s.m->state_hash() != ref[f] && bad < 0) bad = int(f);
			p.step();
			a.clear(); s.m->take_audio(a);
		}
		check(bad < 0 && s.m->state_hash() == rp.end_hash && p.drift() < 0, std::string(what) + (bad < 0 ? "" : ", differs at frame " + std::to_string(bad)));
	};
	auto go = [&](uint32_t f, const char *what) {
		const auto t0 = std::chrono::steady_clock::now();
		const uint32_t from = p.pos();
		std::string w;
		bool ok = p.seek(f, w);
		const uint32_t landed = p.pos();
		while (p.seek_step()) { a.clear(); s.m->take_audio(a); }
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		check(ok && p.pos() == f && s.m->state_hash() == ref[f], std::string(what) + ": " + std::to_string(from) + " to " + std::to_string(f) + " from " + std::to_string(landed) + " in " + std::to_string(int(ms)) + " ms " + w);
	};
	run_to_end("played on a new machine, every frame is as recorded");
	check(text(stats) == "changed since", "playing it writes nothing in stats/");
	check(shown("since " ) == 1 && shown("refused") == 1 && !shown("CHANGED"), "the added mods drew, and what would change the game was refused");
	const uint32_t n = uint32_t(frames);
	go(n - 100, "back a little");
	go(n - 101, "one frame back");
	check(shown("since ") == 1 && !shown(("since " + std::to_string(n - 101)).c_str()), "after going back the added mods start afresh");
	s.mods->set_view("a_show.lua", false);
	check(!shown("since ") && shown("refused") == 1 && !s.mods->view_on("a_show.lua"), "one is taken away at once, the other stays");
	s.mods->set_view("a_show.lua", true);
	check(shown("since 1") == 1 && shown("refused") == 1, "and put back at once, while nothing runs");
	go(n / 2 + 7, "back to the middle");
	go(0, "back to the start");
	go(n * 3 / 4 + 11, "forward");
	run_to_end("after all that, on to the end as recorded");

	// taken over for a while: other inputs, then back to the very same moment, twice, and on as recorded
	{
		go(n / 3 + 5, "to where it is tried");
		std::string w;
		const uint32_t at = p.pos(), before = s.m->state_hash();
		check(p.hold(w), "the moment is kept " + w);
		uint32_t other[2] = {};
		for (int k = 0; k < 2; k++)
		{
			s.mods->outside().list.resize(s.mods->outside().at);
			s.mods->outside().mode = mod_outside::record;
			for (uint32_t f = 0; f < 700; f++)
			{
				bool reset;
				cabinet_inputs in = rp.at(at + f, reset);
				in.p[0] = {};
				in.p[0].right = f % 50 < 30; in.p[0].turbo = true; in.p[0].shoot = f % 40 < 4;
				s.mods->apply_presses(in);
				s.mods->take_inputs(in);
				s.m->set_inputs(in); s.m->run_frame(); s.mods->frame();
				a.clear(); s.m->take_audio(a);
			}
			other[k] = s.m->state_hash();
			check(p.back_to_held(w) && p.pos() == at && s.m->state_hash() == before, "back at the same moment " + w);
		}
		check(other[0] == other[1] && other[0] != ref[at + 700], "the same try twice ends the same, and not as recorded");
		run_to_end("and the replay goes on to its end as recorded");
	}

	// taken over in the middle: the recording goes on with other inputs, and plays again
	go(n / 2, "to where it is taken over");
	replay mine = p.up_to_here();
	s.mods->outside().list.resize(s.mods->outside().at);
	s.mods->outside().mode = mod_outside::record;
	for (int f = 0; f < 1500; f++)
	{
		cabinet_inputs in{};
		in.p[0].left = f % 60 < 30; in.p[0].shoot = f % 45 < 5; in.p[0].turbo = true;
		s.mods->apply_presses(in);
		mine.record(in, false, *s.m);
		s.mods->take_inputs(in);
		s.m->set_inputs(in); s.m->run_frame(); s.mods->frame();
		a.clear(); s.m->take_audio(a);
	}
	mine.end_hash = s.m->state_hash();
	mine.answers = s.mods->outside().list;
	replay again;
	check(replay::decode(mine.encode(), again, err) && again.count() == n / 2 + 1500, "a game taken over makes a whole recording " + err);
	session s2;
	if (!begin(cat, g, mods, &again, s2)) { check(false, "it starts"); return; }
	replay_player p2;
	bool ok = p2.begin(again, *s2.m, *s2.mods, 8);
	while (p2.step()) { a.clear(); s2.m->take_audio(a); }
	check(ok && p2.drift() < 0 && s2.m->state_hash() == mine.end_hash, "and that plays from the start to its own end");

	// a replay that does not belong says so
	session s3;
	replay wrong = rp;
	replay blank;
	for (uint32_t f = 0; f < wrong.count(); f++)
	{
		bool reset;
		const cabinet_inputs in = wrong.at(f, reset);
		blank.add(f < 900 ? in : cabinet_inputs{}, reset);      // nobody presses Start
	}
	wrong.frames = blank.frames;
	if (!begin(cat, g, mods, &wrong, s3)) { check(false, "it starts"); return; }
	replay_player p3;
	p3.begin(wrong, *s3.m, *s3.mods, 8);
	while (p3.step()) { a.clear(); s3.m->take_audio(a); }
	check(p3.drift() >= 900, "one that goes another way is noticed, at frame " + std::to_string(p3.drift()));
	s.mods->stop(); s2.mods->stop(); s3.mods->stop();
	fs::remove_all(dir, ec);
}

int main(int argc, char **argv)
{
	if (argc < 3) file_tests();
	else
		for (const game_info &g : game_list())
			if (!std::strcmp(g.id, argv[2])) rom_tests(argv[1], g, argc > 3 ? std::atoi(argv[3]) : 6000);
	printf("%d checks, %d failed\n", g_ok + g_bad, g_bad);
	return g_bad ? 1 : 0;
}
