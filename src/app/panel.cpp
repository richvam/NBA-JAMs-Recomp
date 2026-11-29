// panel.cpp - the second-screen panel (docs/DUALSCREEN.md, D2). See panel.h.
#include "panel.h"
#include "ui/lettering.h"
#include <algorithm>
#include <cmath>

static const int kLines = 240, kTabH = 40;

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
}

void panel::set_status(const std::string &s)
{
	if (s == m_status) return;
	m_status = s;
	m_dirty = true;
}

void panel::tab_rect(panel_page p, int &x, int &y, int &w, int &h) const
{
	x = m_cv.w * int(p) / pp_count;
	w = m_cv.w * (int(p) + 1) / pp_count - x;
	y = m_cv.h - kTabH;
	h = kTabH;
}

int panel::tab_at(float fx, float fy) const
{
	if (fx < 0 || fx >= 1 || fy < 0 || fy >= 1) return -1;
	if (int(fy * m_cv.h) < m_cv.h - kTabH) return -1;
	return std::clamp(int(fx * float(int(pp_count))), 0, pp_count - 1);
}

void panel::touch(const panel_touch &t)
{
	switch (t.kind)
	{
		case panel_touch::down:
			m_taps++;
			m_finger = t.id;
			m_pressed = tab_at(t.x, t.y);
			m_dirty = true;
			break;
		case panel_touch::move:
			if (t.id == m_finger && m_pressed >= 0 && tab_at(t.x, t.y) != m_pressed) { m_pressed = -1; m_dirty = true; }
			break;
		case panel_touch::up:
			if (t.id != m_finger) break;
			// a tab is chosen when the finger lifts on the tab it went down on
			if (m_pressed >= 0 && tab_at(t.x, t.y) == m_pressed) m_page = panel_page(m_pressed);
			m_pressed = -1;
			m_finger = -1;
			m_dirty = true;
			break;
	}
}

bool panel::draw(unsigned now_ms)
{
	(void)now_ms;
	if (!m_dirty) return false;
	m_dirty = false;
	canvas &cv = m_cv;
	using namespace ui;
	cv.fill(0, 0, cv.w, cv.h, 0xff10141c);
	// the status line
	cv.fill(0, 0, cv.w, 22, 0xff1c2433);
	draw_text(cv, 6, 6, fit_px(m_status.empty() ? "NBA JAM Recomp" : m_status, cv.w - 12, face::note), face::note, ink_of(0xffd0d8e8));
	// the page
	draw_text(cv, 10, 34, page_name(m_page), face::title, ink_of(0xffffc040));
	int y = 34 + text_h(face::title) + 12;
	for (const std::string &l : wrap_px("This page gets its buttons in the next update. Tap the tabs below to switch pages.", cv.w - 20, face::list, 4))
	{
		draw_text(cv, 10, y, l, face::list, ink_of(0xffe0e0e0));
		y += text_h(face::list) + 5;
	}
	draw_text(cv, 10, cv.h - kTabH - text_h(face::note) - 6, "Taps: " + std::to_string(m_taps), face::note, ink_of(0xff8090a8));
	// the tabs
	for (int p = 0; p < pp_count; p++)
	{
		int x, ty, w, h;
		tab_rect(panel_page(p), x, ty, w, h);
		uint32_t const bg = p == m_pressed ? 0xff3a5a90 : p == m_page ? 0xff2a3a58 : 0xff182030;
		cv.fill(x, ty, w, h, bg);
		cv.frame(x, ty, w, h, 0xff40506c);
		if (p == m_page) cv.fill(x + 1, ty, w - 2, 3, 0xffffc040);
		std::string const n = fit_px(page_name(panel_page(p)), w - 6, face::list);
		draw_text(cv, x + (w - text_w(n, face::list)) / 2, ty + (h - text_h(face::list)) / 2, n, face::list, ink_of(p == m_page ? 0xffffffff : 0xffa0a8b8));
	}
	return true;
}
