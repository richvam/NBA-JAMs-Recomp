// panel.cpp - the second-screen panel (docs/DUALSCREEN.md, D2 and D3). See panel.h.
#include "panel.h"
#include "ui/lettering.h"
#include <algorithm>
#include <cmath>

static const int kLines = 240, kTabH = 40, kTop = 22, kGap = 6;

const char *panel::page_name(panel_page p)
{
	static const char *n[pp_count] = { "Game", "Online", "Info", "Video" };
	return p >= 0 && p < pp_count ? n[p] : "";
}

void panel::set_size(int px_w, int px_h)
{
	if (px_w <= 0 || px_h <= 0) return;
	int const w = std::clamp(int(std::lround(double(kLines) * px_w / px_h)), 160, 960);
	if (w == m_cv.w) return;
	m_cv = canvas(w, kLines);
	m_dirty = true;
	layout();
}

void panel::set_status(const std::string &s)
{
	if (s == m_status) return;
	m_status = s;
	m_dirty = true;
}

void panel::set_state(const panel_state &st)
{
	if (st == m_st) return;
	if (!st.in_game && !st.net) m_confirm = pa_none;
	m_st = st;
	m_dirty = true;
	layout();
}

std::vector<panel_action> panel::take_actions()
{
	std::vector<panel_action> a;
	a.swap(m_actions);
	return a;
}

void panel::tab_rect(panel_page p, int &x, int &y, int &w, int &h) const
{
	x = m_cv.w * int(p) / pp_count;
	w = m_cv.w * (int(p) + 1) / pp_count - x;
	y = m_cv.h - kTabH;
	h = kTabH;
}

bool panel::button_rect(panel_action a, int &x, int &y, int &w, int &h) const
{
	for (const hit &b : m_hits)
		if (b.id == int(a)) { x = b.x; y = b.y; w = b.w; h = b.h; return true; }
	return false;
}

// a button in a grid of `cols` columns and four rows between the status line and the tabs
void panel::button(int col, int row, int cols, panel_action a, const std::string &label, bool enabled)
{
	(void)label;
	int const room = m_cv.h - kTop - kTabH - kGap, rh = room / 4;
	int const x0 = kGap + (m_cv.w - kGap) * col / cols, x1 = kGap + (m_cv.w - kGap) * (col + 1) / cols - kGap;
	m_hits.push_back({ x0, kTop + kGap + row * rh, x1 - x0, rh - kGap, int(a), enabled });
}

// where everything is; draw() writes the labels in the same order
void panel::layout()
{
	m_hits.clear();
	for (int p = 0; p < pp_count; p++)
	{
		int x, y, w, h;
		tab_rect(panel_page(p), x, y, w, h);
		m_hits.push_back({ x, y, w, h, kTab + p, true });
	}
	const panel_state &s = m_st;
	if (m_page == pp_game && s.in_game)
	{
		button(0, 0, 2, s.paused ? pa_resume : pa_pause, "", true);
		button(1, 0, 2, pa_shot, "", true);
		button(0, 1, 2, pa_save, "", s.states);
		button(1, 1, 2, pa_load, "", s.states && !s.slot_info[s.slot].empty());
		button(0, 2, 2, pa_slot, "", s.states);
		button(1, 2, 2, pa_reset, "", !s.online);
		button(0, 3, 1, pa_quit, "", true);
	}
	else if (m_page == pp_online)
	{
		if (s.net) button(0, 3, 1, pa_leave, "", true);
		else button(0, 3, 1, pa_online_menu, "", s.at_menu);
	}
	else if (m_page == pp_video)
	{
		button(0, 0, 2, pa_look, "", true);
		button(1, 0, 2, pa_shape, "", true);
		button(0, 1, 2, pa_scaling, "", true);
		button(1, 1, 2, pa_scanlines, "", true);
		button(0, 2, 2, pa_volume_down, "", true);
		button(1, 2, 2, pa_volume_up, "", true);
	}
}

int panel::hit_at(float fx, float fy) const
{
	if (fx < 0 || fx >= 1 || fy < 0 || fy >= 1) return -1;
	int const x = int(fx * m_cv.w), y = int(fy * m_cv.h);
	for (const hit &b : m_hits)
		if (b.enabled && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return b.id;
	return -1;
}

void panel::touch(const panel_touch &t)
{
	switch (t.kind)
	{
		case panel_touch::down:
			m_taps++;
			m_finger = t.id;
			m_pressed = hit_at(t.x, t.y);
			m_dirty = true;
			break;
		case panel_touch::move:
			if (t.id == m_finger && m_pressed >= 0 && hit_at(t.x, t.y) != m_pressed) { m_pressed = -1; m_dirty = true; }
			break;
		case panel_touch::up:
		{
			if (t.id != m_finger) break;
			// chosen when the finger lifts on what it went down on
			int const id = m_pressed >= 0 && hit_at(t.x, t.y) == m_pressed ? m_pressed : -1;
			m_pressed = -1;
			m_finger = -1;
			m_dirty = true;
			if (id < 0) break;
			if (id >= kTab) { m_page = panel_page(id - kTab); m_confirm = pa_none; layout(); break; }
			if ((id == pa_quit || id == pa_leave) && m_confirm != id) { m_confirm = id; break; }   // a second tap does it
			m_confirm = pa_none;
			m_actions.push_back(panel_action(id));
			break;
		}
	}
}

static std::string label_of(panel_action a, const panel_state &s, int confirm)
{
	switch (a)
	{
		case pa_pause: return "Pause menu";
		case pa_resume: return "Resume";
		case pa_shot: return "Screenshot";
		case pa_save: return "Save";
		case pa_load: return "Load";
		case pa_slot: return "Slot " + std::to_string(s.slot + 1) + (s.slot_info[s.slot].empty() ? ": empty" : ": " + s.slot_info[s.slot]);
		case pa_reset: return "Reset";
		case pa_quit: return confirm == pa_quit ? "Tap again to quit" : s.online ? "Leave online game" : "Quit game";
		case pa_look: return "Look: " + s.look;
		case pa_shape: return "Shape: " + s.shape;
		case pa_scaling: return "Scaling: " + s.scaling;
		case pa_scanlines: return "Scanlines " + std::to_string(s.scanlines) + "%";
		case pa_volume_down: return "Volume -";
		case pa_volume_up: return "Volume + (" + std::to_string(s.volume) + "%)";
		case pa_online_menu: return s.at_menu ? "Online menu" : "Online menu (from the game list)";
		case pa_leave: return confirm == pa_leave ? "Tap again to leave" : s.net == 2 ? "Leave the online game" : "Leave the room";
		default: return "";
	}
}

bool panel::draw(unsigned now_ms)
{
	(void)now_ms;
	if (!m_dirty) return false;
	m_dirty = false;
	if (m_hits.empty()) layout();
	canvas &cv = m_cv;
	using namespace ui;
	cv.fill(0, 0, cv.w, cv.h, 0xff10141c);
	// the status line
	cv.fill(0, 0, cv.w, kTop, 0xff1c2433);
	draw_text(cv, 6, 6, fit_px(m_status.empty() ? "NBA JAM Recomp" : m_status, cv.w - 12, face::note), face::note, ink_of(0xffd0d8e8));
	// a page without buttons says why
	std::string note;
	if (m_page == pp_game && !m_st.in_game) note = "Pick a game on the main screen. Its buttons show here while it runs.";
	if (m_page == pp_info && m_st.info.empty())
		note = m_st.in_game ? "No info for this game yet. Turn on the Panel info mod (Lua mods) for the score and clock, or a mod that adds its own rows."
		                    : "Score, clock and what Lua mods add show here during a game.";
	if (!note.empty())
	{
		int y = kTop + 14;
		for (const std::string &l : wrap_px(note, cv.w - 20, face::list, 5))
		{
			draw_text(cv, 10, y, l, face::list, ink_of(0xffe0e0e0));
			y += text_h(face::list) + 5;
		}
	}
	if (m_page == pp_info && !m_st.info.empty())
	{
		// label on the left, value on the right; a row with no value is a heading
		int y = kTop + 8;
		int const lh = text_h(face::list) + 7;
		for (const panel_info_row &r : m_st.info)
		{
			if (y + text_h(face::list) > m_cv.h - kTabH - 4) break;
			if (r.value.empty())
				draw_text(cv, 10, y, fit_px(r.label, cv.w - 20, face::list), face::list, ink_of(0xffffc040));
			else
			{
				std::string const v = fit_px(r.value, (cv.w - 20) * 3 / 5, face::list);
				int const vw = text_w(v, face::list);
				draw_text(cv, 10, y, fit_px(r.label, cv.w - 30 - vw, face::note), face::note, ink_of(0xffa0a8b8));
				draw_text(cv, cv.w - 10 - vw, y, v, face::list, ink_of(r.color | 0xff000000u));
			}
			y += lh;
		}
	}
	if (m_page == pp_online)
	{
		int y = kTop + 8;
		int const bottom = m_cv.h - kTabH - (m_cv.h - kTop - kTabH - kGap) / 4 - 2;
		for (size_t i = 0; i < m_st.online_lines.size() && y + text_h(face::note) < bottom; i++)
		{
			bool const warn = m_st.desync && i + 1 == m_st.online_lines.size();
			draw_text(cv, 10, y, fit_px(m_st.online_lines[i], cv.w - 20, face::note), face::note, ink_of(warn ? 0xffff6060 : i == 0 ? 0xffffc040 : 0xffe0e0e0));
			y += text_h(face::note) + 6;
		}
	}
	for (const hit &b : m_hits)
	{
		bool const tab = b.id >= kTab;
		bool const current = tab && b.id - kTab == m_page;
		uint32_t bg = !b.enabled ? 0xff141820 : b.id == m_pressed ? 0xff3a5a90 : current ? 0xff2a3a58 : tab ? 0xff182030 : 0xff22304a;
		if (b.id == m_confirm) bg = b.id == m_pressed ? 0xffb04040 : 0xff803030;
		cv.fill(b.x, b.y, b.w, b.h, bg);
		cv.frame(b.x, b.y, b.w, b.h, b.enabled ? 0xff40506c : 0xff262c38);
		if (current) cv.fill(b.x + 1, b.y, b.w - 2, 3, 0xffffc040);
		std::string const t = fit_px(tab ? page_name(panel_page(b.id - kTab)) : label_of(panel_action(b.id), m_st, m_confirm), b.w - 8, face::list);
		uint32_t const ink = !b.enabled ? 0xff505868 : current || !tab ? 0xffffffff : 0xffa0a8b8;
		draw_text(cv, b.x + (b.w - text_w(t, face::list)) / 2, b.y + (b.h - text_h(face::list)) / 2, t, face::list, ink_of(ink));
	}
	return true;
}
