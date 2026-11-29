// paneltest - the second-screen panel (docs/DUALSCREEN.md, D2) without a screen: its size,
// tab taps, the touch queue, and the drawn picture.
// usage: paneltest [out_dir]   (writes panel.ppm there when given)
#include "panel.h"
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

static int g_run = 0, g_fail = 0;
#define CHECK(c, what) do { g_run++; if (c) printf("ok   %s\n", what); else { g_fail++; printf("FAIL %s\n", what); } } while (0)

static void tap(panel &p, long long id, float x, float y, float ux = -1, float uy = -1)
{
	p.touch({ panel_touch::down, id, x, y });
	p.touch({ panel_touch::up, id, ux < 0 ? x : ux, uy < 0 ? y : uy });
}

// the centre of a tab, as fractions of the panel
static void tab_centre(const panel &p, panel_page pg, float &fx, float &fy)
{
	int x, y, w, h;
	p.tab_rect(pg, x, y, w, h);
	fx = (x + w / 2.0f) / p.image().w;
	fy = (y + h / 2.0f) / p.image().h;
}

int main(int argc, char **argv)
{
	panel p;
	p.set_size(1240, 1080);   // the AYN Thor's bottom screen
	CHECK(p.image().h == 240 && p.image().w == 276, "the picture keeps 240 lines and the screen's shape");
	p.set_size(1080, 1240);
	CHECK(p.image().w == 209, "a portrait screen gets a narrower picture");
	p.set_size(1240, 1080);
	CHECK(p.draw(0), "the first draw makes a picture");
	CHECK(!p.draw(16), "nothing changed: no new picture");
	CHECK(p.page() == pp_game, "the Game page is first");

	float x, y;
	tab_centre(p, pp_online, x, y);
	tap(p, 1, x, y);
	CHECK(p.page() == pp_online, "a tap on a tab opens its page");
	CHECK(p.draw(32), "a tap redraws");
	tab_centre(p, pp_video, x, y);
	float x2, y2;
	tab_centre(p, pp_info, x2, y2);
	tap(p, 2, x, y, x2, y2);
	CHECK(p.page() == pp_online, "sliding off a tab before lifting chooses nothing");
	tap(p, 3, 0.5f, 0.3f);
	CHECK(p.page() == pp_online, "a tap above the tabs does not change the page");
	p.touch({ panel_touch::down, 4, x, y });
	p.touch({ panel_touch::up, 5, x, y });
	CHECK(p.page() == pp_online, "another finger lifting does not finish a tap");
	p.touch({ panel_touch::up, 4, x, y });
	CHECK(p.page() == pp_video, "the finger that pressed lifts: the tab is chosen");
	CHECK(p.taps() == 4, "every finger down is counted");

	// the queue: one thread writes, the main loop reads, in order and nothing lost
	panel_touch_queue q;
	const int n = 100000;
	std::thread w([&] { for (int i = 0; i < n;) if (q.push({ panel_touch::move, i, 0, 0 })) i++; else std::this_thread::yield(); });
	int got = 0;
	bool order = true;
	panel_touch t;
	while (got < n) if (q.pop(t)) { order = order && t.id == got; got++; }
	w.join();
	CHECK(order && got == n, "the touch queue keeps every touch, in order, across threads");
	int pushed = 0;
	while (q.push({})) pushed++;
	CHECK(pushed == 256, "a full queue refuses more");

	// D3: the Game and Video pages' buttons become actions
	auto press = [&](panel_action a) {
		int bx, by, bw, bh;
		p.draw(0);
		if (!p.button_rect(a, bx, by, bw, bh)) return false;
		tap(p, 9, (bx + bw / 2.0f) / p.image().w, (by + bh / 2.0f) / p.image().h);
		return true;
	};
	int bx, by, bw, bh;
	tab_centre(p, pp_game, x, y); tap(p, 1, x, y);
	CHECK(!p.button_rect(pa_pause, bx, by, bw, bh), "no game running: the Game page has no buttons");
	panel_state st;
	st.in_game = true; st.states = true; st.look = "CRT"; st.shape = "Original 4:3"; st.scaling = "Fit";
	p.set_state(st);
	p.take_actions();
	CHECK(press(pa_pause) && p.take_actions() == std::vector<panel_action>{ pa_pause }, "Pause menu sends its action");
	CHECK(press(pa_load) && p.take_actions().empty(), "Load does nothing while the slot is empty");
	st.slot_info[0] = "12:30"; p.set_state(st);
	CHECK(press(pa_load) && p.take_actions() == std::vector<panel_action>{ pa_load }, "Load works once the slot has a state");
	press(pa_quit);
	CHECK(p.take_actions().empty(), "the first tap on Quit only asks");
	press(pa_quit);
	CHECK(p.take_actions() == std::vector<panel_action>{ pa_quit }, "the second tap on Quit quits");
	press(pa_quit); press(pa_shot);
	press(pa_quit);
	CHECK(p.take_actions() == std::vector<panel_action>{ pa_shot }, "another button in between cancels the question");
	p.take_actions();
	st.online = true; st.states = false; p.set_state(st);
	CHECK(press(pa_reset) && p.take_actions().empty(), "online: Reset is off");
	CHECK(press(pa_save) && p.take_actions().empty(), "online: Save is off");
	tab_centre(p, pp_video, x, y); tap(p, 1, x, y);
	CHECK(press(pa_look) && press(pa_volume_up) && p.take_actions() == (std::vector<panel_action>{ pa_look, pa_volume_up }), "the Video page sends its actions");
	// D4: the Online page
	{
		panel q;
		q.set_size(1240, 1080);
		panel_state o;
		float ox, oy;
		q.tab_rect(pp_online, bx, by, bw, bh);
		ox = (bx + bw / 2.0f) / q.image().w; oy = (by + bh / 2.0f) / q.image().h;
		tap(q, 1, ox, oy);
		auto qpress = [&](panel_action a) {
			q.draw(0);
			if (!q.button_rect(a, bx, by, bw, bh)) return false;
			tap(q, 9, (bx + bw / 2.0f) / q.image().w, (by + bh / 2.0f) / q.image().h);
			return true;
		};
		q.set_state(o);
		CHECK(qpress(pa_online_menu) && q.take_actions().empty(), "Online menu is off away from the game list");
		o.at_menu = true; q.set_state(o);
		CHECK(qpress(pa_online_menu) && q.take_actions() == std::vector<panel_action>{ pa_online_menu }, "Online menu opens from the game list");
		o.net = 1; o.online_lines = { "Hosting as Pocket", "Code: 7KQ2-M9", "Player 2: 41 ms" }; q.set_state(o);
		CHECK(!q.button_rect(pa_online_menu, bx, by, bw, bh), "in a room: no Online menu button");
		qpress(pa_leave);
		CHECK(q.take_actions().empty(), "the first tap on Leave only asks");
		qpress(pa_leave);
		CHECK(q.take_actions() == std::vector<panel_action>{ pa_leave }, "the second tap leaves");
		o.net = 2; o.desync = true; o.online_lines.push_back("DESYNC: restart the online game"); q.set_state(o);
		q.draw(0);
		if (argc > 1)
		{
			std::string f = std::string(argv[1]) + "/panel_online.ppm";
			if (FILE *out = fopen(f.c_str(), "wb"))
			{
				const canvas &c = q.image();
				fprintf(out, "P6\n%d %d\n255\n", c.w, c.h);
				for (uint32_t v : c.px) { unsigned char b[3] = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v }; fwrite(b, 1, 3, out); }
				fclose(out);
			}
		}
	}
	// D5: the Info page draws what mods send, and changes the picture when they change
	{
		panel q;
		q.set_size(1240, 1080);
		q.tab_rect(pp_info, bx, by, bw, bh);
		tap(q, 1, (bx + bw / 2.0f) / q.image().w, (by + bh / 2.0f) / q.image().h);
		CHECK(q.page() == pp_info, "the Info tab opens the Info page");
		panel_state o;
		o.in_game = true;
		q.set_state(o);
		q.draw(0);
		std::vector<uint32_t> empty = q.image().px;
		o.info = { { "NBA JAM T.E.", "", 0xffffffff }, { "Score", "45 - 38", 0xffffffff }, { "Quarter", "3rd", 0xffffffff }, { "Clock", "1:24.6", 0xffffff40 } };
		q.set_state(o);
		CHECK(q.draw(16) && q.image().px != empty, "rows from a mod are drawn");
		CHECK(!q.draw(32), "the same rows again: nothing to draw");
		o.info[1].value = "47 - 38";
		q.set_state(o);
		CHECK(q.draw(48), "a changed row redraws");
		if (argc > 1)
		{
			std::string f = std::string(argv[1]) + "/panel_info.ppm";
			if (FILE *out = fopen(f.c_str(), "wb"))
			{
				const canvas &c = q.image();
				fprintf(out, "P6\n%d %d\n255\n", c.w, c.h);
				for (uint32_t v : c.px) { unsigned char b[3] = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v }; fwrite(b, 1, 3, out); }
				fclose(out);
			}
		}
	}
	// D5: the box score, as the game's halftime stats screen
	{
		panel q;
		q.set_size(1240, 1080);
		q.tab_rect(pp_info, bx, by, bw, bh);
		tap(q, 1, (bx + bw / 2.0f) / q.image().w, (by + bh / 2.0f) / q.image().h);
		panel_state o;
		o.in_game = true;
		panel_box &b = o.box;
		b.on = true; b.title = "2ND QTR  0:00.0"; b.score[0] = 26; b.score[1] = 13;
		const char *n[4] = { "PIPPEN", "RODMAN", "ANTHONY", "MAYBERRY" }, *w[4] = { "P1", "CPU", "CPU", "CPU" };
		for (int k = 0; k < 4; k++) { b.names[k] = n[k]; b.who[k] = w[k]; }
		b.rows = { { "FG'S", { "5/9", "8/14", "4/13", "2/14" } }, { "3 PTS", { "0/2", "0/1", "0/0", "1/7" } },
		           { "POINTS", { "10", "16", "8", "5" } }, { "DUNKS", { "0", "5", "1", "0" } },
		           { "ASSISTS", { "0", "0", "3", "3" } }, { "STEALS", { "0", "4", "7", "1" } },
		           { "BLOCKS", { "2", "8", "0", "2" } }, { "REBNDS", { "0/1", "2/4", "1/3", "1/3" } },
		           { "INJURED", { "3", "9", "5", "8" }, true }, { "TRNOVR", { "3", "6", "1", "2" }, true } };
		q.set_state(o);
		CHECK(q.draw(0), "the box score draws");
		// green under Rodman's 16 points: somewhere right of the middle of the blue panel
		bool green = false;
		const canvas &c = q.image();
		for (int yy = 60; yy < c.h - 40 && !green; yy++)
			for (int xx = c.w / 4; xx < c.w / 2; xx++)
			{
				uint32_t v = c.px[size_t(yy) * c.w + xx];
				if (((v >> 8) & 0xff) > 0xc0 && ((v >> 16) & 0xff) < 0x80 && (v & 0xff) < 0xa0) { green = true; break; }
			}
		CHECK(green, "the better teammate's number is green");
		bool red = false;
		for (int yy = 60; yy < c.h - 40 && !red; yy++)
			for (int xx = c.w / 4; xx < c.w / 2; xx++)
			{
				uint32_t v = c.px[size_t(yy) * c.w + xx];
				if (((v >> 16) & 0xff) > 0xe0 && ((v >> 8) & 0xff) < 0x70 && (v & 0xff) < 0x70) { red = true; break; }
			}
		CHECK(red, "ten rows fit, and the larger number of a low row (injuries, turnovers) is red");
		if (argc > 1)
		{
			std::string f = std::string(argv[1]) + "/panel_box.ppm";
			if (FILE *out = fopen(f.c_str(), "wb"))
			{
				fprintf(out, "P6\n%d %d\n255\n", c.w, c.h);
				for (uint32_t v : c.px) { unsigned char bb[3] = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v }; fwrite(bb, 1, 3, out); }
				fclose(out);
			}
		}
	}
	st.online = false; st.states = true; p.set_state(st);
	tab_centre(p, pp_game, x, y); tap(p, 1, x, y);
	p.set_status("In a game: NBA JAM T.E.");
	p.draw(48);
	if (argc > 1)
	{
		std::string f = std::string(argv[1]) + "/panel.ppm";
		if (FILE *o = fopen(f.c_str(), "wb"))
		{
			const canvas &c = p.image();
			fprintf(o, "P6\n%d %d\n255\n", c.w, c.h);
			for (uint32_t v : c.px) { unsigned char b[3] = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v }; fwrite(b, 1, 3, o); }
			fclose(o);
		}
	}
	printf("%d run, %d failed\n", g_run, g_fail);
	return g_fail ? 1 : 0;
}
