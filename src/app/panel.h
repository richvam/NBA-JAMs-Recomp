// panel.h - the second-screen panel (docs/DUALSCREEN.md, phase D2): a picture drawn with the
// menu lettering, sized to the second screen, and the taps on it. Nothing here knows SDL or
// Android: the app shows the picture (an Android Presentation, or --panel-window on a
// computer) and passes touches in through panel_touch_queue. The panel never sends game
// input; its buttons become menu actions (D3), so online play cannot desync through it.
#pragma once
#include "ui/canvas.h"
#include <atomic>
#include <cstdint>
#include <string>

struct panel_touch
{
	enum kind_t : int { down, move, up } kind = down;
	long long id = 0;     // the finger
	float x = 0, y = 0;   // fractions of the panel's width and height
};

// Touches from another thread (Android's UI thread) to the main loop: one writer, one reader,
// no locks. A full queue drops the newest touch; an "up" that is dropped is repaired by
// panel::touch, which treats a "down" of a finger it thinks is held as a new press.
class panel_touch_queue
{
public:
	bool push(const panel_touch &t)
	{
		unsigned const w = m_w.load(std::memory_order_relaxed);
		if (w - m_r.load(std::memory_order_acquire) >= kSize) return false;
		m_q[w % kSize] = t;
		m_w.store(w + 1, std::memory_order_release);
		return true;
	}
	bool pop(panel_touch &t)
	{
		unsigned const r = m_r.load(std::memory_order_relaxed);
		if (r == m_w.load(std::memory_order_acquire)) return false;
		t = m_q[r % kSize];
		m_r.store(r + 1, std::memory_order_release);
		return true;
	}
private:
	static constexpr unsigned kSize = 256;
	panel_touch m_q[kSize];
	std::atomic<unsigned> m_w{ 0 }, m_r{ 0 };
};

enum panel_page { pp_game, pp_online, pp_info, pp_video, pp_count };

class panel
{
public:
	panel() : m_cv(320, 240) {}
	// the screen's size in pixels: the picture keeps 240 lines and the screen's shape
	void set_size(int px_w, int px_h);
	// one line at the top: what the main screen is doing ("In a game: NBA JAM T.E.")
	void set_status(const std::string &s);
	void touch(const panel_touch &t);
	// redraws when something changed; true when the picture is new
	bool draw(unsigned now_ms);
	const canvas &image() const { return m_cv; }
	panel_page page() const { return m_page; }
	int taps() const { return m_taps; }
	static const char *page_name(panel_page p);
	// where a page's tab is, in picture pixels (for tests)
	void tab_rect(panel_page p, int &x, int &y, int &w, int &h) const;
private:
	canvas m_cv;
	std::string m_status;
	panel_page m_page = pp_game;
	int m_pressed = -1;          // the tab under a finger, -1 none
	long long m_finger = -1;     // the finger that pressed it
	int m_taps = 0;
	bool m_dirty = true;
	int tab_at(float fx, float fy) const;
};
