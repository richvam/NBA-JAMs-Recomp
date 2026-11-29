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
#include <vector>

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

// What a panel button asks the app to do (D3). Each is something the pause menu or a key
// already does, so the app runs the same code; none is game input.
enum panel_action
{
	pa_none, pa_pause, pa_resume, pa_shot, pa_save, pa_load, pa_slot, pa_reset, pa_quit,
	pa_look, pa_shape, pa_scaling, pa_scanlines, pa_volume_down, pa_volume_up,
	pa_online_menu, pa_leave,   // D4
};

// D5: a row of the Info page, from a Lua mod's nba.panel(label, value, color)
struct panel_info_row
{
	std::string label, value;
	uint32_t color = 0xffffffff;
	bool operator==(const panel_info_row &) const = default;
};

// The Info page as the game's own stats screen (from nba.panel_box): the score and a title
// across the top, team 1 (players 1-2) in blue on the left and team 2 in red on the right,
// one row per stat with a value for each player. In each team the larger number of a row is
// green, or red for a row marked `low` (injuries, turnovers: more is worse).
struct panel_box
{
	bool on = false;
	std::string title;                  // "1ST QTR  2:41"
	int score[2] = { 0, 0 };
	std::string names[4], who[4];       // who: "P1", "CPU"...
	struct row
	{
		std::string label, v[4];
		bool low = false;
		bool operator==(const row &) const = default;
	};
	std::vector<row> rows;
	bool operator==(const panel_box &) const = default;
};

// What the app tells the panel each frame, to draw the pages
struct panel_state
{
	bool in_game = false, paused = false, online = false;
	bool states = false;            // save states are on and the game is offline
	int slot = 0;                   // 0..2
	std::string slot_info[3];       // when each slot was saved, "" empty
	std::string look, shape, scaling;
	int scanlines = 60, volume = 80;   // percent
	// D4: the Online page
	bool at_menu = false;           // the game list is up: the online menu can open
	int net = 0;                    // 0 not online, 1 in the lobby, 2 in an online game
	std::vector<std::string> online_lines;   // role, code, players and pings, delay
	bool desync = false;
	// D5: the Info page
	std::vector<panel_info_row> info;
	panel_box box;
	bool operator==(const panel_state &) const = default;
};

class panel
{
public:
	panel() : m_cv(320, 240) {}
	// the screen's size in pixels: the picture keeps 240 lines and the screen's shape
	void set_size(int px_w, int px_h);
	// one line at the top: what the main screen is doing ("In a game: NBA JAM T.E.")
	void set_status(const std::string &s);
	void set_state(const panel_state &st);
	// the buttons tapped since the last call, oldest first
	std::vector<panel_action> take_actions();
	void touch(const panel_touch &t);
	// redraws when something changed; true when the picture is new
	bool draw(unsigned now_ms);
	const canvas &image() const { return m_cv; }
	panel_page page() const { return m_page; }
	int taps() const { return m_taps; }
	static const char *page_name(panel_page p);
	// where a page's tab is, in picture pixels (for tests)
	void tab_rect(panel_page p, int &x, int &y, int &w, int &h) const;
	// where a button of the page on show is, from the last draw; false when it is not there
	bool button_rect(panel_action a, int &x, int &y, int &w, int &h) const;
private:
	canvas m_cv;
	std::string m_status;
	panel_page m_page = pp_game;
	panel_state m_st;
	struct hit { int x, y, w, h, id; bool enabled; };   // id: a panel_action, or kTab + page
	std::vector<hit> m_hits;     // what can be tapped, from the last draw
	std::vector<panel_action> m_actions;
	int m_confirm = pa_none;     // Quit or Leave was tapped once: the next tap on it does it
	static constexpr int kTab = 1000;
	int m_pressed = -1;          // the hit id under a finger, -1 none
	long long m_finger = -1;     // the finger that pressed it
	int m_taps = 0;
	bool m_dirty = true;
	int hit_at(float fx, float fy) const;
	void layout();
	void draw_box(canvas &cv) const;
	void button(int col, int row, int cols, panel_action a, const std::string &label, bool enabled);
};
