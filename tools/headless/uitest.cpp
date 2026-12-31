// uitest.cpp - tests of the menu toolkit (src/app/ui). No ROM, no SDL, no display.
// usage: uitest [out_dir]     (exit code 0 = all passed; with out_dir, PNGs of the gallery are written)
//
// What is checked:
//   U1.1  every widget draws; nothing is drawn outside its panel
//   U1.2  the automated walk: from the start, every item that can take focus is reached with
//         directions and tab buttons alone, focus never rests on a header or a disabled item,
//         and Back is reported from every state
//   U1.3  keyboard, controller buttons, the stick, mouse and touch all drive the same screen;
//         hold-to-repeat speeds up
//   U1.4  the prompts follow the device used last
//   U1.5  text that does not fit is shortened or scrolled, never longer than its space
#include "ui/gallery.h"
#include "ui/themes.h"
#include "ui/screens.h"
#include "chat_draw.h"
#include "ui/keyboard.h"
#include <algorithm>
#include <cmath>
#include "miniz.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <tuple>

using namespace ui;

static int g_fail = 0, g_run = 0;
#define CHECK(cond, msg) do { g_run++; if (!(cond)) { g_fail++; printf("FAIL  %s  (line %d)\n", std::string(msg).c_str(), __LINE__); } else printf("ok    %s\n", std::string(msg).c_str()); } while (0)

static event ev(act a) { event e; e.a = a; return e; }
static event ptr(event::ptr_t p, float x, float y, float amount = 0) { event e; e.ptr = p; e.x = x; e.y = y; e.amount = amount; return e; }

static void write_png(const std::string &dir, const std::string &name, const canvas &cv)
{
	if (dir.empty()) return;
	std::vector<uint8_t> rgb(size_t(cv.w) * cv.h * 3);
	for (size_t i = 0; i < cv.px.size(); i++) { rgb[i * 3] = uint8_t(cv.px[i] >> 16); rgb[i * 3 + 1] = uint8_t(cv.px[i] >> 8); rgb[i * 3 + 2] = uint8_t(cv.px[i]); }
	size_t len = 0;
	void *png = tdefl_write_image_to_png_file_in_memory(rgb.data(), cv.w, cv.h, 3, &len);
	FILE *f = fopen((dir + "/" + name).c_str(), "wb");
	if (f && png) { fwrite(png, 1, len, f); }
	if (f) fclose(f);
	mz_free(png);
}

// every usable item of the screen, as (tab, panel, index)
static std::set<std::tuple<int, int, int>> all_usable(const screen &s)
{
	std::set<std::tuple<int, int, int>> out;
	for (int t = 0; t < int(s.tabs.size()); t++)
		for (int p = 0; p < int(s.tabs[size_t(t)].panels.size()); p++)
			for (int i = 0; i < int(s.tabs[size_t(t)].panels[size_t(p)].items.size()); i++)
				if (s.tabs[size_t(t)].panels[size_t(p)].items[size_t(i)].focusable()) out.insert({ t, p, i });
	return out;
}

int main(int argc, char **argv)
{
	std::string out = argc > 1 ? argv[1] : "";
	theme th;

	// ---------------- U1.2: the automated walk ----------------
	{
		screen start = make_gallery();
		static const act moves[] = { act::up, act::down, act::left, act::right, act::tab_prev, act::tab_next, act::page_up, act::page_down };
		std::set<std::tuple<int, int, int>> seen;
		std::vector<screen> todo = { start };
		bool focus_always_ok = true, back_always = true, never_on_bad = true;
		int states = 0;
		while (!todo.empty())
		{
			screen s = todo.back();
			todo.pop_back();
			const item *f = s.focused();
			int fi = s.tabs[size_t(s.cur_tab)].panels.empty() ? -1 : s.tabs[size_t(s.cur_tab)].panels[size_t(s.cur_panel)].focus;
			auto key = std::make_tuple(s.cur_tab, s.cur_panel, fi);
			if (seen.count(key)) continue;
			seen.insert(key);
			states++;
			focus_always_ok = focus_always_ok && s.focus_ok();
			if (f && s.cur_tab != 3) never_on_bad = never_on_bad && f->focusable();
			{ screen b = s; back_always = back_always && b.handle(ev(act::back)).what == result::back; }
			for (act m : moves) { screen n = s; n.handle(ev(m)); todo.push_back(n); }
		}
		auto want = all_usable(start);
		int missing = 0;
		for (auto &w : want) if (!seen.count(w)) { missing++; printf("      not reached: tab %d panel %d item %d\n", std::get<0>(w), std::get<1>(w), std::get<2>(w)); }
		CHECK(missing == 0, "walk: all " + std::to_string(want.size()) + " usable items of the gallery are reached with directions and tab buttons alone");
		CHECK(focus_always_ok && never_on_bad, "walk: focus is never lost and never on a header or a disabled item (" + std::to_string(states) + " states)");
		CHECK(back_always, "walk: Back is reported from every state");
		bool on_text_tab = false;
		for (auto &k : seen) on_text_tab = on_text_tab || std::get<0>(k) == 3;
		CHECK(on_text_tab, "walk: a tab with nothing to select can be entered and left");
	}

	// ---------------- the rule, case by case ----------------
	{
		screen s = make_gallery();
		CHECK(s.focused() && s.focused()->id == g_play, "focus starts on the first usable item, not on the header above it");
		s.handle(ev(act::down)); s.handle(ev(act::down));
		CHECK(s.focused()->id == g_toast, "Down moves to the next item");
		s.handle(ev(act::down));
		CHECK(s.focused()->id == 91, "Down skips a header and a disabled item");
		s.handle(ev(act::down));
		CHECK(s.focused()->id == 91, "Down at the bottom, with no panel below: focus stays");
		s.handle(ev(act::right));
		CHECK(s.cur_panel != 0 && s.focused()->focusable(), "Right from a button goes to the panel on that side");
		screen t = make_gallery();
		t.handle(ev(act::right));
		CHECK(t.focused()->id == g_music, "...and lands level with where it came from (second row to second row)");
		result r = t.handle(ev(act::right));
		CHECK(r.what == result::changed && r.id == g_music && t.find(g_music)->on && t.focused()->id == g_music, "Right on a toggle changes it and does not move");
		t.handle(ev(act::down));
		r = t.handle(ev(act::left));
		CHECK(r.what == result::changed && t.find(g_shader)->choice == 2, "Left on a picker steps back");
		for (int i = 0; i < 3; i++) t.handle(ev(act::right));
		CHECK(t.find(g_shader)->choice == 0, "a picker wraps round");
		t.handle(ev(act::down));
		for (int i = 0; i < 5; i++) t.handle(ev(act::right));
		CHECK(t.find(g_volume)->value == 1.0f, "a slider stops at its maximum");
		for (int i = 0; i < 3; i++) t.handle(ev(act::left));
		CHECK(std::abs(t.find(g_volume)->value - 0.7f) < 1e-5f, "a slider moves in whole steps (0.7, not 0.70000005)");
		t.handle(ev(act::down)); t.handle(ev(act::down));
		CHECK(t.focused()->id == 93, "Down past the last usable item goes to the panel below (the disabled toggle is skipped)");
		t.handle(ev(act::up));
		CHECK(t.focused()->id == g_delay, "Up from there comes back to the last usable item above");
		r = t.handle(ev(act::confirm));
		CHECK(r.what == result::none, "Confirm on a slider does nothing");
		t.handle(ev(act::tab_next));
		CHECK(t.cur_tab == 1 && t.focused()->id == g_grid0, "the shoulder button goes to the next tab, focus on its first item");
		t.handle(ev(act::right)); t.handle(ev(act::down));
		CHECK(t.focused()->id == g_grid0 + 9, "in a grid, Down from above a disabled cell jumps over it");
		t.handle(ev(act::up)); t.handle(ev(act::left)); t.handle(ev(act::down));
		CHECK(t.focused()->id == g_grid0 + 4, "grid: Left and Down move by cell");
		t.handle(ev(act::right));
		CHECK(t.focused()->id == g_grid0 + 6, "grid: Right jumps over a disabled cell in the row");
		t.handle(ev(act::down)); t.handle(ev(act::down));
		CHECK(t.focused()->id == 95, "grid: Down from the last row goes to the panel below");
		t.handle(ev(act::tab_prev)); t.handle(ev(act::tab_prev));
		CHECK(t.cur_tab == 3, "tabs wrap round");
		CHECK(t.handle(ev(act::confirm)).what == result::none && t.handle(ev(act::down)).what == result::none && t.focus_ok(), "a tab with nothing to select takes any input without harm");
		t.handle(ev(act::tab_prev));
		CHECK(t.cur_tab == 2 && t.focused()->id == g_list0, "long list: focus on the first item under the first header");
		t.handle(ev(act::page_down));
		int after_page = t.focused()->id;
		CHECK(after_page > g_list0 + 8, "Page down moves about a panel of items (now on item " + std::to_string(after_page - g_list0 + 1) + ")");
		for (int i = 0; i < 60; i++) t.handle(ev(act::down));
		CHECK(t.focused()->id == g_list0 + 39, "holding Down ends on the last item");
		const panel &lp = t.tabs[2].panels[0];
		CHECK(lp.focus / 1 >= lp.scroll && lp.focus < lp.scroll + t.rows_visible(0), "the list has scrolled so that the focused item is visible");
		for (int i = 0; i < 60; i++) t.handle(ev(act::up));
		CHECK(t.focused()->id == g_list0 && t.tabs[2].panels[0].scroll == 0, "back at the top the first header is in view again");
	}

	// ---------------- dialog and toast ----------------
	{
		screen s = make_gallery();
		s.handle(ev(act::down));
		gallery_react(s, s.handle(ev(act::confirm)), 0);
		CHECK(s.asking(), "a button opens the confirm dialog");
		CHECK(s.handle(ev(act::down)).what == result::none && s.focused()->id == g_ask, "while it is open the screen behind does not move");
		result r = s.handle(ev(act::confirm));
		CHECK(r.what == result::no && r.id == g_ask && !s.asking(), "the dialog starts on No: Confirm at once answers No");
		s.ask("Sure?", 7);
		s.handle(ev(act::left));
		r = s.handle(ev(act::confirm));
		CHECK(r.what == result::yes && r.id == 7, "Left, then Confirm answers Yes");
		s.ask("Sure?", 8);
		r = s.handle(ev(act::back));
		CHECK(r.what == result::no && !s.asking(), "Back in a dialog means No and closes it");
		CHECK(s.handle(ev(act::back)).what == result::back, "...and the next Back leaves the screen");
	}

	// ---------------- U1.3: every kind of input drives it ----------------
	{
		// keyboard
		screen s = make_gallery();
		input in;
		auto pump = [&](screen &sc) { event e; result last; while (in.next(e)) { result r = sc.handle(e); if (r.what != result::none) last = r; } return last; };
		raw_event k; k.kind = raw_event::key_down; k.k = key::down;
		in.feed(k, 0); k.kind = raw_event::key_up; in.feed(k, 10);
		pump(s);
		CHECK(s.focused()->id == g_ask && in.last_device() == device::keyboard, "keyboard: Down arrow moves");
		k.kind = raw_event::key_down; k.k = key::e; in.feed(k, 20); pump(s);
		CHECK(s.cur_tab == 1, "keyboard: E is next tab");
		k.k = key::tab; k.shift = true; in.feed(k, 30); pump(s);
		CHECK(s.cur_tab == 0, "keyboard: Shift+Tab is previous tab");
		k.shift = false; k.k = key::escape; in.feed(k, 40);
		CHECK(pump(s).what == result::back, "keyboard: Esc is Back");

		// controller buttons and stick
		raw_event p; p.kind = raw_event::pad_down; p.dev = device::playstation; p.p = pad::r1;
		in.feed(p, 100); pump(s);
		CHECK(s.cur_tab == 1 && in.last_device() == device::playstation, "controller: R1 is next tab, and the device is remembered");
		p.p = pad::south; in.feed(p, 110);
		CHECK(pump(s).what == result::activated, "controller: the bottom button confirms");
		p.p = pad::east; in.feed(p, 120);
		CHECK(pump(s).what == result::back, "controller: the right button is Back");
		raw_event st; st.kind = raw_event::pad_stick; st.dev = device::xbox; st.x = 0.9f; st.y = 0;
		in.feed(st, 200); st.x = 0.0f; in.feed(st, 210); pump(s);
		CHECK(s.focused()->id == g_grid0 + 1, "controller: the left stick moves once per push");
		st.x = 0.5f; in.feed(st, 220); st.x = 0.45f; in.feed(st, 230); st.x = 0; in.feed(st, 240); pump(s);
		CHECK(s.focused()->id == g_grid0 + 1, "controller: a stick inside the dead zone does nothing");

		// hold to repeat, speeding up
		screen l = make_gallery();
		l.handle(ev(act::tab_next)); l.handle(ev(act::tab_next));
		input rep;
		raw_event d; d.kind = raw_event::pad_down; d.p = pad::down;
		rep.feed(d, 1000);
		std::vector<unsigned> times;
		event e;
		for (unsigned t = 1000; t <= 3000; t++)
		{
			rep.tick(t);
			while (rep.next(e)) { times.push_back(t); l.handle(e); }
		}
		CHECK(times.size() > 20 && times[1] - times[0] >= input::kRepeatDelay, "holding a direction repeats after a pause (" + std::to_string(times.size()) + " moves in 2 s)");
		bool faster = true;
		for (size_t i = 3; i < times.size(); i++) faster = faster && (times[i] - times[i - 1]) <= (times[i - 1] - times[i - 2]) + 1;
		unsigned last_gap = times.back() - times[times.size() - 2];
		CHECK(faster && last_gap <= input::kRepeatMin + 1, "the repeat speeds up to one move every " + std::to_string(last_gap) + " ms");
		d.kind = raw_event::pad_up; rep.feed(d, 3001);
		for (unsigned t = 3001; t < 3600; t++) rep.tick(t);
		CHECK(!rep.next(e), "releasing stops it");

		// mouse
		screen m = make_gallery();
		input mi;
		auto slot_of = [&](screen &sc, int id) { for (auto &sl : sc.slots()) if (sc.tabs[size_t(sc.cur_tab)].panels[size_t(sl.panel)].items[size_t(sl.index)].id == id) return sl.r; return rectf{}; };
		rectf rt = slot_of(m, g_toast);
		raw_event mm; mm.kind = raw_event::mouse_move; mm.x = rt.x + 10; mm.y = rt.y + 5;
		mi.feed(mm, 0);
		bool lone = !mi.next(e) && mi.last_device() != device::mouse;    // one motion alone: a window moving under a still pointer
		mm.x += 1; mi.feed(mm, 16);
		while (mi.next(e)) m.handle(e);
		CHECK(lone && m.focused()->id == g_toast && mi.last_device() == device::mouse, "mouse: hovering an item gives it the focus; one motion alone (a window moving under a still pointer) does not");
		mm.kind = raw_event::mouse_down; mi.feed(mm, 10); mm.kind = raw_event::mouse_up; mi.feed(mm, 20);
		result mr; while (mi.next(e)) { result r = m.handle(e); if (r.what != result::none) mr = r; }
		CHECK(mr.what == result::activated && mr.id == g_toast, "mouse: clicking presses it");
		rectf rd = slot_of(m, 90);
		mm.kind = raw_event::mouse_move; mm.x = rd.x + 10; mm.y = rd.y + 5; mi.feed(mm, 30);
		while (mi.next(e)) m.handle(e);
		CHECK(m.focused()->id == g_toast, "mouse: a disabled item does not take the focus");
		rectf tr = m.tab_rect(2);
		mm.kind = raw_event::mouse_down; mm.x = tr.x + 4; mm.y = tr.y + 4; mi.feed(mm, 40); mm.kind = raw_event::mouse_up; mi.feed(mm, 50);
		while (mi.next(e)) m.handle(e);
		CHECK(m.cur_tab == 2, "mouse: clicking a tab opens it");
		raw_event wh; wh.kind = raw_event::wheel; wh.y = -2;
		rectf pr = m.panel_rect(0);
		mm.kind = raw_event::mouse_move; mm.x = pr.x + 20; mm.y = pr.y + 60; mi.feed(mm, 55);
		mi.feed(wh, 60);
		while (mi.next(e)) m.handle(e);
		CHECK(m.tabs[2].panels[0].scroll == 6 && m.focus_ok(), "mouse: the wheel scrolls the list, and focus stays on something visible");
		// slider by click
		screen sl = make_gallery();
		rectf rv = slot_of(sl, g_volume);
		result sr = sl.handle(ptr(event::click, sl.slider_bar(rv).x + 1, rv.y + 5));
		CHECK(sr.what == result::changed && sl.find(g_volume)->value == 0.0f, "mouse: clicking the left end of a slider sets its minimum");

		// touch
		screen tt = make_gallery();
		input ti;
		rectf ra = slot_of(tt, g_ask);
		raw_event td; td.kind = raw_event::touch_down; td.x = ra.x + 10; td.y = ra.y + 5; ti.feed(td, 0);
		td.kind = raw_event::touch_up; ti.feed(td, 50);
		result trr; while (ti.next(e)) { result r = tt.handle(e); if (r.what != result::none) trr = r; }
		CHECK(trr.what == result::activated && trr.id == g_ask && ti.last_device() == device::touch, "touch: a tap presses the item under the finger");
		tt.handle(ev(act::tab_next)); tt.handle(ev(act::tab_next));
		rectf lpn = tt.panel_rect(0);
		td.kind = raw_event::touch_down; td.x = lpn.x + 30; td.y = lpn.y + 150; ti.feed(td, 100);
		for (int i = 1; i <= 10; i++) { td.kind = raw_event::touch_move; td.y = lpn.y + 150 - i * 6.0f; ti.feed(td, 100 + unsigned(i) * 10); }
		td.kind = raw_event::touch_up; ti.feed(td, 300);
		bool pressed = false;
		while (ti.next(e)) pressed = (tt.handle(e).what == result::activated) || pressed;
		CHECK(tt.tabs[2].panels[0].scroll == 5 && !pressed, "touch: dragging 60 pixels scrolls 5 rows and presses nothing");
	}

	// ---------------- every box scrolls, every arrow works ----------------
	{
		auto lines = [](int n) { panel p; for (int i = 0; i < n; i++) p.items.push_back(label("line " + std::to_string(i))); return p; };
		auto wheel = [](float x, float y, float rows) { event e; e.ptr = event::scroll; e.x = x; e.y = y; e.amount = rows; return e; };
		auto mid = [](const rectf &r) { return std::make_pair(r.x + r.w / 2, r.y + r.h / 2); };
		auto two = [&](panel left, panel right)
		{
			screen s;
			tab t;
			t.name = "T";
			left.r = { 0, 0, 0.5f, 1 }; right.r = { 0.52f, 0, 0.48f, 1 };
			t.panels = { left, right };
			s.tabs = { t };
			s.fix_focus();
			return s;
		};
		panel few;
		few.items = { button(1, "One"), button(2, "Two") };

		// the wheel goes to the box under the pointer, through the real input path
		screen s = two(few, lines(60));
		panel &text = s.tabs[0].panels[1];
		input in;
		event e;
		raw_event m; m.kind = raw_event::mouse_move;
		std::tie(m.x, m.y) = mid(s.panel_rect(1));
		in.feed(m, 0); in.feed(m, 10);
		raw_event w; w.kind = raw_event::wheel; w.y = -1;
		in.feed(w, 20);
		while (in.next(e)) s.handle(e);
		CHECK(text.scroll == 3 && s.cur_panel == 0 && s.focused()->id == 1, "wheel: it scrolls the box under the pointer, also a box of text beside the buttons");

		// the marks at the right of a box
		const bool only_down = !s.more(0, true) && s.more(1, true) && s.more(1, false);
		auto [dx, dy] = mid(s.scroll_mark(1, true));
		auto [ux, uy] = mid(s.scroll_mark(1, false));
		s.handle(ptr(event::click, dx, dy));
		const bool down = text.scroll == 6;
		for (int i = 0; i < 40; i++) s.handle(ptr(event::click, dx, dy));
		const bool bottom = text.scroll == 60 - s.rows_visible(1) && !s.more(1, true);
		for (int i = 0; i < 40; i++) s.handle(ptr(event::click, ux, uy));
		CHECK(only_down && down && bottom && text.scroll == 0 && !s.more(1, false), "marks: a click on the arrow of a box scrolls it, to both ends");

		// a box of text is reached and read without a mouse
		s.handle(ev(act::right));
		const bool there = s.cur_panel == 1 && s.focus_ok();
		s.fix_focus();
		for (int i = 0; i < 5; i++) s.handle(ev(act::down));
		const bool read = s.cur_panel == 1 && text.scroll == 5;
		s.handle(ev(act::left));
		CHECK(there && read && s.cur_panel == 0 && s.focused()->id == 1, "directions: Right goes into a long text, Up and Down read it, Left comes back");
		screen shorter = two(few, lines(5));
		shorter.handle(ev(act::right));
		CHECK(shorter.cur_panel == 0, "directions: a text that is all in sight is not gone into");

		// text before, between and after the things to select
		panel mixed = lines(20);
		mixed.items.push_back(button(3, "Middle"));
		for (auto &i : lines(40).items) mixed.items.push_back(i);
		mixed.items.push_back(button(4, "Last"));
		for (auto &i : lines(25).items) mixed.items.push_back(i);
		screen x = two(mixed, few);
		panel &mp = x.tabs[0].panels[0];
		std::set<int> seen;
		auto look = [&] { for (int i = 0; i < x.rows_visible(0); i++) seen.insert(mp.scroll + i); };
		for (int i = 0; i < 100; i++) { x.handle(ev(act::up)); x.fix_focus(); look(); }
		const bool top = mp.scroll == 0;
		bool stuck = false, jumped = false;
		for (int i = 0; i < 200; i++) { const int was = mp.scroll; x.handle(ev(act::down)); x.fix_focus(); look(); jumped = jumped || mp.scroll > was + 1; }
		stuck = mp.scroll != int(mp.items.size()) - x.rows_visible(0);
		CHECK(top && !stuck && !jumped && seen.size() == mp.items.size() && mp.focus == 61, "directions: every line of a box with text and buttons comes into sight, line by line");
		mp.scroll = 0;
		const result hidden = x.handle(ev(act::confirm));
		const bool shown = mp.focus >= mp.scroll && mp.focus < mp.scroll + x.rows_visible(0);
		CHECK(hidden.what == result::none && shown && x.handle(ev(act::confirm)).id == 4, "directions: a button out of sight is shown first, then pressed");
		std::tie(m.x, m.y) = mid(x.panel_rect(0));
		mp.scroll = 0; mp.focus = 20;
		for (int i = 0; i < 40; i++) { x.handle(wheel(m.x, m.y, 3)); x.fix_focus(); }
		CHECK(!x.more(0, true), "wheel: it does not stop at a long text between buttons");

		// pickers and sliders with the mouse, where they are really drawn
		theme th;
		canvas cv(screen::kW, screen::kH);
		panel set;
		set.items = { picker(5, "Short", { "A", "B", "C" }, 1), picker(6, "Long", { "One", "A value that is far too long for its place", "Three" }, 1), slider(7, "Level", 0.5f, 0, 1, 0.1f) };
		screen y = two(set, few);
		y.draw(cv, th, device::mouse, 0);
		auto row_of = [&](int id) { for (auto &sl : y.slots()) if (y.tabs[0].panels[size_t(sl.panel)].items[size_t(sl.index)].id == id) return sl.r; return rectf{}; };
		const float right = row_of(5).x + row_of(5).w - 15;
		y.handle(ptr(event::click, right - float(text_w("< B", face::list)), row_of(5).y + 5));
		const bool back = y.find(5)->choice == 0;
		y.handle(ptr(event::click, right, row_of(5).y + 5)); y.handle(ptr(event::click, right, row_of(5).y + 5));
		const bool on = y.find(5)->choice == 2;
		y.handle(ptr(event::click, row_of(6).x + row_of(6).w / 2 + 2, row_of(6).y + 5));
		const bool lb = y.find(6)->choice == 0;
		CHECK(back && on && lb, "pickers: a click on < goes back and on > goes on, for short and long values");
		y.handle(ptr(event::click, row_of(7).x + 20, row_of(7).y + 5));
		const bool name = y.find(7)->value == 0.5f;
		const rectf bar = y.slider_bar(row_of(7));
		input di;
		raw_event d; d.kind = raw_event::mouse_down; d.x = bar.x + bar.w / 2; d.y = bar.y + 5; di.feed(d, 0);
		d.kind = raw_event::mouse_move; d.x = bar.x + bar.w + 30; di.feed(d, 10); d.x += 1; di.feed(d, 20);
		d.kind = raw_event::mouse_up; di.feed(d, 30);
		while (di.next(e)) y.handle(e);
		const bool drag = y.find(7)->value == 1.0f;
		d.kind = raw_event::touch_down; d.x = bar.x + bar.w; d.y = bar.y + 5; di.feed(d, 100);
		d.kind = raw_event::touch_move; d.x = bar.x - 20; di.feed(d, 110);
		d.kind = raw_event::touch_up; di.feed(d, 120);
		while (di.next(e)) y.handle(e);
		CHECK(name && drag && y.find(7)->value == 0.0f, "sliders: the bar follows the mouse and a finger, and a click on the name changes nothing");
	}

	// ---------------- U1.4: prompts ----------------
	CHECK(glyph(device::xbox, act::confirm) == "A" && glyph(device::playstation, act::confirm) == "Cross" && glyph(device::nintendo, act::confirm) == "B" && glyph(device::keyboard, act::confirm) == "Enter",
	      "prompts: Confirm is A, Cross, B or Enter by device");
	CHECK(glyph(device::xbox, act::tab_next) == "RB" && glyph(device::playstation, act::tab_next) == "R1" && glyph(device::nintendo, act::tab_next) == "R" && glyph(device::keyboard, act::tab_next) == "E",
	      "prompts: next tab is RB, R1, R or E");
	CHECK(glyph(device::touch, act::confirm) == "Tap" && glyph(device::mouse, act::confirm) == "Click", "prompts: touch and mouse have their own word for Confirm");

	// ---------------- U1.5: text ----------------
	{
		std::string longs = "A label that is far too long for its row";
		bool ok = true;
		for (int n = 0; n <= 45; n++)
		{
			ok = ok && int(fit(longs, n).size()) <= n;
			for (unsigned t = 0; t < 12000; t += 37) ok = ok && int(marquee(longs, n, t).size()) <= n;
		}
		CHECK(ok, "text: fit and marquee never return more characters than there is room for");
		CHECK(fit(longs, 12) == "A label th.." && fit("Short", 12) == "Short" && fit("Trailing space cut", 10) == "Trailing..", "text: a shortened text ends in two dots, a short one is untouched");
		bool start = false, end = false;
		for (unsigned t = 0; t < 12000; t += 10) { std::string m = marquee(longs, 20, t); start = start || m == longs.substr(0, 20); end = end || m == longs.substr(longs.size() - 20); }
		CHECK(start && end, "text: the marquee shows the beginning and reaches the end");
	}

	// ---------------- U1.1: drawing ----------------
	{
		screen s = make_gallery();
		for (int t = 0; t < int(s.tabs.size()); t++)
		{
			canvas cv(screen::kW, screen::kH);
			s.cur_tab = t; s.cur_panel = 0; s.fix_focus();
			s.draw(cv, th, t == 1 ? device::playstation : t == 2 ? device::nintendo : t == 3 ? device::keyboard : device::xbox, 0);
			static const char *names[] = { "gallery_1_widgets.png", "gallery_2_grid.png", "gallery_3_long_list.png", "gallery_4_text.png" };
			write_png(out, names[t], cv);
		}
		// nothing spills out of a panel: the gap between the two columns of tab 1 holds only background
		screen a = make_gallery(), b = make_gallery();
		for (auto &p : b.tabs[0].panels) p.items.clear();
		canvas ca(screen::kW, screen::kH), cb(screen::kW, screen::kH);
		a.tabs[0].panels[0].focus = 7;                      // the over-long label, focused, mid-scroll
		a.draw(ca, th, device::xbox, 2500); b.draw(cb, th, device::xbox, 2500);
		rectf l = a.panel_rect(0), r = a.panel_rect(1);
		bool clean = true;
		for (int x = int(l.x + l.w); x < int(r.x); x++) for (int y = screen::kTop; y < screen::kBottom; y++) clean = clean && ca.px[size_t(y) * ca.w + x] == cb.px[size_t(y) * cb.w + x];
		CHECK(int(r.x) - int(l.x + l.w) >= 4 && clean, "drawing: an over-long label stays inside its panel");
		bool differs = false;
		for (size_t i = 0; i < ca.px.size(); i++) differs = differs || ca.px[i] != cb.px[i];
		CHECK(differs, "drawing: items are drawn");
		// focus bar: the focused row is drawn differently from the same row unfocused
		screen f1 = make_gallery(), f2 = make_gallery();
		f2.handle(ev(act::down));
		canvas c1(screen::kW, screen::kH), c2(screen::kW, screen::kH);
		f1.draw(c1, th, device::xbox, 0); f2.draw(c2, th, device::xbox, 0);
		rectf row = f1.slots()[1].r;
		CHECK(c1.px[size_t(row.y + 6) * c1.w + size_t(row.x + row.w / 2)] != c2.px[size_t(row.y + 6) * c2.w + size_t(row.x + row.w / 2)], "drawing: the highlight bar follows the focus");
		// dialog and toast
		screen d = make_gallery();
		d.toast("Saved to nbajam_recomp.ini", 0);
		canvas ct(screen::kW, screen::kH);
		d.draw(ct, th, device::keyboard, 100);
		write_png(out, "gallery_5_toast.png", ct);
		d.ask("Reset the game? Anything not saved in the game's own memory is lost.", 1);
		canvas cd(screen::kW, screen::kH);
		d.draw(cd, th, device::xbox, 5000);
		write_png(out, "gallery_6_dialog.png", cd);
		bool dimmed = (cd.px[5 * cd.w + 5] & 0xff) < (ct.px[5 * ct.w + 5] & 0xff);
		CHECK(dimmed, "drawing: the dialog dims the screen behind it");
		canvas cx(screen::kW, screen::kH);
		d.draw(cx, th, device::xbox, 5000);
		bool same = cx.px == cd.px;
		CHECK(same, "drawing: the same state and time give the same picture");
	}

	// ---------------- U2.1: the project lettering ----------------
	{
		std::string errs;
		for (auto &e : lettering_errors()) errs += " " + e;
		CHECK(errs.empty(), "lettering: every drawing is well formed" + errs);
		std::string missing;
		for (int c = 32; c < 127; c++)
		{
			if (c >= 'a' && c <= 'z') continue;
			for (face f : { face::note, face::list, face::title })
				if (!has_glyph(char(c), f)) missing += char(c);
		}
		CHECK(missing.empty(), "lettering: capitals, digits and all ASCII punctuation are drawn in the three sizes" + (missing.empty() ? "" : ", missing: " + missing));
		CHECK(text_h(face::note) == 7 && text_h(face::list) == 8 && text_h(face::title) == 16, "lettering: three sizes, 7, 8 and 16 pixels high");
		CHECK(text_w("start a game", face::list) == text_w("START A GAME", face::list) && !has_glyph('a', face::list), "lettering: lower case is shown as capitals");
		CHECK(text_w("\xc3\xb1", face::list) == text_w("??", face::list) && !has_glyph('\xf1', face::list), "lettering: a character it does not have is shown as '?' and reported by has_glyph");
		CHECK(text_w("", face::list) == 0 && text_w("I", face::list) < text_w("M", face::list) && text_w("AB", face::title) == 2 * text_w("AB", face::list), "lettering: widths are per glyph, and the title is twice the list size");

		// drawn text: a gradient from top to bottom inside a dark outline, and nothing outside its box
		const ink k = { 0xffffec60, 0xffff5a10, 0xff000000 };
		bool boxed = true, graded = true, outlined = true;
		for (face f : { face::note, face::list, face::title })
		{
			canvas cv(200, 60);
			std::fill(cv.px.begin(), cv.px.end(), 0xff123456);
			const std::string s = "HE'S ON FIRE 42";
			int x0 = 20, y0 = 20, w = text_w(s, f), h = text_h(f), far = f == face::title ? 2 : 1;
			draw_text(cv, x0, y0, s, f, k);
			int out = 0;
			for (int y = 0; y < cv.h; y++) for (int x = 0; x < cv.w; x++)
			{
				uint32_t c = cv.px[size_t(y) * cv.w + x];
				if (c == 0xff123456) continue;
				if (x < x0 - 1 || y < y0 - 1 || x >= x0 + w + far || y >= y0 + h + far) boxed = false;
				if (c == k.outline) out++;
			}
			outlined = outlined && out > 0;
			// the stem of the H: red falls from the top row to the bottom row
			auto green = [&](int row) { return int((cv.px[size_t(y0 + row) * cv.w + size_t(x0 + (f == face::title ? 1 : 0))] >> 8) & 0xff); };
			graded = graded && green(1) > green(h / 2) && green(h / 2) > green(h - 2);
		}
		CHECK(boxed, "lettering: text stays inside its measured box plus the outline");
		CHECK(outlined && graded, "lettering: letters have an outline and a top-to-bottom gradient");

		std::string longs = "A label that is far too long for its row";
		bool ok = true, start = false, end = false;
		for (face f : { face::note, face::list, face::title })
			for (int px = 0; px <= 330; px += 7)
			{
				ok = ok && text_w(fit_px(longs, px, f), f) <= px;
				for (unsigned t = 0; t < 12000; t += 190) ok = ok && text_w(marquee_px(longs, px, f, t), f) <= px;
				if (px >= 24) for (auto &l : wrap_px(longs, px, f, 3)) ok = ok && text_w(l, f) <= px;
			}
		CHECK(ok, "lettering: fitted, scrolling and wrapped text is never wider than its space");
		for (unsigned t = 0; t < 12000; t += 10)
		{
			std::string m = marquee_px(longs, 120, face::list, t);
			start = start || longs.compare(0, m.size(), m) == 0;
			end = end || (m.size() <= longs.size() && longs.compare(longs.size() - m.size(), m.size(), m) == 0);
		}
		std::string f12 = fit_px(longs, 90, face::list);
		CHECK(start && end && f12.size() > 4 && f12.substr(f12.size() - 2) == ".." && fit_px("SHORT", 90, face::list) == "SHORT", "lettering: the marquee shows the beginning and reaches the end; a shortened text ends in two dots");
		auto lines = wrap_px("Reset the game? Anything not saved in the game's own memory is lost.", 240, face::list, 4);
		std::string joined;
		for (auto &l : lines) joined += (joined.empty() ? "" : " ") + l;
		CHECK(lines.size() > 1 && joined == "Reset the game? Anything not saved in the game's own memory is lost.", "lettering: wrapping breaks at spaces and loses no word");

		canvas sheet(screen::kW, screen::kH);
		for (int y = 0; y < sheet.h; y++) sheet.fill(0, y, sheet.w, 1, 0xff14102c);
		draw_sheet(sheet, { th.title_top, th.title_bottom, th.outline }, th.ink_for(th.text));
		write_png(out, "font_sheet.png", sheet);
		// the gallery is drawn with it: the title area holds the title's two gradient ends
		screen g = make_gallery();
		canvas cg(screen::kW, screen::kH);
		g.draw(cg, th, device::xbox, 0);
		bool warm = false, hot = false;
		for (int y = 2; y < 21; y++) for (int x = 0; x < cg.w; x++)
		{
			uint32_t c = cg.px[size_t(y) * cg.w + x];
			int r = (c >> 16) & 0xff, gr = (c >> 8) & 0xff, b = c & 0xff;
			warm = warm || (y < 8 && r > 240 && gr > 200 && b < 140);
			hot = hot || (y > 14 && r > 230 && gr < 140 && b < 60);
		}
		CHECK(warm && hot, "lettering: the gallery's title is drawn in the project lettering with the theme's gradient");
	}

	// ---------------- U2.3: themes ----------------
	{
		const std::vector<std::string> &ids = theme_ids();
		CHECK(ids.size() == 5 && ids[0] == "neutral", "themes: neutral and one per game family are built in");
		std::string bad;
		for (auto &id : ids)
		{
			std::vector<std::string> problems;
			theme_spec sp = parse_theme(id, builtin_theme(id), &problems);
			for (auto &p : problems) bad += " " + p;
			if (sp.name.empty() || sp.name == id) bad += " " + id + ": no name";
		}
		CHECK(bad.empty(), "themes: every built-in theme file reads without a problem" + bad);
		CHECK(theme_id_for_game("nbajam") == "nbajam" && theme_id_for_game("nbajamte") == "te" && theme_id_for_game("nbajamse") == "te" &&
		      theme_id_for_game("nbahangt") == "hangtime" && theme_id_for_game("nbamht") == "mht" && theme_id_for_game("pong") == "neutral",
		      "themes: each game has its family's theme; T.E. and SE share one; an unknown game is neutral");
		theme neutral;
		theme_spec n = parse_theme("neutral", builtin_theme("neutral"));
		CHECK(n.colours.bar == neutral.bar && n.colours.bg_top == neutral.bg_top && n.colours.title_bottom == neutral.title_bottom && n.colours.text == neutral.text,
		      "themes: the neutral file holds the toolkit's default colours");

		std::vector<std::string> problems;
		theme_spec sp = parse_theme("x", "name = Test ; a comment\nbar = #102030\n\ntext = red\nnonsense\nwhat = 3\npanel_alpha = 300\nbackground = 400x254\nbackground_crop = 1 2 3\nlist_font = 9\n", &problems);
		CHECK(sp.name == "Test" && sp.colours.bar == 0xff102030 && sp.bg_w == 400 && sp.bg_h == 254 && sp.list_font == 9, "themes: a file's lines are read, comments left out");
		CHECK(problems.size() == 5 && sp.colours.text == neutral.text && sp.colours.panel_alpha == 255 && sp.crop[2] == 0,
		      "themes: lines that make no sense are listed and skipped; those keys keep the neutral values (" + std::to_string(problems.size()) + " listed)");

		// without ROM art a game family's theme is the neutral one, whole
		theme_spec ht = parse_theme("hangtime", builtin_theme("hangtime"));
		theme plain = make_theme(ht, nullptr);
		rom_art::art_set none;
		theme plain2 = make_theme(ht, &none);
		CHECK(ht.colours.bar != neutral.bar && plain.bar == neutral.bar && plain.backdrop.empty() && !plain.title_font && !plain.list_font && plain2.bar == neutral.bar,
		      "themes: without ROM art the neutral theme is used whole");

		// cross-fade
		theme a = neutral, b = ht.colours;
		b.backdrop.assign(size_t(screen::kW) * screen::kH, 0xff204060);
		theme m0 = mix_themes(a, b, 0.0f), m1 = mix_themes(a, b, 1.0f), mh = mix_themes(a, b, 0.5f);
		auto red = [](uint32_t c) { return int((c >> 16) & 0xff); };
		bool halfway = std::abs(red(mh.bar) - (red(a.bar) + red(b.bar)) / 2) <= 1 && mh.backdrop.size() == b.backdrop.size();
		uint32_t top = mh.backdrop.empty() ? 0 : mh.backdrop[0];
		halfway = halfway && std::abs(red(top) - (red(a.bg_top) + 0x20) / 2) <= 1;
		CHECK(m0.bar == a.bar && m0.backdrop.empty() && m1.bar == b.bar && m1.backdrop == b.backdrop && halfway,
		      "themes: the cross-fade starts at one theme, ends at the other and mixes colours and backgrounds between");

		// a theme file in the data folder is read instead of the built-in one
		if (!out.empty())
		{
			std::error_code ec;
			std::filesystem::create_directories(out + "/themes", ec);
			std::string path = out + "/themes/te.theme";
			if (FILE *f = fopen(path.c_str(), "wb")) { fputs("name = Mine\nbar = #010203\n", f); fclose(f); }
			theme_spec mine = load_theme_spec("te", out), stock = load_theme_spec("hangtime", out);
			std::filesystem::remove(path, ec);
			std::filesystem::remove(out + "/themes", ec);
			CHECK(mine.name == "Mine" && mine.colours.bar == 0xff010203 && stock.name == "NBA Hangtime" && load_theme_spec("te", "").name == "NBA JAM Tournament Edition",
			      "themes: themes/<id>.theme in the data folder replaces the built-in file; the others stay built in");
		}

		// the gallery's theme tab
		std::vector<std::string> names;
		for (auto &id : ids) names.push_back(parse_theme(id, builtin_theme(id)).name);
		screen g = make_gallery(names);
		CHECK(make_gallery().tabs.size() == 4 && g.tabs.size() == 5 && g.tabs[4].panels[0].items.size() == 6, "themes: the gallery has a tab with a button per theme");
		g.cur_tab = 4; g.cur_panel = 0; g.fix_focus();
		g.handle(ev(act::down));
		result r = g.handle(ev(act::confirm));
		CHECK(r.what == result::activated && r.id == g_theme0 + 1, "themes: pressing a theme's button reports which one");
	}

	// ---------------- U2.3 / U2.4: a theme with ROM art, and glyphs the ROM font lacks ----------------
	{
		// a hand-made stand-in for a font read from a ROM: A, B and 1, 9 rows high, white
		// with a dark edge; it has no '#' and no '?'
		auto f = std::make_shared<rom_art::font>();
		f->cap_h = 9;
		for (char c : { 'A', 'B', '1', 'a', 'b' })
		{
			rom_art::picture &p = f->glyph[static_cast<unsigned char>(c)];
			p.w = 6; p.h = 9;
			p.px.assign(54, 0);
			for (int y = 0; y < 9; y++) for (int x = 0; x < 6; x++) p.px[size_t(y) * 6 + x] = (x == 0 || y == 0 || x == 5 || y == 8) ? 0xff202020 : (y < 5 ? 0xffffffff : 0xffc0c0ff);
		}
		ink k = ink_from(*f);
		CHECK(k.outline == 0xff202020 && k.top == 0xffffffff && (k.bottom & 0xff) == 0xff && ((k.bottom >> 16) & 0xff) < 0xff,
		      "missing glyphs: the colours of the fallback are taken from the game's font (outline, top, bottom)");
		CHECK(text_w("AB", *f) == 13 && text_w("A B", *f) > text_w("AB", *f) && text_w("A#B", *f) > text_w("AB", *f) + 2 && text_w("", *f) == 0,
		      "missing glyphs: a character the game's font lacks still takes its room");
		canvas cv(120, 30);
		std::fill(cv.px.begin(), cv.px.end(), 0xff123456);
		draw_text(cv, 10, 10, "A#B", *f);
		int w_a = 6, w_all = text_w("A#B", *f);
		int own = 0, borrowed = 0, lit = 0, rows_top = 99, rows_bot = -1;
		for (int y = 0; y < cv.h; y++) for (int x = 0; x < cv.w; x++)
		{
			uint32_t c = cv.px[size_t(y) * cv.w + x];
			if (c == 0xff123456) continue;
			if (x < 10 + w_a) own++;
			else if (x < 10 + w_all - 6 - 1) { borrowed++; if (c != k.outline) { lit++; rows_top = std::min(rows_top, y); rows_bot = std::max(rows_bot, y); } }
		}
		CHECK(own == 54 && borrowed > 20 && lit > 10, "missing glyphs: the missing character is drawn from the project lettering between the game's letters");
		CHECK(rows_top == 10 && rows_bot == 18, "missing glyphs: the borrowed character has the height of the game's capitals (rows " + std::to_string(rows_top) + " to " + std::to_string(rows_bot) + ")");
		bool whole = true;
		for (int c = 33; c < 127; c++)
		{
			canvas one(40, 30);
			std::fill(one.px.begin(), one.px.end(), 0xff123456);
			draw_text(one, 5, 5, std::string(1, char(c)), *f);
			bool any = false;
			for (uint32_t p : one.px) any = any || p != 0xff123456;
			whole = whole && any && text_w(std::string(1, char(c)), *f) > 0;
		}
		CHECK(whole, "missing glyphs: every printable character shows something in a game's font");
		canvas dimmed(120, 30);
		std::fill(dimmed.px.begin(), dimmed.px.end(), 0xff123456);
		draw_text(dimmed, 10, 10, "A", *f, 0xff808080);
		CHECK(dimmed.px[size_t(12) * dimmed.w + 12] == 0xff808080, "missing glyphs: a tint dims the game's letters (a disabled row)");

		// the gallery in a theme that has a background and the game's lettering
		theme art = th;
		art.backdrop.assign(size_t(screen::kW) * screen::kH, 0xff305070);
		art.title_font = f; art.list_font = f; art.panel_alpha = 128;
		screen s = make_gallery();
		canvas plain(screen::kW, screen::kH), themed(screen::kW, screen::kH);
		s.draw(plain, th, device::xbox, 0);
		s.draw(themed, art, device::xbox, 0);
		write_png(out, "gallery_8_rom_font_stand_in.png", themed);
		rectf p0 = s.panel_rect(0);
		uint32_t in_panel = themed.px[size_t(p0.y + p0.h - 4) * themed.w + size_t(p0.x + p0.w - 4)];
		CHECK(themed.px[2 * themed.w + 2] == 0xff305070 && in_panel != th.panel && in_panel != 0xff305070, "themes: the background is painted behind the screen and shows through the panels");
		// nothing spills: the gap between the two columns holds only background
		rectf l = s.panel_rect(0), r2 = s.panel_rect(1);
		bool clean = true;
		for (int x = int(l.x + l.w); x < int(r2.x); x++) for (int y = screen::kTop; y < screen::kBottom; y++) clean = clean && themed.px[size_t(y) * themed.w + x] == 0xff305070;
		CHECK(clean && themed.px != plain.px, "themes: in a game's lettering the rows still stay inside their panels");
	}

	// ---------------- the screens not rebuilt yet: old layout, new lettering ----------------
	{
		canvas cv(200, 40);
		std::fill(cv.px.begin(), cv.px.end(), 0xff123456);
		cv.text(8, 8, "AB I", 0xffffffff);
		// each character keeps its 8-pixel cell: nothing left of the first cell's outline,
		// the third cell (a space) empty, the I inside the fourth
		bool cells = true, third_empty = true, fourth = false;
		for (int y = 0; y < cv.h; y++) for (int x = 0; x < cv.w; x++)
		{
			bool ink_here = cv.px[size_t(y) * cv.w + x] != 0xff123456;
			if (ink_here && (x < 7 || x > 8 + 32 || y < 7 || y > 16)) cells = false;
			if (ink_here && x >= 8 + 17 && x < 8 + 23) third_empty = false;
			if (ink_here && x >= 8 + 24 && x < 8 + 32) fourth = true;
		}
		CHECK(cells && third_empty && fourth && cv.text_w("AB I") == 32, "old screens: text keeps its 8-pixel cells, so every old layout holds");
		bool outlined = false, graded = false;
		for (uint32_t p : cv.px) { outlined = outlined || p == 0xff000000; graded = graded || (p != 0xff000000 && p != 0xff123456 && p != 0xffffffff); }
		CHECK(outlined && graded, "old screens: their text is drawn in the project lettering (outline and gradient)");
		canvas big(200, 60);
		std::fill(big.px.begin(), big.px.end(), 0xff123456);
		big.text(8, 8, "A", 0xffff8020, 4);
		int top = 99, bottom = -1;
		for (int y = 0; y < big.h; y++) for (int x = 0; x < big.w; x++) if (big.px[size_t(y) * big.w + x] != 0xff123456 && big.px[size_t(y) * big.w + x] != 0xff000000) { top = std::min(top, y); bottom = std::max(bottom, y); }
		CHECK(top == 8 && bottom == 8 + 31, "old screens: text four cells high is the title lettering doubled");
		// a file name keeps its lower case: drawn in the plain font, not as capitals
		canvas a(200, 40), b(200, 40), c2(200, 40);
		a.text(8, 8, "nbajam_recomp.ini", 0xffffffff);
		b.text_plain(8, 8, "nbajam_recomp.ini", 0xffffffff);
		c2.text(8, 8, "Esc: back", 0xffffffff);
		canvas d(200, 40);
		d.text_plain(8, 8, "Esc: back", 0xffffffff);
		canvas sample(400, 300);
		sample.text(sample.w / 2 - sample.text_w("NBA JAM", 4) / 2, 8, "NBA JAM", 0xffff8020, 4);
		sample.text(sample.w / 2 - sample.text_w("RECOMP", 2) / 2, 42, "RECOMP", 0xffffffff, 2);
		int sy = sample.text_wrap(12, 70, "Data (portable): C:/Users/someone/Games/NBAJamRecomp", 0xffa0a0c0);
		sy = sample.text_wrap(12, sy + 3, "A recompilation of Midway's NBA JAM saga from the original source code that was made public.", 0xffd8e0ff);
		sy = sample.text_wrap(12, sy + 3, "Built from source:", 0xff80ff80);
		sy = sample.text_wrap(12, sy, " T.E. rev 4.0 (identical to the final ROM)", 0xffd8e0ff);
		sy = sample.text_wrap(12, sy, "Sources: github.com/historicalsource and Asure", 0xffb0b0b0);
		sample.text(8, sample.h - 11, "Enter / Esc: back (saved to mods.ini)", 0xffb0b0b0);
		write_png(out, "old_screens_sample.png", sample);
		CHECK(a.px == b.px && c2.px != d.px, "old screens: file names and web addresses keep their lower case; other words use the lettering");
	}

	// ---------------- U3.1 / U3.2: the game picker and Settings ----------------
	{
		picker_state st;
		const char *titles[5] = { "NBA JAM", "NBA JAM Tournament Edition", "NBA JAM T.E. Special Edition", "NBA Hangtime", "NBA Maximum Hangtime" };
		for (int i = 0; i < 5; i++)
		{
			picker_game g;
			g.title = titles[i]; g.revision = "1994 - rev 4.0 (source build = ROM)"; g.board = i < 3 ? "T-Unit" : "Wolf Unit";
			g.big = { "NBA JAM", "T.E." };
			g.available = i != 3; g.from_source = i == 1;
			g.why = "Copy the MAME romset nbahangt.zip to roms/";
			st.games.push_back(g);
		}
		st.mods_on = 1; st.mods_total = 2; st.version = "1.2.3"; st.roms_dir = "C:/Users/someone/AppData/Roaming/NBAJamRecomp/roms";
		settings_state ss;
		ss.shaders = { "Sharp (pixel perfect)", "Smooth", "Scanlines", "CRT", "Curved CRT" };
		ss.side_names = { "Black", "Blurred picture", "arcade-border" };

		// the U1.2 walk on both screens: every usable item reached by directions and tab
		// buttons alone, focus never lost, Back reported everywhere
		auto walk = [&](const screen &start, const std::string &name)
		{
			static const act moves[] = { act::up, act::down, act::left, act::right, act::tab_prev, act::tab_next, act::page_up, act::page_down };
			std::set<std::tuple<int, int, int>> seen;
			std::vector<screen> todo = { start };
			bool ok = true, back = true;
			while (!todo.empty())
			{
				screen s = todo.back();
				todo.pop_back();
				auto key = std::make_tuple(s.cur_tab, s.cur_panel, s.tabs[size_t(s.cur_tab)].panels[size_t(s.cur_panel)].focus);
				if (seen.count(key)) continue;
				seen.insert(key);
				// on an item that can be used, or in a text longer than its box, to read it
				ok = ok && s.focus_ok() && (!s.focused() || s.focused()->focusable() || s.rows_total(s.cur_panel) > s.rows_visible(s.cur_panel));
				{ screen b = s; back = back && b.handle(ev(act::back)).what == result::back; }
				for (act m : moves) { screen n = s; n.handle(ev(m)); todo.push_back(n); }
			}
			int missing = 0;
			auto want = all_usable(start);
			for (auto &w : want) missing += !seen.count(w);
			CHECK(missing == 0 && ok && back, name + ": all " + std::to_string(want.size()) + " usable items are reached with directions and tab buttons alone; focus is never lost; Back is always reported");
		};
		screen pk = make_picker(st);
		walk(pk, "picker");
		screen se = make_settings(ss);
		walk(se, "settings");

		// picker: what it shows
		CHECK(pk.focused() && pk.focused()->id == pk_game0 && pk.find(pk_game0 + 3)->dim && pk.find(pk_game0 + 3)->focusable() && pk.find(pk_game0 + 3)->value_text == "No ROMs" && pk.find(pk_game0)->value_text.empty() && pk.rows_visible(1) >= 8 && pk.rows_visible(0) >= 5,
		      "picker: the games are listed; one without ROMs is greyed but can still be highlighted; list and menu show every row");
		auto side = [&](const screen &s) { std::string all; for (auto &i : s.tabs[0].panels[2].items) all += i.label + " "; return all; };
		update_picker(pk, st, 0);
		std::string ready = side(pk);
		for (int i = 0; i < 3; i++) pk.handle(ev(act::down));
		int at = picker_game_index(pk, 0);
		update_picker(pk, st, at);
		std::string missing_rom = side(pk);
		CHECK(at == 3 && ready.find("READY TO PLAY") != std::string::npos && missing_rom.find("CANNOT BE PLAYED YET") != std::string::npos && missing_rom.find("nbahangt.zip") != std::string::npos &&
		      missing_rom.find("Version 1.2.3") != std::string::npos, "picker: the side panel follows the highlighted game and gives the reason when it cannot be played");
		result r = pk.handle(ev(act::confirm));
		CHECK(r.what == result::activated && r.id == pk_game0 + 3, "picker: pressing a game reports it, playable or not");
		for (int i = 0; i < 2; i++) pk.handle(ev(act::down));
		CHECK(pk.cur_panel == 1 && pk.focused()->id == pk_online && picker_game_index(pk, at) == 3,
		      "picker: below the list is the menu; it remembers the game, and Online is there whichever game is highlighted: a lobby picks its own");
		CHECK(pk.find(pk_mods)->value_text == "1 of 2 on", "picker: the menu shows how many Lua mods are on");
		picker_state none = st;
		for (auto &g : none.games) g.available = false;
		screen first = make_picker(none);
		std::string fr = side(first);
		CHECK(first.find(pk_online)->disabled, "picker: Online is off while no game has ROMs");
		CHECK(fr.find("NO GAMES FOUND") != std::string::npos && fr.find("Look for ROMs again") != std::string::npos && fr.find("C:/Us") != std::string::npos,
		      "picker: with no game playable it says where the ROM sets go");
		picker_state news = st;
		news.news_new = true; news.news_tag = "v1.3.0";
		screen pn = make_picker(news);
		CHECK(side(pn).find("NEW VERSION AVAILABLE") != std::string::npos && pn.find(pk_news)->value_text == "New version", "picker: a new version is announced on the side panel and on the News entry");
		pk.handle(ev(act::back));
		CHECK(!pk.asking(), "picker: Back is left to the program (which asks before quitting)");

		// settings: the widgets and the state agree both ways
		ss.shape = 1; ss.scaling = 2; ss.shader = 4; ss.scanlines = 0.4f; ss.sides = 2; ss.fullscreen = true; ss.volume = 0.3f;
		ss.free_play = false; ss.four_players = false; ss.country = 2; ss.video_clips = false; ss.news = false;
		show_settings(se, ss);
		settings_state back2;
		back2.shaders = ss.shaders; back2.side_names = ss.side_names;
		read_settings(se, back2);
		CHECK(back2.shape == 1 && back2.scaling == 2 && back2.shader == 4 && std::fabs(back2.scanlines - 0.4f) < 0.01f && back2.sides == 2 && back2.fullscreen && std::fabs(back2.volume - 0.3f) < 0.01f &&
		      !back2.free_play && !back2.four_players && back2.country == 2 && !back2.video_clips && !back2.news, "settings: every value goes to its widget and back unchanged");
		se.cur_tab = 0; se.cur_panel = 0; se.fix_focus();
		result ch = se.handle(ev(act::right));
		read_settings(se, back2);
		CHECK(ch.what == result::changed && ch.id == st_shape && back2.shape == 2, "settings: changing a widget reports it and the new value is read back");
		ss.max_wide = 2;
		show_settings(se, ss);
		read_settings(se, back2);
		CHECK(back2.max_wide == 2, "settings: the widest view (W5.2) goes to its widget and back");
		ss.shape = 3; ss.full_height = 1;
		show_settings(se, ss);
		read_settings(se, back2);
		CHECK(back2.shape == 3 && back2.full_height == 1, "settings: four shapes and the full court's height go to their widgets and back");
		CHECK(se.tabs.size() == 6 && se.tabs[0].name == "Video" && se.tabs[1].name == "Court view" && se.tabs[2].name == "Sound" && se.tabs[3].name == "Game" && se.tabs[5].name == "Touch", "settings: Video, Court view, Sound, Game, Program and Touch tabs");
		{
			settings_state cs = ss, cb;
			cs.courts = { { "NBA Jam", 50 }, { "NBA Jam TE", 0 }, { "NBA Jam SE", 100 }, { "NBA Hangtime", 70 }, { "NBA Maximum Hangtime", 30 } };
			cb.courts = cs.courts;
			screen cv5 = make_settings(cs);
			walk(cv5, "settings with five court views");
			cv5.handle(ev(act::tab_next));
			cv5.handle(ev(act::down));
			const bool on = settings_court(cv5) == 1;
			cv5.handle(ev(act::right));
			read_settings(cv5, cb);
			CHECK(on && cb.courts[1].zoom == 10 && cb.courts[0].zoom == 50 && cb.courts[2].zoom == 100 && cb.courts[3].zoom == 70 && cb.courts[4].zoom == 30, "settings: each game has its own court view");
			canvas c(screen::kW, screen::kH);
			theme cth;
			cv5.draw(c, cth, device::keyboard, 0);
			draw_court_view(c, cv5, cth, 480, 230, 1020);
			write_png(out, "settings_court.png", c);
		}
		ss.touch_mode = 1; ss.touch_size = 1.3f; ss.touch_opacity = 0.7f;
		show_settings(se, ss);
		read_settings(se, back2);
		CHECK(back2.touch_mode == 1 && std::fabs(back2.touch_size - 1.3f) < 0.01f && std::fabs(back2.touch_opacity - 0.7f) < 0.01f, "settings: touch controls (R7.3) go to their widgets and back");

		// pictures
		theme th2;
		canvas c1(screen::kW, screen::kH);
		screen shot = make_picker(st);
		update_picker(shot, st, 0);
		shot.draw(c1, th2, device::xbox, 0);
		draw_picker_name(c1, shot, th2, st.games[0], nullptr);
		write_png(out, "picker_1_ready.png", c1);
		for (int i = 0; i < 3; i++) shot.handle(ev(act::down));
		update_picker(shot, st, 3);
		canvas c2(screen::kW, screen::kH);
		shot.draw(c2, th2, device::keyboard, 0);
		draw_picker_name(c2, shot, th2, st.games[3], nullptr);
		write_png(out, "picker_2_no_roms_for_game.png", c2);
		canvas c3(screen::kW, screen::kH);
		first.draw(c3, th2, device::playstation, 0);
		draw_picker_name(c3, first, th2, none.games[0], nullptr);
		write_png(out, "picker_3_first_run.png", c3);
		for (int t = 0; t < 4; t++)
		{
			canvas c(screen::kW, screen::kH);
			se.cur_tab = t; se.cur_panel = 0; se.fix_focus();
			se.draw(c, th2, device::xbox, 0);
			write_png(out, "settings_" + std::to_string(t + 1) + ".png", c);
		}
		// the name is drawn inside the side panel
		rectf ir = shot.panel_rect(2);
		bool inside = true, drawn = false;
		canvas a(screen::kW, screen::kH), b(screen::kW, screen::kH);
		shot.draw(a, th2, device::xbox, 0); shot.draw(b, th2, device::xbox, 0);
		draw_picker_name(b, shot, th2, st.games[3], nullptr);
		for (int y = 0; y < a.h; y++) for (int x = 0; x < a.w; x++)
			if (a.px[size_t(y) * a.w + x] != b.px[size_t(y) * b.w + x]) { drawn = true; inside = inside && x > ir.x && x < ir.x + ir.w - 1 && y > ir.y && y < ir.y + 5 * screen::kRow + 2; }
		CHECK(drawn && inside, "picker: the game's name is drawn large at the top of the side panel, inside it");
	}

	// ---------------- U3.3 / U3.4: Controls and Lua mods ----------------
	{
		auto walk = [&](const screen &start, const std::string &name)
		{
			static const act moves[] = { act::up, act::down, act::left, act::right, act::tab_prev, act::tab_next, act::page_up, act::page_down };
			std::set<std::tuple<int, int, int>> seen;
			std::vector<screen> todo = { start };
			bool ok = true, back = true;
			while (!todo.empty())
			{
				screen s = todo.back();
				todo.pop_back();
				auto key = std::make_tuple(s.cur_tab, s.cur_panel, s.tabs[size_t(s.cur_tab)].panels[size_t(s.cur_panel)].focus);
				if (seen.count(key)) continue;
				seen.insert(key);
				// on an item that can be used, or in a text longer than its box, to read it
				ok = ok && s.focus_ok() && (!s.focused() || s.focused()->focusable() || s.rows_total(s.cur_panel) > s.rows_visible(s.cur_panel));
				{ screen b = s; back = back && b.handle(ev(act::back)).what == result::back; }
				for (act m : moves) { screen n = s; n.handle(ev(m)); todo.push_back(n); }
			}
			int missing = 0;
			auto want = all_usable(start);
			for (auto &w : want) missing += !seen.count(w);
			CHECK(missing == 0 && ok && back, name + ": all " + std::to_string(want.size()) + " usable items are reached with directions alone; focus is never lost; Back is always reported");
		};

		// Lua mods
		mods_state ms;
		ms.folder = "C:/Users/someone/Games/NBAJamRecomp/mods";
		mod_view a;
		a.name = "Quarter length"; a.description = "Sets how long a quarter lasts, from 30 seconds to 12 minutes, on every game."; a.enabled = true;
		a.options.push_back({ "Minutes", "", 0, { "0:30", "1:30", "3:00", "12:00" }, 1, false });
		a.games = { { "NBA JAM", true, true }, { "NBA JAM Tournament Edition", true, true }, { "NBA Hangtime", false, false } };
		mod_view b;
		b.name = "No select timer"; b.description = "No countdown on team select."; b.enabled = false; b.all_games = false;
		b.games = a.games;
		mod_view c;
		c.name = "Broken script"; c.error = "broken.lua:3: unexpected symbol near 'then'";
		ms.mods = { a, b, c };
		screen md = make_mods(ms);
		walk(md, "Lua mods");
		auto page = [&](const screen &s) { std::string all; for (auto &i : s.tabs[0].panels[1].items) all += i.label + " "; return all; };
		CHECK(md.find(md_mod0)->value_text == "On" && md.find(md_mod0 + 1)->value_text == "Off" && md.find(md_mod0 + 1)->dim && md.find(md_mod0 + 2)->value_text == "Error",
		      "Lua mods: the list says which scripts are on, off or broken");
		std::string p0 = page(md);
		CHECK(p0.find("Sets how long a quarter lasts") != std::string::npos && p0.find("12 minutes") != std::string::npos && md.find(md_enabled) && md.find(md_enabled)->on && md.find(md_apply)->choice == 0 &&
		      md.find(md_opt0)->choices.size() == 4 && md.find(md_opt0)->choice == 1 && md.find(md_game0)->on && md.find(md_game0 + 2)->disabled,
		      "Lua mods: the page shows the whole description, the switch, the games it applies to and its options; an unsupported game cannot be switched");
		CHECK(mods_open_page(md) && md.cur_panel == 1 && md.focused()->id == md_enabled, "Lua mods: confirming a script goes to its page");
		result ch = md.handle(ev(act::confirm));
		CHECK(ch.what == result::changed && ch.id == md_enabled && !md.find(md_enabled)->on, "Lua mods: a change on the page is reported");
		md.cur_panel = 0;
		md.handle(ev(act::down));
		int at = mods_index(md, 0);
		update_mods(md, ms, at);
		CHECK(at == 1 && md.find(md_apply)->choice == 1 && md.tabs[0].panels[1].title == "No select timer", "Lua mods: the page follows the highlighted script");
		md.handle(ev(act::down));
		update_mods(md, ms, mods_index(md, at));
		CHECK(page(md).find("unexpected symbol") != std::string::npos && !md.find(md_enabled) && !mods_open_page(md), "Lua mods: a broken script shows its error and has nothing to change");
		mods_state none;
		none.folder = ms.folder;
		screen empty = make_mods(none);
		CHECK(page(empty).find("Put .lua scripts in this folder") != std::string::npos && empty.focus_ok(), "Lua mods: with no scripts it says where they go");
		// option types (Lua 1.3): groups, toggle, players, a greyed option
		{
			mods_state ts;
			mod_view t;
			t.name = "Types"; t.enabled = true;
			t.options.push_back({ "Minutes", "Length", 0, { "1", "2" }, 0, false });
			t.options.push_back({ "Overtime", "Length", 1, { "Off", "On" }, 1, false });
			t.options.push_back({ "On fire", "Rules", 2, {}, 5, false });
			t.options.push_back({ "Never on fire", "Rules", 1, { "Off", "On" }, 0, true });
			t.options.push_back({ "Plain", "", 0, { "a" }, 0, false });
			ts.mods = { t };
			screen tm = make_mods(ts);
			std::vector<std::string> heads;
			for (auto &i : tm.tabs[0].panels[1].items) if (i.k == kind::header) heads.push_back(i.label);
			CHECK(heads.size() == 4 && heads[0] == "Length" && heads[1] == "Rules" && heads[2] == "OPTIONS" && heads[3] == "GAMES", "Lua mods: group headings come before their options, ungrouped ones under OPTIONS");
			const item *ot = tm.find(md_opt0 + 1);
			CHECK(ot && ot->k == kind::toggle && ot->on, "Lua mods: a toggle option is a switch");
			bool ticks = true;
			for (int p = 0; p < 4; p++) { const item *pl = tm.find(md_ply0 + 8 + p); ticks = ticks && pl && pl->k == kind::toggle && pl->on == ((5 >> p) & 1); }
			CHECK(ticks && page(tm).find("On fire") != std::string::npos, "Lua mods: a players option is a tick per player, from its bit mask");
			const item *g = tm.find(md_opt0 + 3);
			CHECK(g && g->disabled && !g->focusable(), "Lua mods: an option in conflict is greyed out and cannot be changed");
			CHECK(page(tm).find("next game") == std::string::npos, "Lua mods: from the main menu nothing says next game");
			ts.in_game = true;
			ts.mods[0].options[1].live = true;
			update_mods(tm, ts, 0);
			std::string pg = page(tm);
			size_t n = 0;
			for (size_t at = pg.find("applies next game"); at != std::string::npos; at = pg.find("applies next game", at + 1)) n++;
			CHECK(pg.find("On or off and the games apply next game") != std::string::npos && n == 3 && pg.find("On fire (next game)") != std::string::npos,
			      "Lua mods: from the pause menu, every option that is not live says it applies next game");
		}

		// Controls
		controls_state cs;
		cs.games = { "All games", "NBA JAM", "NBA Hangtime" };
		cs.profiles = { "Default", "Fight stick" };
		cs.pad = "Xbox Wireless Controller";
		static const char *names[14] = { "Up", "Down", "Left", "Right", "Shoot", "Pass", "Turbo", "Start", "Coin", "Shove", "Turbo shot", "Shortcut 1", "Shortcut 2", "Dribble move" };
		for (int i = 0; i < 14; i++) cs.actions.push_back({ names[i], i == 4 ? "a, y" : "dpup", i == 4 });
		cs.shortcut_sets = { "-", "Shoot", "Pass", "Turbo + Pass" };
		cs.shortcut[1] = 3;
		screen ct = make_controls(cs);
		walk(ct, "Controls");
		{
			controls_state c2 = cs;
			c2.has_pad = true; c2.plays_as = 2;
			screen a2 = make_controls(c2);
			const item *sl = a2.find(ct_slot);
			c2.has_pad = false;
			screen b2 = make_controls(c2);
			CHECK(sl && sl->choice == 2 && !sl->disabled && b2.find(ct_slot)->disabled && a2.rows_visible(2) >= int(a2.tabs[0].panels[2].items.size()),
			      "Controls: Plays as shows the controller's player, is greyed without a controller, and the right panel fits");
		}
		CHECK(ct.find(ct_act0 + 4)->value_text == "* a, y" && ct.find(ct_act0)->value_text == "dpup" && ct.find(ct_short0 + 1)->choice == 3 && ct.find(ct_profile)->choices.size() == 2 &&
		      ct.tabs[0].panels[1].title == "Buttons: Xbox Wireless Controller" && ct.rows_visible(1) >= 13 && ct.more(1, true) && ct.tabs[0].panels[1].items[7].label == "Dribble move",
		      "Controls: every action shows its binding, a held one is marked, the dribble move is under Turbo, and the one row that does not fit has the scroll mark");
		cs.actions[13].key = "Left Shift"; cs.actions[13].binding = "-";
		update_controls(ct, cs);
		CHECK(ct.find(ct_act0 + 13)->value_text == "Left Shift | -", "Controls: an action shows its key and its button");
		walk(ct, "Controls with a key");
		cs.capturing = 5; cs.seconds = 4; cs.pad.clear(); cs.game = 2; cs.profiles = { "As all games: Default", "Default", "Fight stick" };
		update_controls(ct, cs);
		CHECK(ct.find(ct_act0 + 5)->value_text == "Press it... 4" && ct.tabs[0].panels[1].title == "Buttons (no controller)" && ct.find(ct_game)->choice == 2 &&
		      ct.find(ct_profile)->choices.size() == 3 && ct.find(ct_export_setup)->label == "Export this game's setup",
		      "Controls: an action being bound counts down; one game can follow the all-games profile");
		cs.capturing = -1; cs.naming = true; cs.name = "Stick copy";
		update_controls(ct, cs);
		CHECK(ct.find(ct_new)->label == "Name: Stick copy_", "Controls: the name of a new profile is shown while it is typed");
		ct.cur_panel = 1; ct.fix_focus();
		result pr = ct.handle(ev(act::confirm)), cl = ct.handle(ev(act::context));
		CHECK(pr.what == result::activated && pr.id == ct_act0 && cl.what == result::context && cl.id == ct_act0, "Controls: Confirm on an action asks for a press, the context button clears it");

		theme th2;
		screen shots[3] = { make_mods(ms), make_controls(cs), make_mods(none) };
		static const char *files[3] = { "mods_1_page.png", "controls_1.png", "mods_2_none.png" };
		for (int i = 0; i < 3; i++)
		{
			canvas cv(screen::kW, screen::kH);
			shots[i].draw(cv, th2, i == 1 ? device::xbox : device::keyboard, 0);
			write_png(out, files[i], cv);
		}
	}

	// ---------------- U3.5 / U3.6: Online, the lobby, About and help, News ----------------
	{
		auto walk = [&](const screen &start, const std::string &name)
		{
			static const act moves[] = { act::up, act::down, act::left, act::right, act::tab_prev, act::tab_next, act::page_up, act::page_down };
			std::set<std::tuple<int, int, int>> seen;
			std::vector<screen> todo = { start };
			bool ok = true, back = true;
			while (!todo.empty())
			{
				screen s = todo.back();
				todo.pop_back();
				auto key = std::make_tuple(s.cur_tab, s.cur_panel, s.tabs[size_t(s.cur_tab)].panels[size_t(s.cur_panel)].focus);
				if (seen.count(key)) continue;
				seen.insert(key);
				ok = ok && s.focus_ok();
				{ screen b = s; back = back && b.handle(ev(act::back)).what == result::back; }
				for (act m : moves) { screen n = s; n.handle(ev(m)); todo.push_back(n); }
			}
			int missing = 0;
			auto want = all_usable(start);
			for (auto &w : want) missing += !seen.count(w);
			CHECK(missing == 0 && ok && back, name + ": all " + std::to_string(want.size()) + " usable items are reached with directions alone; focus is never lost; Back is always reported");
		};
		auto text_of = [](const screen &s, int t, int p) { std::string all; for (auto &i : s.tabs[size_t(t)].panels[size_t(p)].items) all += i.label + " " + (i.value_text.empty() ? "" : i.value_text + " "); return all; };

		// a panel of text only is read by scrolling it
		{
			screen s;
			tab t;
			panel p;
			p.r = { 0, 0, 1, 1 };
			for (int i = 0; i < 60; i++) p.items.push_back(label("line " + std::to_string(i)));
			t.panels = { p };
			s.tabs = { t };
			s.fix_focus();
			const int rows = s.rows_visible(0);
			s.handle(ev(act::up));
			bool top = s.tabs[0].panels[0].scroll == 0;
			s.handle(ev(act::down)); s.handle(ev(act::down));
			bool two = s.tabs[0].panels[0].scroll == 2;
			s.handle(ev(act::page_down));
			bool page = s.tabs[0].panels[0].scroll == 2 + rows - 1;
			for (int i = 0; i < 100; i++) s.handle(ev(act::down));
			bool end = s.tabs[0].panels[0].scroll == 60 - rows;
			event wheel; wheel.ptr = event::scroll; wheel.x = 200; wheel.y = 150; wheel.amount = -3;
			s.handle(wheel);
			bool wh = s.tabs[0].panels[0].scroll == 60 - rows - 3;
			s.handle(ev(act::page_up));
			CHECK(top && two && page && end && wh && s.tabs[0].panels[0].scroll == 60 - rows - 3 - (rows - 1) && s.focus_ok(),
			      "text panel: Up and Down scroll a line, the page buttons a page, the wheel too, and it stops at both ends");
		}

		// Online
		online_state os;
		os.game = "NBA JAM Tournament Edition";
		os.local_ips = { "192.168.1.20", "100.84.12.7" };
		screen on = make_online(os);
		walk(on, "Online");
		CHECK(on.focused()->id == on_host && on.find(on_address)->value_text == "not set" && on.find(on_port)->value_text == "7845" && on.find(on_delay)->value == 4 &&
		      on.find(on_join)->value_text == "no address yet" && on.tabs[0].panels[0].title == "Play online" && text_of(on, 0, 0).find("192.168.1.20, 100.84.12.7") != std::string::npos,
		      "Online: host and join, the address, port and delay, and the local addresses to tell the others");
		on.cur_panel = 0; on.tabs[0].panels[0].focus = 0;
		for (int i = 0; i < 4; i++) on.handle(ev(act::down));
		result dl = on.handle(ev(act::right));
		CHECK(dl.what == result::changed && dl.id == on_delay && on.find(on_delay)->value == 5, "Online: the input delay changes with Left and Right");
		os.address = "203.0.113.9"; os.typing = 2; os.typed = "78"; os.available = false; os.delay = 5;
		update_online(on, os);
		CHECK(on.find(on_port)->value_text == "78_" && on.find(on_address)->value_text == "203.0.113.9" && on.find(on_join)->value_text.empty() && on.find(on_host)->dim && on.find(on_host)->value_text == "No ROMs",
		      "Online: a port being typed is shown as it is typed; a game without ROMs cannot be hosted and says so");
		on.handle(ev(act::down));
		const bool both_on = on.find(on_upnp) && on.find(on_upnp)->on && on.find(on_stun)->on;
		result up = on.handle(ev(act::confirm));
		CHECK(both_on && up.what == result::changed && up.id == on_upnp && !on.find(on_upnp)->on &&
		      text_of(on, 0, 1).find("sees your IP address") != std::string::npos,
		      "Online: opening the port (UPnP) and finding a code (STUN) can be switched off; the help says the STUN server sees your IP address");
		// the lobby
		lobby_state ls;
		ls.local_ips = os.local_ips;
		ls.games = { { "NBA JAM", "" }, { "NBA JAM Tournament Edition", "" }, { "NBA Hangtime", "" } };
		ls.game = 1; ls.me = 0;
		ls.place[0].on = ls.place[0].host = true; ls.place[0].name = "Rich";
		screen lb = make_lobby(ls);
		walk(lb, "Lobby (host)");
		CHECK(lb.focused()->id == lb_start && lb.tabs[0].panels[0].title == "In the lobby: 1 of 8" && lb.find(lb_place0)->label == "P1  Rich" && lb.find(lb_place0 + 2)->value_text == "open" &&
		      text_of(lb, 0, 2).find("Code: none") != std::string::npos && text_of(lb, 0, 2).find("port 7845") != std::string::npos && lb.find(lb_invite) && lb.find(lb_copy) && lb.find(lb_game)->choice == 1,
		      "Lobby: the host starts on Start, sees the four seats, the next game and what to tell the others");
		ls.code = "6BR0E-7C2YD"; ls.code_note = "Players join with this code."; ls.inviting = 1;
		update_lobby(lb, ls);
		CHECK(text_of(lb, 0, 2).find("Code: 6BR0E-7C2YD") != std::string::npos && text_of(lb, 0, 2).find("Players join with this code") != std::string::npos &&
		      text_of(lb, 0, 0).find("Letting in 1 player by code") != std::string::npos, "Lobby: the host's code and how it was found; a player being let in by code is shown");
		CHECK(!lb.find(lb_backup), "Lobby: no backup code to copy when there is none");
		ls.code_long = "6BR0E-7C2YD-0000000-LONG";
		update_lobby(lb, ls);
		CHECK(lb.find(lb_backup) && text_of(lb, 0, 2).find("LONG") == std::string::npos, "Lobby: a code too long to type is only copied, never shown");
		ls.inviting = 0;
		auto put = [](lobby_state &l, int k, const char *name, const char *status) { l.place[k].on = true; l.place[k].name = name; l.place[k].status = status; };
		put(ls, 2, "KingKong", "41 ms"); put(ls, 4, "Dana", "30 ms"); put(ls, 5, "A name far long", "120 ms");
		ls.games[1].missing = "Dana";
		ls.delay = 6;
		update_lobby(lb, ls);
		CHECK(lb.tabs[0].panels[0].title == "In the lobby: 4 of 8" && lb.find(lb_delay)->value == 6 && lb.find(lb_place0 + 2)->label == "P3  KingKong" && lb.find(lb_place0 + 2)->value_text == "41 ms" &&
		      lb.find(lb_place0 + 4)->label == "Dana" && lb.find(lb_place0 + 6)->label == "Wait and watch" && lb.focused()->id == lb_start && text_of(lb, 0, 2).find("so they wait: Dana") != std::string::npos,
		      "Lobby: who joins is in a place with the ping, who has no ROMs for the next game is named; focus stays where it was");
		ls.picked = 2;
		update_lobby(lb, ls);
		CHECK(lb.tabs[0].panels[1].title == "Moving KingKong" && lb.find(lb_kick) && lb.find(lb_put) && !lb.find(lb_start) && lb.find(lb_place0 + 2)->value_text == "moving", "Lobby: the host picks somebody up to move or remove them");
		canvas cpick(screen::kW, screen::kH);
		lb.draw(cpick, th, device::xbox, 0);
		write_png(out, "lobby_move.png", cpick);
		ls.picked = -1; ls.vote = true; ls.vote_left = 23; ls.my_vote = 2; ls.place[0].vote = 2; ls.place[2].vote = 2; ls.place[4].vote = 0;
		update_lobby(lb, ls);
		CHECK(lb.tabs[0].panels[1].title == "Vote: 23 s left" && lb.find(lb_vote0) && !lb.find(lb_vote0 + 1) && lb.find(lb_vote0 + 2)->value_text == "2" && lb.find(lb_vote0 + 2)->label == "* NBA Hangtime" && lb.find(lb_count),
		      "Lobby: a vote lists the games everybody has, with the votes and one's own");
		canvas cvote(screen::kW, screen::kH);
		lb.draw(cvote, th, device::xbox, 0);
		write_png(out, "lobby_vote.png", cvote);
		ls.vote = false;
		lobby_state lj;
		lj.host = false; lj.address = "203.0.113.9"; lj.games = ls.games; lj.game = 1;
		screen jn = make_lobby(lj);
		walk(jn, "Lobby (joining)");
		bool waiting = text_of(jn, 0, 0).find("Waiting for an answer") != std::string::npos && jn.find(lb_leave) && jn.find(lb_copy) && !jn.find(lb_start) && !jn.find(lb_invite) &&
		               text_of(jn, 0, 0).find("No answer yet") == std::string::npos;
		lj.no_answer = true; lj.code = "6BR0E-7C2YD";
		update_lobby(jn, lj);
		CHECK(text_of(jn, 0, 0).find("No answer yet. Send the host your") != std::string::npos && text_of(jn, 0, 2).find("6BR0E-7C2YD") != std::string::npos,
		      "Lobby: a player with no answer after a few seconds is told to send the host their code, and sees it");
		lj.no_answer = false;
		for (int k = 0; k < 6; k++) lj.place[k] = ls.place[k];
		lj.place[0].status = "host, 41 ms"; lj.me = 2;
		update_lobby(jn, lj);
		CHECK(waiting && jn.find(lb_place0 + 2)->value_text == "you" && jn.find(lb_place0)->value_text == "host, 41 ms" && !jn.find(lb_start) && !jn.find(lb_game) && text_of(jn, 0, 2).find("The host starts it") != std::string::npos,
		      "Lobby: a player who joins sees who is where and which player they are; only the host can start");
		walk(jn, "Lobby (joined)");
		// N2.4: the connection report
		ls.connection = "moderate";
		lj.connection = "strict";
		lj.links = { { "Rich (Windows)", "41 ms, jitter 3, relayed" }, { "Dana (Linux)", "60 ms, jitter 5, via host" } };
		ls.links = { { "KingKong (Windows)", "41 ms, jitter 3, direct" }, { "Dana (Linux)", "30 ms, jitter 1, via KingKong" } };
		ls.mods = lj.mods = "Quarter length, Net RAM test";
		update_lobby(lb, ls);
		update_lobby(jn, lj);
		CHECK(text_of(lb, 0, 2).find("moderate") != std::string::npos && text_of(jn, 0, 2).find("strict") != std::string::npos && text_of(jn, 0, 2).find("jitter 3, relayed") != std::string::npos &&
		      text_of(jn, 0, 2).find("via host") != std::string::npos,
		      "Lobby: each side sees its connection type; ping, jitter and the path to everybody else (N2.4)");
		CHECK(text_of(lb, 0, 2).find("Lua mods: Quarter") != std::string::npos && text_of(jn, 0, 2).find("Lua mods (the host's): Quarter") != std::string::npos,
		      "Lobby: the host's Lua mods are listed for the host and for the players (roadmap 1.7)");
		{
			canvas c1(screen::kW, screen::kH), c2(screen::kW, screen::kH);
			lb.draw(c1, th, device::xbox, 0);
			jn.draw(c2, th, device::xbox, 0);
			write_png(out, "lobby_report_host.png", c1);
			write_png(out, "lobby_report_player.png", c2);
		}
		// N6: the chat
		{
			CHECK(text_of(lb, 0, 3).find("Nobody has said") != std::string::npos && lb.find(lb_say) && !lb.find(lb_say)->disabled, "Lobby: a chat panel with a line to type in");
			ls.chat = { "* Dana joined the lobby", "Dana: hello, are we playing T.E.?", "Rich: yes" };
			update_lobby(lb, ls);
			const int before = lb.tabs[0].panels[3].scroll;
			for (int k = 0; k < 12; k++) ls.chat.push_back("KingKong: line " + std::to_string(k));
			update_lobby(lb, ls);
			const panel &tk = lb.tabs[0].panels[3];
			const bool last = tk.scroll + lb.rows_visible(3) == int(tk.items.size()) && tk.items.back().label.find("11") != std::string::npos;
			lb.tabs[0].panels[3].scroll = 1;
			ls.chat.push_back("Dana: one more");
			update_lobby(lb, ls);
			CHECK(last && before >= 0 && lb.tabs[0].panels[3].scroll == 1, "Lobby chat: the newest line is in sight, and somebody who reads further up is left there");
			lb.tabs[0].panels[3].scroll = 999;
			ls.typing = true; ls.typed = "a line that is longer than the panel is wide, so its end shows";
			update_lobby(lb, ls);
			const std::string ln = lb.find(lb_say)->label;
			CHECK(ln.substr(0, 2) == "> " && ln.substr(ln.size() - 6) == "shows_" && text_w(ln, face::list) <= int(lb.panel_rect(4).w), "Lobby chat: while typing the end of the line shows");
			canvas c3(screen::kW, screen::kH);
			lb.draw(c3, th, device::keyboard, 0);
			write_png(out, "lobby_chat.png", c3);
			ls.typing = false;
			walk(lb, "Lobby (chat)");
			ls.chat_on = false;
			update_lobby(lb, ls);
			CHECK(lb.find(lb_say)->disabled, "Lobby chat: switched off, there is nothing to type in");

			// over the game
			const int W = 1280, H = 720;
			std::vector<uint8_t> px(size_t(W) * H * 4, 0);
			const chat::box b{ 160, 0, 960, 720 };
			std::vector<chat::line> said = { { "System", chat::kSystem, "Press 'T' to chat..." }, { "Dana", chat::kColors[0], "a long message that does not fit on one line of the picture and goes on under the name, as it does in Fightcade" }, { "Rich", chat::kColors[1], "gg" } };
			const int rows = chat::draw(px, W, H, b, said);
			int x0 = W, x1 = 0, y0 = H;
			bool name = false, white = false;
			for (int y = 0; y < H; y++)
				for (int x = 0; x < W; x++)
				{
					const uint8_t *d = &px[(size_t(y) * W + x) * 4];
					if (!d[3]) continue;
					x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y);
					const uint32_t c = uint32_t(d[0]) << 16 | uint32_t(d[1]) << 8 | d[2];
					name = name || c == chat::kColors[1]; white = white || c == 0xffffff;
				}
			CHECK(rows >= 4 && rows <= 6 && x0 >= 158 && x1 < 160 + 960 / 2 + 40 && y0 > H / 2 && name && white, "chat over the game: at the bottom left of the picture, names in their colour, text in white, at most half as wide");
			std::vector<chat::line> many(30, chat::line{ "Dana", chat::kColors[0], "again" });
			CHECK(chat::draw(px, W, H, b, many) == 8 && chat::draw(px, W, H, b, {}) == 0 && chat::draw(px, W, H, { 0, 0, 10, 10 }, many) == 0, "chat over the game: eight lines at most; nothing for nothing, or in a tiny window");

			keyboard ck;
			ck.open(layout::chat, "Say to everybody", "", 100);
			canvas c4(screen::kW, screen::kH);
			lb.draw(c4, th, device::xbox, 0);
			ck.draw(c4, th, device::xbox, 0);
			write_png(out, "keyboard_chat.png", c4);
			CHECK(ck.type('h') && ck.type('i') && ck.type(' ') && ck.type('(') && ck.type('\'') && !ck.type('\n') && ck.text == "hi ('" && ck.lower(), "keyboard: a message takes every printable character and starts with small letters");
		}

		// About and help
		about_state as;
		as.version = "2026.11.06"; as.build = "abc1234  2026-11-17"; as.data_dir = "C:/Users/someone/Games/NBAJamRecomp"; as.latest = "v2026.12.01"; as.latest_new = true;
		as.game = "NBA Hangtime"; as.profile = "Fight stick"; as.pad = "Xbox Wireless Controller";
		static const char *an[13] = { "Up", "Down", "Left", "Right", "Shoot", "Pass", "Turbo", "Start", "Coin", "Shove", "Turbo shot", "Shortcut 1", "Shortcut 2" };
		static const char *ak[9] = { "Up", "Down", "Left", "Right", "Z", "X", "C", "1", "5" };
		for (int i = 0; i < 13; i++) as.controls.push_back({ an[i], i < 9 ? ak[i] : "", i == 9 ? "x" : i > 10 ? "-" : "a" });
		as.controls.push_back({ "Dribble move", "", "y" });
		as.controls[11].action = "Shortcut 1 = pass";
		screen ab = make_about(as);
		walk(ab, "About and help");
		CHECK(ab.tabs.size() == 4 && text_of(ab, 0, 0).find("Version 2026.11.06") != std::string::npos && text_of(ab, 0, 0).find("v2026.12.01 (new: see News)") != std::string::npos &&
		      text_of(ab, 0, 0).find(as.data_dir) != std::string::npos && text_of(ab, 3, 0).find("ymfm") != std::string::npos && text_of(ab, 2, 0).find("Screenshot F12") != std::string::npos,
		      "About: the version, the latest release, where the files are, the program's keys and the credits");
		CHECK(text_of(ab, 1, 1).find("Shoot Z") != std::string::npos && text_of(ab, 1, 1).find("Shove") == std::string::npos && text_of(ab, 1, 2).find("Shove x") != std::string::npos && text_of(ab, 1, 2).find("Shortcut 1 = pass -") != std::string::npos &&
		      ab.tabs[1].panels[2].title == "Controller: Xbox Wireless Controller" && text_of(ab, 1, 0).find("Fight stick") != std::string::npos &&
		      [&] { screen c = ab; c.cur_tab = 1; return int(c.tabs[1].panels[2].items.size()) <= c.rows_visible(2) && int(c.tabs[1].panels[1].items.size()) <= c.rows_visible(1); }() &&
		      [&] { screen c = ab; c.cur_tab = 2; return int(c.tabs[2].panels[0].items.size()) <= c.rows_visible(0); }(),
		      "Help: the controls are listed from what is set now, keys and controller side by side, and fit without scrolling");
		as.controls[4].key = "Space"; as.controls[4].binding = "b, y"; as.player = 2; as.pad.clear();
		update_about(ab, as);
		CHECK(text_of(ab, 1, 1).find("Shoot Space") != std::string::npos && text_of(ab, 1, 2).find("Shoot b, y") != std::string::npos && ab.find(ab_player)->choice == 2 &&
		      ab.tabs[1].panels[2].title == "Controller: none", "Help: a changed key or binding, and another player, show at once");

		// News
		news_state ns;
		ns.ok = true; ns.is_new = true; ns.name = "NBA JAM Recomp 2026.12.01"; ns.date = "2026-12-01"; ns.version = "2026.11.06"; ns.page = "github.com/richvam/NBA-JAMs-Recomp/releases";
		ns.lines = { "ADDED", "- A Settings screen from the main menu, with picture shape, scaling, look, scanline strength and everything else that was only on a key before.", "- News.", "", "FIXED" };
		for (int i = 0; i < 30; i++) ns.lines.push_back("- Fix number " + std::to_string(i + 1) + ".");
		screen nw = make_news(ns);
		walk(nw, "News");
		const panel &np = nw.tabs[0].panels[0];
		int heads = 0, indented = 0;
		for (auto &i : np.items) { heads += i.k == kind::header; indented += i.label.rfind("  ", 0) == 0; }
		screen nd = nw;
		nd.handle(ev(act::page_down));
		CHECK(np.title == "NBA JAM Recomp 2026.12.01  2026-12-01" && np.items[0].label == "NEW VERSION - YOU HAVE 2026.11.06" && heads == 4 && indented >= 1 && text_of(nw, 0, 0).find("Fix number 30.") != std::string::npos &&
		      int(np.items.size()) > nw.rows_visible(0) && nd.tabs[0].panels[0].scroll > 0, "News: the notes with their headings, long entries wrapped, and it scrolls");
		news_state off; off.on = false;
		news_state none;
		CHECK(text_of(make_news(off), 0, 0).find("Settings") != std::string::npos && text_of(make_news(none), 0, 0).find("No news") != std::string::npos, "News: says when it is switched off, and when there is nothing to show");

		theme th2;
		as.pad = "Xbox Wireless Controller"; as.player = 0;
		screen ab2 = make_about(as), ab3 = make_about(as), ab4 = make_about(as);
		ab2.cur_tab = 1; ab2.fix_focus(); ab3.cur_tab = 2; ab3.fix_focus(); ab4.cur_tab = 3; ab4.fix_focus();
		os.typing = 0; os.available = true;
		screen shots[9] = { make_online(os), lb, jn, make_about(as), ab2, ab3, ab4, nw, nd };
		static const char *files[9] = { "online_1.png", "online_2_lobby_host.png", "online_3_lobby_join.png", "about_1.png", "about_2_controls.png", "about_3_keys.png", "about_4_credits.png", "news_1.png", "news_2_scrolled.png" };
		for (int i = 0; i < 9; i++)
		{
			canvas cv(screen::kW, screen::kH);
			shots[i].draw(cv, th2, i == 1 ? device::xbox : device::keyboard, 0);
			write_png(out, files[i], cv);
		}
	}

	// ---------------- U4: the on-screen keyboard and recent hosts ----------------
	{
		// press the key showing `label`, moving to it with directions only, as a controller does
		auto press_key = [&](keyboard &k, const std::string &label) -> keyboard::outcome
		{
			for (int guard = 0; guard < 200; guard++)
			{
				if (k.current().label == label) return k.handle(ev(act::confirm));
				// find it, then step towards it: rows first, then along the row
				int tr = -1, tc = -1;
				for (int r = 0; r < int(k.rows().size()); r++)
					for (int c = 0; c < int(k.rows()[size_t(r)].size()); c++)
						if (k.rows()[size_t(r)][size_t(c)].label == label) { tr = r; tc = c; }
				if (tr < 0) return keyboard::none;
				if (k.row() != tr) k.handle(ev(tr > k.row() ? act::down : act::up));
				else k.handle(ev(tc > k.col() ? act::right : act::left));
			}
			return keyboard::none;
		};
		auto type_all = [&](keyboard &k, const std::string &s)
		{
			bool ok = true;
			for (char c : s) ok = ok && press_key(k, c == ' ' ? "SP" : std::string(1, c)) == keyboard::typed;
			return ok;
		};

		// an IP address with directions and Confirm only
		keyboard ip;
		ip.open(layout::address, "The host's address", "", 60);
		bool typed = type_all(ip, "192.168.1.20");
		keyboard::outcome ok = press_key(ip, "OK");
		CHECK(typed && ok == keyboard::done && ip.text == "192.168.1.20", "keyboard: an IP address is typed with directions and Confirm alone, and OK takes it");
		keyboard::outcome del = ip.handle(ev(act::context));
		bool erased = ip.text == "192.168.1.2";
		CHECK(del == keyboard::typed && erased && ip.handle(ev(act::back)) == keyboard::cancelled && ip.handle(ev(act::tab_next)) == keyboard::done,
		      "keyboard: the context button deletes, Back cancels, the next-tab button is OK");
		CHECK(!ip.type('/') && !ip.type(' ') && ip.type('a') && ip.text == "192.168.1.2a", "keyboard: the address layout refuses what cannot be in an address; a physical keyboard can still type a name");

		// a profile name, with small letters through the shift key
		keyboard nm;
		nm.open(layout::text, "Name of the new profile", "Default copy", 24);
		for (int i = 0; i < 4; i++) nm.handle(ev(act::context));
		bool shift = press_key(nm, "SMALL") == keyboard::none && nm.lower();
		bool small = type_all(nm, "stick");
		press_key(nm, "CAPITALS");
		bool caps = type_all(nm, " 2");
		CHECK(shift && small && caps && press_key(nm, "OK") == keyboard::done && nm.text == "Default stick 2", "keyboard: a profile name with capitals, small letters, a space and a digit");
		nm.open(layout::text, "x", "", 4);
		for (char c : std::string("ABCDEF")) nm.type(c);
		CHECK(nm.text == "ABCD", "keyboard: no more characters than the field takes");

		// every key can be reached, and the cursor wraps at the edges
		for (layout l : { layout::text, layout::number, layout::address })
		{
			keyboard k;
			k.open(l, "t", "", 8);
			std::set<std::pair<int, int>> seen;
			std::vector<std::pair<int, int>> todo = { { 0, 0 } };
			std::vector<keyboard> states = { k };
			int total = 0;
			for (auto &r : k.rows()) total += int(r.size());
			while (!states.empty())
			{
				keyboard s = states.back();
				states.pop_back();
				if (!seen.insert({ s.row(), s.col() }).second) continue;
				for (act m : { act::up, act::down, act::left, act::right }) { keyboard n = s; n.handle(ev(m)); states.push_back(n); }
			}
			bool inside = true;
			for (auto &r : k.rows()) for (auto &key : r) inside = inside && key.r.x >= keyboard::box_x() && key.r.x + key.r.w <= keyboard::box_x() + keyboard::kW && key.r.y + key.r.h <= keyboard::kY + keyboard::kH - 14;
			keyboard w = k;
			w.handle(ev(act::left));
			CHECK(int(seen.size()) == total && inside && w.col() == int(w.rows()[0].size()) - 1,
			      std::string("keyboard (") + (l == layout::text ? "text" : l == layout::number ? "number" : "address") + "): all " + std::to_string(total) + " keys are reached with directions, all inside the box; Left at the edge wraps");
		}

		// the mouse presses a key directly
		keyboard ms;
		ms.open(layout::number, "port", "", 5);
		const keyboard::key &seven = ms.rows()[2][0];
		event click; click.ptr = event::click; click.x = seven.r.x + 3; click.y = seven.r.y + 3;
		CHECK(ms.handle(click) == keyboard::typed && ms.text == "7" && !ms.type('x'), "keyboard: a click presses a key; the number layout takes digits only");

		// recent hosts on the Online screen (U4.2)
		online_state os;
		os.game = "NBA JAM";
		os.recent = { "192.168.1.20", "my-friend.example" };
		screen on = make_online(os);
		const item *r0 = on.find(on_recent0), *r1 = on.find(on_recent0 + 1);
		on.cur_panel = 0;
		for (int i = 0; i < 9; i++) on.handle(ev(act::down));
		result rj = on.handle(ev(act::confirm));
		CHECK(r0 && r1 && r0->label == "192.168.1.20" && r1->label == "my-friend.example" && rj.what == result::activated && rj.id == on_recent0 + 1 && on.focus_ok(),
		      "Online: hosts joined before are listed, last first, and one is rejoined from the list with Confirm");

		theme th3;
		keyboard shots[3];
		shots[0].open(layout::address, "The host's address", "192.168.", 60);
		shots[1].open(layout::text, "Name of the new profile", "Fight stick copy", 24);
		shots[2].open(layout::number, "UDP port (1024 to 65535)", "78", 5);
		shots[1].handle(ev(act::down)); shots[1].handle(ev(act::right));
		static const char *files[3] = { "keyboard_1_address.png", "keyboard_2_text.png", "keyboard_3_number.png" };
		for (int i = 0; i < 3; i++)
		{
			canvas cv(screen::kW, screen::kH);
			on.draw(cv, th3, device::xbox, 0);
			shots[i].draw(cv, th3, i == 1 ? device::playstation : device::xbox, 0);
			write_png(out, files[i], cv);
		}
		canvas cv(screen::kW, screen::kH);
		on.draw(cv, th3, device::xbox, 0);
		write_png(out, "online_4_recent.png", cv);
	}

	// ---------------- U5: the pause menu ----------------
	{
		auto walk = [&](const screen &start, const std::string &name)
		{
			static const act moves[] = { act::up, act::down, act::left, act::right, act::tab_prev, act::tab_next, act::page_up, act::page_down };
			std::set<std::tuple<int, int, int>> seen;
			std::vector<screen> todo = { start };
			bool ok = true, back = true;
			while (!todo.empty())
			{
				screen s = todo.back();
				todo.pop_back();
				auto key = std::make_tuple(s.cur_tab, s.cur_panel, s.tabs[size_t(s.cur_tab)].panels[size_t(s.cur_panel)].focus);
				if (seen.count(key)) continue;
				seen.insert(key);
				ok = ok && s.focus_ok();
				{ screen b = s; back = back && b.handle(ev(act::back)).what == result::back; }
				for (act m : moves) { screen n = s; n.handle(ev(m)); todo.push_back(n); }
			}
			int missing = 0;
			auto want = all_usable(start);
			for (auto &w : want) missing += !seen.count(w);
			CHECK(missing == 0 && ok && back, name + ": all " + std::to_string(want.size()) + " usable items are reached with directions alone; focus is never lost; Back is always reported");
		};
		pause_state ps;
		ps.game = "NBA JAM Tournament Edition";
		screen pz = make_pause(ps);
		walk(pz, "Pause menu");
		CHECK(pz.focused()->id == ps_resume && pz.handle(ev(act::back)).what == result::back, "Pause menu: opens on Resume, and Back resumes");

		// U5.2: every key that works in a game today has an entry
		struct old_key { const char *key, *what; int id; };
		static const old_key keys[] = {
			{ "Esc", "back to the game list", ps_quit }, { "P", "pause", ps_resume }, { "F1", "help", ps_help }, { "F2", "TEST switch", ps_test },
			{ "F3", "reset", ps_reset }, { "F4", "picture look", ps_video }, { "F5", "scaling", ps_video }, { "F6", "scanline strength", ps_video },
			{ "F7", "picture shape", ps_video }, { "F8", "sides", ps_video }, { "F11", "fullscreen", ps_video }, { "F12", "screenshot", ps_shot },
			{ "- and +", "volume", ps_volume }, { "9", "service credit", ps_service }, { "5", "coin, player 1", ps_coin0 }, { "6", "coin, player 2", ps_coin0 + 1 },
			{ "7", "coin, player 3", ps_coin0 + 2 }, { "8", "coin, player 4", ps_coin0 + 3 },
		};
		int missing = 0;
		for (const old_key &k : keys)
		{
			const item *it = pz.find(k.id);
			if (!it || !it->focusable()) { missing++; printf("      no entry for %s (%s)\n", k.key, k.what); }
		}
		CHECK(missing == 0, "Pause menu: each of the " + std::to_string(sizeof(keys) / sizeof(keys[0])) + " keys a game takes today has an entry (U5.2 checklist)");

		// coins wait for the game; the TEST switch and the volume are reported as they change
		ps.coins[1] = 2; ps.service = 1; ps.test = true; ps.volume = 0.5f;
		update_pause(pz, ps);
		screen tz = pz;
		tz.cur_panel = 2; tz.fix_focus(); tz.handle(ev(act::down));
		result tr = tz.handle(ev(act::confirm));
		CHECK(pz.find(ps_coin0 + 1)->label == "Player 2 +2" && pz.find(ps_service)->value_text == "+1" && pz.find(ps_test)->on && pz.find(ps_volume)->value == 0.5f &&
		      tr.what == result::changed && tr.id == ps_test && !tz.find(ps_test)->on, "Pause menu: coins waiting are counted, the TEST switch is flipped and reported");

		// U5.3: online, nothing that changes the game for the others
		pause_state po = ps;
		po.online = true; po.coins[1] = 0;
		screen on = make_pause(po);
		walk(on, "Pause menu (online)");
		bool greyed = true;
		for (int id : { (int)ps_video, (int)ps_controls, (int)ps_help, ps_coin0 + 1, ps_coin0 + 2, ps_coin0 + 3 }) greyed = greyed && on.find(id)->disabled;
		bool open = true;
		for (int id : { (int)ps_resume, (int)ps_volume, (int)ps_shot, (int)ps_quit, (int)ps_coin0 }) open = open && !on.find(id)->disabled;
		CHECK(greyed && open && on.find(ps_quit)->label == "Leave the lobby" && !on.find(ps_reset) && !on.find(ps_test) && !on.find(ps_service) && !on.find(ps_lobby) && on.find(ps_coin0)->label == "You" && on.tabs[0].panels[0].title == "Online game: still running",
		      "Pause menu online: reset, TEST switch and service are not there, the full settings and the others' coins are greyed; resume, volume, screenshot, your coin and leave are not");
		{
			pause_state h = po;
			h.can_kick = true;
			h.people = { { 0, "Rich", "", true }, { 2, "KingKong", "41 ms", false }, { 4, "Dana", "30 ms", false } };
			screen hp = make_pause(h);
			walk(hp, "Pause menu (online, host)");
			pause_state w = po;
			w.watching = true; w.open_seats = 0b1010; w.people = h.people;
			screen wp = make_pause(w);
			CHECK(!hp.find(ps_photo) && make_pause(pause_state()).find(ps_photo), "Pause menu: photo mode offline only");
			pause_state q = po;
			q.chat = false;
			CHECK(hp.find(ps_say) && !make_pause(q).find(ps_say) && !make_pause(pause_state()).find(ps_say), "Pause menu online: something to say, unless the chat is off");
			CHECK(hp.find(ps_names) && !make_pause(pause_state()).find(ps_names), "Pause menu online: the players' names are switched there");
			CHECK(hp.find(ps_lobby) && hp.find(ps_person0 + 2) && hp.find(ps_person0 + 4) && !hp.find(ps_person0) && !hp.find(ps_seat0 + 1) && !wp.find(ps_person0 + 2) && !wp.find(ps_lobby) &&
			      wp.find(ps_seat0 + 1) && wp.find(ps_seat0 + 3) && !wp.find(ps_seat0), "Pause menu online: the host ends the game or removes somebody; who watches can take an open seat");
			canvas c1(screen::kW, screen::kH), c2(screen::kW, screen::kH);
			hp.draw(c1, th, device::xbox, 0);
			wp.draw(c2, th, device::xbox, 0);
			write_png(out, "pause_online_host.png", c1);
			write_png(out, "pause_online_watch.png", c2);
		}
		// N1.4: save states only when they are on, and never online
		{
			pause_state s0 = ps;
			screen off = make_pause(s0);
			pause_state s1 = ps;
			s1.states = true; s1.slot = 1; s1.slots[1] = "10:56";
			screen st1 = make_pause(s1);
			walk(st1, "Pause menu (save states on)");
			pause_state s2 = s1;
			s2.online = true;
			screen st2 = make_pause(s2);
			pause_state s3 = s1;
			s3.slot = 0;
			update_pause(st1, s3);
			CHECK(!off.find(ps_slot) && !off.find(ps_state_save) && !off.find(ps_state_load) && !st2.find(ps_slot) && !st2.find(ps_state_save) && !st2.find(ps_state_load),
			      "Pause menu: no save state items when save states are off (the default) or online");
			CHECK(st1.find(ps_slot) && st1.find(ps_state_save) && st1.find(ps_state_load) && st1.find(ps_state_load)->disabled && st1.find(ps_state_load)->value_text == "empty" &&
			      !st1.find(ps_state_save)->disabled, "Pause menu with save states on: Slot, Save and Load; Load is greyed on an empty slot");
			update_pause(st1, s1);
			CHECK(!st1.find(ps_state_load)->disabled && st1.find(ps_state_load)->value_text == "10:56" && st1.find(ps_slot)->choice == 1,
			      "Pause menu with save states on: a used slot can be loaded and says when it was saved");
			settings_state sd;
			CHECK(sd.save_states, "Save states are on by default");
		}

		// N5.4: the Replays screen and the menu over a replay
		{
			replays_state none;
			screen e = make_replays(none);
			walk(e, "Replays (none yet)");
			CHECK(e.focused() && e.focused()->id == rp_import && !e.find(rp_watch), "Replays: with none there is only Import");
			replays_state rs;
			for (int i = 0; i < 30; i++)
			{
				replays_state::row r;
				r.game = i % 2 ? "NBA JAM" : "NBA JAM Tournament Edition"; r.when = "24 Dec 2026 15:30"; r.when_short = "24 Dec 15:30"; r.length = "12:34"; r.version = "1.2.0";
				if (i == 1) r.why = "The ROMs of this game are missing.";
				if (i == 2) { r.imported = true; r.mods = { { "Fantasy draft", "", { "Rounds: 3" } }, { "Stats export", "missing here", {} } }; r.views = { { "hitboxes.lua", "Hitboxes", true }, { "show_info.lua", "On-screen info", false } }; r.players = "Online, 2 players"; }
				rs.rows.push_back(r);
			}
			screen l = make_replays(rs);
			walk(l, "Replays");
			result w = l.handle(ev(act::confirm));
			l.handle(ev(act::down));
			const int second = replays_index(l, 0);
			update_replays(l, rs, second);
			const bool off = l.find(rp_watch)->disabled && !l.find(rp_export)->disabled && l.find(rp_item0 + 1)->dim;
			l.handle(ev(act::down));
			update_replays(l, rs, replays_index(l, second));
			l.handle(ev(act::right));
			CHECK(w.what == result::activated && w.id == rp_item0 && second == 1 && off, "Replays: Confirm on one watches it; without its ROMs it can be exported and deleted, not watched");
			CHECK(l.cur_panel == 2 && replays_index(l, 2) == 2 && l.tabs[0].panels[2].title == "Imported replay" && !l.find(rp_watch)->disabled, "Replays: right of the list is the page of the replay last highlighted");
			for (int k = 0; k < 3; k++)
			{
				takeover_state ts;
				ts.when = takeover_state::when_t(k); ts.game = "NBA JAM"; ts.people = 5; ts.left = 12;
				screen to = make_takeover(ts);
				CHECK((to.find(to_start) != nullptr) == (k == 0) && (to.find(to_resume) != nullptr) == (k == 1) && (to.find(to_retry) != nullptr) == (k > 0) && (to.find(to_keep) != nullptr) == (k > 0) && to.find(to_back) &&
				      to.find(to_player)->choice == 0 && takeover_limits()[size_t(to.find(to_limit)->choice)] == 30 && takeover_counts()[size_t(to.find(to_count)->choice)] == 3, "Take over: the screen before, during and after");
				canvas tc(screen::kW, screen::kH);
				to.draw(tc, theme(), device::xbox, 0);
				if (!out.empty()) write_png(out, "takeover_" + std::to_string(k) + ".png", tc);
			}
			watch_state ws;
			ws.game = "NBA JAM"; ws.pos = 65; ws.length = 3725;
			screen m = make_watch(ws);
			walk(m, "Replay menu");
			m.handle(ev(act::down));
			const float was = m.find(wt_pos)->value;
			result sk = m.handle(ev(act::right));
			CHECK(m.find(wt_pos)->label == "1:05 / 1:02:05" && sk.what == result::changed && sk.id == wt_pos && m.find(wt_pos)->value > was, "Replay menu: the timeline moves with left and right and says the time");
			// the bar under a replay: every control on the picture, on every device, pressed where it is drawn
			{
				bool fits = true, all = true;
				const std::vector<int> want = { wb_line, wb_toggle, wb_back, wb_forward, wb_step_back, wb_step_forward, wb_slower, wb_faster, wb_take_over, wb_menu, wb_inputs, wb_style };
				canvas sheet(400, 5 * 60 + 60);
				int row = 0;
				int least = 400;                 // the room between controls at 4:3
				for (device d : { device::keyboard, device::xbox, device::playstation, device::nintendo, device::touch })
				{
					for (int wide : { 400, 536, 904 })
						for (bool paused : { false, true })
						{
							canvas p(wide, 254);
							watch_bar b;
							if (wide == 400) least = std::min(least, watch_bar_gap(d, wide, paused));
							b.at = 0.3; b.to = 0.35; b.pos = 3700; b.length = 7500; b.state = "PAUSED"; b.paused = paused;
							std::vector<bar_spot> sp = draw_watch_bar(p, b, d);
							for (int id : want) all = all && std::count_if(sp.begin(), sp.end(), [&](const bar_spot &s) { return s.id == id; }) == 1;
							all = all && (d == device::touch) == std::none_of(sp.begin(), sp.end(), [](const bar_spot &s) { return s.id == wb_hide; });
							for (size_t i = 0; i < sp.size(); i++)
							{
								const rectf &r = sp[i].r;
								fits = fits && r.x >= 0 && r.x + r.w <= float(wide) + 0.5f && r.y + r.h <= 254 && r.w >= 9 && r.h >= 9;
								for (size_t k = 0; k < i; k++) fits = fits && (sp[k].r.x + sp[k].r.w <= r.x + 0.01f || r.x + r.w <= sp[k].r.x + 0.01f || sp[k].r.y + sp[k].r.h <= r.y + 0.01f || r.y + r.h <= sp[k].r.y + 0.01f);
							}
							if (wide == 400 && !paused) for (int y = 0; y < 60; y++) for (int x = 0; x < 400; x++) sheet.px[size_t(row * 60 + y) * 400 + size_t(x)] = p.px[size_t(194 + y) * 400 + size_t(x)];
						}
					row++;
				}
				canvas p(400, 60);
				watch_bar b; b.controls = false; b.state = "x1";
				const std::vector<bar_spot> only = draw_watch_bar(p, b, device::xbox);
				for (int y = 0; y < 60; y++) for (int x = 0; x < 400; x++) sheet.px[size_t(300 + y) * 400 + size_t(x)] = p.px[size_t(y) * 400 + size_t(x)];
				CHECK(all, "Replay bar: the timeline and every control are there on every device");
				CHECK(least >= 5, "Replay bar: at 4:3 there is still room between the controls");
				CHECK(fits, "Replay bar: at 4:3 and wider, no control leaves the picture or covers another");
				CHECK(only.size() == 1 && only[0].id == wb_line, "Replay bar: with the controls hidden only the timeline is left");
				write_png(out, "replays_3_bar.png", sheet);
				// photo mode's bar (W7.2): the same checks, at the narrowest and wider
				{
					canvas ph(400, 48 * 5);
					bool there = true, inside = true;
					int room = 99, at = 0;
					for (device d : { device::keyboard, device::xbox, device::playstation, device::nintendo, device::touch })
					{
						for (int wide : { 400, 480, 640, 960 })
							for (bool score : { true, false })
							{
								canvas c(wide, 270);
								photo_bar b;
								b.moment = score ? "1:01:40.33" : "+600 frames"; b.look = "Curved CRT"; b.at = 0.4; b.now = 0.8;
								if (wide == 400) room = std::min(room, photo_bar_gap(d, wide));
								const std::vector<bar_spot> sp = draw_photo_bar(c, b, d);
								for (int id = pb_zoom_out; id <= pb_line; id++) there = there && std::count_if(sp.begin(), sp.end(), [&](const bar_spot &s) { return s.id == id; }) == 1;
								for (size_t i = 0; i < sp.size(); i++)
								{
									const rectf &r = sp[i].r;
									inside = inside && r.x >= 0 && r.x + r.w <= float(wide) + 0.5f && r.y >= 270 - kPhotoBarH && r.y + r.h <= 270 && r.w >= 9 && r.h >= 9;
									for (size_t k = 0; k < i; k++) inside = inside && (sp[k].r.x + sp[k].r.w <= r.x + 0.01f || r.x + r.w <= sp[k].r.x + 0.01f || sp[k].r.y + sp[k].r.h <= r.y + 0.01f || r.y + r.h <= sp[k].r.y + 0.01f);
								}
								if (wide == 400 && score) for (int y = 0; y < 44; y++) for (int x = 0; x < 400; x++) ph.px[size_t(at * 48 + y) * 400 + size_t(x)] = 0xff000000 | c.px[size_t(226 + y) * 400 + size_t(x)];
							}
						at++;
					}
					write_png(out, "photo_bar.png", ph);
					CHECK(there, "Photo bar: every control is there once on every device");
					CHECK(room >= 4, "Photo bar: at 400 pixels there is still room between the controls");
					CHECK(inside, "Photo bar: no control leaves the picture or covers another");
				}
				// the inputs: on their own side, clear of the middle and of the bar, on every width
				bool clear = true, sides = true;
				for (int wide : { 400, 536, 904 })
					for (int people = 1; people < 16; people++)
					{
						std::vector<input_list> ls;
						for (int s = 0; s < 4; s++)
						{
							if (!(people >> s & 1)) continue;
							input_list l;
							l.name = "P" + std::to_string(s + 1);
							l.right = s >= 2;
							for (int i = 0; i < kInputRows; i++) l.rows.push_back({ i * 17 + 1, i % 3 - 1, i / 3 % 3 - 1, i % 2 == 0, i % 3 == 0, i % 4 == 0 });
							ls.push_back(l);
						}
						canvas p(wide, 254);
						for (auto &c : p.px) c = 0xff406080;
						const canvas was = p;
						draw_inputs(p, ls, button_style(people % 3));
						bool l_on = false, r_on = false;
						for (int y = 0; y < 254; y++)
							for (int x = 0; x < wide; x++)
								if (p.px[size_t(y) * size_t(wide) + size_t(x)] != was.px[size_t(y) * size_t(wide) + size_t(x)])
								{
									if (y < 44 || y >= 254 - watch_bar_h(true) - 8 || (x >= 64 && x < wide - 64)) clear = false;
									(x < wide / 2 ? l_on : r_on) = true;
								}
						sides = sides && l_on == ((people & 3) != 0) && r_on == ((people & 12) != 0);
						if (wide == 400 && people == 13) { watch_bar wb; wb.state = "x1"; draw_watch_bar(p, wb, device::xbox); write_png(out, "replays_4_inputs.png", p); }
					}
				// the three ways to draw the buttons, on the bar and in the list
				canvas looks(400, 254 * 3);
				bool differ = true, room = true;
				std::vector<uint32_t> before;
				for (int st = 0; st < kButtonStyles; st++)
				{
					input_list l, far;
					l.name = "P1"; far.name = "P3"; far.right = true;
					for (int i = 0; i < 8; i++) l.rows.push_back({ 9, 0, 0, (i & 1) != 0, (i & 2) != 0, (i & 4) != 0 });
					far.rows = l.rows;
					far.names.of[0] = "y"; far.names.of[1] = "rightshoulder"; far.names.of[2] = "+righttrigger";
					canvas p(400, 254);
					for (auto &c : p.px) c = 0xff406080;
					draw_inputs(p, { l, far }, button_style(st));
					differ = differ && p.px != before;
					before = p.px;
					watch_bar wb;
					wb.state = "PAUSED"; wb.pos = 3700; wb.length = 7500; wb.style = button_style(st);
					for (device d : { device::keyboard, device::xbox, device::playstation, device::nintendo, device::touch })
						for (bool wide : { false, true })
						{
							wb.names = wide ? far.names : l.names;
							const auto sp = draw_watch_bar(p, wb, d);
							for (const bar_spot &a : sp)
							{
								if (a.id == wb_style && a.r.x < 8 + text_w("1:01:40 / 2:05:00", face::note)) room = false;
								for (const bar_spot &o : sp) if (&a != &o && a.r.y < o.r.y + o.r.h && o.r.y < a.r.y + a.r.h && a.r.x < o.r.x + o.r.w && o.r.x < a.r.x + a.r.w && a.id != wb_line && o.id != wb_line) room = false;
							}
						}
					for (int y = 216; y < 254; y++) for (int x = 0; x < 400; x++) p.px[size_t(y * 400 + x)] = 0xff406080;
					wb.names = l.names;
					draw_watch_bar(p, wb, st == 2 ? device::playstation : st == 1 ? device::xbox : device::keyboard);
					std::copy(p.px.begin(), p.px.end(), looks.px.begin() + 400 * 254 * st);
				}
				write_png(out, "replays_5_buttons.png", looks);
				CHECK(differ, "Replay inputs: letters, Xbox and PlayStation buttons each look their own way");
				CHECK(room, "Replay bar: the buttons' switch fits beside the time and the other controls on every device");
				CHECK(clear, "Replay inputs: under the names, above the bar and at the sides only, for one to four players");
				CHECK(sides, "Replay inputs: players 1 and 2 on the left, 3 and 4 on the right, nothing on a side with no person");
			}
			theme rt;
			canvas c1(screen::kW, screen::kH), c2(screen::kW, screen::kH);
			l.draw(c1, rt, device::xbox, 0); m.draw(c2, rt, device::keyboard, 0);
			write_png(out, "replays_1.png", c1); write_png(out, "replays_2_menu.png", c2);
		}

		on.ask("Leave the online game? It ends for you.", ps_quit);
		result no = on.handle(ev(act::back));
		on.ask("Leave the online game? It ends for you.", ps_quit);
		on.handle(ev(act::left));
		result yes = on.handle(ev(act::confirm));
		CHECK(no.what == result::no && yes.what == result::yes && yes.id == ps_quit, "Pause menu online: leaving asks first, and Back there means stay");

		// the shortcut can be changed and never set to nothing
		settings_state ss;
		ss.shaders = { "Sharp" }; ss.side_names = { "Black" };
		ss.pause_buttons = 1;
		screen st = make_settings(ss);
		settings_state back_st;
		read_settings(st, back_st);
		CHECK(st.find(st_pause) && st.find(st_pause)->choices == pause_button_names() && back_st.pause_buttons == 1 && pause_button_names().size() == 3 &&
		      std::find(pause_button_names().begin(), pause_button_names().end(), std::string("None")) == pause_button_names().end(),
		      "Settings: the pause menu's controller shortcut can be chosen, and there is no choice of none");

		theme th4;
		screen shots[2] = { make_pause(ps), on };
		static const char *files[2] = { "pause_1.png", "pause_2_online.png" };
		for (int i = 0; i < 2; i++)
		{
			canvas cv(screen::kW, screen::kH);
			shots[i].draw(cv, th4, device::xbox, 0);
			write_png(out, files[i], cv);
		}
	}

	// ---------------- U6: menu music and sounds, in Settings and the status line ----------------
	{
		settings_state a;
		a.shaders = { "Sharp" }; a.side_names = { "Black" };
		a.menu_music = false; a.menu_sounds = true; a.menu_volume = 0.3f;
		screen s = make_settings(a);
		settings_state b;
		read_settings(s, b);
		s.cur_tab = 1; s.fix_focus();
		bool reach = s.find(st_menu_music) && s.find(st_menu_sounds) && s.find(st_menu_volume);
		CHECK(reach && !b.menu_music && b.menu_sounds && std::fabs(b.menu_volume - 0.3f) < 1e-4f, "Settings: menu music, menu sounds and their volume round-trip");
		a.menu_music = true; a.menu_sounds = false; a.menu_volume = 0.9f;
		show_settings(s, a);
		read_settings(s, b);
		CHECK(b.menu_music && !b.menu_sounds && std::fabs(b.menu_volume - 0.9f) < 1e-4f, "Settings: a change from elsewhere shows in the widgets and reads back");
		a.tv_margins = true;
		show_settings(s, a);
		read_settings(s, b);
		CHECK(s.find(st_tv) && b.tv_margins, "Settings: the TV safe area switch round-trips (U7.2)");
		a.frame_log = true;
		show_settings(s, a);
		read_settings(s, b);
		CHECK(s.find(st_frame_log) && b.frame_log, "Settings: the frame time log switch round-trips (R7.6)");
		a.perf_hud = true;
		show_settings(s, a);
		read_settings(s, b);
		CHECK(s.find(st_perf_hud) && b.perf_hud, "Settings: the frame time display switch round-trips");
		CHECK(!settings_state().mod_messages, "Settings: mod messages are hidden by default");
		a.mod_messages = true;
		CHECK(settings_state().player_names == 2, "Settings: names are by each player by default");
		a.player_names = 1;
		show_settings(s, a);
		read_settings(s, b);
		CHECK(s.find(st_names) && b.player_names == 1, "Settings: Player names round-trips");
		CHECK(s.find(st_mod_messages) && b.mod_messages, "Settings: the mod messages switch round-trips");
		{
			online_state ns;
			// a short name stands still; a long one stands, goes by whole within its place, and is back where it was
			auto drawn = [&](const std::string &n, unsigned ms, names_at at = names_at::seats) { canvas c(400, 254); draw_names(c, { { 1, n, false }, { 0, "KINGKONGFRESH00", false }, { 2, "MICHAELJORDAN", false }, { 3, "WWWWWWWWWWWWWWWW", false } }, at, theme(), ms); return c.px; };
			auto one = [&](const std::string &n, unsigned ms) { canvas c(400, 254); draw_names(c, { { 1, n, false } }, names_at::seats, theme(), ms); return c; };
			CHECK(one("RICH", 0).px == one("RICH", 5000).px && one("KINGKONGFRESH00", 0).px == one("KINGKONGFRESH00", 1900).px && one("KINGKONGFRESH00", 0).px != one("KINGKONGFRESH00", 3000).px, "Names: a short name stands still, a long one starts to scroll after two seconds");
			const unsigned once = 2000 + unsigned(text_w("KINGKONGFRESH00", face::list) + 18) * 50;
			CHECK(one("KINGKONGFRESH00", 0).px == one("KINGKONGFRESH00", once).px, "Names: a long name comes back to where it started");
			bool inside = true, last = false;
			for (unsigned ms = 0; ms < once; ms += 50)
			{
				canvas c = one("KINGKONGFRESH00", ms), d = one("KINGKONGFRESH0X", ms);
				last = last || c.px != d.px;
				for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) if ((x < 126 - 37 || x > 126 + 37) && c.px[size_t(y) * c.w + x] != 0xff000000) inside = false;
			}
			CHECK(inside && last, "Names: a long name stays within its player's place, and its last letter comes by");
			CHECK(drawn("RICH", 0, names_at::top) != drawn("RICH", 4000, names_at::top), "Names: at the top centre long names scroll too");
			ns.nickname = "Rich";
			screen nn = make_online(ns);
			const item *ni = nn.find(on_name);
			CHECK(ni && ni->value_text == "Rich", "Online: the nickname shows on the Online screen");
		}

		// "Music on" at the right of the status line, only when it is set
		theme th5;
		canvas off(screen::kW, screen::kH), on(screen::kW, screen::kH);
		s.draw(off, th5, device::xbox, 0);
		th5.note = "Music on";
		s.draw(on, th5, device::xbox, 0);
		int diff_right = 0, diff_left = 0;
		for (int y = screen::kH - 30; y < screen::kH; y++)
			for (int x = 0; x < screen::kW; x++)
				if (on.px[size_t(y) * screen::kW + size_t(x)] != off.px[size_t(y) * screen::kW + size_t(x)]) (x > screen::kW / 2 ? diff_right : diff_left)++;
		CHECK(diff_right > 20 && diff_left == 0, "status line: \"Music on\" is drawn at the right when the music plays, and nothing else moves");
		write_png(out, "settings_sound_music_on.png", on);
		// with the mouse (or touch) the Back button is in that corner: "Music on" stays left of it
		{
			theme th6;
			canvas m_off(screen::kW, screen::kH), m_on(screen::kW, screen::kH);
			s.draw(m_off, th6, device::mouse, 0);
			th6.note = "Music on";
			s.draw(m_on, th6, device::mouse, 0);
			rectf bb = screen::back_button();
			int in_button = 0, changed = 0;
			for (int y = screen::kH - 30; y < screen::kH; y++)
				for (int x = 0; x < screen::kW; x++)
					if (m_on.px[size_t(y) * screen::kW + size_t(x)] != m_off.px[size_t(y) * screen::kW + size_t(x)])
					{
						changed++;
						if (bb.has(float(x), float(y))) in_button++;
					}
			CHECK(changed > 20 && in_button == 0, "status line: with the Back button shown, \"Music on\" is drawn beside it, not over it");
			write_png(out, "settings_sound_music_on_mouse.png", m_on);
		}
	}

	printf("\n%d checks, %d failed\n", g_run, g_fail);
	return g_fail ? 1 : 0;
}
