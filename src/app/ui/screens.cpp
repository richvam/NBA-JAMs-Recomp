// screens.cpp - see screens.h
#include "screens.h"
#include <algorithm>
#include <cmath>

namespace ui
{

// ---------------------------------------------------------------- game picker (U3.1)
static const int kNameRows = 5;          // rows kept free at the top of the side panel for the large name

screen make_picker(const picker_state &st)
{
	screen s;
	s.title = "NBA JAM RECOMP";
	s.prompts = { { act::context, "Online" } };
	tab t;
	t.name = "Games";
	panel games;
	games.title = "Choose a game";
	games.r = { 0.0f, 0.0f, 0.5f, 0.45f };
	for (size_t i = 0; i < st.games.size(); i++) games.items.push_back(button(pk_game0 + int(i), st.games[i].title));
	panel menu;
	menu.title = "Menu";
	menu.r = { 0.0f, 0.48f, 0.5f, 0.52f };
#ifdef __ANDROID__
	// R7.2: the system file picker brings ROMs in (files, or a whole folder)
	menu.items = { button(pk_online, "Online game"), button(pk_settings, "Settings"), button(pk_mods, "Lua mods"), button(pk_controls, "Controls"),
	               button(pk_news, "News"), button(pk_about, "About"), button(pk_romdir, "Add ROMs"), button(pk_romtree, "Add a ROM folder"),
	               button(pk_rescan, "Look for ROMs again"), button(pk_replays, "Replays"), button(pk_quit, "Quit") };
#else
	menu.items = { button(pk_online, "Online game"), button(pk_settings, "Settings"), button(pk_mods, "Lua mods"), button(pk_controls, "Controls"),
	               button(pk_news, "News"), button(pk_about, "About"), button(pk_romdir, "Open my ROM folder"), button(pk_rescan, "Look for ROMs again"), button(pk_replays, "Replays"), button(pk_quit, "Quit") };
#endif
	panel info;
	info.r = { 0.52f, 0.0f, 0.48f, 1.0f };
	t.panels = { games, menu, info };
	s.tabs = { t };
	s.fix_focus();
	update_picker(s, st, 0);
	return s;
}

int picker_game_index(const screen &s, int last)
{
	const item *f = s.focused();
	if (s.cur_panel == 0 && f && f->id >= pk_game0 && f->id < pk_online) return f->id - pk_game0;
	return last;
}

void update_picker(screen &s, const picker_state &st, int game)
{
	if (s.tabs.empty() || s.tabs[0].panels.size() < 3) return;
	for (size_t i = 0; i < st.games.size(); i++)
		if (item *it = s.find(pk_game0 + int(i)))
		{
			it->value_text = st.games[i].available ? "" : "No ROMs";
			it->dim = !st.games[i].available;
		}
	game = std::clamp(game, 0, std::max(0, int(st.games.size()) - 1));
	const bool have = !st.games.empty();
	bool any = false;
	for (auto &g : st.games) any = any || g.available;
	// the game is chosen in the lobby
	if (item *it = s.find(pk_online)) it->disabled = !any;
	if (item *it = s.find(pk_mods)) it->value_text = std::to_string(st.mods_on) + " of " + std::to_string(st.mods_total) + " on";
	if (item *it = s.find(pk_news)) it->value_text = !st.news_on ? "Off" : st.news_new ? "New version" : "";
	s.fix_focus();

	// the side panel: room for the large name, then what the game is and whether it can be played
	panel &info = s.tabs[0].panels[2];
	const int px = int(s.panel_rect(2).w) - 30;
	info.turn_to(game);
	info.items.clear();
	auto lines = [&](const std::string &text) { for (auto &l : wrap_px(text, px, face::list, 6)) info.items.push_back(label(l)); };
	for (int i = 0; i < kNameRows; i++) info.items.push_back(label(""));
	if (have)
	{
		const picker_game &g = st.games[size_t(game)];
		lines(g.revision);
		lines("Board: " + g.board);
		if (g.from_source) lines("Builds from the public source");
		if (!any)
		{
			// first run: nothing can be played yet
			info.items.push_back(header("NO GAMES FOUND"));
#ifdef __ANDROID__
			lines("Choose Add ROMs and pick your ROM sets (ZIP files), or Add a ROM folder. They are copied into:");
			lines(st.roms_dir);
			lines("A computer sees that folder over USB too. After copying there, choose Look for ROMs again.");
#else
			lines("Drag your ROM sets (ZIP files) onto this window, or put them in this folder:");
			lines(st.roms_dir);
			lines("Open my ROM folder opens it. After copying, choose Look for ROMs again.");
#endif
		}
		else if (g.available) info.items.push_back(header("READY TO PLAY"));
		else
		{
			info.items.push_back(header("CANNOT BE PLAYED YET"));
			lines(g.why);
		}
	}
	if (st.news_on && st.news_new) { info.items.push_back(header("NEW VERSION AVAILABLE")); lines(st.news_tag + ": see News"); }
	// the version on the last row
	const int rows = s.rows_visible(2);
	while (int(info.items.size()) < rows - 1) info.items.push_back(label(""));
	if (int(info.items.size()) < rows) info.items.push_back(label("Version " + st.version));
}

void draw_picker_name(canvas &cv, const screen &s, const theme &th, const picker_game &g, const rom_art::art_set *art)
{
	if (g.big.empty()) return;
	const rectf r = s.panel_rect(2);
	const int room_w = int(r.w) - 12, room_h = kNameRows * screen::kRow - 6;
	const int n = int(g.big.size());
	// the tallest font of the game whose lines all fit
	const rom_art::font *best = nullptr;
	if (art)
		for (const rom_art::font &f : art->fonts)
		{
			bool fits = n * (f.cap_h + 3) <= room_h + 3;
			for (auto &l : g.big) fits = fits && text_w(l, f) <= room_w;
			if (fits && (!best || f.cap_h > best->cap_h)) best = &f;
		}
	const int line_h = best ? best->cap_h : text_h(face::title);
	int y = int(r.y) + 4 + (room_h - (n * line_h + (n - 1) * 3)) / 2;
	for (auto &l : g.big)
	{
		if (best) draw_text(cv, int(r.x + r.w / 2) - text_w(l, *best) / 2, y, l, *best, g.available ? 0xffffffff : 0xff707070);
		else
		{
			std::string t = fit_px(l, room_w, face::title);
			ink k = g.available ? ink{ th.title_top, th.title_bottom, th.outline } : th.ink_for(th.text_off);
			draw_text(cv, int(r.x + r.w / 2) - text_w(t, face::title) / 2, y, t, face::title, k);
		}
		y += line_h + 3;
	}
}

// ---------------------------------------------------------------- settings (U3.2)
static void add_text(std::vector<item> &items, const std::string &text, int px, int most = 40);

screen make_settings(const settings_state &st)
{
	screen s;
	s.title = "SETTINGS";
	tab video;
	video.name = "Video";
	panel v;
	v.title = "Picture";
	v.r = { 0.1f, 0.0f, 0.8f, 0.62f };
	v.items = {
		picker(st_shape, "Shape", { "Original 4:3", "Widescreen", "Full court", "Stretch" }, st.shape),
		picker(st_max_wide, "Widest view", { "Window", "16:9", "21:9" }, st.max_wide),
		picker(st_full_height, "Full court height", { "True shape", "Stretched" }, st.full_height),
		picker(st_scaling, "Scaling", { "Integer", "Fit", "Smooth" }, st.scaling),
		picker(st_shader, "Look", st.shaders, st.shader),
		slider(st_scanlines, "Scanlines", st.scanlines, 0.2f, 1.0f, 0.2f),
		picker(st_sides, "Sides of a 4:3 picture", st.side_names, st.sides),
		picker(st_frame_rate, "Frame rate", { "Original (54.7)", "Match display", "Smooth" }, st.frame_rate),
		toggle(st_fullscreen, "Fullscreen", st.fullscreen),
		toggle(st_tv, "Menus inside a TV's safe area", st.tv_margins),
		toggle(st_frame_log, "Log frame times", st.frame_log),
		toggle(st_perf_hud, "Show frame times", st.perf_hud),
	};
	panel vk;
	vk.r = { 0.1f, 0.66f, 0.8f, 0.3f };
	vk.items = { label("Also on keys: F7 shape, F5 scaling,"), label("F4 look, F6 scanlines, F8 sides,"), label("F10 frame times, F11 fullscreen.") };
#ifdef __ANDROID__
	video.panels = { v };                     // no F keys on a phone (R7.1)
#else
	video.panels = { v, vk };
#endif

	tab court;
	court.name = "Court view";
	panel cz;
	cz.title = "How much of the court you see";
	cz.r = { 0.02f, 0.0f, 0.96f, 0.45f };
	for (size_t i = 0; i < st.courts.size(); i++) cz.items.push_back(slider(st_zoom0 + int(i), st.courts[i].game, float(st.courts[i].zoom), 0, 100, 10));
	panel cn;
	cn.r = { 0.02f, 0.49f, 0.48f, 0.47f };
	add_text(cn.items, "0 is the closest, 50 fills the window, 100 is the whole court. It uses the Widescreen shape. In a 4:3 window nothing is closer than 50."
#ifndef __ANDROID__
	         " In a game: [ closer, ] wider."
#endif
	         , int((screen::kW - 16) * 0.48f) - 16);
	panel cd;
	cd.title = "What you see";
	cd.r = { 0.52f, 0.49f, 0.46f, 0.47f };
	court.panels = { cz, cn, cd };

	tab sound;
	sound.name = "Sound";
	panel so;
	so.title = "Sound";
	so.r = { 0.1f, 0.0f, 0.8f, 0.62f };
	so.items = { slider(st_volume, "Volume", st.volume, 0.0f, 1.0f, 0.1f), label("Also on keys: - and +."),
	             header("IN THE MENUS"), toggle(st_menu_music, "Music", st.menu_music), toggle(st_menu_sounds, "Sounds", st.menu_sounds),
	             slider(st_menu_volume, "Menu volume", st.menu_volume, 0.0f, 1.0f, 0.1f),
	             label("Played by the highlighted game's"), label("own sound board, from its ROMs."), label("Without them the menus are silent.") };
	sound.panels = { so };

	tab game;
	game.name = "Game";
	panel g;
	g.title = "Cabinet switches";
	g.r = { 0.1f, 0.0f, 0.8f, 0.9f };
	g.items = {
		toggle(st_free_play, "Free play", st.free_play),
		toggle(st_players, "Four players", st.four_players),
		picker(st_country, "Country", { "USA", "French", "German" }, st.country),
		toggle(st_clips, "Video clips", st.video_clips),
		label("Used the next time a game starts."),
		header("VERSION"),
		picker(st_mht_version, "Maximum Hangtime", { "1.3", "1.03" }, st.mht_version),
		label("When both are in roms/. 1.03 (MAME"), label("nbamht.zip) has hot spots built in; 1.3"), label("is built from the source zip."),
		header("ONLINE"),
		picker(st_names, "Player names", names_choices(), st.player_names),
		label("Over online games and their replays."),
		picker(st_chat, "Chat", { "From everybody", "Only players", "Off" }, st.chat),
		toggle(st_chat_filter, "Chat word filter", st.chat_filter),
		label("T opens the chat in an online game."),
		header("LUA MODS"),
		toggle(st_mod_messages, "Show mod messages", st.mod_messages),
		label("At the bottom of the game, such as a"), label("scored alley-oop. Errors always show."),
	};
	game.panels = { g };

	tab prog;
	prog.name = "Program";
	panel p;
	p.title = "Program";
	p.r = { 0.1f, 0.0f, 0.8f, 0.9f };
	p.items = { toggle(st_news, "Check for new versions", st.news), label("Asks the Releases page once at start."), label("Nothing is downloaded or installed."),
	            header("PAUSE MENU IN A GAME"), picker(st_pause, "Hold on a controller", pause_button_names(), st.pause_buttons),
	            label("Start: one second (a quick press"), label("still joins). Others: half a second."), label("Esc and Guide open it too."),
	            toggle(st_save_states, "Save states", st.save_states), label("Save and Load, three slots per game."), label("Offline games only."),
	            picker(st_quick_pad, "Quick save on a controller", quick_pad_names(), st.quick_pad), label("Hold Back, then the stick click or"), label("right stick shown. F9 on the keyboard.") };
	prog.panels = { p };

	tab touch;
	touch.name = "Touch";
	panel tc;
	tc.title = "Touch controls in a game";
	tc.r = { 0.1f, 0.0f, 0.8f, 0.9f };
	tc.items = { picker(st_touch, "Touch controls", { "Automatic", "On", "Off" }, st.touch_mode),
	             label("Automatic: shown on a touch screen"), label("while no controller is connected."),
	             slider(st_touch_size, "Size", st.touch_size, 0.6f, 1.6f, 0.1f),
	             slider(st_touch_opacity, "Opacity", st.touch_opacity, 0.2f, 1.0f, 0.1f),
	             button(st_touch_arrange, "Arrange the controls"), label("Drag each one where your thumbs rest."),
	             button(st_touch_reset, "Put them back where they were") };
	touch.panels = { tc };

#ifdef __ANDROID__
	// D1: handhelds with two screens (docs/DUALSCREEN.md)
	tab screens;
	screens.name = "Screens";
	panel ds;
	ds.title = "Two screens";
	ds.r = { 0.1f, 0.0f, 0.8f, 0.9f };
	ds.items = { label(st.dual_status.empty() ? "One screen" : st.dual_status),
	             picker(st_dual_screen, "Game on", { "Larger screen", "This screen", "Other screen", "One screen only" }, st.dual_screen),
	             label("The other screen gets the panel."), label("A new screen for the game is used"), label("the next time the app starts.") };
	screens.panels = { ds };
	s.tabs = { video, court, sound, game, prog, touch, screens };
#else
	s.tabs = { video, court, sound, game, prog, touch };
#endif
	s.fix_focus();
	return s;
}

void show_settings(screen &s, const settings_state &st)
{
	auto pick = [&](int id, int v) { if (item *i = s.find(id)) i->choice = std::clamp(v, 0, std::max(0, int(i->choices.size()) - 1)); };
	auto tog = [&](int id, bool v) { if (item *i = s.find(id)) i->on = v; };
	auto sli = [&](int id, float v) { if (item *i = s.find(id)) i->value = std::clamp(v, i->min, i->max); };
	if (item *i = s.find(st_sides)) i->choices = st.side_names;
	pick(st_shape, st.shape); pick(st_max_wide, st.max_wide); pick(st_full_height, st.full_height); pick(st_scaling, st.scaling); pick(st_shader, st.shader); pick(st_sides, st.sides); pick(st_country, st.country); pick(st_chat, st.chat); pick(st_quick_pad, st.quick_pad); pick(st_pause, st.pause_buttons); pick(st_frame_rate, st.frame_rate); pick(st_mht_version, st.mht_version); pick(st_names, st.player_names);
	tog(st_fullscreen, st.fullscreen); tog(st_tv, st.tv_margins); tog(st_frame_log, st.frame_log); tog(st_perf_hud, st.perf_hud); tog(st_mod_messages, st.mod_messages); tog(st_chat_filter, st.chat_filter); tog(st_free_play, st.free_play); tog(st_players, st.four_players); tog(st_clips, st.video_clips); tog(st_news, st.news); tog(st_save_states, st.save_states);
	sli(st_scanlines, st.scanlines); sli(st_volume, st.volume); sli(st_menu_volume, st.menu_volume);
	for (size_t i = 0; i < st.courts.size(); i++) sli(st_zoom0 + int(i), float(st.courts[i].zoom));
	tog(st_menu_music, st.menu_music); tog(st_menu_sounds, st.menu_sounds);
	pick(st_touch, st.touch_mode); sli(st_touch_size, st.touch_size); sli(st_touch_opacity, st.touch_opacity);
	pick(st_dual_screen, st.dual_screen);
}

void read_settings(const screen &s, settings_state &st)
{
	screen &m = const_cast<screen &>(s);
	auto pick = [&](int id, int &v) { if (const item *i = m.find(id)) v = i->choice; };
	auto tog = [&](int id, bool &v) { if (const item *i = m.find(id)) v = i->on; };
	auto sli = [&](int id, float &v) { if (const item *i = m.find(id)) v = std::round(i->value * 10.0f) / 10.0f; };
	pick(st_shape, st.shape); pick(st_max_wide, st.max_wide); pick(st_full_height, st.full_height); pick(st_scaling, st.scaling); pick(st_shader, st.shader); pick(st_sides, st.sides); pick(st_country, st.country); pick(st_chat, st.chat); pick(st_quick_pad, st.quick_pad); pick(st_pause, st.pause_buttons); pick(st_frame_rate, st.frame_rate); pick(st_mht_version, st.mht_version); pick(st_names, st.player_names);
	tog(st_fullscreen, st.fullscreen); tog(st_tv, st.tv_margins); tog(st_frame_log, st.frame_log); tog(st_perf_hud, st.perf_hud); tog(st_mod_messages, st.mod_messages); tog(st_chat_filter, st.chat_filter); tog(st_free_play, st.free_play); tog(st_players, st.four_players); tog(st_clips, st.video_clips); tog(st_news, st.news); tog(st_save_states, st.save_states);
	sli(st_scanlines, st.scanlines); sli(st_volume, st.volume); sli(st_menu_volume, st.menu_volume);
	for (size_t i = 0; i < st.courts.size(); i++) if (const item *z = m.find(st_zoom0 + int(i))) st.courts[i].zoom = int(std::lround(z->value));
	tog(st_menu_music, st.menu_music); tog(st_menu_sounds, st.menu_sounds);
	pick(st_touch, st.touch_mode); sli(st_touch_size, st.touch_size); sli(st_touch_opacity, st.touch_opacity);
	pick(st_dual_screen, st.dual_screen);
}

int settings_court(const screen &s)
{
	const item *f = s.focused();
	const int game = f ? f->id - st_zoom0 : -1;
	return s.cur_tab == 1 && game >= 0 && game < int(s.tabs[1].panels[0].items.size()) ? game : -1;
}

void draw_court_view(canvas &cv, const screen &s, const theme &th, int columns, int lines, int full)
{
	const rectf r = s.panel_rect(2);
	const int w = int(r.w) - 16, h = w * 254 * 6 / (full * 5);          // the game's pixels are taller than wide (4:3 from 400 x 254)
	const int x = int(r.x) + 8, y = int(r.y) + 14 + std::max(0, (int(r.h) - 14 - h) / 2);
	const int floor = y + h * 45 / 100, bottom = y + h, mid = x + w / 2;
	auto px = [&](int a, int b, uint32_t c) { if (a >= x && a < x + w && b >= y && b < bottom) cv.fill(a, b, 1, 1, c); };
	// the stands, and the floor with its lines, wider towards the front as the games draw it
	cv.fill(x, y, w, floor - y, 0xff30304a);
	cv.fill(x, floor, w, bottom - floor, 0xffb8783c);
	const uint32_t paint = 0xfff0e0c0;
	for (int b = floor + 2; b < bottom - 2; b++)
	{
		const int half = w * 42 / 100 + (b - floor) * w * 5 / 100 / std::max(1, bottom - floor);
		px(mid - half, b, paint); px(mid + half, b, paint); px(mid, b, paint);
		if (b == floor + 2 || b == bottom - 3) for (int a = mid - half; a <= mid + half; a++) px(a, b, paint);
	}
	for (int a = 0; a < 360; a += 4) px(mid + int(std::lround(std::cos(a * 0.0174533) * w * 0.05)), (floor + bottom) / 2 + int(std::lround(std::sin(a * 0.0174533) * h * 0.13)), paint);
	for (int side : { -1, 1 }) { const int a = mid + side * w * 40 / 100; cv.fill(a, floor - h / 4, 2, h / 4 + 3, 0xffe8e8f0); cv.fill(a - (side > 0 ? 5 : -2), floor - h / 5, 5, 2, 0xffff7030); }
	// what is outside the view is dark
	const int vw = std::min(w, int(std::lround(double(w) * columns / full))), vh = int(std::lround(double(h) * lines / 254)), vx = mid - vw / 2, vy = bottom - vh;
	cv.blend(x, y, w, vy - y, 0xff000000, 170);
	cv.blend(x, vy, vx - x, vh, 0xff000000, 170);
	cv.blend(vx + vw, vy, x + w - vx - vw, vh, 0xff000000, 170);
	const uint32_t edge = th.title_top | 0xff000000u;
	cv.fill(vx, vy, vw, 1, edge); cv.fill(vx, bottom - 1, vw, 1, edge); cv.fill(vx, vy, 1, vh, edge); cv.fill(vx + vw - 1, vy, 1, vh, edge);
}

const std::vector<std::string> &quick_pad_names()
{
	static const std::vector<std::string> n = { "Off", "Back + L3 save, R3 load", "Back + right stick left / right" };
	return n;
}

const std::vector<std::string> &pause_button_names()
{
	static const std::vector<std::string> n = { "Start (1 second)", "Start + Back", "L3 + R3" };
	return n;
}

// ---------------------------------------------------------------- Lua mods (U3.4)
screen make_mods(const mods_state &st)
{
	screen s;
	s.title = "LUA MODS";
	s.prompts = { { act::context, "On/off" } };
	tab t;
	t.name = "Scripts";
	panel list;
	list.title = "Scripts";
	list.r = { 0.0f, 0.0f, 0.4f, 1.0f };
	for (size_t i = 0; i < st.mods.size(); i++) list.items.push_back(button(md_mod0 + int(i), st.mods[i].name));
	if (st.mods.empty()) list.items.push_back(label("No scripts found"));
	panel page;
	page.r = { 0.42f, 0.0f, 0.58f, 1.0f };
	t.panels = { list, page };
	s.tabs = { t };
	s.fix_focus();
	update_mods(s, st, 0);
	return s;
}

int mods_index(const screen &s, int last)
{
	const item *f = s.focused();
	if (s.cur_panel == 0 && f && f->id >= md_mod0 && f->id < md_enabled) return f->id - md_mod0;
	return last;
}

void update_mods(screen &s, const mods_state &st, int mod)
{
	if (s.tabs.empty() || s.tabs[0].panels.size() < 2) return;
	for (size_t i = 0; i < st.mods.size(); i++)
		if (item *it = s.find(md_mod0 + int(i)))
		{
			const mod_view &m = st.mods[i];
			it->value_text = !m.error.empty() ? "Error" : m.enabled ? "On" : "Off";
			it->dim = !m.enabled || !m.error.empty();
		}
	panel &page = s.tabs[0].panels[1];
	const int px = int(s.panel_rect(1).w) - 30;
	std::vector<item> items;
	auto lines = [&](const std::string &text, int most) { for (auto &l : wrap_px(text, px, face::list, most)) items.push_back(label(l)); };
	if (st.mods.empty())
	{
		lines("Put .lua scripts in this folder:", 2);
		lines(st.folder, 4);
		lines("They are listed here the next time this screen opens.", 3);
	}
	else
	{
		const mod_view &m = st.mods[size_t(std::clamp(mod, 0, int(st.mods.size()) - 1))];
		page.title = m.name;
		page.turn_to(std::clamp(mod, 0, int(st.mods.size()) - 1));
		if (!m.error.empty())
		{
			items.push_back(header("THIS SCRIPT HAS AN ERROR"));
			lines(m.error, 8);
		}
		else
		{
			lines(m.description, 5);
			items.push_back(toggle(md_enabled, "Mod enabled", m.enabled));
			items.push_back(picker(md_apply, "Apply to", { "All games", "Selected games" }, m.all_games ? 0 : 1));
			if (st.in_game) lines("On or off and the games apply next game.", 2);
			std::string group = "\x01";
			for (size_t i = 0; i < m.options.size() && i < 50; i++)
			{
				const mod_view::option &o = m.options[i];
				if (o.group != group) { group = o.group; items.push_back(header(group.empty() ? "OPTIONS" : group)); }
				if (o.kind == 2)
				{
					items.push_back(label(o.label + (o.greyed ? " (off: another option is set)" : "") + (st.in_game && !o.live ? " (next game)" : "")));
					for (int p = 0; p < 4; p++)
					{
						item t = toggle(md_ply0 + 4 * int(i) + p, "   Player " + std::to_string(p + 1), (o.value >> p) & 1);
						t.disabled = o.greyed;
						items.push_back(t);
					}
					continue;
				}
				item it = o.kind == 1 ? toggle(md_opt0 + int(i), o.label, o.value != 0) : picker(md_opt0 + int(i), o.label, o.values, o.value);
				it.disabled = o.greyed;
				items.push_back(it);
				if (st.in_game && !o.live) items.push_back(label("   applies next game"));
			}
			items.push_back(header("GAMES"));
			for (size_t i = 0; i < m.games.size(); i++)
			{
				item g = toggle(md_game0 + int(i), m.games[i].supported ? m.games[i].title : m.games[i].title + " (not supported)", m.games[i].on);
				g.disabled = !m.games[i].supported;
				items.push_back(g);
			}
		}
	}
	if (st.mods.empty()) page.title.clear();
	page.items = items;
	if (page.focus >= int(page.items.size())) page.focus = 0;
	s.fix_focus();
}

bool mods_open_page(screen &s)
{
	if (s.tabs.empty() || s.tabs[0].panels.size() < 2 || s.cur_panel != 0) return false;
	panel &page = s.tabs[0].panels[1];
	for (size_t i = 0; i < page.items.size(); i++)
		if (page.items[i].focusable()) { s.cur_panel = 1; page.focus = int(i); page.scroll = 0; return true; }
	return false;
}

// ---------------------------------------------------------------- Controls (U3.3)
screen make_controls(const controls_state &st)
{
	screen s;
	s.title = "CONTROLS";
	s.prompts = { { act::context, "Clear" } };
	tab t;
	t.name = "Controller";
	panel who;
	who.title = "Who";
	who.r = { 0.0f, 0.0f, 1.0f, 0.23f };
	who.items = { picker(ct_game, "Game", st.games, st.game), picker(ct_player, "Controller", { "Controller 1", "Controller 2", "Controller 3", "Controller 4" }, st.player),
	              picker(ct_profile, "Profile", st.profiles, st.profile) };
	panel acts;
	acts.r = { 0.0f, 0.25f, 0.52f, 0.75f };
	for (size_t i = 0; i < st.actions.size(); i++)
	{
		// the last one, the dribble move, right under the turbo it is made of
		const item b = button(ct_act0 + int(i), st.actions[i].name);
		if (i == 13) acts.items.insert(acts.items.begin() + 7, b); else acts.items.push_back(b);
	}
	panel prof;
	prof.title = "This controller";
	prof.r = { 0.54f, 0.25f, 0.46f, 0.75f };
	prof.items = {
		picker(ct_slot, "Plays as", { "Player 1", "Player 2", "Player 3", "Player 4" }, st.plays_as), header("PROFILE"),
		picker(ct_short0, "Shortcut 1", st.shortcut_sets, st.shortcut[0]), picker(ct_short0 + 1, "Shortcut 2", st.shortcut_sets, st.shortcut[1]),
		slider(ct_dead, "Dead zone", float(st.deadzone), 5, 95, 5),
		button(ct_new, "New profile (a copy)"), button(ct_reset, "Reset to defaults"), button(ct_delete, "Delete profile"),
		button(ct_export, "Export profile"), button(ct_export_setup, "Export setup"), button(ct_import, "Import"),
		label("* held now"),
	};
	t.panels = { who, acts, prof };
	s.tabs = { t };
	s.fix_focus();
	update_controls(s, st);
	return s;
}

void update_controls(screen &s, const controls_state &st)
{
	if (s.tabs.empty() || s.tabs[0].panels.size() < 3) return;
	auto pick = [&](int id, const std::vector<std::string> &choices, int v)
	{
		if (item *i = s.find(id)) { i->choices = choices; i->choice = std::clamp(v, 0, std::max(0, int(choices.size()) - 1)); }
	};
	pick(ct_game, st.games, st.game);
	if (item *i = s.find(ct_player)) i->choice = std::clamp(st.player, 0, 3);
	if (item *i = s.find(ct_slot)) { i->choice = std::clamp(st.plays_as, 0, 3); i->disabled = !st.has_pad; }
	pick(ct_profile, st.profiles, st.profile);
	pick(ct_short0, st.shortcut_sets, st.shortcut[0]);
	pick(ct_short0 + 1, st.shortcut_sets, st.shortcut[1]);
	if (item *i = s.find(ct_dead)) i->value = float(std::clamp(st.deadzone, 5, 95));
	// whose buttons: the player's controller, in the panel's title
	s.tabs[0].panels[1].title = st.pad.empty() ? "Buttons (no controller)" : "Buttons: " + st.pad;
	for (size_t a = 0; a < st.actions.size(); a++)
		if (item *i = s.find(ct_act0 + int(a)))
		{
			if (st.capturing == int(a)) i->value_text = "Press it... " + std::to_string(st.seconds);
			else i->value_text = (st.actions[a].held ? "* " : "") + (st.actions[a].key.empty() ? "" : st.actions[a].key + " | ") + st.actions[a].binding;
		}
	if (item *i = s.find(ct_new)) i->label = st.naming ? "Name: " + st.name + "_" : "New profile (a copy)";
	if (item *i = s.find(ct_export_setup)) i->label = st.game > 0 ? "Export this game's setup" : "Export all-games setup";
}

// ---------------------------------------------------------------- shared by the screens below
// text wrapped to a panel's width, one label a line
static void add_text(std::vector<item> &items, const std::string &text, int px, int most)
{
	for (auto &l : wrap_px(text, px, face::list, most)) items.push_back(label(l));
}

// a line that is not selected: a name at the left and what it is at the right
static item row(const std::string &name, const std::string &value)
{
	item i = label(name);
	i.value_text = value;
	return i;
}

static std::string joined(const std::vector<std::string> &v, const char *none)
{
	std::string all;
	for (auto &s : v) all += (all.empty() ? "" : ", ") + s;
	return all.empty() ? none : all;
}

// ---------------------------------------------------------------- Online (U3.5)
screen make_online(const online_state &st)
{
	screen s;
	s.title = "ONLINE GAME";
	tab t;
	t.name = "Play online";
	panel play;
	play.r = { 0.0f, 0.0f, 0.5f, 1.0f };
	play.items = { button(on_host, "Create a lobby"), button(on_join, "Join a lobby"), header("CONNECTION"), button(on_address, "Address or code"),
	               button(on_port, "UDP port"), slider(on_delay, "Delay", float(st.delay), 1, 10, 1),
	               toggle(on_upnp, "Open the port (UPnP, PCP)", st.upnp), toggle(on_stun, "Find my code (STUN)", st.stun), button(on_name, "Nickname") };
	panel help;
	help.title = "How it works";
	help.r = { 0.52f, 0.0f, 0.48f, 1.0f };
	t.panels = { play, help };
	s.tabs = { t };
	s.fix_focus();
	update_online(s, st);
	return s;
}

void update_online(screen &s, const online_state &st)
{
	if (s.tabs.empty() || s.tabs[0].panels.size() < 2) return;
	s.tabs[0].panels[0].title = "Play online";
	if (item *i = s.find(on_host)) { i->value_text = st.available ? "" : "No ROMs"; i->dim = !st.available; }
	if (item *i = s.find(on_join)) i->value_text = st.address.empty() ? "no address yet" : "";
	if (item *i = s.find(on_address)) i->value_text = st.typing == 1 ? st.typed + "_" : st.address.empty() ? "not set" : st.address;
	if (item *i = s.find(on_name)) i->value_text = st.typing == 3 ? st.typed + "_" : st.nickname.empty() ? "not set" : st.nickname;
	if (item *i = s.find(on_port)) i->value_text = st.typing == 2 ? st.typed + "_" : std::to_string(st.port);
	if (item *i = s.find(on_delay)) i->value = float(std::clamp(st.delay, 1, 10));
	if (item *i = s.find(on_upnp)) i->on = st.upnp;
	if (item *i = s.find(on_stun)) i->on = st.stun;
	panel &help = s.tabs[0].panels[1];
	const int px = int(s.panel_rect(1).w) - 30;
	std::vector<item> items;
	add_text(items, "One creates a lobby, the others join it with its code. There you choose who is which player, and the host picks the games, one after the other. Everybody needs the same ROMs and the same version.", px);
	items.push_back(header("THE HOST"));
	add_text(items, "Tells the others a code. The router's port is opened by UPnP, PCP or NAT-PMP when it allows it; if not, the host lets each player in by the player's own code. With IPv6 the code is longer and needs no router. A player who still cannot connect can go through a player already in, with the longer code the lobby shows.", px);
	items.push_back(header("JOINING"));
	add_text(items, "Type the host's code (or address). If no answer comes, send the host your code.", px);
	items.push_back(header("STUN"));
	add_text(items, "Finding a code asks " + (st.stun_server.empty() ? std::string("a STUN server") : st.stun_server) + ", which sees your IP address. Off: only addresses, as before.", px);
	items.push_back(header("INPUT DELAY"));
	add_text(items, "3 or 4 on a LAN, 5 to 7 over the internet. The host decides.", px);
	help.items = items;
	// under the connection: this computer's own address, for the host to tell the others
	panel &play = s.tabs[0].panels[0];
	play.items.resize(9);
	if (!st.recent.empty())
	{
		play.items.push_back(header("JOIN AGAIN"));
		for (size_t i = 0; i < st.recent.size(); i++) play.items.push_back(button(on_recent0 + int(i), st.recent[i]));
	}
	play.items.push_back(header("YOUR LOCAL ADDRESS"));
	add_text(play.items, joined(st.local_ips, "not known"), int(s.panel_rect(0).w) - 30, 4);
	s.fix_focus();
}

screen make_lobby(const lobby_state &st)
{
	screen s;
	s.title = "LOBBY";
	tab t;
	t.name = st.host ? "Hosting" : "Joining";
	panel who, acts, info;
	who.r = { 0.0f, 0.0f, 0.53f, 0.55f };
	acts.r = { 0.0f, 0.57f, 0.53f, 0.43f };
	info.r = { 0.55f, 0.0f, 0.45f, 0.5f };
	panel talk, say;
	talk.title = "Chat";
	talk.r = { 0.55f, 0.52f, 0.45f, 0.38f };
	say.r = { 0.55f, 0.91f, 0.45f, 0.09f };
	t.panels = { who, acts, info, talk, say };
	s.tabs = { t };
	s.cur_panel = 1;
	update_lobby(s, st);
	if (st.host) for (size_t i = 0; i < s.tabs[0].panels[1].items.size(); i++) if (s.tabs[0].panels[1].items[i].id == lb_start) s.tabs[0].panels[1].focus = int(i);
	s.fix_focus();
	return s;
}

void update_lobby(screen &s, const lobby_state &st)
{
	if (s.tabs.empty() || s.tabs[0].panels.size() < 3) return;
	panel &who = s.tabs[0].panels[0], &acts = s.tabs[0].panels[1], &info = s.tabs[0].panels[2];
	const int px = int(s.panel_rect(2).w) - 30, wpx = int(s.panel_rect(0).w) - 30;
	std::vector<item> w, a, i;
	// the selection stays on the same thing when lines come and go
	auto keep = [](panel &p, std::vector<item> &now)
	{
		const int id = p.focus >= 0 && p.focus < int(p.items.size()) ? p.items[size_t(p.focus)].id : 0;
		p.items = std::move(now);
		for (size_t k = 0; id && k < p.items.size(); k++) if (p.items[k].id == id) p.focus = int(k);
	};
	const int next = st.game >= 0 && st.game < int(st.games.size()) ? st.game : -1;
	if (st.me < 0)
	{
		who.title = "Connection";
		w.push_back(row("Host", st.address));
		w.push_back(row("UDP port", std::to_string(st.port)));
		w.push_back(label("Waiting for an answer..."));
		if (st.no_answer) add_text(w, "No answer yet. Send the host your code: " + (st.code.empty() ? std::string("(none found)") : st.code) + ". They choose Let a player in.", wpx, 4);
	}
	else
	{
		who.title = "In the lobby: " + std::to_string(st.people()) + " of 8";
		auto person = [&](int k)
		{
			const auto &p = st.place[k];
			std::string l = k < st.SEATS ? "P" + std::to_string(k + 1) + "  " : std::string();
			std::string v = p.status;
			if (k == st.me) v = p.host ? "you, host" : "you";
			if (st.vote && p.on) v = p.vote >= 0 ? "voted" : "...";
			if (k == st.picked) v = "moving";
			return button(lb_place0 + k, l + (p.on ? p.name : std::string(k < st.SEATS ? "-" : "Wait and watch")), p.on ? v : k < st.SEATS ? "open" : "");
		};
		w.push_back(header("LEFT TEAM"));
		w.push_back(person(0)); w.push_back(person(1));
		w.push_back(header("RIGHT TEAM"));
		w.push_back(person(2)); w.push_back(person(3));
		w.push_back(header("WAITING"));
		for (int k = st.SEATS; k < st.PLACES; k++) if (st.place[k].on) w.push_back(person(k));
		if (st.me < st.SEATS || st.picked >= 0)
			for (int k = st.SEATS; k < st.PLACES; k++) if (!st.place[k].on) { w.push_back(person(k)); break; }
		if (st.inviting) w.push_back(label("Letting in " + std::to_string(st.inviting) + (st.inviting == 1 ? " player" : " players") + " by code..."));
	}
	keep(who, w);

	acts.title = "";
	if (st.picked >= 0 && st.picked < st.PLACES)
	{
		acts.title = "Moving " + st.place[st.picked].name;
		add_text(a, "Choose their new place above.", wpx, 3);
		a.push_back(button(lb_put, "Leave them there"));
		if (st.picked != st.me) a.push_back(button(lb_kick, "Remove from the lobby"));
	}
	else if (st.vote && st.me >= 0)
	{
		acts.title = "Vote: " + std::to_string(st.vote_left) + " s left";
		for (size_t g = 0; g < st.games.size(); g++)
		{
			if (!st.games[g].missing.empty()) continue;
			int n = 0;
			for (auto &p : st.place) n += p.on && p.vote == int(g);
			a.push_back(button(lb_vote0 + int(g), (st.my_vote == int(g) ? "* " : "") + st.games[g].title, n ? std::to_string(n) : ""));
		}
		if (st.host) a.push_back(button(lb_count, "Count now"));
	}
	else if (st.host)
	{
		std::vector<std::string> titles;
		for (auto &g : st.games) titles.push_back(g.title);
		if (titles.empty()) titles.push_back("none");
		a = { button(lb_start, "Start the game"), picker(lb_game, "Game", titles, std::max(next, 0)), button(lb_vote, "Let everybody vote"), slider(lb_delay, "Delay", float(std::clamp(st.delay, 1, 10)), 1, 10, 1),
		      toggle(lb_rollback, "Rollback", st.rollback), button(lb_copy, "Copy my code"), button(lb_invite, "Let a player in"), button(lb_leave, "Close the lobby") };
		if (!st.code_long.empty()) a.insert(a.end() - 1, button(lb_backup, "Copy a backup code"));
	}
	else
	{
		a = { button(lb_copy, "Copy my code"), button(lb_leave, "Leave the lobby") };
		if (!st.code_long.empty()) a.insert(a.end() - 1, button(lb_backup, "Copy a backup code"));
	}
	keep(acts, a);

	info.title = st.me < 0 ? "Joining" : "Next game";
	const bool code_first = st.host && !st.code.empty();        // in sight without scrolling
	if (code_first) { i.push_back(label("Code: " + st.code)); i.push_back(header("NEXT GAME")); info.title = "Tell the others"; }
	if (st.me >= 0)
	{
		if (next >= 0)
		{
			add_text(i, st.games[size_t(next)].title, px, 2);
			if (!st.games[size_t(next)].missing.empty()) add_text(i, "No ROMs, so they wait: " + st.games[size_t(next)].missing, px, 5);
		}
		if (st.receiving) i.push_back(label("Receiving the game..."));
		else if (st.game_on) add_text(i, "A game is running. You come in to watch in a moment; Start takes an open seat.", px, 6);
		else if (!st.host) add_text(i, "The host starts it. Choose an open place to be that player.", px, 5);
		else add_text(i, "Choose a place, or a person to move them.", px, 3);
		add_text(i, std::string(st.host ? "Lua mods: " : "Lua mods (the host's): ") + (st.mods.empty() ? std::string("none") : st.mods), px, 5);
		if (st.host) add_text(i, st.rollback ? "Netcode: rollback" : "Netcode: lockstep", px, 1);
	}
	i.push_back(header(code_first ? "THE CODE" : st.host ? "TELL THE OTHERS" : "YOUR CODE"));
	if (!code_first) i.push_back(label(st.host ? "Code: " + (st.code.empty() ? std::string("none") : st.code) : st.code.empty() ? std::string("none") : st.code));
	add_text(i, st.code_note, px, 6);
	if (st.host) add_text(i, "Same network: " + joined(st.local_ips, "not known") + ", port " + std::to_string(st.port), px, 4);
	if (st.me >= 0 && (!st.connection.empty() || !st.links.empty()))
	{
		i.push_back(header("CONNECTION"));
		if (!st.connection.empty()) i.push_back(row("Yours", st.connection));
		for (auto &l : st.links) { i.push_back(label(l.name)); add_text(i, "  " + l.status, px, 2); }
	}
	if (!st.host)
	{
		i.push_back(header("YOUR CONTROLS"));
		add_text(i, "The player 1 keys, or the first controller, whichever player you are.", px, 3);
	}
	info.items = i;

	// the chat: the newest line stays in sight unless somebody is reading further up
	if (s.tabs[0].panels.size() < 5) { s.fix_focus(); return; }
	panel &talk = s.tabs[0].panels[3], &say = s.tabs[0].panels[4];
	const int cpx = int(s.panel_rect(3).w) - 18, rows = s.rows_visible(3);
	const bool end = talk.scroll >= int(talk.items.size()) - rows;
	std::vector<item> c;
	for (auto &l : st.chat) add_text(c, l, cpx, 8);
	if (!st.chat_on) add_text(c, "Off (Settings, Game).", cpx, 3);
	else if (st.me < 0) add_text(c, "With everybody in the lobby, once you are in.", cpx, 4);
	else if (c.empty()) add_text(c, "Nobody has said anything yet.", cpx, 4);
	talk.items = c;
	talk.scroll = std::clamp(end ? int(c.size()) : talk.scroll, 0, std::max(0, int(c.size()) - rows));
	item b = button(lb_say, "Say something", "T");
	if (st.typing)
	{
		// the end of a long line is what one sees while typing
		std::string t = st.typed;
		while (!t.empty() && text_w("> " + t + "_", face::list) > int(s.panel_rect(4).w) - 34) t.erase(0, 1);
		b = button(lb_say, "> " + t + "_");
	}
	b.disabled = !st.chat_on || st.me < 0;
	say.items = { b };
	s.fix_focus();
}

// ---------------------------------------------------------------- About and help (U3.6)
screen make_about(const about_state &st)
{
	screen s;
	s.title = "ABOUT AND HELP";
	const int px = screen::kW - 16 - 30;

	tab about;
	about.name = "About";
	panel a;
	a.r = { 0.0f, 0.0f, 1.0f, 1.0f };
	a.items.push_back(row("Version", st.version));
	a.items.push_back(row("Build", st.build));
	if (!st.latest.empty()) a.items.push_back(label("Latest release: " + st.latest + (st.latest_new ? " (new: see News)" : " (you are up to date)")));
	a.items.push_back(header(st.portable ? "YOUR FILES (PORTABLE)" : "YOUR FILES"));
	add_text(a.items, st.data_dir, px, 3);
	a.items.push_back(header("WHAT THIS IS"));
	add_text(a.items, "A recompilation of Midway's NBA JAM saga from the original source code that was made public.", px);
	add_text(a.items, "A fork of NBA JAM Recompiled by Pocket_lucho, made with Claude (Anthropic).", px);
	a.items.push_back(header("BUILT FROM SOURCE"));
	a.items.push_back(label("T.E. rev 4.0 (identical to the final ROM)"));
	a.items.push_back(label("T.E. Special Edition rev 5.02 (identical)"));
	a.items.push_back(label("Maximum Hangtime 1.3 (identical to the ROM)"));
	about.panels = { a };

	tab ctl;
	ctl.name = "Controls";
	panel who;
	who.r = { 0.0f, 0.0f, 1.0f, 0.135f };
	who.items = { picker(ab_player, "Player", { "Player 1", "Player 2", "Player 3", "Player 4" }, st.player), label("") };
	panel keys;
	keys.title = "Keyboard";
	keys.r = { 0.0f, 0.153f, 0.4f, 0.847f };
	panel pad;
	pad.r = { 0.42f, 0.153f, 0.58f, 0.847f };
	ctl.panels = { who, keys, pad };

	tab prog;
	prog.name = "Keys";
	panel k;
	k.title = "The program's keys";
	k.r = { 0.0f, 0.0f, 1.0f, 1.0f };
#ifdef __APPLE__
	// a Mac keyboard has no Print Screen, and the F keys may need fn (R6.2)
	static const char *const kFull = "F11, Ctrl+Cmd+F or Cmd+Return", *const kShot = "F12 (with fn on a laptop)";
#else
	static const char *const kFull = "F11 or Alt+Enter", *const kShot = "F12 or Print Screen";
#endif
	static const char *const kKeys[][2] = {
		{ "Pause menu, in a game", "Esc" }, { "Pause without the menu", "P" }, { "Court view: closer, wider", "[ and ]" }, { "Help over the game", "F1" }, { "TEST switch (service menu)", "F2" },
		{ "Reset the game", "F3" }, { "Service credit", "9" }, { "Picture look", "F4" }, { "Scaling, scanline strength", "F5, F6" },
		{ "Picture shape", "F7" }, { "Sides of a 4:3 picture", "F8" },
		{ "Fullscreen", kFull }, { "Screenshot", kShot }, { "Volume", "- and +" }, { "Online game, chat in it", "N in the menu, T or /" },
	};
#ifdef __ANDROID__
	// a phone or handheld: touch, the back gesture and a controller, no F keys (R7.1)
	k.title = "Buttons and gestures";
	static const char *const kTouch[][2] = {
		{ "Choose in a menu", "Tap, or A on a controller" }, { "Back", "Back gesture, < Back, or B" },
		{ "Pause menu, in a game", "Back gesture, or hold Start" }, { "Picture, sound, game", "Settings in the menu" },
		{ "Touch controls", "Settings, Touch tab" }, { "Add ROMs", "Add ROMs in the menu" },
	};
	for (auto &r : kTouch) k.items.push_back(row(r[0], r[1]));
	add_text(k.items, "With a keyboard attached, the desktop keys (Esc, F1 to F12) work too.", px, 2);
#else
	for (auto &r : kKeys) k.items.push_back(row(r[0], r[1]));
	add_text(k.items, "F4 to F8, F11 and the volume are also in Settings.", px, 2);
#endif
	prog.panels = { k };

	tab cred;
	cred.name = "Credits";
	panel c;
	c.r = { 0.0f, 0.0f, 1.0f, 1.0f };
	c.items.push_back(header("TOOLS"));
	add_text(c.items, "Own TI GSPA assembler and Midway's LOAD2 (emu2).", px);
	c.items.push_back(header("EMULATION"));
	add_text(c.items, "MAME cores (TMS34010, 6809, ADSP-2105) and ymfm.", px);
	c.items.push_back(header("CHAT LETTERS"));
	add_text(c.items, "DejaVu Sans Bold, from Bitstream Vera (c) 2003 Bitstream, Inc. Licence: README.txt.", px);
	c.items.push_back(header("SOURCES AND ORIGINAL PROJECT"));
	c.items.push_back(label("github.com/historicalsource and Asure"));
	c.items.push_back(label("github.com/PocketLucho/NBA-JAM---Recompiled"));
	c.items.push_back(header("RELEASES"));
	c.items.push_back(label("github.com/richvam/NBA-JAMs-Recomp"));
	c.items.push_back(label(""));
	c.items.push_back(label("NBA JAM (c) Midway. Non-profit fan project."));
	cred.panels = { c };

	s.tabs = { about, ctl, prog, cred };
	s.fix_focus();
	update_about(s, st);
	return s;
}

void update_about(screen &s, const about_state &st)
{
	if (s.tabs.size() < 2 || s.tabs[1].panels.size() < 3) return;
	if (item *i = s.find(ab_player)) i->choice = std::clamp(st.player, 0, 3);
	panel &keys = s.tabs[1].panels[1], &pad = s.tabs[1].panels[2];
	pad.title = st.pad.empty() ? "Controller: none" : "Controller: " + st.pad;
	keys.items.clear();
	pad.items.clear();
	for (auto &r : st.controls)
	{
		if (!r.key.empty()) keys.items.push_back(row(r.action, r.key));
		pad.items.push_back(row(r.action, r.binding));
	}
	const int px = int((screen::kW - 16) * 0.4f) - 30;       // the width of the keyboard's list
	keys.items.push_back(label(""));
	add_text(keys.items, "Changed in Controls, like the buttons.", px, 3);
	// which profile that is, under the player
	panel &who = s.tabs[1].panels[0];
	if (who.items.size() > 1) who.items[1] = row("Profile, set in Controls", st.profile);
}

// ---------------------------------------------------------------- News
screen make_news(const news_state &st)
{
	screen s;
	s.title = "NEWS";
	tab t;
	t.name = "Latest release";
	panel p;
	p.r = { 0.0f, 0.0f, 1.0f, 1.0f };
	const int px = screen::kW - 16 - 30;
	if (!st.on) add_text(p.items, "News is switched off. Switch on \"Check for new versions\" in Settings, on the Program tab, to see the latest release here.", px);
	else if (!st.ok) add_text(p.items, "No news. Either there is no connection, or no version has been published yet.", px);
	else
	{
		p.title = st.name + (st.date.empty() ? "" : "  " + st.date);
		p.items.push_back(header(st.is_new ? "NEW VERSION - YOU HAVE " + st.version : "YOU HAVE " + st.version + ": UP TO DATE"));
		for (const std::string &l : st.lines)
		{
			if (l.empty()) { p.items.push_back(label("")); continue; }
			bool caps = l[0] != '-' && l[0] != ' ', letter = false;
			for (char c : l) { caps = caps && !(c >= 'a' && c <= 'z'); letter = letter || (c >= 'A' && c <= 'Z'); }
			if (caps && letter) { p.items.push_back(header(fit_px(l, px, face::list))); continue; }
			// a list entry's further lines are set in under its first
			const bool entry = l.rfind("- ", 0) == 0;
			auto w = wrap_px(l, entry ? px - 12 : px, face::list, 12);
			for (size_t k = 0; k < w.size(); k++) p.items.push_back(label(k && entry ? "  " + w[k] : w[k]));
		}
		if (!st.page.empty()) { p.items.push_back(label("")); p.items.push_back(header("THE RELEASES PAGE")); add_text(p.items, st.page, px, 2); }
	}
	t.panels = { p };
	s.tabs = { t };
	s.fix_focus();
	return s;
}

} // namespace ui

namespace ui
{

// ---------------------------------------------------------------- Replays (N5.4)
screen make_replays(const replays_state &st)
{
	screen s;
	s.title = "REPLAYS";
	tab t;
	t.name = "Recorded games";
	panel list;
	list.title = "Newest first";
	list.r = { 0.0f, 0.0f, 0.56f, 0.86f };
	for (size_t i = 0; i < st.rows.size(); i++) list.items.push_back(button(int(rp_item0 + i), st.rows[i].game, st.rows[i].when_short));
	if (st.rows.empty()) add_text(list.items, "No replays yet. Every game you play for more than ten seconds is kept here when you quit it.", int(screen::kW * 0.56f) - 46);
	panel tools;
	tools.r = { 0.0f, 0.89f, 0.56f, 0.11f };
	tools.items = { button(rp_import, "Import a replay") };
	panel page;
	page.r = { 0.58f, 0.0f, 0.42f, 1.0f };
	t.panels = { list, tools, page };
	s.tabs = { t };
	s.fix_focus();
	update_replays(s, st, 0);
	return s;
}

int replays_index(const screen &s, int last)
{
	const item *f = s.focused();
	return s.cur_panel == 0 && f && f->id >= rp_item0 && f->id < rp_import ? f->id - rp_item0 : last;
}

void update_replays(screen &s, const replays_state &st, int sel)
{
	if (s.tabs.empty() || s.tabs[0].panels.size() < 3) return;
	for (size_t i = 0; i < st.rows.size(); i++)
		if (item *it = s.find(int(rp_item0 + i))) it->dim = !st.rows[i].why.empty();
	panel &page = s.tabs[0].panels[2];
	page.items.clear();
	if (st.rows.empty()) { s.fix_focus(); return; }
	const replays_state::row &r = st.rows[size_t(std::clamp(sel, 0, int(st.rows.size()) - 1))];
	const int px = int(s.panel_rect(2).w) - 30;
	page.turn_to(sel);
	page.title = r.imported ? "Imported replay" : "Your game";
	page.items = { button(rp_watch, "Watch"), button(rp_export, "Export"), button(rp_delete, "Delete"), header("") };
	page.items[0].disabled = !r.why.empty();
	add_text(page.items, r.game, px, 2);
	add_text(page.items, r.when, px, 1);
	add_text(page.items, "Length " + r.length, px, 1);
	if (!r.players.empty()) add_text(page.items, r.players, px, 1);
	if (!r.why.empty()) { page.items.push_back(header("CANNOT BE WATCHED")); add_text(page.items, r.why, px, 5); }
	page.items.push_back(header("LUA MODS IN IT"));
	if (r.mods.empty()) add_text(page.items, "None", px, 1);
	for (const replays_state::row::mod &m : r.mods)
	{
		add_text(page.items, m.state.empty() ? m.name : m.name + ": " + m.state, px, 2);
		for (const std::string &o : m.options) add_text(page.items, "- " + o, px, 2);
	}
	if (!r.mods.empty() && r.why.empty()) add_text(page.items, "Used for the replay in place of your own.", px, 3);
	page.items.push_back(header("ALSO SHOW"));
	for (size_t i = 0; i < r.views.size(); i++) page.items.push_back(toggle(int(rp_view0 + i), r.views[i].name, r.views[i].on));
	if (r.views.empty()) add_text(page.items, "No mod for this game", px, 2);
	page.items.push_back(header(""));
	add_text(page.items, "Version " + r.version, px, 2);
	s.fix_focus();
}

const std::vector<std::string> &watch_speeds()
{
	static const std::vector<std::string> n = { "x1/4", "x1/2", "x1", "x2", "x4", "x8" };
	return n;
}

std::string clock_text(int s)
{
	char b[32];
	s = std::max(0, s);
	if (s >= 3600) snprintf(b, sizeof b, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
	else snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
	return b;
}

const std::vector<int> &takeover_limits() { static const std::vector<int> n = { 15, 30, 60, 0 }; return n; }
const std::vector<int> &takeover_counts() { static const std::vector<int> n = { 0, 3, 5, 10 }; return n; }

screen make_takeover(const takeover_state &st)
{
	screen s;
	const bool setup = st.when == takeover_state::setup, over = st.when == takeover_state::over;
	s.title = setup ? "TAKE OVER" : over ? "TIME IS UP" : "TAKEN OVER";
	tab t;
	t.name = st.game;
	std::vector<std::string> who, limits, counts;
	for (int i = 0; i < 4; i++) who.push_back("P" + std::to_string(i + 1) + (st.people >> i & 1 ? "" : " (CPU)"));
	for (int n : takeover_limits()) limits.push_back(n ? std::to_string(n) + " s" : "No limit");
	for (int n : takeover_counts()) counts.push_back(n ? std::to_string(n) + " s" : "At once");
	panel p;
	p.title = setup ? "Play from here" : over ? "What now?" : st.left > 0 ? clock_text(st.left) + " left" : "No limit";
	p.r = { 0.0f, 0.0f, 0.56f, 1.0f };
	if (setup) p.items = { button(to_start, "Start") };
	else
	{
		if (!over) p.items.push_back(button(to_resume, "Resume"));
		p.items.push_back(button(to_retry, "Retry"));
	}
	p.items.push_back(button(to_back, "Back to the replay"));
	if (!setup && (over || takeover_limits()[size_t(st.limit)])) p.items.push_back(button(to_keep, "Keep playing, no limit"));
	p.items.push_back(header(setup ? "" : "FOR THE NEXT TRY"));
	p.items.push_back(picker(to_player, "Play as", who, st.player));
	p.items.push_back(picker(to_limit, "Time", limits, st.limit));
	p.items.push_back(picker(to_count, "Count down", counts, st.count));
	if (!setup) { p.items.push_back(header("")); p.items.push_back(button(to_quit, "Back to the replays")); }
	panel help;
	help.title = "How it works";
	help.r = { 0.58f, 0.0f, 0.42f, 1.0f };
	const int px = int(screen::kW * 0.42f) - 40;
	for (const char *l : { "You play one player, with any controller. Press Start to join as a CPU player.", "The others repeat what they pressed.",
	                       "Retry starts again from the same moment.", "Only a game with no limit is saved as a new replay." })
	{
		add_text(help.items, l, px, 6);
		help.items.push_back(header(""));
	}
	help.items.pop_back();
	t.panels = { p, help };
	s.tabs = { t };
	s.fix_focus();
	return s;
}

screen make_watch(const watch_state &st)
{
	screen s;
	s.title = "REPLAY";
	tab t;
	t.name = st.game;
	panel p;
	p.title = "Watching";
	p.r = { 0.0f, 0.0f, 0.56f, 1.0f };
	const int len = std::max(1, st.length);
	p.items = { button(wt_resume, "Resume"), slider(wt_pos, "At", 0, 0, float(len), float(std::max(1, len / 60))), picker(wt_speed, "Speed", watch_speeds(), st.speed),
	            button(wt_restart, "From the start"), button(wt_take_over, "Take over: play from here"), header(""),
	            button(wt_export, "Export this replay"), slider(wt_volume, "Volume", st.volume, 0, 1, 0.1f), toggle(wt_inputs, "Show the inputs", st.inputs),
	            picker(wt_style, "Shown as", { "Letters", "Xbox", "PlayStation" }, st.style), button(wt_shot, "Screenshot"), button(wt_photo, "Photo mode"),
	            header(""), button(wt_quit, "Back to the replays") };
	if (st.names >= 0) p.items.insert(p.items.begin() + 10, picker(wt_names, "Player names", names_choices(), st.names));
	panel help;
	help.title = "While watching";
	help.r = { 0.58f, 0.0f, 0.42f, 1.0f };
	const int px = int(screen::kW * 0.42f) - 40;
	auto say = [&](const std::string &head, const std::vector<std::string> &lines) {
		help.items.push_back(header(head));
		for (const std::string &l : lines) add_text(help.items, l, px, 2);
	};
#ifdef __ANDROID__
	say("TOUCH", { "Middle: pause", "Sides: 5 s back or on" });
#else
	say("KEYBOARD", { "Space: pause", "Left/Right: 5 s", "with Shift: 30 s", "Up/Down: speed", ", and . : 1 frame", "T: take over", "I: inputs", "B: button icons", "H: hide the bar" });
#endif
	say("CONTROLLER", { "A: pause", "Left/Right: 5 s", "Up/Down: speed", "LB/RB: 1 frame", "Y: take over", "X: inputs", "B: button icons", "Back: hide the bar" });
	if (!st.views.empty())
	{
		p.items.push_back(header("ALSO SHOW"));
		for (size_t i = 0; i < st.views.size(); i++) p.items.push_back(toggle(int(wt_view0 + i), st.views[i].name, st.views[i].on));
	}
	t.panels = { p, help };
	s.tabs = { t };
	s.fix_focus();
	update_watch(s, st);
	return s;
}

void update_watch(screen &s, const watch_state &st)
{
	if (item *i = s.find(wt_pos)) { i->label = clock_text(st.pos) + " / " + clock_text(st.length); i->value = float(std::min(st.pos, st.length)); }
	if (item *i = s.find(wt_speed)) i->choice = st.speed;
	if (item *i = s.find(wt_volume)) i->value = st.volume;
	if (item *i = s.find(wt_inputs)) i->on = st.inputs;
	if (item *i = s.find(wt_style)) i->choice = st.style;
	if (item *i = s.find(wt_names)) i->choice = std::max(st.names, 0);
	for (size_t k = 0; k < st.views.size(); k++) if (item *i = s.find(int(wt_view0 + k))) i->on = st.views[k].on;
}

// ---------------------------------------------------------------- the bar under a replay
namespace
{
constexpr int kIcon = 11;                // icons are this high
constexpr uint32_t kCap = 0xffe8e8f0, kDark = 0xff202028;

// an icon: what it looks like, and its width
struct icon
{
	enum shape_t { round, cap, arrows, cross, symbol } shape = cap;
	std::string text;                    // round: a letter, or a PlayStation shape 'x', 'o', 't' or 's'; cap: the words on it; arrows, cross, symbol: which
	uint32_t colour = kCap;
	int width() const
	{
		if (shape == cap) return std::max(kIcon, text_w(text, face::note) + 6);
		return shape == arrows ? kIcon * 2 + 1 : text == "space" ? 19 : kIcon;
	}
};

void triangle(canvas &cv, int cx, int cy, char way, uint32_t c)   // 5 x 3 or 3 x 5, around cx, cy
{
	for (int i = 0; i < 3; i++)
	{
		const int n = 1 + 2 * i;
		if (way == 'u') cv.fill(cx - i, cy - 1 + i, n, 1, c);
		if (way == 'd') cv.fill(cx - i, cy + 1 - i, n, 1, c);
		if (way == 'l') cv.fill(cx - 1 + i, cy - i, 1, n, c);
		if (way == 'r') cv.fill(cx + 1 - i, cy - i, 1, n, c);
	}
}

void ring(canvas &cv, int x, int y, uint32_t c)          // 5 x 5
{
	for (int i : { 0, 4 }) { cv.fill(x + 1, y + i, 3, 1, c); cv.fill(x + i, y + 1, 1, 3, c); }
}

void key_cap(canvas &cv, int x, int y, int w)
{
	cv.fill(x + 1, y, w - 2, kIcon, kCap);
	cv.fill(x, y + 1, w, kIcon - 2, kCap);
	cv.fill(x + 1, y + kIcon - 1, w - 2, 1, 0xff9090a0);
}

void draw_icon(canvas &cv, int x, int y, const icon &ic)
{
	const int w = ic.width(), mid = kIcon / 2;
	switch (ic.shape)
	{
	case icon::cap:
		key_cap(cv, x, y, w);
		draw_text(cv, x + (w - text_w(ic.text, face::note)) / 2, y + 2, ic.text, face::note, ink{ kDark, kDark, kCap });
		break;
	case icon::arrows:                   // two keys, or two buttons to tap
		for (int i = 0; i < 2; i++)
		{
			const int kx = x + i * (kIcon + 1);
			key_cap(cv, kx, y, kIcon);
			triangle(cv, kx + mid, y + mid, ic.text[size_t(i)], kDark);
		}
		break;
	case icon::cross:                    // a d-pad with the two directions lit
	{
		cv.fill(x + 3, y, 5, kIcon, 0xff606070);
		cv.fill(x, y + 3, kIcon, 5, 0xff606070);
		if (ic.text == "lr") { cv.fill(x, y + 3, 4, 5, kCap); cv.fill(x + 7, y + 3, 4, 5, kCap); }
		else { cv.fill(x + 3, y, 5, 4, kCap); cv.fill(x + 3, y + 7, 5, 4, kCap); }
		break;
	}
	case icon::symbol:                   // pause and play on a touch screen; the space bar; Start and Back as they are marked now
		key_cap(cv, x, y, w);
		if (ic.text == "space") { cv.fill(x + 4, y + 6, w - 8, 1, kDark); cv.fill(x + 4, y + 4, 1, 3, kDark); cv.fill(x + w - 5, y + 4, 1, 3, kDark); }
		else if (ic.text == "start") for (int i = 0; i < 3; i++) cv.fill(x + 3, y + 3 + 2 * i, 5, 1, kDark);
		else if (ic.text == "back") { cv.frame(x + 2, y + 2, 5, 5, kDark); cv.fill(x + 4, y + 4, 5, 5, kCap); cv.frame(x + 4, y + 4, 5, 5, kDark); }
		else
		if (ic.text == "pause") { cv.fill(x + 3, y + 3, 2, 5, kDark); cv.fill(x + 6, y + 3, 2, 5, kDark); }
		else for (int i = 0; i < 4; i++) cv.fill(x + 4 + i, y + 2 + i, 1, 7 - 2 * i, kDark);
		break;
	case icon::round:
		for (int j = 0; j < kIcon; j++)
			for (int i = 0; i < kIcon; i++)
			{
				const int d = (i - mid) * (i - mid) + (j - mid) * (j - mid);
				if (d <= 30) cv.fill(x + i, y + j, 1, 1, d >= 20 ? kCap : kDark);
			}
		if (ic.text == "x") for (int i = -2; i <= 2; i++) { cv.fill(x + mid + i, y + mid + i, 1, 1, ic.colour); cv.fill(x + mid + i, y + mid - i, 1, 1, ic.colour); }
		else if (ic.text == "s") cv.frame(x + mid - 2, y + mid - 2, 5, 5, ic.colour);
		else if (ic.text == "o") ring(cv, x + mid - 2, y + mid - 2, ic.colour);
		else if (ic.text == "t")
		{
			cv.fill(x + mid, y + 3, 1, 1, ic.colour);
			for (int i : { -1, 1 }) { cv.fill(x + mid + i, y + 4, 1, 2, ic.colour); cv.fill(x + mid + 2 * i, y + 6, 1, 1, ic.colour); }
			cv.fill(x + mid - 2, y + 7, 5, 1, ic.colour);
		}
		else draw_text(cv, x + (kIcon - text_w(ic.text, face::note) + 1) / 2, y + 2, ic.text, face::note, ink{ ic.colour, ic.colour, kDark });
		break;
	}
}

// one control: its icons, what it does, and what a click on its left and right half does
struct control { std::vector<icon> icons; std::string text; int left, right; };

std::vector<control> bar_controls(device d, bool paused)
{
	const std::string play = paused ? "Play" : "Pause";
	auto cap = [](const std::string &s) { return icon{ icon::cap, s }; };
	auto mark = [](const std::string &s) { return icon{ icon::symbol, s }; };
	auto two = [](const std::string &s) { return icon{ icon::arrows, s }; };
	auto dpad = [](const std::string &s) { return icon{ icon::cross, s }; };
	std::vector<control> c;
	if (d == device::touch)
	{
		c = { { { mark(paused ? "play" : "pause") }, play, wb_toggle, wb_toggle }, { { two("lr") }, "5 s", wb_back, wb_forward },
		      { { cap("-1"), cap("+1") }, "Frame", wb_step_back, wb_step_forward }, { { two("du") }, "Speed", wb_slower, wb_faster },
		      { {}, "Take over", wb_take_over, wb_take_over }, { {}, "Menu", wb_menu, wb_menu } };
		return c;
	}
	if (d == device::keyboard || d == device::mouse)
	{
		c = { { { mark("space") }, play, wb_toggle, wb_toggle }, { { two("lr") }, "5 s", wb_back, wb_forward }, { { cap(","), cap(".") }, "Frame", wb_step_back, wb_step_forward },
		      { { two("du") }, "Speed", wb_slower, wb_faster }, { { cap("T") }, "Take over", wb_take_over, wb_take_over }, { { cap("Esc") }, "Menu", wb_menu, wb_menu } };
		return c;
	}
	const bool ps = d == device::playstation, nin = d == device::nintendo;
	// SDL reports a Nintendo controller's buttons by their letters
	const icon a{ icon::round, ps ? "x" : "A", ps ? 0xff90b0ffu : nin ? kCap : 0xff70e060u }, y{ icon::round, ps ? "t" : "Y", ps ? 0xff60e0b0u : nin ? kCap : 0xffffd040u };
	c = { { { a }, play, wb_toggle, wb_toggle }, { { dpad("lr") }, "5 s", wb_back, wb_forward },
	      { { cap(ps ? "L1" : nin ? "L" : "LB"), cap(ps ? "R1" : nin ? "R" : "RB") }, "Frame", wb_step_back, wb_step_forward }, { { dpad("ud") }, "Speed", wb_slower, wb_faster },
	      { { y }, "Take over", wb_take_over, wb_take_over }, { { nin ? cap("+") : mark("start") }, "Menu", wb_menu, wb_menu } };
	return c;
}

icon hide_icon(device d)
{
	if (d == device::nintendo) return { icon::cap, "-" };
	if (d == device::xbox || d == device::playstation) return { icon::symbol, "back" };
	return { icon::cap, "H" };
}

icon inputs_icon(device d)
{
	if (d == device::nintendo) return { icon::round, "X" };
	if (d == device::playstation) return { icon::round, "s", 0xffff90c0 };
	if (d == device::xbox) return { icon::round, "X", 0xff70b0ff };
	return { icon::cap, "I" };
}

icon style_icon(device d)
{
	if (d == device::nintendo) return { icon::round, "B" };
	if (d == device::playstation) return { icon::round, "o", 0xffff7070 };
	if (d == device::xbox) return { icon::round, "B", 0xffff7060 };
	return { icon::cap, "B" };
}

// Shoot, Pass or Turbo (0-2) as the players' inputs show it, 9 rows high
struct face_look { char kind; std::string text; uint32_t colour; };   // kind: l letter, d disc, p PlayStation shape, c cap
face_look look_of(int which, button_style st, const pad_names &names)
{
	static const face_look letters[3] = { { 'l', "S", 0xff70e060 }, { 'l', "P", 0xffff8070 }, { 'l', "T", 0xff70b0ff } };
	static const struct { const char *name; face_look xbox, ps; } all[] = {
		{ "a", { 'd', "A", 0xff70e060 }, { 'p', "x", 0xff90b0ff } }, { "b", { 'd', "B", 0xffff8070 }, { 'p', "o", 0xffff7070 } },
		{ "x", { 'd', "X", 0xff70b0ff }, { 'p', "s", 0xffff90c0 } }, { "y", { 'd', "Y", 0xffffd040 }, { 'p', "t", 0xff60e0b0 } },
		{ "leftshoulder", { 'c', "LB", kCap }, { 'c', "L1", kCap } }, { "rightshoulder", { 'c', "RB", kCap }, { 'c', "R1", kCap } },
		{ "+lefttrigger", { 'c', "LT", kCap }, { 'c', "L2", kCap } }, { "+righttrigger", { 'c', "RT", kCap }, { 'c', "R2", kCap } },
		{ "leftstick", { 'c', "LS", kCap }, { 'c', "L3", kCap } }, { "rightstick", { 'c', "RS", kCap }, { 'c', "R3", kCap } } };
	if (st != button_style::letters)
		for (const auto &a : all) if (names.of[which] == a.name) return st == button_style::xbox ? a.xbox : a.ps;
	return letters[which];
}
int face_w(const face_look &f) { return f.kind == 'l' ? 8 : f.kind == 'c' ? text_w(f.text, face::note) + 3 : 9; }

void draw_face(canvas &cv, int x, int y, const face_look &f)
{
	const int w = face_w(f);
	if (f.kind == 'l' || f.kind == 'c') { cv.fill(x + 1, y, w - 2, 9, f.colour); cv.fill(x, y + 1, w, 7, f.colour); }
	else
	{
		static const int in[9] = { 2, 1, 0, 0, 0, 0, 0, 1, 2 };
		for (int j = 0; j < 9; j++) cv.fill(x + in[j], y + j, 9 - 2 * in[j], 1, f.kind == 'd' ? f.colour : 0xff303040);
	}
	if (f.kind != 'p') { draw_text(cv, x + (w - text_w(f.text, face::note) + 1) / 2, y + 1, f.text, face::note, ink{ 0xff181820, 0xff181820, f.colour }); return; }
	const int sx = x + 2, sy = y + 2;                                      // the shape: 5 x 5
	if (f.text == "x") for (int i = 0; i < 5; i++) { cv.fill(sx + i, sy + i, 1, 1, f.colour); cv.fill(sx + i, sy + 4 - i, 1, 1, f.colour); }
	else if (f.text == "o") ring(cv, sx, sy, f.colour);
	else if (f.text == "s") cv.frame(sx, sy, 5, 5, f.colour);
	else
	{
		cv.fill(sx + 2, sy, 1, 1, f.colour);
		for (int i : { -1, 1 }) { cv.fill(sx + 2 + i, sy + 1, 1, 2, f.colour); cv.fill(sx + 2 + 2 * i, sy + 3, 1, 1, f.colour); }
		cv.fill(sx, sy + 4, 5, 1, f.colour);
	}
}

int icons_w(const control &c)
{
	int w = 0;
	for (const icon &i : c.icons) w += i.width() + 1;
	return w ? w + 2 : 0;
}
int control_w(const control &c) { return icons_w(c) + text_w(c.text, face::note); }

std::vector<control> photo_controls(device d)
{
	auto cap = [](const std::string &s) { return icon{ icon::cap, s }; };
	const std::string score = "Score";
	if (d == device::touch)
		return { { { cap("-"), cap("+") }, "Zoom", pb_zoom_out, pb_zoom_in }, { { cap("-1"), cap("+1") }, "Frame", pb_step_back, pb_step_forward },
		         { {}, score, pb_score, pb_score }, { {}, "Look", pb_look, pb_look }, { {}, "Save", pb_save, pb_save }, { {}, "Back", pb_back, pb_back } };
	if (d == device::keyboard || d == device::mouse)
		return { { { cap("-"), cap("+") }, "Zoom", pb_zoom_out, pb_zoom_in }, { { cap(","), cap(".") }, "Frame", pb_step_back, pb_step_forward },
		         { { cap("N") }, score, pb_score, pb_score }, { { cap("L") }, "Look", pb_look, pb_look }, { { icon{ icon::symbol, "space" } }, "Save", pb_save, pb_save },
		         { { cap("Esc") }, "Back", pb_back, pb_back } };
	const bool ps = d == device::playstation, nin = d == device::nintendo;
	auto face_button = [&](const char *xbox, uint32_t xc, const char *shape, uint32_t pc) { return icon{ icon::round, ps ? shape : xbox, ps ? pc : nin ? kCap : xc }; };
	return { { { cap(ps ? "L2" : nin ? "ZL" : "LT"), cap(ps ? "R2" : nin ? "ZR" : "RT") }, "Zoom", pb_zoom_out, pb_zoom_in },
	         { { cap(ps ? "L1" : nin ? "L" : "LB"), cap(ps ? "R1" : nin ? "R" : "RB") }, "Frame", pb_step_back, pb_step_forward },
	         { { face_button("Y", 0xffffd040u, "t", 0xff60e0b0u) }, score, pb_score, pb_score }, { { face_button("X", 0xff70b0ffu, "s", 0xffff90c0u) }, "Look", pb_look, pb_look },
	         { { face_button("A", 0xff70e060u, "x", 0xff90b0ffu) }, "Save", pb_save, pb_save }, { { face_button("B", 0xffff7060u, "o", 0xffff7070u) }, "Back", pb_back, pb_back } };
}
void draw_controls(canvas &cv, const std::vector<control> &c, float sy, std::vector<bar_spot> &spots);
} // namespace

int watch_bar_gap(device d, int width, bool paused)
{
	const std::vector<control> c = bar_controls(d, paused);
	int need = 0;
	for (const control &i : c) need += control_w(i);
	return (width - 16 - need) / int(c.size());
}

int watch_bar_h(bool controls) { return controls ? 38 : 22; }

std::vector<bar_spot> draw_watch_bar(canvas &cv, const watch_bar &b, device d)
{
	std::vector<bar_spot> spots;
	const int top = cv.h - watch_bar_h(b.controls), x = 8, w = cv.w - 16;
	// darker towards the bottom, so the picture goes on under it
	for (int y = top - 8; y < cv.h; y++) cv.blend(0, y, cv.w, 1, 0xff000000, std::min(190, 24 + (y - top + 8) * 12));

	const ink white = ink_of(0xffffffff), yellow = ink_of(0xffffe080);
	draw_text(cv, x, top + 1, clock_text(b.pos) + " / " + clock_text(b.length), face::note, white);
	draw_text(cv, cv.w - x - text_w(b.state, face::note), top + 1, b.state, face::note, yellow);
	int free_x = cv.w - x - text_w("PAUSED", face::note) - 14;            // what goes on this line ends here
	if (b.controls && d != device::touch)
	{
		// hiding all this goes on the line above, left of the widest state, so it never moves
		const icon ic = hide_icon(d);
		const int hx = free_x - text_w("Hide", face::note) - ic.width() - 3;
		draw_icon(cv, hx, top - 1, ic);
		draw_text(cv, hx + ic.width() + 3, top + 1, "Hide", face::note, white);
		spots.push_back({ { float(hx - 4), float(top - 3), float(ic.width() + 11 + text_w("Hide", face::note)), 11 }, wb_hide });
		free_x = hx - 12;
	}
	if (b.controls)
	{
		const bool touch = d == device::touch;
		const icon ic = inputs_icon(d);
		const int iw = touch ? 0 : ic.width() + 3, hx = free_x - text_w("Inputs", face::note) - iw;
		if (!touch) draw_icon(cv, hx, top - 1, ic);
		draw_text(cv, hx + iw, top + 1, "Inputs", face::note, b.inputs ? white : ink_of(0xff8888a0));
		spots.push_back({ { float(hx - 4), float(top - 3), float(iw + 8 + text_w("Inputs", face::note)), 11 }, wb_inputs });
		// how the buttons are drawn: the three as they look now. The word goes if the time needs the room
		const icon si = style_icon(d);
		face_look f[3];
		int fw = -1;
		for (int i = 0; i < 3; i++) { f[i] = look_of(i, b.style, b.names); fw += face_w(f[i]) + 1; }
		const std::string word = "Buttons";
		const int sw = touch ? 0 : si.width() + 3, ww = text_w(word, face::note) + 3, end = hx - 12;
		const int clock_end = x + text_w(clock_text(b.pos) + " / " + clock_text(b.length), face::note) + 10;
		const bool with_word = end - fw - sw - ww >= clock_end;
		const int bx = end - fw - sw - (with_word ? ww : 0);
		int px = bx + sw;
		if (!touch) draw_icon(cv, bx, top - 1, si);
		if (with_word) { draw_text(cv, px, top + 1, word, face::note, white); px += ww; }
		for (const face_look &i : f) { draw_face(cv, px, top, i); px += face_w(i) + 1; }
		spots.push_back({ { float(bx - 4), float(top - 3), float(end - bx + 8), 11 }, wb_style });
	}
	const int ly = top + 12, done = int(std::clamp(b.at, 0.0, 1.0) * w), to = int(std::clamp(b.to, 0.0, 1.0) * w);
	cv.fill(x, ly, w, 3, 0xff585868);
	cv.fill(x, ly, done, 3, 0xffffa020);
	cv.fill(x + std::min(to, w - 2), ly - 2, 2, 7, 0xffffffff);
	spots.push_back({ { float(x), float(ly - 4), float(w), 10 }, wb_line });
	if (!b.controls) return spots;

	draw_controls(cv, bar_controls(d, b.paused), float(ly + 6), spots);
	return spots;
}

int photo_bar_gap(device d, int width)
{
	const std::vector<control> c = photo_controls(d);
	int need = 0;
	for (const control &i : c) need += control_w(i);
	return (width - 16 - need) / int(c.size());
}

std::vector<bar_spot> draw_photo_bar(canvas &cv, const photo_bar &b, device d)
{
	std::vector<bar_spot> spots;
	const int top = cv.h - kPhotoBarH, x = 8;
	cv.fill(0, top, cv.w, kPhotoBarH, 0xc0000000);       // the alpha counts: the picture shows through
	const ink white = ink_of(0xffffffff), yellow = ink_of(0xffffe080);
	draw_text(cv, x, top + 4, "PHOTO", face::note, yellow);
	draw_text(cv, x + text_w("PHOTO", face::note) + 10, top + 4, b.moment, face::note, white);
	int right = cv.w - x;
	// a word at the right that can be pressed, with its key
	auto word = [&](const std::vector<icon> &icons, const std::string &text, int id) {
		int w = text_w(text, face::note);
		for (const icon &i : icons) w += i.width() + 3;
		int px = right - w;
		spots.push_back({ { float(px - 4), float(top), float(w + 8), 14 }, id });
		for (const icon &i : icons) { draw_icon(cv, px, top + 2, i); px += i.width() + 3; }
		draw_text(cv, px, top + 4, text, face::note, white);
		right -= w + 12;
	};
	const bool pad = d == device::xbox || d == device::playstation || d == device::nintendo;
	if (d == device::touch) word({}, "Hide", pb_hide); else word({ hide_icon(d) }, "Hide", pb_hide);
	if (d == device::touch) word({}, "Reset", pb_reset); else word({ icon{ icon::cap, pad ? d == device::playstation ? "R3" : "RS" : "R" } }, "Reset", pb_reset);
	right -= text_w(b.look, face::note);
	draw_text(cv, right, top + 4, b.look, face::note, yellow);
	// how to move is no button: it goes where there is room
	if (d == device::keyboard || d == device::mouse)
	{
		const icon arrows{ icon::arrows, "lr" };
		const int px = x + text_w("PHOTO", face::note) + 10 + text_w(b.moment, face::note) + 12;
		if (px + arrows.width() + 3 + text_w("Move", face::note) + 8 <= right)
		{
			draw_icon(cv, px, top + 2, arrows);
			draw_text(cv, px + arrows.width() + 3, top + 4, "Move", face::note, white);
		}
	}
	if (b.at >= 0)
	{
		const int w = cv.w - 2 * x, ly = top + 16, now = int(std::clamp(b.now, 0.0, 1.0) * w), at = int(std::clamp(b.at, 0.0, 1.0) * w);
		cv.fill(x, ly, w, 3, 0xff585868);
		cv.fill(x, ly, at, 3, 0xffffa020);
		cv.fill(x + std::min(now, w - 2), ly - 1, 2, 5, 0xffffe080);       // where the game was paused
		cv.fill(x + std::clamp(at - 1, 0, w - 3), ly - 2, 3, 7, 0xffffffff);
		spots.push_back({ { float(x), float(ly - 2), float(w), 9 }, pb_line });
	}
	draw_controls(cv, photo_controls(d), float(top + 23), spots);
	return spots;
}

namespace
{
void draw_controls(canvas &cv, const std::vector<control> &c, float sy, std::vector<bar_spot> &spots)
{
	const ink white = ink_of(0xffffffff);
	const int x = 8;
	int need = 0;
	for (const control &i : c) need += control_w(i);
	const float gap = float(cv.w - 2 * x - need) / float(c.size());      // the same room around every one
	float cx = float(x);
	const int iy = cv.h - 5 - kIcon;
	for (const control &i : c)
	{
		int px = int(cx + gap / 2);
		for (const icon &ic : i.icons) { draw_icon(cv, px, iy, ic); px += ic.width() + 1; }
		if (!i.icons.empty()) px += 2;
		draw_text(cv, px, iy + 2, i.text, face::note, white);
		// all the room around it can be pressed. Two buttons: each its own half of the icons,
		// and the words belong to the second
		const float end = cx + gap + float(control_w(i)), split = cx + gap / 2 + float(icons_w(i) - 2) / 2;
		const float sh = float(cv.h) - sy;
		if (i.left == i.right) spots.push_back({ { cx, sy, end - cx, sh }, i.left });
		else { spots.push_back({ { cx, sy, split - cx, sh }, i.left }); spots.push_back({ { split, sy, end - split, sh }, i.right }); }
		cx = end;
	}
}
} // namespace

// ---------------------------------------------------------------- the players' inputs
namespace
{
// a stick position: an arrow in 7 x 7 pixels, or a ring for the middle
void draw_stick(canvas &cv, int x, int y, int dx, int dy)
{
	static const char *const up[7] = { "...#...", "..###..", ".#####.", "...#...", "...#...", "...#...", "...#..." };
	static const char *const corner[7] = { "..#####", "...####", "....###", "...#.##", "..#...#", ".#.....", "#......" };   // up and right
	static const char *const middle[7] = { ".......", "..###..", ".#...#.", ".#...#.", ".#...#.", "..###..", "......." };
	const uint32_t c = dx || dy ? 0xffffffff : 0xff9090a0;
	for (int j = 0; j < 7; j++)
		for (int i = 0; i < 7; i++)
		{
			bool on;
			if (!dx && !dy) on = middle[j][i] == '#';
			else if (!dx) on = up[dy < 0 ? j : 6 - j][i] == '#';
			else if (!dy) on = up[dx < 0 ? i : 6 - i][j] == '#';
			else on = corner[dy < 0 ? j : 6 - j][dx > 0 ? i : 6 - i] == '#';
			if (on) cv.fill(x + i, y + j, 1, 1, c);
		}
}
} // namespace

void draw_inputs(canvas &cv, const std::vector<input_list> &players, button_style style)
{
	const int kRow = 10, y0 = 46, y1 = y0 + kRow * (kInputRows + 1);     // under the names, above the bar
	for (int side = 0; side < 2; side++)
	{
		std::vector<const input_list *> here;
		for (const input_list &p : players) if (p.right == (side == 1)) here.push_back(&p);
		if (here.empty()) continue;
		const int room = (y1 - y0) / int(here.size()) / kRow - 1;                      // rows each, under its name
		int y = y0;
		for (const input_list *p : here)
		{
			const bool r = p->right;
			face_look f[3];
			int kWide = 30;
			for (int i = 0; i < 3; i++) { f[i] = look_of(i, style, p->names); kWide += face_w(f[i]) + 1; }
			const int left = r ? cv.w - kWide - 2 : 2;
			// from the edge of the picture inwards: the frames, the stick, the buttons
			auto at = [&](int from_edge, int w) { return r ? left + kWide - from_edge - w : left + from_edge; };
			cv.blend(left, y, kWide, kRow, 0xff000000, 170);
			draw_text(cv, at(3, text_w(p->name, face::note)), y + 2, p->name, face::note, ink_of(0xffffe080));
			y += kRow;
			const int n = std::min(room, int(p->rows.size()));
			for (int i = 0; i < n; i++, y += kRow)
			{
				const input_row &in = p->rows[size_t(i)];
				cv.blend(left, y, kWide, kRow, 0xff000000, i ? 110 : 170);
				const std::string held = std::to_string(std::min(in.frames, 99));
				// the numbers line up on the side of the stick
				draw_text(cv, r ? left + kWide - 16 : left + 16 - text_w(held, face::note), y + 2, held, face::note, ink_of(0xffffffff));
				draw_stick(cv, at(19, 7), y + 1, in.x, in.y);
				int edge = 29;
				const bool on[3] = { in.shoot, in.pass, in.turbo };
				for (int k = 0; k < 3; k++)
				{
					if (!on[k]) continue;
					draw_face(cv, at(edge, face_w(f[k])), y, f[k]);
					edge += face_w(f[k]) + 1;
				}
			}
			y += (room - n) * kRow;
		}
	}
}

// ---------------------------------------------------------------- the players' names
const std::vector<std::string> &names_choices()
{
	static const std::vector<std::string> v = { "Off", "Top centre", "By each player" };
	return v;
}

// In the lettering of the game: Hangtime's own 9 pixel letters on a panel like its clock's; NBA
// JAM has none that small, so its names are in the project's letters in the yellow of its name
// plates, with nothing behind them, as there. A name too long for its place stands for two
// seconds, goes round once to the left and stands again.
void draw_names(canvas &cv, const std::vector<name_tag> &who, names_at where, const theme &t, unsigned now_ms)
{
	if (where == names_at::off || who.empty()) return;
	const rom_art::font *own = t.list_font.get();
	const int h = own ? own->cap_h : text_h(face::list);
	auto width = [&](const std::string &s) { return own ? text_w(s, *own) : text_w(s, face::list); };
	auto put_on = [&](canvas &to, int x, int y, const std::string &s, bool me, bool quiet)
	{
		if (own) draw_text(to, x, y, s, *own, me ? 0xffffffff : quiet ? 0xffff7060 : 0xffffff48);
		else draw_text(to, x, y, s, face::list, quiet ? ink_of(0xffffffff) : me ? ink{ 0xffffffc0, 0xffffc820, 0xff000000 } : ink{ 0xffffe040, 0xffe88800, 0xff000000 });
	};
	auto put = [&](int x, int y, const std::string &s, bool me, bool quiet) { put_on(cv, x, y, s, me, quiet); };
	// a name in at most `room` pixels: whole, or the part of it that is passing by
	auto put_name = [&](int x, int y, int room, const std::string &s, bool me)
	{
		const int w = width(s);
		if (w <= room) { put(x, y, s, me, false); return; }
		const int round = w + 18, hold = 2000, per_px = 50;              // 20 pixels a second
		const int on = std::max(0, (int(now_ms % unsigned(hold + round * per_px)) - hold) / per_px);
		// drawn on a copy of the picture as wide as the room, which cuts it at both ends
		canvas part(room + 2, h + 6);
		auto copy = [&](bool back)
		{
			for (int j = 0; j < part.h; j++) for (int i = 0; i < part.w; i++)
			{
				const int cx = x - 1 + i, cy = y - 2 + j;
				if (cx < 0 || cy < 0 || cx >= cv.w || cy >= cv.h) continue;
				uint32_t &a = cv.px[size_t(cy) * cv.w + cx], &b = part.px[size_t(j) * part.w + i];
				if (back) a = b; else b = a;
			}
		};
		copy(false);
		put_on(part, 1 - on, 2, s, me, false);
		put_on(part, 1 - on + round, 2, s, me, false);
		copy(true);
	};
	auto plate = [&](int x, int y, int w)
	{
		if (!own) return;
		cv.blend(x - 5, y - 3, w + 10, h + 6, t.panel, 200);
		cv.fill(x - 5, y - 3, w + 10, 1, t.panel_edge);
		cv.fill(x - 5, y + h + 2, w + 10, 1, t.panel_edge);
	};
	if (where == names_at::seats)
	{
		// the game gives each player a quarter of its 400 columns; the wide view moves the plates
		// apart (wide_view::hud_shift)
		static const int at[4] = { 46, 126, 273, 351 }, strip[4] = { 50, 150, 250, 350 };
		for (const name_tag &n : who)
		{
			if (n.seat < 0 || n.seat > 3) continue;
			const int w = std::min(width(n.name), own ? 66 : 72);           // a plate is wider than its name
			const int cx = at[n.seat] + (cv.w - 400) / 2 + (strip[n.seat] - 200) * (cv.w - 400) / 400, x = std::clamp(cx - w / 2, 6, std::max(6, cv.w - 6 - w));
			plate(x, own ? 34 : 33, w);
			put_name(x, own ? 34 : 33, w, n.name, n.me);
		}
		return;
	}
	// one line: the longest names get less room, together, until all fit
	std::vector<const name_tag *> team[2];
	for (const name_tag &n : who) if (n.seat >= 0 && n.seat < 4) team[n.seat / 2].push_back(&n);
	const int gap = width("A") * 2 / 3, amp = width("&") + 2 * gap;
	const rom_art::font *big = own ? own : t.title_font && t.title_font->cap_h <= 13 && t.title_font->has('V') && t.title_font->has('S') ? t.title_font.get() : nullptr;
	const std::string vs = "VS";
	const int vw = big ? text_w(vs, *big) : width(vs);
	const bool both = !team[0].empty() && !team[1].empty();
	int room = std::min(cv.w, 400) - 24 - (both ? vw + 4 * gap : 0), n = 0;
	for (auto &tm : team) { n += int(tm.size()); if (tm.size() > 1) room -= amp; }
	if (!n) return;
	int most = room, total = 0;
	for (;; most--)
	{
		total = 0;
		for (auto &tm : team) for (auto *g : tm) total += std::min(most, width(g->name));
		if (total <= room || most < 20) break;
	}
	for (auto &tm : team) if (tm.size() > 1) total += amp;
	if (both) total += vw + 4 * gap;
	int x = (cv.w - total) / 2;
	const int y = own ? 40 : 36;
	plate(x, y, total);
	for (int k = 0; k < 2; k++)
	{
		for (size_t i = 0; i < team[k].size(); i++)
		{
			if (i) { put(x + gap, y, "&", false, true); x += amp; }
			const int w = std::min(most, width(team[k][i]->name));
			put_name(x, y, w, team[k][i]->name, team[k][i]->me);
			x += w;
		}
		if (!k && both)
		{
			x += 2 * gap;
			if (big && big != own) draw_text(cv, x, y - (big->cap_h - h) / 2, vs, *big);
			else put(x, y, vs, false, true);
			x += vw + 2 * gap;
		}
	}
}

// ---------------------------------------------------------------- pause menu (U5)
screen make_pause(const pause_state &st)
{
	screen s;
	s.title = "PAUSED";
	tab t;
	t.name = st.game;
	panel game;
	game.title = st.online ? "Online game: still running" : "Game";
	game.r = { 0.0f, 0.0f, 0.5f, 1.0f };
	game.items = { button(ps_resume, "Resume"), slider(ps_volume, "Volume", st.volume, 0, 1, 0.1f), button(ps_shot, "Screenshot"),
	               header("SETTINGS"), button(ps_video, "Video and sound"), button(ps_controls, "Controls"), button(ps_help, "Help: the controls"),
	               header(""), button(ps_quit, st.online ? "Leave the lobby" : "Quit to the game list") };
	if (!st.online) game.items.insert(game.items.begin() + 3, button(ps_photo, "Photo mode"));
	if (st.zoom >= 0) game.items.insert(game.items.begin() + 2, slider(ps_zoom, "Court view", float(st.zoom), 0, 100, 10));
	if (st.online) game.items.insert(game.items.begin() + 3, picker(ps_names, "Player names", names_choices(), st.names));
	if (st.online && st.chat) game.items.insert(game.items.begin() + 1, button(ps_say, "Say something", "T"));
	if (st.online && st.can_kick) game.items.insert(game.items.end() - 1, button(ps_lobby, "Back to the lobby"));
	panel coins;
	coins.title = "Insert a coin";
	coins.r = { 0.52f, 0.0f, 0.48f, 0.22f };
	coins.cols = 2;
	for (int i = 0; i < 4; i++) coins.items.push_back(button(ps_coin0 + i, "Player " + std::to_string(i + 1)));
	panel cab;
	if (st.online)
	{
		// who is there takes the place of what only works offline
		cab.title = st.can_kick ? "Players: pick to remove" : "Players";
		cab.r = { 0.52f, 0.24f, 0.48f, 0.76f };
		t.panels = { game, coins, cab };
		s.tabs = { t };
		update_pause(s, st);
		return s;
	}
	cab.title = "Cabinet";
	cab.r = { 0.52f, 0.24f, 0.48f, 0.76f };
	cab.items = { button(ps_service, "Service credit"), toggle(ps_test, "TEST switch", st.test), button(ps_reset, "Reset the game") };
	if (st.states && !st.online)
	{
		cab.items.push_back(header("SAVE STATE"));
		cab.items.push_back(picker(ps_slot, "Slot", { "1", "2", "3" }, st.slot));
		cab.items.push_back(button(ps_state_save, "Save"));
		cab.items.push_back(button(ps_state_load, "Load"));
	}
	t.panels = { game, coins, cab };
	s.tabs = { t };
	s.fix_focus();
	update_pause(s, st);
	return s;
}

void update_pause(screen &s, const pause_state &st)
{
	if (s.tabs.empty() || s.tabs[0].panels.size() < 3) return;
	// online: nothing that would change the game for the others; the full-screen settings
	// would stop drawing a game that keeps running, so they wait for an offline game
	for (int id : { (int)ps_video, (int)ps_controls, (int)ps_mods, (int)ps_help, (int)ps_service, (int)ps_test, (int)ps_reset })
		if (item *i = s.find(id)) { i->disabled = st.online; }
	for (int p = 0; p < 4; p++)
		if (item *i = s.find(ps_coin0 + p))
		{
			i->disabled = st.online && p > 0;
			// a grid cell shows its label only: the coins waiting go in it
			i->label = (st.online && p == 0 ? std::string("You") : "Player " + std::to_string(p + 1)) + (st.coins[p] ? " +" + std::to_string(st.coins[p]) : "");
		}
	if (item *i = s.find(ps_service)) i->value_text = st.service ? "+" + std::to_string(st.service) : "";
	if (item *i = s.find(ps_test)) i->on = st.test;
	if (item *i = s.find(ps_volume)) i->value = st.volume;
	if (item *i = s.find(ps_zoom)) i->value = float(st.zoom);
	if (item *i = s.find(ps_names)) i->choice = st.names;
	const bool states = st.states && !st.online && s.find(ps_slot);
	if (states)
	{
		const int n = std::clamp(st.slot, 0, 2);
		const std::string &in = st.slots[n];
		if (item *i = s.find(ps_slot)) i->choice = n;
		if (item *i = s.find(ps_state_load)) { i->disabled = in.empty(); i->value_text = in.empty() ? "empty" : in; }
	}
	panel &cab = s.tabs[0].panels[2];
	if (st.online)
	{
		const int px = int(s.panel_rect(2).w) - 30;
		const int id = cab.focus >= 0 && cab.focus < int(cab.items.size()) ? cab.items[size_t(cab.focus)].id : 0;
		cab.items.clear();
		for (auto &p : st.people)
		{
			const std::string l = (p.place < 4 ? "P" + std::to_string(p.place + 1) + "  " : std::string("Watching: ")) + p.name;
			item b = st.can_kick && !p.me ? button(ps_person0 + p.place, l, p.status) : row(l, p.me ? "you" : p.status);
			cab.items.push_back(b);
		}
		if (st.watching)
			for (int k = 0; k < 4; k++) if (st.open_seats >> k & 1) cab.items.push_back(button(ps_seat0 + k, "Play as P" + std::to_string(k + 1)));
		cab.items.push_back(label(""));
		add_text(cab.items, "Online, the game goes on while this menu is open. Greyed: offline only.", px, 5);
		for (size_t k = 0; id && k < cab.items.size(); k++) if (cab.items[k].id == id) cab.focus = int(k);
		s.fix_focus();
		return;
	}
	while (cab.items.size() > (states ? 7u : 3u)) cab.items.pop_back();
	cab.items.push_back(label(""));
	const int px = int(s.panel_rect(2).w) - 30;
	if (st.online) add_text(cab.items, "Online, the game goes on while this menu is open. Greyed: offline only.", px, 5);
	else add_text(cab.items, "The game waits while this menu is open. Coins go in when it resumes.", px, 5);
	s.fix_focus();
}

} // namespace ui
