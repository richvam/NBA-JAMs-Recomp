// widetest.cpp - the widescreen engine hooks change nothing (roadmap W3.1).
//
//   widetest <base> <sym_dir> <frames> [games...]
//
// For each game whose ROMs are in <base>, two machines play the same scripted inputs side by
// side. The second has every widescreen hook on:
//   * a watch on the game's display routine (DISPLAY, from the symbol file in <sym_dir>),
//     which walks the object list each time the routine starts, reading only;
//   * an observer on the blitter that draws every command the game issues a second time,
//     into a 512-pixel-wide picture and into a 1024-pixel-wide one (blit_to).
// Checked: every frame's hash (main RAM, picture, sound) is the same in both machines; the
// watch ran; and the two copies hold the same pixels in the columns both have (0 to 511),
// so the wide picture draws exactly what the board draws. Exit status 0 when all pass.
// With WIDETEST_PNG=<dir>, at four frames it writes the board's picture (<game>_<frame>_board.png)
// and that frame's commands drawn into the 1024 x 512 picture (<game>_<frame>_wide.png): both
// video pages, the 56-pixel pad, and black where nothing was drawn this frame.
//
// W3.2: a third machine draws the wide gameplay picture (wide_view, WIDETEST_COLS columns,
// 533 by default). Checked: its frame hashes equal the plain machine's too, and in every frame
// of play every column of the wide view holds a drawn pixel. At WIDETEST_COLS=400 the view must
// be exactly the game's own picture of the same display pass wherever its camera is the game's. With WIDETEST_PNG the same four
// frames are written as <game>_<frame>_view.png.
#include "games.h"
#include "romload.h"
#include "wide_view.h"
#include "miniz.h"
#include <algorithm>
#include <map>
#include <memory>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

static void write_png(const std::string &path, int w, int h, const std::vector<u32> &px)
{
	std::vector<u8> rgb(size_t(w) * h * 3);
	for (size_t i = 0; i < size_t(w) * h; i++) { rgb[i * 3] = u8(px[i] >> 16); rgb[i * 3 + 1] = u8(px[i] >> 8); rgb[i * 3 + 2] = u8(px[i]); }
	size_t len = 0;
	void *png = tdefl_write_image_to_png_file_in_memory(rgb.data(), w, h, 3, &len);
	if (FILE *f = fopen(path.c_str(), "wb")) { fwrite(png, 1, len, f); fclose(f); }
	mz_free(png);
}

static cabinet_inputs inputs_for(int f)
{
	cabinet_inputs in{};
	if (f >= 600 && f < 606) in.p[0].shoot = true;
	if (f >= 900 && f < 906) { in.p[0].coin = true; }
	if (f >= 960 && f < 966) { in.p[0].start = true; }
	if (f > 1000 && (f % 50) < 4) in.p[0].shoot = true;
	if (f > 1400 && (f % 200) < 60) in.p[0].right = true;
	if (f > 1400 && (f % 90) < 5) in.p[0].turbo = true;
	return in;
}

static u32 frame_hash(arcade_machine &m)
{
	std::vector<float> a;
	u32 h = m.state_hash();
	h = fnv1a(m.frame(), size_t(m.width()) * m.height() * 4, h);
	m.take_audio(a);
	return fnv1a(a.data(), a.size() * sizeof(float), h);
}

// "  NAME = 0x01234567," from the game's symbol file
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

int main(int argc, char **argv)
{
	if (argc < 4) { fprintf(stderr, "usage: widetest <base> <sym_dir> <frames> [games...]\n"); return 2; }
	std::string base = argv[1], symdir = argv[2];
	int frames = atoi(argv[3]);
	// WIDETEST_COLS=full: the whole court, as wide as each game needs
	bool const full = getenv("WIDETEST_COLS") && !strcmp(getenv("WIDETEST_COLS"), "full");
	int cols = getenv("WIDETEST_COLS") && !full ? atoi(getenv("WIDETEST_COLS")) : 533;
	// WIDETEST_CROP=<rows>: a closer view, without that many rows at the top (W7.4)
	int const crop = getenv("WIDETEST_CROP") ? std::clamp(atoi(getenv("WIDETEST_CROP")), 0, 127) : 0;
	std::vector<std::string> want(argv + 4, argv + argc);
	game_catalog cat(base);
	int pass = 0, fail = 0;
	for (auto &g : game_list())
	{
		if (!want.empty() && std::find(want.begin(), want.end(), g.id) == want.end()) continue;
		std::string why, err;
		if (!cat.available(g, why)) { if (!want.empty()) printf("SKIP %s: %s\n", g.id, why.c_str()); continue; }
		auto a = cat.create(g, err), b = cat.create(g, err), c = cat.create(g, err);
		if (!a || !b || !c) { printf("FAIL %s: %s\n", g.id, err.c_str()); fail++; continue; }
		char fp[16];
		std::vector<u8> *prog = b->program_rom();     // named as the Lua mods name it (mods.cpp)
		snprintf(fp, sizeof fp, "%08x", prog ? crc32_of(prog->data(), prog->size()) : 0u);
		// WIDETEST_QUARTER=<seconds>: shorter quarters, so a run reaches halftime and the final
		// stats sooner. As mods/quarter_length.lua does: the clock starts from the constant in
		// "movi QRTRTIME,a0" (09E0 0000 0300, 3:00 as min<<24 | tens<<16 | secs<<8), changed in
		// each machine's copy of the program ROM (never in a file).
		if (const char *q = getenv("WIDETEST_QUARTER"))
		{
			int const sec = std::clamp(atoi(q), 10, 540);
			u16 const hi = u16((sec / 60) << 8 | (sec % 60) / 10), lo = u16((sec % 10) << 8);
			int patched = 0;
			for (auto *mach : { a.get(), b.get(), c.get() })
				if (std::vector<u8> *r = mach->program_rom())
					for (size_t i = 0; i + 6 <= r->size(); i += 2)
						if ((*r)[i] == 0xE0 && (*r)[i + 1] == 0x09 && (*r)[i + 2] == 0 && (*r)[i + 3] == 0 && (*r)[i + 4] == 0 && (*r)[i + 5] == 0x03)
						{
							(*r)[i + 2] = u8(lo); (*r)[i + 3] = u8(lo >> 8); (*r)[i + 4] = u8(hi); (*r)[i + 5] = u8(hi >> 8);
							patched++;
						}
			printf("     %s quarters of %d:%02d (%d places in the ROMs)\n", g.id, sec / 60, sec % 60, patched);
		}
		dip_settings d;
		a->set_dips(d); a->reset();
		b->set_dips(d); b->reset();
		c->set_dips(d); c->reset();
		std::string sym = symdir + "/" + g.id + "_" + fp + ".lua";
		u32 display = symbol(sym, "DISPLAY"), objlst = symbol(sym, "OBJLST");
		wide_symbols ws;
		ws.display = display; ws.objlst = objlst;
		ws.worldtlx = symbol(sym, "WORLDTLX"); ws.worldtly = symbol(sym, "WORLDTLY");
		ws.gndx = symbol(sym, "gndx"); ws.gndpos_t = symbol(sym, "gndpos_t"); ws.dtype = symbol(sym, "dtype"); ws.dpage = symbol(sym, "dpage"); ws.pcnt = symbol(sym, "PCNT"); ws.scrntl = symbol(sym, "SCRNTL"); ws.scrnlr = symbol(sym, "SCRNLR"); ws.ballobj = symbol(sym, "ballobj_p");
		std::unique_ptr<wide_view> view;
		// the games wide_game_for knows: T.E. (W3.2), Hangtime and Maximum Hangtime (W4.2)
		const wide_game *wg = wide_game_for(g.id);
		if (wg && full) cols = wide_view::full_court_columns(*wg);
		if (wg && ws.complete()) view = std::make_unique<wide_view>(*c, ws, cols, *wg);
		if (view) view->set_crop(crop);
		long own_total = 0, play = 0, play_full = 0, play_same_cam = 0, same400 = 0, ref_frames = 0;
		// the wide view at the game camera's furthest left and right (the court's ends, W5.1)
		int cam_lo = 1 << 30, cam_hi = -(1 << 30), lo_frame = 0, hi_frame = 0;
		std::vector<u32> lo_pic, hi_pic;
		std::vector<u16> ref_work(size_t(512) * 512, 0), ref_done(ref_work.size(), 0);
		int ref_page = 0, ref_done_page = 0;
		u32 const dpage = symbol(sym, "dpage");
		int view_bad = -1;
		long camera_moved = 0;         // full court: frames in play whose camera was not at mid-court
		bool const photo = getenv("WIDETEST_PHOTO") != nullptr;
		int last_top = crop, most_up = 0, fastest = 0;
		long ups = 0;
		long photos = 0, photo_wide = 0, photo_bad = 0;
		long to_wide = 0, to_fixed = 0;
		bool was_wide = false;
		std::string switches;

		long watched = 0, objects = 0;
		if (display && objlst)
			b->watch_pc(display, [&]() {
				if (watched++) { ref_done.swap(ref_work); ref_done_page = ref_page; ref_frames++; }
				std::fill(ref_work.begin(), ref_work.end(), 0);
				ref_page = dpage && b->peek16(dpage) ? 0 : 256;
				u32 o = u32(b->peek16(objlst)) | u32(b->peek16(objlst + 16)) << 16;
				for (int n = 0; o && n < 600; n++) { objects++; o = u32(b->peek16(o)) | u32(b->peek16(o + 16)) << 16; }
			});
		std::vector<u16> narrow(size_t(512) * 512, 0), wide(size_t(1024) * 512, 0);
		long dmas = 0;
		b->observe_dma([&](const u16 *regs) {
			dmas++;
			b->wide_blit(regs, ref_work.data(), 512);
			b->wide_blit(regs, narrow.data(), 512);
			b->wide_blit(regs, wide.data(), 1024);
		});

		const char *pngdir = getenv("WIDETEST_PNG");
		const int at = getenv("WIDETEST_AT") ? atoi(getenv("WIDETEST_AT")) : -1;      // another frame to write
		auto shot = [&](int f) { return pngdir && (f == at || f == 600 || f == 1500 || f == frames * 3 / 4 || f == frames); };
		int first_bad = -1, pix_bad_frames = 0;
		for (int f = 1; f <= frames; f++)
		{
			if (shot(f)) { std::fill(narrow.begin(), narrow.end(), 0); std::fill(wide.begin(), wide.end(), 0); }
			a->set_inputs(inputs_for(f)); a->run_frame();
			b->set_inputs(inputs_for(f)); b->run_frame();
			// WIDETEST_PHOTO=1: machine c is photographed now and then as photo mode does it (W7.2): a
			// look ahead with a clean view of the whole court, and back. Nothing may differ after it
			if (photo && view && f > 1200 && f % 97 == 0)
			{
				std::vector<u8> now;
				std::vector<u32> const px(c->frame(), c->frame() + size_t(c->width()) * c->height());
				u32 const before = c->state_hash();
				bool ok = c->save_state_to(now);
				{
					wide_view v(*c, ws, wide_view::full_court_columns(*wg), *wg);
					v.set_clean(true);
					for (int i = 0; i < 8 && v.frames() < 1; i++) c->run_frame();
					ok = ok && v.frames() >= 1;
					if (ok && v.is_wide()) photo_wide++;
					if (ok && v.is_wide() && getenv("WIDETEST_PNG") && photo_wide % 5 == 1)
					{
						const u32 *pens = c->pens();
						std::vector<u32> p(size_t(v.columns()) * wide_view::HEIGHT);
						for (int y = 0; y < wide_view::HEIGHT; y++)
							for (int x = 0; x < v.columns(); x++) p[size_t(y) * v.columns() + x] = pens[v.picture()[size_t(y) * v.pitch() + x] & 0x7fff];
						write_png(std::string(getenv("WIDETEST_PNG")) + "/" + g.id + "_photo_" + std::to_string(f) + ".png", v.columns(), wide_view::HEIGHT, p);
					}
				}
				ok = c->load_state(now) && ok;
				c->show_frame(px);
				std::vector<float> dropped;
				c->take_audio(dropped);
				view->attach();
				ok = ok && c->state_hash() == before && std::equal(px.begin(), px.end(), c->frame());
				photos++;
				if (!ok) photo_bad++;
			}
			c->set_inputs(inputs_for(f)); c->run_frame();
			u32 const ha = frame_hash(*a);
			if (first_bad < 0 && ha != frame_hash(*b)) first_bad = f;
			if (view_bad < 0 && ha != frame_hash(*c)) view_bad = f;
			// screen switching (W3.3): every change between play (wide) and a fixed screen (4:3)
			if (view && view->show_wide() != was_wide)
			{
				was_wide = view->show_wide();
				(was_wide ? to_wide : to_fixed)++;
				if (switches.size() < 200) switches += (switches.empty() ? "" : " ") + std::string(was_wide ? "wide@" : "4:3@") + std::to_string(f);
			}
			if (view && view->show_wide() && getenv("WIDETEST_PNG") && (view->game_centre() < cam_lo || view->game_centre() > cam_hi))
			{
				const u32 *pens = c->pens();
				std::vector<u32> v(size_t(view->columns()) * view->lines());
				for (int y = 0; y < view->lines(); y++)
					for (int x = 0; x < view->columns(); x++)
						v[size_t(y) * view->columns() + x] = pens[view->picture()[size_t(y) * view->pitch() + x] & 0x7fff];
				if (view->game_centre() < cam_lo) { cam_lo = view->game_centre(); lo_pic = v; lo_frame = f; }
				if (view->game_centre() > cam_hi) { cam_hi = view->game_centre(); hi_pic = v; hi_frame = f; }
			}
			if (view && view->is_wide() && view->floor_lines() > 0)
			{
				play++;
				if (view->top() != last_top) { ups++; most_up = std::max(most_up, crop - view->top()); fastest = std::max(fastest, std::abs(view->top() - last_top)); last_top = view->top(); }
				own_total += view->own_objects();
				// every column of the view holds something drawn (no empty strip at a side)
				int empty = 0;
				for (int x = 0; x < view->columns(); x++)
				{
					bool any = false;
					for (int y = 0; y < view->lines() && !any; y++) any = view->picture()[size_t(y) * view->pitch() + x] != 0;
					if (!any) empty++;
				}
				if (!empty) play_full++;
				if (view->render_centre() == view->game_centre()) play_same_cam++;
				if (full && (!view->full_court() || view->render_centre() != 0)) camera_moved++;
				// at 400 columns, wherever the wide camera is the game's, the view must hold exactly what the
				// game drew in the same display pass (machine b draws the game's own commands of each pass)
				if (cols == 400 && !crop && view->render_centre() == view->game_centre() && view->frames() == ref_frames)
				{
					bool same = true;
					for (int y = 0; y < wide_view::HEIGHT && same; y++)
						same = memcmp(&view->picture()[size_t(y) * view->pitch()], &ref_done[size_t(ref_done_page + y) * 512 + 56], 400 * sizeof(u16)) == 0;
					if (same) same400++;
					else if (const char *dd = getenv("WIDETEST_DIFF"))
					{
						// the first frame that differs: the view, the game's picture, and the differing pixels in red
						static int written = 0;
						if (!written++)
						{
							const u32 *pens = c->pens();
							std::vector<u32> v(400 * size_t(wide_view::HEIGHT)), r(v.size()), m(v.size());
							for (int y = 0; y < wide_view::HEIGHT; y++)
								for (int x = 0; x < 400; x++)
								{
									u16 const a = view->picture()[size_t(y) * view->pitch() + x], b = ref_done[size_t(ref_done_page + y) * 512 + 56 + x];
									size_t const i = size_t(y) * 400 + x;
									v[i] = pens[a & 0x7fff]; r[i] = pens[b & 0x7fff]; m[i] = a == b ? (r[i] >> 2 & 0x3f3f3f) : 0xff0000;
								}
							std::string const stem = std::string(dd) + "/" + g.id + "_" + std::to_string(f);
							write_png(stem + "_diff_view.png", 400, wide_view::HEIGHT, v);
							write_png(stem + "_diff_game.png", 400, wide_view::HEIGHT, r);
							write_png(stem + "_diff.png", 400, wide_view::HEIGHT, m);
						}
					}
				}
			}
			bool same = true;
			for (int y = 0; y < 512 && same; y++) same = memcmp(&narrow[size_t(y) * 512], &wide[size_t(y) * 1024], 512 * sizeof(u16)) == 0;
			if (!same) pix_bad_frames++;
			if (shot(f))
			{
				std::string stem = std::string(pngdir) + "/" + g.id + "_" + std::to_string(f);
				std::vector<u32> board(a->frame(), a->frame() + size_t(a->width()) * a->height()), w(size_t(1024) * 512);
				write_png(stem + "_board.png", a->width(), a->height(), board);
				const u32 *pens = b->pens();
				for (size_t i = 0; i < w.size(); i++) w[i] = pens ? pens[wide[i] & 0x7fff] : 0;
				write_png(stem + "_wide.png", 1024, 512, w);
				if (view)
				{
					std::vector<u32> v(size_t(view->columns()) * view->lines());
					for (int y = 0; y < view->lines(); y++)
						for (int x = 0; x < view->columns(); x++)
							v[size_t(y) * view->columns() + x] = pens ? pens[view->picture()[size_t(y) * view->pitch() + x] & 0x7fff] : 0;
					write_png(stem + "_view.png", view->columns(), view->lines(), v);
				}
			}
		}
		if (view && !lo_pic.empty())
		{
			std::string const stem = std::string(getenv("WIDETEST_PNG")) + "/" + g.id + "_" + std::to_string(view->columns());
			write_png(stem + "_left_end.png", view->columns(), view->lines(), lo_pic);
			write_png(stem + "_right_end.png", view->columns(), view->lines(), hi_pic);
			printf("     %s camera from %d (frame %d) to %d (frame %d) from mid-court\n", g.id, cam_lo, lo_frame, cam_hi, hi_frame);
		}
		bool ok = first_bad < 0 && pix_bad_frames == 0 && dmas > 0 && (!display || watched > 0) && view_bad < 0 && play_full == play && !camera_moved && (!full || play > 0) && !photo_bad && (!photo || !view || photo_wide > 0) && (cols != 400 || crop || same400 == play_same_cam);
		if (photo) printf("     %s photos: %ld taken, %ld of the court, %ld did not put the game back\n", g.id, photos, photo_wide, photo_bad);
		if (view && crop)
			printf("     %s closer view: %d rows, went up to %d rows after the ball, %d a picture at most, in %ld pictures\n", g.id, view->lines(), most_up, fastest, ups);
		if (view)
			printf("     %s switches: %ld to the wide view, %ld back to 4:3 (%s)\n", g.id, to_wide, to_fixed, switches.c_str());
		if (view)
			printf("     %s wide view %d columns: hashes %s, %ld frames in play, %ld with no empty column, %ld 3D objects drawn whole by the view%s\n", g.id, cols,
			       view_bad < 0 ? "equal" : ("differ from frame " + std::to_string(view_bad)).c_str(), play, play_full, own_total,
			       cols == 400 && !crop ? (", " + std::to_string(same400) + " of " + std::to_string(play_same_cam) + " with the game's camera the same as the game's own picture").c_str() : "");
		printf("%s %s: %d frames, hashes %s, %ld blitter commands drawn again (%s), display routine %s\n",
		       ok ? "ok  " : "FAIL", g.id, frames, first_bad < 0 ? "equal" : ("differ from frame " + std::to_string(first_bad)).c_str(), dmas,
		       pix_bad_frames ? (std::to_string(pix_bad_frames) + " frames with different pixels").c_str() : "same pixels in 512 and 1024 wide",
		       display ? ("watched " + std::to_string(watched) + " times, " + std::to_string(objects) + " objects read").c_str() : "not watched (no symbol file)");
		(ok ? pass : fail)++;
	}
	printf("\n%d passed, %d failed\n", pass, fail);
	return fail ? 1 : 0;
}
