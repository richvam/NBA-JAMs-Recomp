// main.cpp - NBA JAM Recomp: one application for the whole NBA JAM saga.
// Game picker at start-up, SDL2 video/audio/input, per-game NVRAM.
#include "version.h"
#include "paths.h"
#include "news.h"
#include "chat.h"
#include "chat_draw.h"
#include "overlay.h"
#include "games.h"
#include "ui/canvas.h"
#include "ui/gallery.h"
#include "ui/art_view.h"
#include "ui/themes.h"
#include "ui/screens.h"
#include "ui/keyboard.h"
#include "menu_sound.h"
#include "pad_script.h"
#include "ui/ui_sdl.h"
#include "miniz.h"
#include "gl_present.h"
#include "touch_pad.h"
#include "panel.h"
#include "netplay.h"
#include "rollback_machine.h"
#include "nat.h"
#include "mods.h"
#include "state_file.h"
#include "audio_join.h"
#include "mod_draw.h"
#include "controls.h"
#include "shaders.h"
#include "wide_view.h"
#include "photo_cam.h"
#include "frame_guard.h"
#include "replay.h"
#include "file_dialog.h"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <array>
#include <deque>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <ctime>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <mmsystem.h>                 // timeBeginPeriod (the frame rate setting)
#endif

// ---------------------------------------------------------------------------
// configuration (nbajam_recomp.ini next to the executable)
// ---------------------------------------------------------------------------
struct key_map
{
	SDL_Scancode up, down, left, right, shoot, pass, turbo, start, coin;
	SDL_Scancode dribble = SDL_SCANCODE_UNKNOWN;    // turbo twice (double_tap); on no key until one is chosen
};



// ---------------------------------------------------------------------------
// The log file (logs/nbajam_recomp.log in the data folder): everything the program logs
// with SDL_Log, the scripts' messages and the online events, for a bug report. Small on
// purpose: the session before is kept as nbajam_recomp.old.log, a file stops growing at
// LOG_MAX bytes (it then starts over as .old), and the same line repeated is written once
// with a count. Lines before the data folder is known wait in memory.
// ---------------------------------------------------------------------------
namespace applog
{
static constexpr long LOG_MAX = 512 * 1024;
static SDL_mutex *g_mx = nullptr;
static FILE *g_f = nullptr;
static std::string g_path, g_last;
static long g_bytes = 0;
static int g_repeat = 0;
static std::vector<std::string> g_early;
static SDL_LogOutputFunction g_prev = nullptr;
static void *g_prev_data = nullptr;
static const auto g_t0 = std::chrono::steady_clock::now();

static std::string old_path() { return g_path.substr(0, g_path.size() - 4) + ".old.log"; }

static void write_raw(const std::string &line)
{
	if (!g_f) { if (g_early.size() < 300) g_early.push_back(line); return; }
	if (g_bytes > LOG_MAX)
	{
		// full: this one becomes .old, a new one starts
		fclose(g_f);
		std::remove(old_path().c_str());
		std::rename(g_path.c_str(), old_path().c_str());
		g_f = fopen(g_path.c_str(), "w");
		g_bytes = 0;
		if (!g_f) return;
		fputs("(the log was full: the earlier lines are in nbajam_recomp.old.log)\n", g_f);
	}
	g_bytes += long(line.size()) + 1;
	fputs(line.c_str(), g_f);
	fputc('\n', g_f);
	fflush(g_f);
}

static void add(const char *prio, const char *msg)
{
	if (g_mx) SDL_LockMutex(g_mx);
	std::string m = msg;
	if (m == g_last) g_repeat++;
	else
	{
		if (g_repeat) write_raw("        (the line above " + std::to_string(g_repeat) + " more time" + (g_repeat > 1 ? "s" : "") + ")");
		g_repeat = 0;
		g_last = m;
		char t[32];
		double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_t0).count();
		snprintf(t, sizeof t, "%9.3f %s ", sec, prio);
		write_raw(t + m);
	}
	if (g_mx) SDL_UnlockMutex(g_mx);
}

static void SDLCALL sdl_out(void *, int category, SDL_LogPriority priority, const char *message)
{
	static const char *names[] = { "     ", "VERB ", "DEBUG", "INFO ", "WARN ", "ERROR", "FATAL" };
	add(names[std::clamp(int(priority), 0, 6)], message);
	if (g_prev) g_prev(g_prev_data, category, priority, message);   // the console / Android log as before
}

static void line(const char *s) { SDL_Log("%s", s); }

// before anything is logged
// Android can run the program's main again in the same process (the activity is made
// anew, for example when the screen density changes): then all this is already in place,
// and taking sdl_out itself as the previous output would make every line call itself.
static void install()
{
	if (!g_mx) g_mx = SDL_CreateMutex();
	SDL_LogOutputFunction cur = nullptr;
	void *cur_data = nullptr;
	SDL_LogGetOutputFunction(&cur, &cur_data);
	if (cur != sdl_out) { g_prev = cur; g_prev_data = cur_data; }
	SDL_LogSetOutputFunction(sdl_out, nullptr);
	g_mod_log = line;
}

// once the data folder is known: the last session's log becomes .old
static void open(const std::string &data_dir)
{
	std::error_code ec;
	const std::string dir = path_join(data_dir, "logs");
	std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
	const std::string p = path_join(dir, "nbajam_recomp.log");
	if (g_mx) SDL_LockMutex(g_mx);
	if (g_f && g_path == p) { if (g_mx) SDL_UnlockMutex(g_mx); return; }   // main run again (Android): go on in the same file
	if (g_f) { fclose(g_f); g_f = nullptr; }
	g_path = p;
	std::remove(old_path().c_str());
	std::rename(g_path.c_str(), old_path().c_str());
	g_f = fopen(g_path.c_str(), "w");
	if (g_f)
	{
		std::time_t now = std::time(nullptr);
		char stamp[64];
		std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", std::localtime(&now));
		std::string head = std::string("NBA JAM Recomp log, started ") + stamp + " (times in seconds from the start)";
		write_raw(head);
		for (const std::string &l : g_early) write_raw(l);
	}
	g_early.clear();
	if (g_mx) SDL_UnlockMutex(g_mx);
}
}

#ifdef _WIN32
// A crash on Windows writes crashes/NBAJamRecomp-<time>.dmp (a minidump: the threads' stacks
// and the modules) and crashes/NBAJamRecomp-<time>.txt (the exception, where it happened, the
// version) into the data folder, so a crash that cannot be repeated can still be looked at.
// dbghelp.dll is loaded only then; nothing else is done in a crashed process than writing.
static char g_crash_dir[MAX_PATH * 2];
static LONG WINAPI write_crash_dump(EXCEPTION_POINTERS *ep)
{
	if (!g_crash_dir[0]) return EXCEPTION_CONTINUE_SEARCH;
	CreateDirectoryA(g_crash_dir, nullptr);
	SYSTEMTIME t;
	GetLocalTime(&t);
	char base[MAX_PATH * 2 + 64];
	snprintf(base, sizeof base, "%s\\NBAJamRecomp-%04u%02u%02u-%02u%02u%02u", g_crash_dir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	// where: the module the faulting address is in, and the offset into it
	void *at = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;
	char mod[MAX_PATH] = "?";
	HMODULE hm = nullptr;
	if (at && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)at, &hm))
		GetModuleFileNameA(hm, mod, sizeof mod);
	char txt[sizeof base + 8];
	snprintf(txt, sizeof txt, "%s.txt", base);
	if (FILE *f = fopen(txt, "w"))
	{
		fprintf(f, "NBA JAM Recomp %s crashed\nexception 0x%08lX at %p\nmodule %s + 0x%llx\nthread %lu\n", app_version(),
			ep && ep->ExceptionRecord ? (unsigned long)ep->ExceptionRecord->ExceptionCode : 0ul, at, mod,
			(unsigned long long)((const char *)at - (const char *)hm), (unsigned long)GetCurrentThreadId());
		fclose(f);
	}
	if (HMODULE dh = LoadLibraryA("dbghelp.dll"))
	{
		using write_fn = BOOL(WINAPI *)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
		auto fn = reinterpret_cast<write_fn>(reinterpret_cast<void *>(GetProcAddress(dh, "MiniDumpWriteDump")));
		char dmp[sizeof base + 8];
		snprintf(dmp, sizeof dmp, "%s.dmp", base);
		HANDLE h = CreateFileA(dmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (fn && h != INVALID_HANDLE_VALUE)
		{
			MINIDUMP_EXCEPTION_INFORMATION mi{ GetCurrentThreadId(), ep, FALSE };
			fn(GetCurrentProcess(), GetCurrentProcessId(), h, MINIDUMP_TYPE(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules), ep ? &mi : nullptr, nullptr, nullptr);
		}
		if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
	}
	return EXCEPTION_CONTINUE_SEARCH;   // Windows still reports it as before
}
static void install_crash_dumps(const std::string &data_dir)
{
	snprintf(g_crash_dir, sizeof g_crash_dir, "%s\\crashes", data_dir.c_str());
	SetUnhandledExceptionFilter(write_crash_dump);
}
#else
static void install_crash_dumps(const std::string &) {}
#endif

static std::string joined_names(const std::vector<std::string> &v)
{
	std::string s;
	for (const std::string &n : v) s += (s.empty() ? "" : ",") + n;
	return s;
}

static const char *const kNamesIds[3] = { "off", "top", "seats" };
static const char *const kButtonStyleIds[ui::kButtonStyles] = { "letters", "xbox", "playstation" };

struct config
{
	int scale = 0;                // window size in multiples of 400x300; 0 = from the screen size
	bool fullscreen = false;
	bool tv_margins = false;      // the menus inside a TV's safe area: 5 % in from each edge (U7.2)
#ifdef __ANDROID__
	int touch_mode = 0;           // on-screen touch controls (R7.3): 0 automatic, 1 on, 2 off
#else
	int touch_mode = 2;
#endif
	std::string touch_layout;     // touch_layout::save(); empty = the default places
	int dual_screen = 0;          // D1, Android: 0 automatic (the game on the larger screen), 1 this screen, 2 the other screen, 3 one screen only
	bool smooth = false;          // legacy (SDL renderer fallback)
	bool scanlines = false;       // legacy
	int shader = 3;               // 0 sharp, 1 smooth, 2 scanlines, 3 CRT, 4 CRT curved
	view_scaling scaling = view_scaling::fit;     // F5: integer, fit, smooth (view.h)
	float scan_strength = 0.6f;
	int frame_rate = 0;           // 0 original (the game's own ~54.7 Hz), 1 match the display (vsync, a game frame a refresh), 2 smooth (vsync, frames blended)
	bool replay_inputs = true;    // replay_inputs=1: what the players press, at the sides of a replay
	int take_limit = 1, take_count = 1;   // takeover_time, takeover_countdown: seconds, as indexes into ui::takeover_limits() and _counts()
	int replay_buttons = 0;       // replay_buttons=letters, xbox or playstation: how those are drawn (ui::button_style)
	std::vector<std::string> replay_views;   // replay_views=a.lua,b.lua: Lua mods shown over a replay that was recorded without them
	bool perf_hud = false;        // perf_hud=1: frame rate and frame times over the game (F10)
	int player_names = 2;         // player_names=off, top or seats (ui::names_at): names over online games and their replays
	bool mod_messages = false;    // mod_messages=1: what Lua mods log is shown over the game (script errors always are)
	bool frame_log = false;       // frame_time_log=1: one line per 120 game frames in frame_times.log (W5.3)
	int max_wide = 0;             // the widest true widescreen view (W5.2): 0 as wide as the window, 1 16:9, 2 21:9
	int side_fill = 0;            // F8: around a 4:3 picture on a wider screen: 0 black, 1 blurred picture, 2 an overlay
	std::string overlay;          // name of the chosen overlay (overlays/ in the data folder)
	float overlay_opacity = 1.0f; // of overlays with a transparent opening
	view_shape shape = view_shape::original;      // F7: original 4:3, widescreen, full court, stretch (view.h)
	bool full_tall = false;                       // Full court stretched to the height of the window
	std::map<std::string, int> court_view;        // Widescreen: how much of the court each game shows, 0 to 100 (court_view_for); missing: 50
	int zoom_of(const std::string &game) const { auto i = court_view.find(game); return i == court_view.end() ? kCourtNormal : i->second; }
	bool use_opengl = true;
	float volume = 0.8f;
	int chat = 0;                 // N6: online chat over the game from 0 everybody, 1 the players only; 2 off
	bool chat_filter = true;      // rude words as ****
	bool news = true;             // ask the Releases feed for the latest version at start (R2.3)
	bool save_states = true;      // N1.4: Save and Load in the pause menu and on F9, offline only
	int mht_version = 0;          // Maximum Hangtime when both are in roms/: 0 = 1.3, 1 = 1.03
	int net_port = 7845;
	int net_delay = 4;
	bool net_rollback = false;    // N9.2: host tables with rollback instead of lockstep
	std::string net_host;
	std::string net_name;         // the nickname the other players see online
	std::vector<std::string> net_recent;   // hosts joined before, the last one first (U4.2)
	bool net_upnp = true;         // N2.1: ask the router to forward the port when hosting
	bool net_stun = true;         // N2.2: ask a STUN server for this computer's public address (its code)
	std::string net_stun_server = "stun.l.google.com:19302";
	// which cabinet player each controller plays as, by the controller's GUID (missing: its
	// place in the connection order, as before). Lets two controllers sit on players 1 and 3
	// for co-op on one side, or 1 and 2 for head to head.
	std::map<std::string, int> pad_slot;
	int quick_pad = 1;            // quick save / load on a controller: 0 off, 1 Back + L3 (save) / R3 (load), 2 Back + right stick left / right
	int pause_buttons = 0;        // held on a controller to open the pause menu: 0 Start (1 s), 1 Start + Back, 2 L3 + R3 (U5.1)
	bool menu_music = true, menu_sounds = true;   // U6: from the highlighted game's sound board
	float menu_volume = 0.6f;
	std::string pad_profile[4] = { "Default", "Default", "Default", "Default" };   // controller profile of each player
	std::map<std::string, std::array<std::string, 4>> game_profiles;   // per-game override ("" = use pad_profile)
	dip_settings dips;
	key_map keys[4] = {
		{ SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_1, SDL_SCANCODE_5 },
		{ SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_V, SDL_SCANCODE_2, SDL_SCANCODE_6 },
		{ SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_PERIOD, SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_3, SDL_SCANCODE_7 },
		{ SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_J, SDL_SCANCODE_L, SDL_SCANCODE_H, SDL_SCANCODE_SEMICOLON, SDL_SCANCODE_U, SDL_SCANCODE_4, SDL_SCANCODE_8 },
	};
};

static std::string trim(std::string s)
{
	size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

static constexpr int kKeys = 10;
static const char *kNames[kKeys] = { "up", "down", "left", "right", "shoot", "pass", "turbo", "start", "coin", "dribble" };

static const char *const kChatIds[3] = { "all", "players", "off" };
static SDL_Scancode *key_slot(key_map &k, int i)
{
	SDL_Scancode *s[kKeys] = { &k.up, &k.down, &k.left, &k.right, &k.shoot, &k.pass, &k.turbo, &k.start, &k.coin, &k.dribble };
	return s[i];
}
static SDL_Scancode key_at(const key_map &k, int i) { return *key_slot(const_cast<key_map &>(k), i); }
// the key slot of an action in the Controls screen; -1: the shortcuts are on a controller only
static int key_of_action(int a) { return a < kNumButtons ? a : a == A_DRIBBLE ? kNumButtons : -1; }

static void save_config(const std::string &path, config &c)
{
	std::ofstream f(path);
	f << "# NBA JAM Recomp - configuration\n[general]\n# news=1 asks github.com once at start for the latest release (only to tell you; nothing is downloaded)\nnews=" << c.news << "\n# pause_button: held on a controller for the pause menu (Esc and Guide always work): start (one second; a quick press still goes to the game), start+back or l3+r3 (half a second)\npause_button=" << (c.pause_buttons == 2 ? "l3+r3" : c.pause_buttons == 1 ? "start+back" : "start") << "\n# quick_save_pad: controller shortcut for save and load while playing offline: off, back+l3r3 (hold Back, click the left stick to save, the right stick to load) or back+rstick (hold Back, push the right stick left to save, right to load)\nquick_save_pad=" << (c.quick_pad == 2 ? "back+rstick" : c.quick_pad == 1 ? "back+l3r3" : "off") << "\n# save_states=1 adds Save and Load (three slots per game) to the pause menu of an offline game\nsave_states=" << c.save_states << "\n# mht_version: the Maximum Hangtime to play when both are in roms/: 1.3 (built from the source zip) or 1.03 (MAME nbamht.zip, which has the hot spots)\nmht_version=" << (c.mht_version == 1 ? "1.03" : "1.3") << "\n# the menus play the highlighted game's own music and sounds, from its ROMs\nmenu_music=" << c.menu_music << "\nmenu_sounds=" << c.menu_sounds << "\nmenu_volume=" << c.menu_volume << "\n\n[video]\n# scale: size of the window in multiples of 400x300; 0 = chosen from the screen size\nscale=" << c.scale << "\nfullscreen=" << c.fullscreen << "\n# tv_margins=1 keeps the menus 5% in from each edge, for TVs that cut the edges off\ntv_margins=" << c.tv_margins
	  << "\n# shader: 0 sharp, 1 smooth, 2 scanlines, 3 CRT, 4 curved CRT\nshader=" << c.shader
	  << "\n# view: original (4:3), widescreen (more of the court in play; all five games) fullcourt (the whole court in play) or stretch (fills the window, distorted).\nview=" << view_shape_id(c.shape)
	  << "\n# full_court_height: true (its own shape, bars above and below) or stretched (as high as the window; the players look tall)\nfull_court_height=" << (c.full_tall ? "stretched" : "true")
	  << "\n# court_view_<game>: how much of the court Widescreen shows: 0 the closest, 50 as wide as the window, 100 the whole court" << [&] { std::string r; for (const game_info &g : game_list()) r += "\ncourt_view_" + std::string(g.id) + "=" + std::to_string(c.zoom_of(g.id)); return r; }()
	  << "\n# scaling: integer (whole multiples of the game's lines), fit (fills the height, crisp pixels), smooth (fills the height, filtered)\nscaling=" << view_scaling_id(c.scaling) << "\n# frame_time_log=1 writes how long each 120 game frames took to draw to frame_times.log in the data folder\nframe_time_log=" << c.frame_log << "\n# frame_rate: original (the game's own rate, about 54.7 frames a second), display (one game frame each screen refresh, with vsync: on a 60 Hz screen the game runs about 10% faster), smooth (with vsync, at the screen's rate, neighbouring game frames blended; same game speed). Online games always use original\nframe_rate=" << (c.frame_rate == 1 ? "display" : c.frame_rate == 2 ? "smooth" : "original") << "\n# perf_hud=1 shows the frame rate and frame times over the game (F10 switches it)\nperf_hud=" << c.perf_hud << "\n# mod_messages=1 shows what Lua mods report (an alley-oop scored...) at the bottom of the game; the log file has it either way, and script errors always show\nmod_messages=" << c.mod_messages << "\n# player_names: the players' names over online games and their replays: off, top (in the middle under the score) or seats (under each player's plate)\nplayer_names=" << kNamesIds[c.player_names] << "\n# chat: online chat over the game, all (from everybody), players (only from the players) or off; chat_filter=1 shows rude words as ****\nchat=" << kChatIds[c.chat] << "\nchat_filter=" << c.chat_filter << "\n# replay_inputs=1 shows what each player pressed at the sides while a replay plays (I switches it)\nreplay_inputs=" << c.replay_inputs << "\n# replay_buttons: letters (S shoot, P pass, T turbo), xbox or playstation (the buttons they are on in each player's control profile)\nreplay_buttons=" << kButtonStyleIds[c.replay_buttons] << "\n# takeover_time: how long you play when you take over a replay, in seconds: 15, 30, 60 or 0 (no limit)\ntakeover_time=" << ui::takeover_limits()[size_t(c.take_limit)] << "\n# takeover_countdown: the count before it starts, in seconds: 0, 3, 5 or 10\ntakeover_countdown=" << ui::takeover_counts()[size_t(c.take_count)] << "\n# replay_views: Lua mods that only show something (hitboxes.lua...), shown over every replay of a game they are for\nreplay_views=" << joined_names(c.replay_views) << "\n# max_view_width: the widest the Widescreen view gets: widest (as wide as the window, up to 1000 columns), 16:9 or 21:9; a wider window gets sides\nmax_view_width=" << (c.max_wide == 1 ? "16:9" : c.max_wide == 2 ? "21:9" : "widest") << "\n# side_fill: around a 4:3 picture on a wider screen: black, blur (the picture, blurred and dimmed), overlay (an image from overlays/ in the data folder)\nside_fill=" << (c.side_fill == 1 ? "blur" : c.side_fill == 2 ? "overlay" : "black") << "\noverlay=" << c.overlay << "\n# overlay_opacity: 0.1 to 1, for overlays with a transparent opening\noverlay_opacity=" << c.overlay_opacity << "\nscanline_strength=" << c.scan_strength
	  << "\n# opengl=0 uses the basic SDL renderer (no shaders)\nopengl=" << c.use_opengl
	  << "\n\n[touch]\n# touch_controls: auto (on a touch screen while no controller is connected), on or off\ntouch_controls=" << (c.touch_mode == 1 ? "on" : c.touch_mode == 2 ? "off" : "auto")
	  << "\n\n[screens]\n# dual_screen (Android with two screens): auto (the game on the larger screen), this (the screen the app opens on), other, off (one screen only)\ndual_screen=" << (c.dual_screen == 1 ? "this" : c.dual_screen == 2 ? "other" : c.dual_screen == 3 ? "off" : "auto")
	  << "\n# where each control is (x,y as fractions of the window: stick, shoot, pass, turbo, start, coin), then size and opacity\ntouch_layout=" << c.touch_layout
	  << "\n\n[audio]\nvolume=" << c.volume
	  << "\n\n[network]\nport=" << c.net_port << "\ninput_delay=" << c.net_delay << "\n# lockstep or rollback (when hosting)\nnetcode=" << (c.net_rollback ? "rollback" : "lockstep") << "\nupnp=" << c.net_upnp << "\nstun=" << c.net_stun << "\nstun_server=" << c.net_stun_server << "\n# nickname: what the other players see you as online (up to 16 characters)\nnickname=" << c.net_name << "\nlast_host=" << c.net_host << "\nrecent_hosts=" << [&] { std::string r; for (auto &h : c.net_recent) r += (r.empty() ? "" : ",") + h; return r; }()
	  << "\n\n[dips]\nfree_play=" << c.dips.free_play << "\nfour_players=" << c.dips.four_players
	  << "\ncountry=" << c.dips.country << "\nvideo_clips=" << c.dips.video_clips
	  << "\n\n[controllers]\n# profile of each player's pad (files in controller_profiles/, edit them in the Controls menu)\n";
	for (int p = 0; p < 4; p++) f << "p" << (p + 1) << "_profile=" << c.pad_profile[p] << "\n";
	f << "# plays_as=<controller GUID>:<1-4>: the cabinet player a controller plays as (Controls, \"Plays as\")\n";
	for (auto &ps : c.pad_slot) f << "plays_as=" << ps.first << ":" << (ps.second + 1) << "\n";
	f << "# per-game profiles: <game>.p1_profile=... (games: nbajam nbajamte nbajamse nbahangt nbamht)\n";
	for (auto &g : c.game_profiles)
		for (int p = 0; p < 4; p++)
			if (!g.second[size_t(p)].empty()) f << g.first << ".p" << (p + 1) << "_profile=" << g.second[size_t(p)] << "\n";
	f << "\n[keys]\n"
	  << "# SDL key names (https://wiki.libsdl.org/SDL2/SDL_Scancode). dribble: turbo twice quickly, on one key\n";
	for (int p = 0; p < 4; p++)
		for (int i = 0; i < kKeys; i++)
			f << "p" << (p + 1) << "_" << kNames[i] << "=" << SDL_GetScancodeName(*key_slot(c.keys[p], i)) << "\n";
}

static void load_config(const std::string &path, config &c)
{
	std::ifstream f(path);
	if (!f) { save_config(path, c); return; }
	std::string line;
	bool have_view = false;
	int old_aspect = -1;
	while (std::getline(f, line))
	{
		line = trim(line);
		if (line.empty() || line[0] == '#' || line[0] == '[') continue;
		auto eq = line.find('=');
		if (eq == std::string::npos) continue;
		std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
		if (k == "language") continue;       // from older versions: the program is English only for now
		else if (k == "news") c.news = atoi(v.c_str()) != 0;
		else if (k == "save_states") c.save_states = atoi(v.c_str()) != 0;
		else if (k == "mht_version") c.mht_version = v == "1.03" ? 1 : 0;
		else if (k == "quick_save_pad") c.quick_pad = v == "back+rstick" ? 2 : v == "back+l3r3" ? 1 : 0;
		else if (k == "pause_button") c.pause_buttons = v == "l3+r3" ? 2 : v == "start+back" ? 1 : 0;
		else if (k == "pause_buttons") c.pause_buttons = v == "l3+r3" ? 2 : 0;   // before: start+back (the default then, which opens a Windows menu) becomes Start
		else if (k == "menu_music") c.menu_music = atoi(v.c_str()) != 0;
		else if (k == "menu_sounds") c.menu_sounds = atoi(v.c_str()) != 0;
		else if (k == "menu_volume") c.menu_volume = std::clamp(float(atof(v.c_str())), 0.0f, 1.0f);
		else if (k == "scale") c.scale = std::clamp(atoi(v.c_str()), 0, 8);
		else if (k == "fullscreen") c.fullscreen = atoi(v.c_str()) != 0;
		else if (k == "tv_margins") c.tv_margins = atoi(v.c_str()) != 0;
		else if (k == "touch_controls") c.touch_mode = v == "on" ? 1 : v == "off" ? 2 : 0;
		else if (k == "touch_layout") c.touch_layout = v;
		else if (k == "dual_screen") c.dual_screen = v == "this" ? 1 : v == "other" ? 2 : v == "off" ? 3 : 0;
		else if (k == "frame_time_log") c.frame_log = atoi(v.c_str()) != 0;
		else if (k == "perf_hud") c.perf_hud = atoi(v.c_str()) != 0;
		else if (k == "mod_messages") c.mod_messages = atoi(v.c_str()) != 0;
		else if (k == "chat") { for (int i = 0; i < 3; i++) if (v == kChatIds[i]) c.chat = i; }
		else if (k == "chat_filter") c.chat_filter = atoi(v.c_str()) != 0;
		else if (k == "player_names") { for (int i = 0; i < 3; i++) if (v == kNamesIds[i]) c.player_names = i; }
		else if (k == "replay_inputs") c.replay_inputs = atoi(v.c_str()) != 0;
		else if (k == "takeover_time") { for (size_t i = 0; i < ui::takeover_limits().size(); i++) if (atoi(v.c_str()) == ui::takeover_limits()[i]) c.take_limit = int(i); }
		else if (k == "takeover_countdown") { for (size_t i = 0; i < ui::takeover_counts().size(); i++) if (atoi(v.c_str()) == ui::takeover_counts()[i]) c.take_count = int(i); }
		else if (k == "replay_views") { c.replay_views.clear(); std::stringstream vs(v); for (std::string n; std::getline(vs, n, ',');) if (!n.empty()) c.replay_views.push_back(n); }
		else if (k == "replay_buttons") { for (int i = 0; i < ui::kButtonStyles; i++) if (v == kButtonStyleIds[i]) c.replay_buttons = i; }
		else if (k == "frame_rate") c.frame_rate = v == "display" ? 1 : v == "smooth" ? 2 : 0;
		else if (k == "nickname") c.net_name = netplay::clean_name(v);
		else if (k == "max_view_width") c.max_wide = v == "16:9" ? 1 : v == "21:9" ? 2 : 0;
		else if (k == "smooth") c.smooth = atoi(v.c_str()) != 0;
		else if (k == "scanlines") c.scanlines = atoi(v.c_str()) != 0;
		else if (k == "shader") c.shader = std::clamp(atoi(v.c_str()), 0, kNumShaders - 1);
		else if (k == "full_court_height") c.full_tall = v == "stretched";
		else if (k.rfind("court_view_", 0) == 0) c.court_view[k.substr(11)] = std::clamp(atoi(v.c_str()), 0, 100);
		else if (k == "view") { view_shape_from_id(v.c_str(), c.shape); have_view = true; }
		else if (k == "scaling") view_scaling_from_id(v.c_str(), c.scaling);
		else if (k == "side_fill") { c.side_fill = v == "blur" ? 1 : (v == "overlay" || v == "bezel") ? 2 : 0; if (v == "bezel" && c.overlay.empty()) c.overlay = "bezel"; }
		else if (k == "overlay") c.overlay = v;
		else if (k == "overlay_opacity") c.overlay_opacity = std::clamp(float(atof(v.c_str())), 0.1f, 1.0f);
		// settings of versions before W1. aspect= becomes the nearest new shape unless view= is there.
		// integer_scale= is not carried over: it was the old default, and Fit is the new one.
		else if (k == "aspect") old_aspect = std::clamp(atoi(v.c_str()), 0, 3);
		else if (k == "integer_scale") continue;
		else if (k == "scanline_strength") c.scan_strength = std::clamp(float(atof(v.c_str())), 0.0f, 1.0f);
		else if (k == "opengl") c.use_opengl = atoi(v.c_str()) != 0;
		else if (k == "port") c.net_port = std::clamp(atoi(v.c_str()), 1024, 65535);
		else if (k == "input_delay") c.net_delay = std::clamp(atoi(v.c_str()), 1, 10);
		else if (k == "netcode") c.net_rollback = v == "rollback";
		else if (k == "last_host") c.net_host = v;
		else if (k == "upnp") c.net_upnp = atoi(v.c_str()) != 0;
		else if (k == "stun") c.net_stun = atoi(v.c_str()) != 0;
		else if (k == "stun_server") c.net_stun_server = v;
		else if (k == "recent_hosts")
		{
			c.net_recent.clear();
			size_t a = 0;
			while (a <= v.size() && c.net_recent.size() < 5)
			{
				size_t b = v.find(',', a);
				std::string h = trim(v.substr(a, b == std::string::npos ? std::string::npos : b - a));
				if (!h.empty()) c.net_recent.push_back(h);
				if (b == std::string::npos) break;
				a = b + 1;
			}
		}
		else if (k == "plays_as")
		{
			size_t const colon = v.rfind(':');
			if (colon != std::string::npos && colon > 0)
			{
				int const n = atoi(v.c_str() + colon + 1);
				if (n >= 1 && n <= 4) c.pad_slot[v.substr(0, colon)] = n - 1;
			}
		}
		else if (k == "volume") c.volume = std::clamp(float(atof(v.c_str())), 0.0f, 1.0f);
		else if (k == "free_play") c.dips.free_play = atoi(v.c_str()) != 0;
		else if (k == "four_players") c.dips.four_players = atoi(v.c_str()) != 0;
		else if (k == "country") c.dips.country = std::clamp(atoi(v.c_str()), 0, 2);
		else if (k == "video_clips") c.dips.video_clips = atoi(v.c_str()) != 0;
		else if (k.size() > 11 && k.substr(k.size() - 11, 2) == ".p" && k.substr(k.size() - 8) == "_profile" && k[k.size() - 9] >= '1' && k[k.size() - 9] <= '4')
		{
			if (valid_profile_name(v)) c.game_profiles[k.substr(0, k.size() - 11)][size_t(k[k.size() - 9] - '1')] = v;
		}
		else if (k.size() == 10 && k[0] == 'p' && k.substr(2) == "_profile" && k[1] >= '1' && k[1] <= '4') { if (valid_profile_name(v)) c.pad_profile[k[1] - '1'] = v; }
		else if (k.size() > 3 && k[0] == 'p' && k[2] == '_')
		{
			int p = k[1] - '1';
			if (p < 0 || p > 3) continue;
			for (int i = 0; i < kKeys; i++)
				if (k.substr(3) == kNames[i])
				{
					SDL_Scancode sc = SDL_GetScancodeFromName(v.c_str());
					if (sc != SDL_SCANCODE_UNKNOWN) *key_slot(c.keys[p], i) = sc;
				}
		}
	}
	if (!have_view && old_aspect >= 0) c.shape = view_shape_from_old_aspect(old_aspect);
}

// ---------------------------------------------------------------------------
// small software text renderer
// ---------------------------------------------------------------------------
static const char *shader_name(int i)
{
	static const char *en[] = { "Sharp (pixel perfect)", "Smooth", "Scanlines", "CRT", "Curved CRT" };
	i = std::clamp(i, 0, kNumShaders - 1);
	return en[i];
}

// ---------------------------------------------------------------------------
// application
// ---------------------------------------------------------------------------
class app
{
public:
	int run();
	void show_gallery() { m_gallery = true; }      // --ui-gallery: the widget gallery instead of the menu
	void show_rom_art() { m_rom_art = true; }      // --rom-art: what the art reader finds in the ROMs
private:
	bool m_gallery = false, m_rom_art = false;
public:
	// --pad-script <file>: the controller-only audit (U7.1). A virtual controller follows the
	// script and the keyboard is ignored.
	void use_pad_script(const std::string &path) { m_script_path = path; }
	void use_panel_window() { m_panel_window = true; }
private:
	std::string m_script_path;
	pad_script m_script;
	bool m_scripted = false;
	SDL_Joystick *m_vpad = nullptr;
	unsigned m_script_t0 = 0;
	int m_script_pass = 0, m_script_fail = 0;
	bool start_pad_script();
	void script_tick();
	const char *screen_name() const;
	void gallery_loop();
	void rom_art_loop();
	enum class screen { menu, settings, net_menu, net_lobby, game, about, mods, mod_detail, controls, news, pause, touch_arrange, replays, photo };
	// on-screen touch controls (R7.3)
	touch_pad m_touch;
	// D2: the second-screen panel (docs/DUALSCREEN.md): an Android Presentation, or on a
	// computer a second window with --panel-window
	panel m_panel;
	bool m_panel_window = false;
	SDL_Window *m_panel_win = nullptr;
	unsigned m_panel_shown = 0;               // when the panel's picture was last sent out
	bool m_panel_held = false;                // the mouse is down in the panel window
	void panel_tick();
	void panel_actions();                     // D3: the panel's buttons, run between frames
	int m_panel_slots_for = -1;               // the game whose slots the panel has read
	unsigned m_panel_online_at = 0;           // D4: when the Online page's lines were made
	int m_panel_online_net = -1;
	std::vector<std::string> m_panel_online;
	void next_look();
	void next_scaling();
	void next_shape();
	void next_scanlines();
	void change_volume(int dir);
	bool panel_event(const SDL_Event &e);     // true: the event was the panel window's
	std::string m_hud_key;                 // what the touch layer last drawn showed
	bool touch_shown() const;
	void update_hud(bool touch);
	void draw_chat_plain(int ww, int wh, const view_rect &at);
	void touch_arrange_frame();

	void open_window();
	void present(const u32 *pixels, int w, int h, bool game);
	void menu_frame();
	void settings_frame();
	// the screens rebuilt on the menu toolkit (roadmap U3): the game picker and Settings
	ui::input m_ui_in;
	ui::screen m_picker, m_settings, m_mods_scr, m_ctl_scr, m_online_scr, m_lobby_scr, m_about_scr, m_news_scr;
	// menu music and sounds (U6)
	std::unique_ptr<menu_sound> m_msound;
	bool ui_next(ui::event &ev);       // the next menu event, with its sound
	// the pause menu (U5)
	ui::screen m_pause_scr;
	screen m_back_to = screen::menu;   // where Settings, Controls, Lua mods and About return: the picker, or the pause menu
	int m_coin_pulse[4] = { 0, 0, 0, 0 }, m_service_pulse = 0;   // coins from the menu: 8 frames each, the coin held for 4 of them
	unsigned m_combo_since = 0;
	static constexpr unsigned kStartHoldMs = 1000;   // Start held this long opens the pause menu
	unsigned m_start_since[4] = {};    // when Start went down on each controller (0: up)
	bool m_start_used[4] = {};         // that press opened the pause menu: nothing for the game
	int m_start_pulse[4] = {};         // frames of Start still to give the game after a quick press
	bool m_combo_wait = false;         // the shortcut acted: wait for its buttons to be let go
	bool m_menu_guide = false;
	bool pause_held(SDL_GameController *c);
	bool pause_shortcut();
	void open_pause();
	// photo mode (W7.2): an offline game or a replay stands still, and a flat camera goes over the court
	struct photo_state
	{
		bool replay = false;
		std::vector<u8> here;                    // offline: the game as it was, to go on from
		std::vector<u32> here_frame;             // and the picture it showed
		u32 here_hash = 0;
		cabinet_inputs here_in;                  // and what was pressed
		int step = 0;                            // frames looked ahead, or below 0 back (offline)
		int want = 0;                            // where the timeline is held
		bool wanted = false, line_drag = false;  // it is held, and moves with the mouse or finger
		long long line_finger = -1;
		int line_end = 0;                        // the timeline's right end while it is held
		int hold = 0;                            // LB or RB held: -1, 1
		unsigned hold_since = 0, hold_last = 0;
		std::vector<std::vector<u8>> marks;      // the game at step 0, MARK, 2 * MARK...
		std::vector<u32> px;                     // the picture: the whole court, or the game's own screen
		int w = 0, h = 0;
		bool court = false, score = true, bar = true, stale = false;
		int look = 0;
		photo_cam cam;
		double game_x = -1;                      // where the game's own camera was put: it is followed until the picture is moved
		unsigned last = 0;
		bool drag = false;                       // the mouse holds the picture
		struct finger { long long id; float x, y; };
		std::vector<finger> fingers;
		std::string bar_key;                     // what the bar last drawn showed
		std::vector<ui::bar_spot> spots;
		int bar_scale = 1;                       // window pixels a pixel of the bar
		canvas bar_cv{ 1, 1 };
	} m_photo;
#ifdef __ANDROID__
	static constexpr int PHOTO_MARK = 30;        // half the memory: about 5 MB each
#else
	static constexpr int PHOTO_MARK = 15;
#endif
	static constexpr int PHOTO_MOST = 600;
	// the last ten seconds of an offline game: what was pressed in each frame, and the machine
	// before every PHOTO_MARK-th, so that photo mode can go back and run up to any of them
	static constexpr int PHOTO_BACK = 547, PHOTO_SECOND = 55;
	struct past_frames
	{
		std::deque<cabinet_inputs> in;
		std::deque<std::vector<u8>> marks;       // marks[k]: before in[k * PHOTO_MARK]
		void clear() { in.clear(); marks.clear(); }
	} m_past;
	void past_note(const cabinet_inputs &in);    // just before a frame runs with these
	int past_back() const { return std::min(PHOTO_BACK, std::max(0, int(m_past.in.size()) - 1)); }
	void photo_line(double x, int ww);           // the timeline is held at this column of the window
	void open_photo();
	void close_photo();                          // the game is exactly as it was
	void photo_take();                           // draws the picture of this moment
	void photo_follow(int ww, int wh);
	void photo_step(int dir);                    // frames on or back
	void photo_do(int id);                       // a ui::photo_bar_id
	void photo_bar_draw(int ww, int wh);
	void photo_present(int ww, int wh, bool save);
	bool photo_event(const SDL_Event &e);        // true: it was for photo mode
	void photo_window(int &ww, int &wh) const;
	void photo_frame();
	void resume_game();
	bool pause_frame();
	bool step_game(bool menu_open);
	cabinet_inputs menu_inputs();
	void add_pulses(cabinet_inputs &in);
	int m_edit_what = 0;               // online: 1 the address is being typed, 2 the port, 3 the nickname
	bool m_edit_join = false;          // join as soon as the address is typed
	enum class after_name { nothing, host, join };
	after_name m_after_name = after_name::nothing;   // what the player chose before a nickname was asked for
	int m_about_player = 0;
	bool m_news_shown = false;         // the News screen was built with a release to show
	void ui_show(ui::screen &s);
	ui::about_state about_now();
	ui::mods_state mods_now();
	view_rect m_ui_shown;                 // where the menu picture is in the window, for the mouse
	int m_ui_ww = 1, m_ui_wh = 1;
	void ui_frame_begin();
	ui::picker_state picker_now();
	ui::settings_state settings_now();
	void apply_settings(const ui::settings_state &want);
	void open_online();
	// the theme follows the highlighted game, with a cross-fade (U2.3)
	std::map<std::string, rom_art::art_set> m_arts;
	ui::theme m_theme, m_theme_from, m_theme_to;
	int m_theme_w = 0;
	std::string m_theme_game;
	unsigned m_theme_start = 0;
	bool m_theme_fading = false;
	const rom_art::art_set *art_of(const std::string &game_id);
	void follow_theme(const std::string &game_id, unsigned now);
	void net_menu_frame();
	void net_lobby_frame();
	ui::lobby_state lobby_now();
	u32 games_here() const;
	void net_load();
	void net_give_state();
	void net_pause(ui::pause_state &st);
	int m_kick_place = -1;
	void draw_player_names(canvas &cv);
	ui::theme m_names_theme;             // of the running game (m_theme is the menus')
	int m_names_game = -1;
	cabinet_inputs net_seat_input(cabinet_inputs in);
	int m_lobby_pick = -1;               // host: the place of who is being moved
	bool m_lobby_voting = false, m_to_lobby = false;   // m_to_lobby: stop_game() keeps the online session
	int m_seat_start = 0;                // frames: Start is pressed for a player who has just got a seat
	bool m_wish_held = false;
	void about_frame();
	void mods_frame();
	void controls_frame();
	void apply_setup(const import_result &r);
	bool game_frame(int steps = 1, float blend = 1.0f);   // returns true when an emulated frame was run
	// the frame rate setting: the game's last two pictures (before any overlay), for blending
	std::vector<u32> m_pic[2];
	int m_pic_cur = 0, m_pic_w = 0, m_pic_h = 0;
	int m_pic_age = 2, m_pic_pan = 0, m_pic_crop = 0, m_pic_top = 0; // the newest: for draw_mod_overlay
	bool m_pic_pair = false;           // both pictures are there and the same size
	void keep_picture(bool ran);
	void draw_still_wide();                      // a new wide view's first picture while the game stands still
	int m_vsync = -1;                  // as last set: -1 not yet, 0 off, 1 on
	void set_vsync(bool on);
	double display_hz() const;
	double m_audio_ratio = 1.0, m_audio_frac = 0.0;   // game sound squeezed when the game runs at the display's rate
	double m_acc = 0.0;                // Smooth: game time not yet run, in seconds
	bool start_game(int index, bool net_client = false, const replay *from = nullptr);
	// N5.4: replays (replay.h). Every game is recorded from power-on and kept in
	// replays/<game>/ when it ends; replays from others go to replays/imported/.
	replay m_rec;
	bool m_rec_on = false;             // this game is being recorded
	bool m_rec_new = false;            // its first frame has not run: what it starts with is still to be noted
	bool m_rec_reset = false;          // the game was reset since the last frame
	std::string m_rec_path;
	struct rec_slot { bool ok = false, reset = false; u32 hash = 0; replay rec; } m_rec_slot[3];   // the recording as it was when each slot was saved
	void reset_game();
	void rec_begin();
	void rec_frame(const cabinet_inputs &in);
	void rec_save(u32 end_hash);
	// watching one
	enum class watch { toggle, back, forward, back_far, forward_far, slower, faster, step_back, step_forward, take_over, menu, bar, inputs, style };
	replay_player m_play;
	bool m_guest = false;              // the game was started from a replay: its NVRAM is not this player's
	bool m_watch_paused = false, m_watch_quiet = false, m_watch_drift_said = false;
	int m_watch_speed = 2;             // index into ui::watch_speeds()
	double m_watch_acc = 0.0;
	unsigned m_watch_hud_until = 0;
	std::string m_watch_path;
	std::vector<watch> m_watch_cmds;
	bool start_replay(const std::string &path);
	void do_watch(watch w);
	void watch_seek(u32 frame);
	bool watch_step();
	bool watch_key(SDL_Keycode k, Uint16 mod);
	bool watch_button(int button);
	void watch_touch(float px, float py);              // a click or tap, in window units
	bool m_watch_bar = true;           // the controls are shown under the picture
	std::vector<ui::bar_spot> m_watch_spots;
	int m_watch_cw = 400, m_watch_ch = 254;            // the canvas the spots are on
	// Taking over: the replay stays loaded (m_play holds the moment), the game runs with this
	// player's inputs for one seat and the recorded ones for the others, and it can go back
	enum class take { off, setup, count, playing, over } m_take = take::off;
	int m_take_player = -1;            // 0-3; -1: not chosen yet for this replay
	bool m_take_keep = false;          // Keep playing: this try has no limit any more
	u32 m_take_frames = 0;             // played in this try
	unsigned m_take_t = 0;             // when the count began, or the time was up
	bool taking() const { return m_take == take::count || m_take == take::playing || m_take == take::over; }
	bool watching() const { return m_play.active() && !taking(); }
	bool take_unlimited() const { return m_take_keep || !ui::takeover_limits()[size_t(m_cfg.take_limit)]; }
	double take_left() const { return ui::takeover_limits()[size_t(m_cfg.take_limit)] - m_take_frames / m_mach->refresh_hz(); }
	unsigned replay_people();
	void take_over();
	void take_begin();
	bool take_back(bool leave);
	bool take_step();
	void draw_take(canvas &cv);
	ui::takeover_state take_state();
	bool take_menu_frame();
	void draw_watch(canvas &cv);
	void draw_watch_inputs(canvas &cv);
	ui::pad_names watch_names(int pad);
	std::vector<ui::replays_state::row::view> watch_views(const std::string &game, const std::string &recorded);
	void set_watch_view(const std::string &file, bool on);
	ui::watch_state watch_now();
	bool watch_menu_frame();
	void show_over_game(ui::screen &scr);
	ui::screen m_watch_scr;
	// the Replays screen
	ui::screen m_replays_scr;
	ui::replays_state m_replays;
	std::vector<std::string> m_replay_files;
	int m_replay_sel = 0;
	void open_replays(const std::string &select = "");
	void replays_frame();
	bool import_replay(const std::string &path);
	void export_replay(const std::string &path);
	void export_to_folder();
	void open_folder(const std::string &dir);
	void poll_dialog();
	file_dialog m_dialog;
	bool m_dialog_saving = false;
	std::string m_export_from, m_export_name;
	void stop_game(bool keep_resume = false);
	void poll_events();
	cabinet_inputs gather_inputs();
	void draw_overlay(canvas &cv);
	void draw_background(canvas &cv);
	// where the picture goes: the game uses the player's settings, menus are always 4:3 and fitted
	view_rect view_for(int win_w, int win_h, int w, int h, bool game) const
	{
		const bool tall = m_cfg.shape == view_shape::full_court && m_cfg.full_tall && m_presenting_wide;
		if (game) return compute_view(win_w, win_h, w, h, tall ? view_shape::stretch : m_cfg.shape, m_cfg.scaling, m_presenting_wide);
		return menu_rect(win_w, win_h, w, h);
	}
	// R7.8: the edges a phone's rounded corners or camera cut into, in drawable pixels
	// (left, top, right, bottom); the menus stay inside them
	int m_safe[4] = { 0, 0, 0, 0 };
	void read_safe_area();
	view_rect menu_rect(int win_w, int win_h, int w, int h) const
	{
		const int l = m_safe[0], t = m_safe[1], r = m_safe[2], b = m_safe[3];
		if (!(l | t | r | b) || win_w - l - r < w || win_h - t - b < h) return menu_view(win_w, win_h, w, h, m_cfg.tv_margins);
		view_rect v = menu_view(win_w - l - r, win_h - t - b, w, h, m_cfg.tv_margins);
		v.x += l; v.y += t;
		return v;
	}
	void say_view(bool scaling_changed);
	void change_court(int dir);                  // [ and ]: closer and wider
	void set_court(const std::string &game, int zoom);
	court_view court_now(const std::string &game, int zoom) const;
	int m_wide_wait = 0;                         // frames until a changed wide view has its first picture
	bool m_wide_asked = false;                   // draw_still_wide was tried for this view
	// overlays / borders (overlay.h)
	std::vector<overlay_entry> m_overlays;
	bool use_overlay(const std::string &name);   // loads it into the presenter; false if it is not there or unreadable
	void next_side_fill();
	void save_screenshot(const u32 *px, int w, int h);
	std::string net_mod_names(const std::string &game_id);
	void refresh_availability();
	// R3.2: ROMs dropped on the window are copied into the ROM folder, then looked for again
	bool rescan_roms(unsigned now);                 // false in a game (the catalog is in use)
	int copy_into_roms(const std::string &from, std::string &err);   // files copied; never overwrites
	int m_dropped = 0;                              // files copied by the drop in progress
	std::string m_drop_err;
	void open_rom_folder(bool folder = false);   // Android: the system file picker (files, or a folder)
	void message(const std::string &m, u32 ms = 2500) { m_message = m; m_message_until = SDL_GetTicks() + ms; }
	std::string nv_path(const game_info &g) const { return path_join(path_join(m_base, "saves"), std::string(g.id) + ".nv"); }

	std::string m_base, m_cfgpath;      // m_base = the user's data folder (paths.h)
	app_paths m_paths;
	// release news (R2.3)
	news_feed m_news;
	news_item m_news_item;          // latest published release, once known
	bool m_news_new = false;        // ...and it is newer than this program
	void poll_news();
	void news_frame();
	void choose_data_folder();
	config m_cfg;
	SDL_Window *m_win = nullptr;
	SDL_Renderer *m_ren = nullptr;
	SDL_Texture *m_tex = nullptr;
	gl_presenter m_gl;
	int m_texw = 0, m_texh = 0;
	SDL_AudioDeviceID m_audio = 0;
	std::vector<SDL_GameController *> m_pads;
	profile_store m_profiles;
	int m_ctl_player = 0, m_ctl_sel = 0, m_ctl_game = -1, m_ctl_scroll = 0;   // m_ctl_game: -1 = all games
	// profile a player's pad uses in a game (-1 = the all-games choice)
	std::string &profile_slot(int game, int player)
	{
		if (game < 0) return m_cfg.pad_profile[player];
		return m_cfg.game_profiles[game_list()[size_t(game)].id][size_t(player)];
	}
	static std::string pad_guid(SDL_GameController *c)
	{
		char g[64] = {};
		SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(SDL_GameControllerGetJoystick(c)), g, sizeof g);
		return g;
	}
	// the cabinet player controller i plays as (Controls, "Plays as"); online the host gives
	// each computer its seat, and the first controller plays it
	int pad_player(size_t i)
	{
		if (m_net_game || i >= m_pads.size()) return int(i);
		auto it = m_cfg.pad_slot.find(pad_guid(m_pads[i]));
		return it == m_cfg.pad_slot.end() ? int(i) : std::clamp(it->second, 0, 3);
	}
	const pad_profile &active_profile(int player)
	{
		const std::string *n = &m_cfg.pad_profile[player];
		if (m_cur_game >= 0)
		{
			auto it = m_cfg.game_profiles.find(game_list()[size_t(m_cur_game)].id);
			if (it != m_cfg.game_profiles.end() && !it->second[size_t(player)].empty() && m_profiles.find(it->second[size_t(player)]) >= 0) n = &it->second[size_t(player)];
		}
		return m_profiles.get(*n);
	}
	int m_capture = -1;                // action waiting for a pad press, -1 = none
	u32 m_capture_until = 0;
	bool m_captured = false;
	pad_input m_capture_in;
	SDL_Scancode m_capture_key = SDL_SCANCODE_UNKNOWN;   // a key was pressed instead
	bool bind_key(int action, SDL_Scancode k);           // false: it cannot be, and why was said
	double_tap m_dribble[4];
	bool m_menu_clear = false;
	std::unique_ptr<game_catalog> m_cat;
	std::unique_ptr<arcade_machine> m_mach;
	// true widescreen (roadmap W3): the wide gameplay picture of the running game, when it has
	// one (Tournament Edition 4.0 and Special Edition) and the shape is Widescreen
	std::unique_ptr<wide_view> m_wide;
	frame_guard m_guard;               // steps the shader down when drawing is too slow (W5.3)
	void guard_frame(double ms, int ww, int wh, int used);
	// R7.6: what a frame costs, in frame_times.log every 120 game frames (frame_time_log=1)
	struct perf_window
	{
		int frames = 0, late = 0, shown = 0;   // shown: game pictures presented (more than frames with Smooth)
		double emu_sum = 0, emu_max = 0, gap_sum = 0, gap_max = 0;
		std::chrono::steady_clock::time_point last{};
	} m_perf;
	// the frame time display (F10, Settings > Video "Show frame times"): the last kHud game
	// frames, for its graph, and the frame rate over the last half second
	static constexpr int kHud = 120;
	struct perf_hud
	{
		float gap[kHud] = {}, emu[kHud] = {};
		int at = 0, count = 0, frames = 0;
		double fps = 0;
		std::chrono::steady_clock::time_point since{};
	} m_hud;
	void draw_perf_hud(canvas &cv);
	unsigned m_slow_logged = 0;        // ticks of the last "frames late" log line
	int m_audio_dev_ms = 0;            // the audio device's own buffer
	bool m_power_save = false;         // Android's battery saver: the shader is kept at Smooth at most
	unsigned m_power_checked = 0;
	void perf_frame(double emu_ms, double hz);
	void check_power_save();
	bool m_wide_possible = false;      // the running game can draw it (its symbols are there)
	bool m_presenting_wide = false;    // the picture being presented is the wide one
	int wide_columns() const;          // the view width that fills the window's shape
	void update_wide();                // makes, remakes or drops m_wide to match shape and window
	bool wide_symbols_of(wide_symbols &ws);
	screen m_screen = screen::menu;
	int m_cur_game = -1;
	int m_sel = 0;
	bool m_quit = false, m_paused = false, m_show_help = false, m_test = false, m_shot = false;
	std::string m_message;
	u32 m_message_until = 0;
	std::vector<bool> m_avail;
	std::vector<std::string> m_why;
	bool m_menu_up = false, m_menu_down = false, m_menu_left = false, m_menu_right = false, m_menu_ok = false, m_menu_back = false, m_menu_net = false;
	std::vector<float> m_abuf;
	audio_join m_join;                 // no click where a loaded state's sound starts (N1.2)
	// save states (roadmap N1.4): offline, three slots per game in states/<game>/
	int m_state_slot = 0;
	int m_quick_req = 0;          // 1 save, 2 load: asked by a controller combo, done at the top of the next loop
	int m_quick_prev[4] = {};
	void quick_pad_poll(SDL_GameController *c, size_t i, unsigned &m);
	std::string m_slot_info[3];        // what is in each slot of this game ("" empty)
	std::string slot_path(int n) const;
	void read_slots();
	void save_slot(int n);
	bool load_slot(int n);
	bool write_state(const std::string &path, std::string &err, u32 &hash);
	bool read_state(const std::string &path, std::string &err, u32 &saved, u32 &now);
	bool read_state(const std::vector<u8> &file, std::string &err, u32 &saved, u32 &now);
	bool pack_state(std::vector<u8> &file, std::string &err, u32 &hash);
	// R7.5: the app put away and brought back (phones); the game is kept in states/resume.state
	// in case the system closes the app meanwhile, and goes on from there on the next start
	std::string resume_path() const;
	void went_background();
	void came_foreground();
	void resume_saved_game();

	// Lua mods
	mod_manager m_mods;
	int m_mod_sel = 0, m_mod_row = 0;

	// netplay
	netplay m_net;
	upnp_mapper m_upnp;                // N2.1: the router's port forward while hosting
	u32 m_join_t = 0;                  // when joining started (the hint after a few seconds)
	void net_traversal_start();
	std::string net_code_note(std::string &code, std::string *longer = nullptr);
	std::string note_v4(std::string &code, bool host);
	net_addr m_code4;                         // the IPv4 part of the code last shown
	bool m_editing = false;            // text is being typed: on the on-screen keyboard or a physical one (U4.1)
	ui::keyboard m_kbd;
	std::string &m_edit = m_kbd.text;
	// N6: the chat. What was said since the lobby was entered, and the program's own lines
	struct chat_entry { std::string name, text; u32 color = 0; bool system = false, player = false; unsigned until = 0; };
	std::vector<chat_entry> m_chat;
	std::vector<std::string> m_chat_names;    // whoever has spoken, for the colours
	bool m_chat_typing = false;               // a line is being typed on the keyboard, in the lobby or over the game
	bool m_chat_kbd = false;                  // or on the on-screen keyboard
	bool m_chat_quiet = false;                // the keys go to the game again once all are let go
	char m_chat_first = 0;                    // the key that opened it, whose own letter is not typed
	unsigned m_chat_t = 0;
	screen m_chat_where = screen::menu;
	std::string m_chat_text, m_chat_key;
	std::vector<u8> m_chat_px;
	SDL_Texture *m_chat_tex = nullptr;        // without OpenGL
	void chat_poll();
	void chat_system(const std::string &text);
	void chat_open(char key);
	void chat_close();
	void chat_kbd_close();
	bool chat_opens(const SDL_KeyboardEvent &k) const;
	void chat_type(const SDL_KeyboardEvent &k);
	void chat_say(const std::string &text);
	std::string chat_shown(const std::string &s) const { return m_cfg.chat_filter ? chat::masked(s) : s; }
	std::vector<chat::line> chat_lines(unsigned now) const;
	std::string chat_hint() const;
	void kbd_open(ui::layout l, const std::string &title, const std::string &start, size_t max_len);
	int kbd_step();                    // 0 still typing, 1 OK, 2 cancelled
	bool m_net_game = false;           // current game runs under netplay
	rollback_machine m_rb_game;        // N9.2: rollback, the machine and the Lua mods as rollback_sync sees them
	rollback_sync m_rb;
	bool m_rb_on = false;              // m_rb started for the current online game
	u32 m_rb_tick = 0;
	bool step_rollback(const cabinet_inputs &local);
	std::vector<std::string> m_local_ips;
	net_addr m_local6;                        // this computer's public IPv6 address, if it has one (N2.2)
};

bool app::rescan_roms(unsigned)
{
	if (m_mach) return false;
	if (m_msound) m_msound->silence();       // not while its worker reads a game
	m_cat->rescan();
	refresh_availability();
	m_arts.clear();
	m_theme_game.clear();
	return true;
}

// Copies a dropped file, or every file under a dropped folder, into the ROM folder. A file
// already there with the same name and size is skipped; another with the same name is kept
// and the new one gets a number. ROMs are recognised by their contents, so names do not matter.
int app::copy_into_roms(const std::string &from, std::string &err)
{
	namespace fs = std::filesystem;
	std::error_code ec;
	auto utf8 = [](const fs::path &p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); };
	const fs::path dst = fs::u8path(path_join(m_base, "roms"));
	fs::create_directories(dst, ec);
	const fs::path src = fs::u8path(from);
	if (fs::equivalent(src.parent_path(), dst, ec)) return 0;   // already there
	std::vector<std::pair<fs::path, fs::path>> todo;           // source, name inside roms/
	if (fs::is_directory(src, ec))
	{
		for (auto it = fs::recursive_directory_iterator(src, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
			if (it->is_regular_file(ec)) todo.push_back({ it->path(), fs::relative(it->path(), src.parent_path(), ec) });
	}
	else if (fs::is_regular_file(src, ec)) todo.push_back({ src, src.filename() });
	else { err = "cannot read " + utf8(src.filename()); return 0; }
	int n = 0;
	for (auto &[s, rel] : todo)
	{
		fs::path d = dst / rel;
		fs::create_directories(d.parent_path(), ec);
		if (fs::exists(d, ec))
		{
			if (fs::file_size(d, ec) == fs::file_size(s, ec)) continue;
			for (int k = 2; fs::exists(d, ec); k++) d = dst / rel.parent_path() / fs::u8path(utf8(rel.stem()) + " (" + std::to_string(k) + ")" + utf8(rel.extension()));
		}
		if (fs::copy_file(s, d, fs::copy_options::none, ec)) n++;
		else err = "could not copy " + utf8(s.filename());
	}
	SDL_Log("dropped %s: %d copied into %s", from.c_str(), n, utf8(dst).c_str());
	return n;
}

#ifdef __ANDROID__
#include <jni.h>
// R7.2: the Java side (dist/android/NBAJamActivity.java) copies what was chosen in the system
// file picker into roms/ and reports here, from its own thread; the main loop rescans
static Uint32 g_roms_imported_event = 0;

// D2: the second screen's surface and touches, from Java's UI thread (NBAJamActivity.PanelView)
#include <android/native_window_jni.h>
#include <mutex>
static std::mutex g_panel_mx;                 // guards g_panel_win: Java may take it away at any time
static ANativeWindow *g_panel_win = nullptr;
static int g_panel_w = 0, g_panel_h = 0;      // the surface's size in pixels
static panel_touch_queue g_panel_touches;
extern "C" JNIEXPORT void JNICALL Java_io_github_richvam_nbajam_NBAJamActivity_nativePanelSurface(JNIEnv *env, jclass, jobject surface, jint w, jint h)
{
	std::lock_guard<std::mutex> l(g_panel_mx);
	if (g_panel_win) ANativeWindow_release(g_panel_win);
	g_panel_win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
	g_panel_w = w; g_panel_h = h;
}
extern "C" JNIEXPORT void JNICALL Java_io_github_richvam_nbajam_NBAJamActivity_nativePanelTouch(JNIEnv *, jclass, jint kind, jint id, jfloat x, jfloat y)
{
	g_panel_touches.push({ panel_touch::kind_t(std::clamp(int(kind), 0, 2)), id, x, y });
}
extern "C" JNIEXPORT void JNICALL Java_io_github_richvam_nbajam_NBAJamActivity_nativeRomsImported(JNIEnv *, jclass, jint copied, jint failed)
{
	if (!g_roms_imported_event) return;
	SDL_Event e{};
	e.type = g_roms_imported_event;
	e.user.code = copied;
	e.user.data1 = reinterpret_cast<void *>(intptr_t(failed));
	SDL_PushEvent(&e);
}
// N5.4: a replay chosen in the system file picker, copied into the app's cache by Java (from its
// own thread): it goes the way of a file dropped on the window
extern "C" JNIEXPORT void JNICALL Java_io_github_richvam_nbajam_NBAJamActivity_nativeReplayPicked(JNIEnv *env, jclass, jstring path)
{
	const char *p = env->GetStringUTFChars(path, nullptr);
	if (!p) return;
	SDL_Event e{};
	e.type = SDL_DROPFILE;
	e.drop.file = SDL_strdup(p);
	env->ReleaseStringUTFChars(path, p);
	SDL_PushEvent(&e);
}
// calls a static method of the activity that takes two strings
static void android_call(const char *method, const std::string &a, const std::string &b)
{
	JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	jobject act = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !act) return;
	jclass cls = env->GetObjectClass(act);
	if (jmethodID m = env->GetStaticMethodID(cls, method, "(Ljava/lang/String;Ljava/lang/String;)V"))
	{
		jstring x = env->NewStringUTF(a.c_str()), y = env->NewStringUTF(b.c_str());
		env->CallStaticVoidMethod(cls, m, x, y);
		env->DeleteLocalRef(x);
		env->DeleteLocalRef(y);
	}
	if (env->ExceptionCheck()) env->ExceptionClear();
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(act);
}
// the router for NAT-PMP and PCP (nat.cpp): Android does not let an app read /proc/net/route
u32 android_default_gateway()
{
	JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	jobject act = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !act) return 0;
	jclass cls = env->GetObjectClass(act);
	jmethodID m = env->GetStaticMethodID(cls, "defaultGateway", "()I");
	u32 g = m ? u32(env->CallStaticIntMethod(cls, m)) : 0;
	if (env->ExceptionCheck()) { env->ExceptionClear(); g = 0; }
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(act);
	return g;
}
static void android_pick_roms(const std::string &dir, bool folder)
{
	JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	jobject act = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !act) return;
	jclass cls = env->GetObjectClass(act);
	jmethodID m = env->GetStaticMethodID(cls, "pickRoms", "(Ljava/lang/String;Z)V");
	if (m)
	{
		jstring s = env->NewStringUTF(dir.c_str());
		env->CallStaticVoidMethod(cls, m, s, jboolean(folder));
		env->DeleteLocalRef(s);
	}
	if (env->ExceptionCheck()) env->ExceptionClear();
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(act);
}
#endif

void app::open_rom_folder(bool folder)
{
	const std::string dir = path_join(m_base, "roms");
	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
#ifdef __ANDROID__
	if (m_scripted) { SDL_Log("pick roms: %s", dir.c_str()); return; }
	if (!g_roms_imported_event) g_roms_imported_event = SDL_RegisterEvents(1);
	android_pick_roms(dir, folder);
	return;
#else
	(void)folder;
#endif
	open_folder(dir);
}

void app::open_folder(const std::string &dir)
{
	if (m_scripted) { SDL_Log("open folder: %s", dir.c_str()); message("Opened " + dir, 3000); return; }   // no file manager in a scripted run
	std::string url = "file:///";
	for (char c : dir) url += c == '\\' ? '/' : c;
	if (SDL_OpenURL(url.c_str()) == 0) message("Opened " + dir, 3000);
	else message("Could not open " + dir, 6000);
}

void app::refresh_availability()
{
	m_avail.clear();
	m_why.clear();
	for (const auto &g : game_list())
	{
		std::string why;
		m_avail.push_back(m_cat->available(g, why));
		m_why.push_back(why);
	}
}

void app::open_window()
{
	// window size: the saved multiple, or (0) about three quarters of the screen height, so the
	// window is not tiny on a 4K screen (W1.4)
	int scale = m_cfg.scale;
	if (scale <= 0)
	{
		SDL_DisplayMode dm{};
		scale = SDL_GetDesktopDisplayMode(0, &dm) == 0 ? std::clamp(dm.h * 3 / 4 / 300, 2, 8) : 3;
	}
	int w = 400 * scale, h = 300 * scale;
	Uint32 fs = m_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0;
	if (m_cfg.use_opengl)
	{
#ifdef __ANDROID__
		// R7.1: OpenGL ES 2.0 (the shaders already have a GLSL ES 1.00 version)
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
#endif
		SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
		m_win = SDL_CreateWindow("NBA JAM Recomp", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
			SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | fs);
		std::string err;
		if (m_win && m_gl.init(m_win, err)) return;
		if (m_win) SDL_DestroyWindow(m_win);
		m_win = nullptr;
		message("OpenGL not available: no shaders (" + err.substr(0, 60) + ")", 8000);
		SDL_Log("OpenGL: %s", err.c_str());
	}
	m_win = SDL_CreateWindow("NBA JAM Recomp", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_RESIZABLE | fs);
	m_ren = SDL_CreateRenderer(m_win, -1, SDL_RENDERER_ACCELERATED);
	if (!m_ren) m_ren = SDL_CreateRenderer(m_win, -1, SDL_RENDERER_SOFTWARE);
}

// Message after F5 / F7: the two settings, and what they mean on this window. Integer
// scaling never leaves a large part of the screen empty without saying so.
void app::say_view(bool scaling_changed)
{
	int ww = 0, wh = 0;
	if (m_gl.ok()) m_gl.drawable_size(ww, wh);
	else if (m_ren) SDL_GetRendererOutputSize(m_ren, &ww, &wh);
	view_rect r = compute_view(ww, wh, 400, 254, m_cfg.shape, m_cfg.scaling);
	// one line of at most 49 characters fits over the game picture
	std::string s;
	if (scaling_changed)
	{
		s = std::string("Scaling: ") + view_scaling_name(m_cfg.scaling);
		if (m_cfg.scaling == view_scaling::integer && r.unused > kIntegerUnusedWarning)
			s += " (" + std::to_string(int(r.unused * 100 + 0.5f)) + "% of the screen unused)";
		else if (m_cfg.scaling == view_scaling::integer) s += " (whole-number size)";
		else if (m_cfg.scaling == view_scaling::fit) s += " (fills the height, crisp)";
		else s += " (fills the height, filtered)";
	}
	else
	{
		s = std::string("Shape: ") + view_shape_name(m_cfg.shape);
		if (m_cfg.shape == view_shape::stretch) s += " (picture is distorted)";
	}
	message(s, 4000);
}

bool app::use_overlay(const std::string &name)
{
	if (!m_gl.ok()) return false;
	for (const auto &e : m_overlays)
		if (e.name == name)
		{
			std::vector<u8> rgba;
			int w = 0, h = 0;
			std::string err;
			if (!load_overlay(e, rgba, w, h, err)) { SDL_Log("overlay %s: %s", e.name.c_str(), err.c_str()); return false; }
			m_gl.set_overlay(rgba.data(), w, h);
			return true;
		}
	return false;
}

// F8: black -> blurred picture -> each overlay in overlays/ -> black. An overlay that cannot
// be read is skipped with a message in the log.
// F4 to F7, - and +, and the panel's Video page (D3)
void app::next_look()
{
	m_cfg.shader = (m_cfg.shader + 1) % kNumShaders;
	m_guard.reset();    // the player's choice: measured again from it
	message(std::string("Video: ") + shader_name(m_cfg.shader) + (m_gl.ok() ? "" : " (no OpenGL: approximate)"));
}

void app::next_scaling()
{
	m_cfg.scaling = view_scaling((int(m_cfg.scaling) + 1) % 3);
	say_view(true);
}

void app::next_shape()
{
	// Widescreen is only offered on a game that really draws a wider picture (W3):
	// Tournament Edition 4.0 and Special Edition. On the others F7 goes between
	// Original 4:3 and Stretch; calling a 4:3 picture "Widescreen" would be a lie.
	const bool wide_ok = m_wide_possible;
	// and the same for Full court.
	if (m_cfg.shape == view_shape::original) m_cfg.shape = wide_ok ? view_shape::widescreen : view_shape::stretch;
	else if (m_cfg.shape == view_shape::widescreen) m_cfg.shape = wide_ok ? view_shape::full_court : view_shape::stretch;
	else if (m_cfg.shape == view_shape::full_court) m_cfg.shape = view_shape::stretch;
	else m_cfg.shape = view_shape::original;
	say_view(false);
}

// Another view of the court is Widescreen's: moving it in another shape goes there
void app::set_court(const std::string &game, int zoom)
{
	m_cfg.court_view[game] = std::clamp(zoom, 0, 100);
	m_cfg.shape = view_shape::widescreen;
}

court_view app::court_now(const std::string &game, int zoom) const
{
	const wide_game *wg = wide_game_for(game.c_str());
	return court_view_for(zoom, wide_columns(), wg ? wide_view::full_court_columns(*wg) : 400);
}

void app::change_court(int dir)
{
	const std::string id = game_list()[size_t(m_cur_game)].id;
	if (!m_wide_possible) { message("Court view: not in this game"); return; }
	const int was = m_cfg.shape == view_shape::full_court ? 100 : m_cfg.zoom_of(id);
	const int to = std::clamp((was + dir * 10 + (dir > 0 ? 0 : 9)) / 10 * 10, 0, 100);
	const court_view a = court_now(id, was), b = court_now(id, to);
	if (dir < 0 && was <= kCourtNormal && a.columns == b.columns && a.lines == b.lines) { message(to < was || was == 0 ? wide_columns() <= 400 ? "Closer needs a window wider than 4:3" : "This is the closest" : ""); return; }
	set_court(id, to);
	message("Court view: " + std::to_string(to) + (to == 0 ? " (the closest)" : to == kCourtNormal ? " (as wide as the window)" : to == 100 ? " (the whole court)" : ""), 1500);
}

void app::next_scanlines()
{
	m_cfg.scan_strength = m_cfg.scan_strength >= 0.95f ? 0.2f : m_cfg.scan_strength + 0.2f;
	message("Scanline strength: " + std::to_string(int(m_cfg.scan_strength * 100 + 0.5f)) + "%");
}

void app::change_volume(int dir)
{
	m_cfg.volume = std::clamp(m_cfg.volume + 0.1f * float(dir), 0.0f, 1.0f);
	message("Volume " + std::to_string(int(m_cfg.volume * 100 + 0.5f)) + "%", 1200);
}

void app::next_side_fill()
{
	if (!m_gl.ok()) { m_cfg.side_fill = 0; message("Sides: need OpenGL (black)", 4000); return; }
	m_overlays = list_overlays(m_base);          // pick up files added while the program runs
	size_t at = m_overlays.size();
	if (m_cfg.side_fill == 2)
		for (size_t i = 0; i < m_overlays.size(); i++) if (m_overlays[i].name == m_cfg.overlay) at = i;
	if (m_cfg.side_fill == 0) { m_cfg.side_fill = 1; message("Sides: blurred picture", 3000); return; }
	for (size_t i = m_cfg.side_fill == 1 ? 0 : at + 1; i < m_overlays.size(); i++)
		if (use_overlay(m_overlays[i].name))
		{
			m_cfg.side_fill = 2;
			m_cfg.overlay = m_overlays[i].name;
			message("Overlay: " + m_cfg.overlay.substr(0, 38), 3000);
			return;
		}
	bool none = m_overlays.empty();
	m_cfg.side_fill = 0;
	m_gl.set_overlay(nullptr, 0, 0);
	message(none ? "Sides: black (no images in overlays/)" : "Sides: black", none ? 5000 : 3000);
}

void app::guard_frame(double ms, int ww, int wh, int used)
{
	bool stepped = false;
	if (!m_guard.add(ms, ww, wh, used, stepped)) return;
	if (stepped)
		message(std::string("Video: ") + shader_name(used) + " is too slow at " + std::to_string(ww) + "x" + std::to_string(wh) +
		        " (" + std::to_string(int(m_guard.last_avg + 0.5)) + " ms a frame): using " + shader_name(m_guard.cap), 6000);
	if (m_cfg.frame_log)
		if (FILE *f = fopen(path_join(m_base, "frame_times.log").c_str(), "a"))
		{
			fprintf(f, "%dx%d %s: GPU %.2f ms average, %.2f ms longest, over %d frames%s\n", ww, wh, shader_name(used), m_guard.last_avg, m_guard.last_max,
			        frame_guard::kWindow, stepped ? (std::string(" -> stepped down to ") + shader_name(m_guard.cap)).c_str() : "");
			fclose(f);
		}
}

void app::perf_frame(double emu_ms, double hz)
{
	auto now = std::chrono::steady_clock::now();
	perf_window &p = m_perf;
	if (p.last != std::chrono::steady_clock::time_point{})
	{
		double gap = std::chrono::duration<double, std::milli>(now - p.last).count();
		if (gap < 250)          // not across a pause or the app put away
		{
			p.gap_sum += gap; p.gap_max = std::max(p.gap_max, gap);
			if (gap > 1500.0 / hz) p.late++;     // half a frame later than the game's rate
			p.emu_sum += emu_ms; p.emu_max = std::max(p.emu_max, emu_ms);
			p.frames++;
			m_hud.gap[m_hud.at] = float(gap);
			m_hud.emu[m_hud.at] = float(emu_ms);
			m_hud.at = (m_hud.at + 1) % kHud;
			m_hud.count = std::min(m_hud.count + 1, kHud);
		}
	}
	m_hud.frames++;
	if (m_hud.since == std::chrono::steady_clock::time_point{}) m_hud.since = now;
	if (double el = std::chrono::duration<double>(now - m_hud.since).count(); el >= 0.5)
	{
		m_hud.fps = el < 2 ? m_hud.frames / el : 0;    // 0: across a pause
		m_hud.frames = 0;
		m_hud.since = now;
	}
	p.last = now;
	if (p.frames < frame_guard::kWindow) return;
	const int queued = m_audio ? int(SDL_GetQueuedAudioSize(m_audio) / sizeof(float) * 1000 / 48000) : 0;
	int ww = 0, wh = 0;
	if (m_gl.ok()) m_gl.drawable_size(ww, wh);
	char line[480];
	snprintf(line, sizeof line, "%dx%d %s%s: emulation and drawing %.2f ms average, %.2f longest; frames %.2f ms apart (game %.2f), longest %.2f, %d late of %d; %.1f pictures a second (%s); GPU %s; audio %d ms queued + %d ms device",
	         ww, wh, shader_name(m_power_save ? std::min(m_guard.shader(m_cfg.shader), 1) : m_guard.shader(m_cfg.shader)), m_power_save ? " (battery saver)" : "",
	         p.emu_sum / p.frames, p.emu_max, p.gap_sum / p.frames, 1000.0 / hz, p.gap_max, p.late, p.frames,
	         p.gap_sum > 0 ? p.shown * 1000.0 / p.gap_sum : 0.0, m_cfg.frame_rate == 1 ? "match display" : m_cfg.frame_rate == 2 ? "smooth" : "original",
	         m_gl.gpu_timing() ? (std::to_string(m_guard.last_avg).substr(0, 5) + " ms average").c_str() : "not measured", queued, m_audio_dev_ms);
	if (m_cfg.frame_log)
	{
		if (FILE *f = fopen(path_join(m_base, "frame_times.log").c_str(), "a")) { fprintf(f, "%s\n", line); fclose(f); }
		SDL_Log("frame times: %s", line);
	}
	else if (p.late * 10 > p.frames && SDL_GetTicks() - m_slow_logged > 60000)
	{
		// a tenth of the frames late: worth a line in the log file, at most once a minute
		m_slow_logged = SDL_GetTicks();
		SDL_Log("slow frames: %s", line);
	}
	const auto last = p.last;
	p = perf_window{};
	p.last = last;
}

#ifdef __ANDROID__
// D1: tells the activity which screen the game wants (docs/DUALSCREEN.md)
static void android_dual_screen(int mode)
{
	JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	jobject act = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !act) return;
	jclass cls = env->GetObjectClass(act);
	jmethodID m = env->GetStaticMethodID(cls, "setDualScreen", "(I)V");
	if (m) env->CallStaticVoidMethod(cls, m, jint(mode));
	if (env->ExceptionCheck()) env->ExceptionClear();
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(act);
}

static std::string android_dual_status()
{
	std::string r = "One screen";
	JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	jobject act = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !act) return r;
	jclass cls = env->GetObjectClass(act);
	jmethodID m = env->GetStaticMethodID(cls, "dualScreenStatus", "()Ljava/lang/String;");
	jstring js = m ? static_cast<jstring>(env->CallStaticObjectMethod(cls, m)) : nullptr;
	if (env->ExceptionCheck()) { env->ExceptionClear(); js = nullptr; }
	if (js)
	{
		if (const char *c = env->GetStringUTFChars(js, nullptr)) { r = c; env->ReleaseStringUTFChars(js, c); }
		env->DeleteLocalRef(js);
	}
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(act);
	return r;
}

static bool android_power_save()
{
	JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	jobject act = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !act) return false;
	jclass cls = env->GetObjectClass(act);
	jmethodID m = env->GetStaticMethodID(cls, "powerSaveMode", "()Z");
	bool on = m && env->CallStaticBooleanMethod(cls, m);
	if (env->ExceptionCheck()) { env->ExceptionClear(); on = false; }
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(act);
	return on;
}
#endif

void app::read_safe_area()
{
#ifdef __ANDROID__
	JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	jobject act = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !act) return;
	jclass cls = env->GetObjectClass(act);
	jmethodID m = env->GetStaticMethodID(cls, "safeInsets", "()[I");
	jintArray a = m ? static_cast<jintArray>(env->CallStaticObjectMethod(cls, m)) : nullptr;
	if (env->ExceptionCheck()) { env->ExceptionClear(); a = nullptr; }
	if (a && env->GetArrayLength(a) == 4)
	{
		jint v[4];
		env->GetIntArrayRegion(a, 0, 4, v);
		for (int i = 0; i < 4; i++) m_safe[i] = std::max(0, int(v[i]));
		SDL_Log("safe area: %d %d %d %d (left, top, right, bottom)", m_safe[0], m_safe[1], m_safe[2], m_safe[3]);
	}
	if (a) env->DeleteLocalRef(a);
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(act);
#endif
}

// every two seconds in a game: Android's battery saver keeps the picture cheap (R7.6)
void app::check_power_save()
{
#ifdef __ANDROID__
	const unsigned now = SDL_GetTicks();
	if (m_power_checked && now - m_power_checked < 2000) return;
	m_power_checked = now ? now : 1;
	const bool on = android_power_save();
	if (on != m_power_save)
	{
		m_power_save = on;
		SDL_Log("battery saver %s", on ? "on" : "off");
		if (on && m_cfg.shader > 1) message("Battery saver: the picture uses Smooth", 4000);
	}
#endif
}

void app::set_vsync(bool on)
{
	if (m_vsync == int(on)) return;
	m_vsync = int(on);
	bool ok = m_gl.ok() ? m_gl.set_vsync(on) : (m_ren && SDL_RenderSetVSync(m_ren, on ? 1 : 0) == 0);
	SDL_Log("vsync %s%s", on ? "on" : "off", ok ? "" : " (not supported here: timed instead)");
}

// waits until t: sleeps most of the time, then spins the last bit (a sleep can overshoot a
// millisecond or more)
static void wait_until(std::chrono::steady_clock::time_point t)
{
#ifdef _WIN32
	// a high-resolution waitable timer: Windows 11 ignores timeBeginPeriod for a window that
	// is not in front, and Sleep then rounds up to 15.6 ms
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
	// looked up at run time: older MinGW headers leave CreateWaitableTimerExW out
	using create_fn = HANDLE (WINAPI *)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
	static HANDLE timer = []() -> HANDLE {
		auto fn = reinterpret_cast<create_fn>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreateWaitableTimerExW")));
		return fn ? fn(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS) : nullptr;
	}();
	const auto spin = std::chrono::microseconds(timer ? 300 : 1200);
#else
	const auto spin = std::chrono::microseconds(200);   // Linux, macOS and Android sleep to a fraction of a millisecond
#endif
	for (;;)
	{
		auto now = std::chrono::steady_clock::now();
		if (now >= t) return;
		if (t - now > spin + std::chrono::microseconds(300))
		{
#ifdef _WIN32
			if (timer)
			{
				LARGE_INTEGER due;
				due.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(t - now - spin).count() / 100;
				if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) { WaitForSingleObject(timer, INFINITE); continue; }
			}
#endif
			std::this_thread::sleep_for(t - now - spin);
		}
		else std::this_thread::yield();
	}
}

// the refresh rate of the screen the window is on (60 when it cannot be read)
double app::display_hz() const
{
	SDL_DisplayMode dm;
	int d = m_win ? SDL_GetWindowDisplayIndex(m_win) : 0;
	if (SDL_GetCurrentDisplayMode(d < 0 ? 0 : d, &dm) == 0 && dm.refresh_rate >= 30) return dm.refresh_rate;
	return 60.0;
}

void app::present(const u32 *pixels, int w, int h, bool game)
{
	int shader = game ? m_cfg.shader : 0;
	if (m_shot && !game) save_screenshot(pixels, w, h);
	if (m_gl.ok())
	{
		int ww, wh;
		m_gl.drawable_size(ww, wh);
		update_hud((game && m_screen == screen::game && touch_shown()) || m_screen == screen::touch_arrange);
		if (!game)
		{
			m_gl.present(pixels, w, h, shader, view_for(ww, wh, w, h, game), m_cfg.scan_strength, true, m_cfg.side_fill);
			return;
		}
		// a game frame: timed, and drawn with the shader the guard allows (W5.3)
		m_perf.shown++;
		int const used = m_power_save ? std::min(m_guard.shader(shader), 1) : m_guard.shader(shader);
		m_gl.present(pixels, w, h, used, view_for(ww, wh, w, h, game), m_cfg.scan_strength, true, m_cfg.side_fill);
		if (m_gl.gpu_timing() && m_gl.gpu_ms() >= 0) guard_frame(m_gl.gpu_ms(), ww, wh, used);
		return;
	}
	bool smooth = shader == 1 || (game && m_cfg.scaling == view_scaling::smooth);
	if (!m_tex || w != m_texw || h != m_texh || m_cfg.smooth != smooth)
	{
		if (m_tex) SDL_DestroyTexture(m_tex);
		m_cfg.smooth = smooth;
		SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, smooth ? "1" : "0");
		m_tex = SDL_CreateTexture(m_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
		m_texw = w; m_texh = h;
	}
	SDL_UpdateTexture(m_tex, nullptr, pixels, w * 4);
	int ww, wh;
	SDL_GetRendererOutputSize(m_ren, &ww, &wh);
	view_rect vr = view_for(ww, wh, w, h, game);
	SDL_Rect dst = { vr.x, vr.y, vr.w, vr.h };
	SDL_SetRenderDrawColor(m_ren, 0, 0, 0, 255);
	SDL_RenderClear(m_ren);
	SDL_RenderCopy(m_ren, m_tex, nullptr, &dst);
	if (shader >= 2 && dst.h >= h * 2)
	{
		SDL_SetRenderDrawBlendMode(m_ren, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(m_ren, 0, 0, 0, Uint8(140 * m_cfg.scan_strength));
		for (int y = 0; y < h; y++)
		{
			int yy = dst.y + (y * dst.h) / h + (dst.h / h) - 1;
			SDL_RenderDrawLine(m_ren, dst.x, yy, dst.x + dst.w, yy);
		}
	}
	if (game && m_net_game && m_screen == screen::game) draw_chat_plain(ww, wh, vr);
	SDL_RenderPresent(m_ren);
}

// the chat without OpenGL: a texture of the window's size over the picture
void app::draw_chat_plain(int ww, int wh, const view_rect &at)
{
	const std::vector<chat::line> said = chat_lines(SDL_GetTicks());
	if (said.empty()) return;
	std::string key = std::to_string(ww) + "x" + std::to_string(wh) + "," + std::to_string(at.x) + "," + std::to_string(at.w) + "," + std::to_string(at.h);
	for (auto &l : said) key += "\n" + l.name + "\t" + l.text + char('A' + int(l.alpha * 12));
	if (!m_chat_tex || key != m_chat_key)
	{
		if (m_chat_tex) SDL_DestroyTexture(m_chat_tex);
		m_chat_key = key;
		m_chat_px.assign(size_t(ww) * size_t(wh) * 4, 0);
		chat::draw(m_chat_px, ww, wh, { at.x, at.y, at.w, at.h - at.h * 15 / 254 }, said);
		m_chat_tex = SDL_CreateTexture(m_ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, ww, wh);
		if (!m_chat_tex) return;
		SDL_UpdateTexture(m_chat_tex, nullptr, m_chat_px.data(), ww * 4);
		SDL_SetTextureBlendMode(m_chat_tex, SDL_BLENDMODE_BLEND);
	}
	SDL_RenderCopy(m_ren, m_chat_tex, nullptr, nullptr);
}

#ifdef __ANDROID__
// SDL sends "will enter background" on Android's own thread, just before it holds the main
// loop: the watch waits (a short time) for the main loop to keep the game first
static SDL_atomic_t g_bg_asked;
static SDL_sem *g_bg_done;
static int SDLCALL lifecycle_watch(void *, SDL_Event *e)
{
	if (e->type == SDL_APP_WILLENTERBACKGROUND && g_bg_done)
	{
		SDL_AtomicSet(&g_bg_asked, 1);
		SDL_SemWaitTimeout(g_bg_done, 2000);
	}
	return 1;
}
#endif

void app::poll_events()
{
#ifdef __ANDROID__
	if (SDL_AtomicGet(&g_bg_asked)) { went_background(); SDL_AtomicSet(&g_bg_asked, 0); SDL_SemPost(g_bg_done); }
#endif
	m_menu_up = m_menu_down = m_menu_left = m_menu_right = m_menu_ok = m_menu_back = m_menu_net = m_menu_clear = m_menu_guide = false;
	if (m_scripted) script_tick();
	if (m_quick_req)
	{
		int req = m_quick_req;
		m_quick_req = 0;
		if (m_mach && !m_net_game && m_cfg.save_states && m_screen == screen::game && !m_play.active()) { if (req == 1) save_slot(m_state_slot); else load_slot(m_state_slot); }
	}
	// each screen change goes to the log (the Android tests follow the menus by it)
	static screen logged = screen(-1);
	if (m_screen != logged) { logged = m_screen; SDL_Log("screen: %s", screen_name()); }
	if (m_chat_typing && m_screen != m_chat_where) chat_close();       // the game started or ended meanwhile
	if (m_chat_kbd && m_screen != screen::net_lobby && m_screen != screen::pause) chat_kbd_close();
	panel_tick();
	SDL_Event e;
	while (SDL_PollEvent(&e))
	{
		if (panel_event(e)) continue;
		if (m_scripted && (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT) && !(e.type != SDL_TEXTINPUT && e.key.windowID == 0xFFFFFFFFu)) continue;   // the keyboard is unplugged, but the script's own `key` presses (windowID marks them) arrive   // the keyboard is unplugged
		// the rebuilt screens take their input through the toolkit's one layer (U1.3); releases
		// are always passed on, so nothing stays "held" after a screen change
		// not while a button is being bound; while text is typed, keys type and only the
		// controller, mouse and touch drive the on-screen keyboard
		const bool toolkit = m_screen != screen::game && m_capture < 0 && !((m_editing || m_chat_typing) && (e.type == SDL_KEYDOWN || e.type == SDL_TEXTINPUT));
		if (toolkit || e.type == SDL_KEYUP || e.type == SDL_CONTROLLERBUTTONUP || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_FINGERUP)
		{
			ui::raw_event raw;
			if (ui::from_sdl(e, m_ui_shown, m_ui_ww, m_ui_wh, raw)) m_ui_in.feed(raw, SDL_GetTicks());
		}
		if (m_screen == screen::photo && photo_event(e)) continue;
		// a replay's bar shows the buttons of the device used last
		if (watching() && m_screen == screen::game)
		{
			if (e.type == SDL_KEYDOWN) m_ui_in.saw(ui::device::keyboard);
			if (e.type == SDL_CONTROLLERBUTTONDOWN) m_ui_in.saw(ui::pad_family(SDL_GameControllerFromInstanceID(e.cbutton.which)));
			if (e.type == SDL_FINGERDOWN && SDL_GetTouchDeviceType(e.tfinger.touchId) == SDL_TOUCH_DEVICE_DIRECT) m_ui_in.saw(ui::device::touch);
			if (e.type == SDL_MOUSEBUTTONDOWN && e.button.which != SDL_TOUCH_MOUSEID) m_ui_in.saw(ui::device::mouse);
		}
		switch (e.type)
		{
			case SDL_QUIT: m_quit = true; break;
			case SDL_APP_DIDENTERFOREGROUND: came_foreground(); break;
#ifndef __ANDROID__
			case SDL_APP_WILLENTERBACKGROUND: went_background(); break;   // iOS and others: from the queue
#endif
			case SDL_CONTROLLERDEVICEADDED:
				if (SDL_GameController *c = SDL_GameControllerOpen(e.cdevice.which))
				{
					m_pads.push_back(c);
					char guid[40];
					SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(SDL_GameControllerGetJoystick(c)), guid, sizeof guid);
					SDL_Log("controller connected: %s (%s)", SDL_GameControllerName(c) ? SDL_GameControllerName(c) : "unnamed", guid);
				}
				break;
			case SDL_CONTROLLERDEVICEREMOVED:
				SDL_Log("controller disconnected (instance %d)", int(e.cdevice.which));
				for (size_t i = 0; i < m_pads.size(); i++)
					if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(m_pads[i])) == e.cdevice.which)
					{
						SDL_GameControllerClose(m_pads[i]);
						m_pads.erase(m_pads.begin() + long(i));
						break;
					}
				break;
			case SDL_FINGERDOWN:
			case SDL_FINGERMOTION:
			case SDL_FINGERUP:
				// (a laptop's touchpad also sends finger events: only a touch screen counts)
				if (watching() && m_screen == screen::game && e.type == SDL_FINGERDOWN && SDL_GetTouchDeviceType(e.tfinger.touchId) == SDL_TOUCH_DEVICE_DIRECT)
				{
					int ww = 1, wh = 1;
					SDL_GetWindowSize(m_win, &ww, &wh);
					watch_touch(e.tfinger.x * float(ww), e.tfinger.y * float(wh));
				}
				if ((m_screen == screen::game && touch_shown()) || m_screen == screen::touch_arrange)
				{
					int ww = 1, wh = 1;
					if (m_win) SDL_GetWindowSize(m_win, &ww, &wh);
					long long id = (long long)e.tfinger.fingerId;
					if (e.type == SDL_FINGERDOWN) m_touch.down(id, e.tfinger.x, e.tfinger.y, ww, wh);
					else if (e.type == SDL_FINGERMOTION) m_touch.move(id, e.tfinger.x, e.tfinger.y, ww, wh);
					else m_touch.up(id);
				}
				break;
			case SDL_MOUSEBUTTONDOWN:
				if (watching() && m_screen == screen::game && e.button.button == SDL_BUTTON_LEFT && e.button.which != SDL_TOUCH_MOUSEID)
				{
					watch_touch(float(e.button.x), float(e.button.y));
				}
				break;
			case SDL_MOUSEMOTION:
				if (m_play.active()) m_watch_hud_until = SDL_GetTicks() + 2500;
				break;
			case SDL_DROPBEGIN: m_dropped = 0; m_drop_err.clear(); break;
#ifdef __ANDROID__
			default:
				if (g_roms_imported_event && e.type == g_roms_imported_event && !m_mach)
				{
					int copied = e.user.code, failed = int(intptr_t(e.user.data1));
					rescan_roms(SDL_GetTicks());
					int ready = 0;
					for (bool a : m_avail) ready += a;
					std::string m = failed < 0 ? std::string("This device has no file picker: copy ROMs over USB")
					                           : "Added " + std::to_string(copied) + (copied == 1 ? " file" : " files") + ": " + std::to_string(ready) + " of " +
					                               std::to_string(int(game_list().size())) + " games ready";
					if (failed > 0) m += " (" + std::to_string(failed) + " could not be read)";
					message(m, 6000);
					SDL_Log("%s", m.c_str());
				}
				break;
#endif
			case SDL_DROPFILE:
				if (e.drop.file)
				{
					std::string const f = e.drop.file;
					SDL_free(e.drop.file);
					std::string ext = f.size() > 4 ? f.substr(f.size() - 4) : "";
					for (char &ch : ext) ch = char(tolower(ch));
					if (ext == ".ini")
					{
						// a controller profile or setup (U3)
						std::string m;
						import_result r;
						bool ok = m_profiles.import_file(f, m, r);
						if (ok && r.setup) apply_setup(r);
						message(ok ? "Imported: " + m + (r.setup ? " (setup applied)" : "") : "Import: " + m, 5000);
					}
					else if (ext == ".njr") import_replay(f);
					else if (m_mach) message("Drop ROMs on the game list, not during a game", 4000);
					else
					{
						// ROMs: a zip, any file, or a folder of them
						std::string err;
						m_dropped += copy_into_roms(f, err);
						if (!err.empty()) m_drop_err = err;
					}
				}
				break;
			case SDL_DROPCOMPLETE:
				if (!m_mach && (m_dropped > 0 || !m_drop_err.empty()))
				{
					rescan_roms(SDL_GetTicks());
					int ready = 0;
					for (bool a : m_avail) ready += a;
					std::string m = "Copied " + std::to_string(m_dropped) + (m_dropped == 1 ? " file" : " files") + " to the ROM folder: " +
					                std::to_string(ready) + " of " + std::to_string(int(game_list().size())) + " games ready";
					if (!m_drop_err.empty()) m += " (" + m_drop_err + ")";
					message(m, 6000);
					SDL_Log("%s", m.c_str());
				}
				m_dropped = 0;
				m_drop_err.clear();
				break;
			case SDL_CONTROLLERAXISMOTION:
				if (m_capture >= 0 && !m_captured && std::abs(int(e.caxis.value)) > 24000)
				{
					m_capture_in = { true, int(e.caxis.axis), e.caxis.value < 0 ? -1 : 1 };
					m_captured = true;
				}
				break;
			case SDL_CONTROLLERBUTTONDOWN:
				if (m_capture >= 0)
				{
					if (!m_captured) { m_capture_in = { false, int(e.cbutton.button), 1 }; m_captured = true; }
					break;
				}
				if (m_editing) break;          // the on-screen keyboard has the controller
				if (watching() && m_screen == screen::game && watch_button(e.cbutton.button)) break;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_X) m_menu_clear = true;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) m_menu_up = true;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) m_menu_down = true;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT) m_menu_left = true;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) m_menu_right = true;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_A || e.cbutton.button == SDL_CONTROLLER_BUTTON_START) m_menu_ok = true;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) m_menu_guide = true;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE || (m_screen != screen::game && e.cbutton.button == SDL_CONTROLLER_BUTTON_B)) m_menu_back = true;
				if (e.cbutton.button == SDL_CONTROLLER_BUTTON_Y) m_menu_net = true;
				break;
			case SDL_WINDOWEVENT:
				// fullscreen chosen with the window's own control (the green button on a Mac,
				// which gives the game its own Space): the setting follows
				if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) read_safe_area();
				if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED && m_win)
					m_cfg.fullscreen = (SDL_GetWindowFlags(m_win) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP;
				break;
			case SDL_TEXTINPUT:
				if (m_chat_typing)
				{
					const char *c = e.text.text;
					// some systems send the letter of the key that opened the line after it
					const bool own = m_chat_first && !c[1] && std::tolower((unsigned char)c[0]) == m_chat_first && SDL_GetTicks() - m_chat_t < 60;
					m_chat_first = 0;
					if (own) break;
					for (; *c; c++) if (*c >= 32 && *c < 127 && m_chat_text.size() < chat::MAX_LEN) m_chat_text += *c;
					break;
				}
				if (m_editing)
					for (const char *c = e.text.text; *c; c++) m_kbd.type(*c);       // the keyboard's layout says which characters it takes
				break;
			case SDL_KEYDOWN:
			{
				SDL_Keycode k = e.key.keysym.sym;
				bool alt = (e.key.keysym.mod & KMOD_ALT) != 0;
				// Mac (R6.2): Command is KMOD_GUI. Ctrl+Command+F and Command+Enter go fullscreen,
				// Command+V pastes; Command+Q quits through SDL's own app menu
				bool cmd = (e.key.keysym.mod & KMOD_GUI) != 0;
				bool fs_key = k == SDLK_F11 || (k == SDLK_RETURN && (alt || cmd)) || (k == SDLK_f && cmd && (e.key.keysym.mod & KMOD_CTRL));
				if (m_chat_typing) { chat_type(e.key); break; }
				if (m_capture >= 0 && k != SDLK_ESCAPE && k != SDLK_AC_BACK)
				{
					if (!m_captured && !e.key.repeat) { m_capture_key = e.key.keysym.scancode; m_captured = true; }
					break;
				}
				if (m_editing)
				{
					if (k == SDLK_F12 || k == SDLK_PRINTSCREEN) m_shot = true;     // a screenshot works while typing too
					if (k == SDLK_BACKSPACE) m_kbd.erase();
					if (k == SDLK_v && (e.key.keysym.mod & (KMOD_CTRL | KMOD_GUI)))
						if (char *t = SDL_GetClipboardText()) { for (char *c = t; *c; c++) if (!isspace((unsigned char)*c)) m_kbd.type(*c); SDL_free(t); }
					if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SELECT) m_menu_ok = true;
					if (k == SDLK_ESCAPE || k == SDLK_AC_BACK) m_menu_back = true;
					break;
				}
				if (!fs_key && watching() && m_screen == screen::game && watch_key(k, e.key.keysym.mod)) break;
				if (chat_opens(e.key)) { chat_open(k == SDLK_SLASH ? '/' : 't'); break; }
				if (k == SDLK_UP) m_menu_up = true;
				if (k == SDLK_DOWN) m_menu_down = true;
				if (k == SDLK_LEFT) m_menu_left = true;
				if (k == SDLK_RIGHT) m_menu_right = true;
				if ((k == SDLK_RETURN && !alt && !cmd) || k == SDLK_SELECT) m_menu_ok = true;   // SELECT: a TV remote's centre key
				if (k == SDLK_ESCAPE || k == SDLK_AC_BACK) m_menu_back = true;   // AC_BACK: Android's back gesture and button
				if (k == SDLK_n) m_menu_net = true;
				if (k == SDLK_DELETE || k == SDLK_BACKSPACE) m_menu_clear = true;
				if (fs_key)
				{
					m_cfg.fullscreen = !m_cfg.fullscreen;
					SDL_SetWindowFullscreen(m_win, m_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
				}
				if (k == SDLK_F1) m_show_help = !m_show_help;
				if (k == SDLK_F10)
				{
					m_cfg.perf_hud = !m_cfg.perf_hud;
					save_config(m_cfgpath, m_cfg);
					message(m_cfg.perf_hud ? "Frame times: shown" : "Frame times: hidden", 1500);
				}
				if (k == SDLK_F12 || k == SDLK_PRINTSCREEN) m_shot = true;
				if (k == SDLK_F4) next_look();
				if (k == SDLK_F5) next_scaling();
				if (k == SDLK_F8)
				{
					next_side_fill();
				}
				if (k == SDLK_F7) next_shape();
				if (k == SDLK_F6) next_scanlines();
				if ((k == SDLK_LEFTBRACKET || k == SDLK_RIGHTBRACKET) && m_mach && m_cur_game >= 0 && m_screen == screen::game) change_court(k == SDLK_LEFTBRACKET ? -1 : 1);
				if (k == SDLK_MINUS || k == SDLK_KP_MINUS) change_volume(-1);
				if (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS) change_volume(1);
				if (m_mach && !m_net_game && !m_play.active())
				{
					if (k == SDLK_F2) { m_test = !m_test; message(m_test ? "TEST switch: ON (service menu)" : "TEST switch: OFF", 2000); }
					if (k == SDLK_F3) reset_game();
					// quick save and load: F9 saves in the current slot, Shift+F9 loads it, Ctrl+F9 changes the slot
					if (k == SDLK_F9 && m_cfg.save_states && m_screen == screen::game)
					{
						if (e.key.keysym.mod & KMOD_CTRL) { m_state_slot = (m_state_slot + 1) % 3; read_slots(); message("State slot " + std::to_string(m_state_slot + 1) + (m_slot_info[m_state_slot].empty() ? ": empty" : ": saved " + m_slot_info[m_state_slot]), 2000); }
						else if (e.key.keysym.mod & KMOD_SHIFT) load_slot(m_state_slot);
						else save_slot(m_state_slot);
					}
					if (k == SDLK_p || k == SDLK_PAUSE) m_paused = !m_paused;
				}
				break;
			}
		}
	}
}

// ---------------------------------------------------------------- the controller-only audit (U7.1)
// D2: what the panel shows on its status line, its touches, and its picture sent out at most
// 30 times a second, and only when it changed
void app::panel_tick()
{
	unsigned const now = SDL_GetTicks();
	std::string st = m_net.active() ? "Online" : m_mach ? "In a game" : "Menu";
	if (m_mach && m_cur_game >= 0) st += std::string(": ") + game_list()[size_t(m_cur_game)].title;
	if (!m_message.empty() && now < m_message_until) st = m_message;   // what a button just did
	m_panel.set_status(st);
	panel_state ps;
	ps.in_game = m_mach && m_cur_game >= 0 && (m_screen == screen::game || m_screen == screen::pause);
	ps.paused = m_screen == screen::pause;
	ps.online = m_net_game;
	ps.states = ps.in_game && m_cfg.save_states && !m_net_game && !m_play.active();
	if (ps.states && m_panel_slots_for != m_cur_game) { read_slots(); m_panel_slots_for = m_cur_game; }
	if (!ps.in_game) m_panel_slots_for = -1;
	ps.slot = m_state_slot;
	for (int n = 0; n < 3; n++) ps.slot_info[n] = m_slot_info[n];
	ps.look = shader_name(m_cfg.shader);
	ps.shape = view_shape_name(m_cfg.shape);
	ps.scaling = view_scaling_name(m_cfg.scaling);
	ps.scanlines = int(m_cfg.scan_strength * 100 + 0.5f);
	ps.volume = int(m_cfg.volume * 100 + 0.5f);
	// D4: the Online page, from what the lobby screen shows; worked out twice a second
	ps.at_menu = m_screen == screen::menu;
	ps.net = !m_net.active() ? 0 : m_net_game && m_mach ? 2 : 1;
	if (now - m_panel_online_at >= 500 || ps.net != m_panel_online_net)
	{
		m_panel_online_at = now;
		m_panel_online_net = ps.net;
		m_panel_online.clear();
		if (!ps.net) m_panel_online = { "Not online", "Host or join from the Online menu.", "Up to four players and four who watch, on any mix of devices." };
		else
		{
			const bool host = m_net.role() == netplay::mode::host;
			m_panel_online.push_back((host ? std::string("Hosting as ") : m_net.seated() ? "Player " + std::to_string(m_net.local_slot() + 1) + ": " : std::string("Watching: ")) + m_net.name_of(m_net.local_slot()));
			if (host && ps.net == 1)
			{
				std::string code;
				net_code_note(code);
				if (!code.empty()) m_panel_online.push_back("Code: " + code);
			}
			for (const netplay::link_info &l : m_net.links())
				m_panel_online.push_back(m_net.name_of(l.slot) + ": " + std::to_string(l.ping) + " ms" + (l.jitter > 4 ? " (+/-" + std::to_string(l.jitter) + ")" : "") + (l.relayed ? ", relayed" : ""));
			if (m_net.links().empty() && !host) m_panel_online.push_back("Ping: " + std::to_string(m_net.ping_ms()) + " ms");
			m_panel_online.push_back("Players: " + std::to_string(m_net.here()) + "   Input delay: " + std::to_string(m_net.delay()) + " frames   Netcode: " + netplay::netcode_name(m_net.code()));
			if (m_net.desynced()) m_panel_online.push_back("DESYNC: restart the online game");
		}
	}
	ps.online_lines = m_panel_online;
	ps.desync = ps.net && m_net.desynced();
	// D5: the Info page, from the running Lua mods' nba.panel rows
	if (ps.in_game)
		for (const mod_manager::panel_row &r : m_mods.panel_rows()) ps.info.push_back({ r.label, r.value, r.color });
	if (ps.in_game) ps.box = m_mods.panel_box_now();
	m_panel.set_state(ps);
	panel_actions();
#ifdef __ANDROID__
	std::lock_guard<std::mutex> l(g_panel_mx);
	// D6: the second screen goes to the log file, for bug reports from other handhelds
	static int logged_w = -1, logged_h = -1;
	if (g_panel_w != logged_w || g_panel_h != logged_h)
	{
		logged_w = g_panel_w; logged_h = g_panel_h;
		if (g_panel_win) SDL_Log("second screen: panel %d x %d (%s)", g_panel_w, g_panel_h, android_dual_status().c_str());
		else SDL_Log("second screen: none");
	}
	if (!g_panel_win) return;
	m_panel.set_size(g_panel_w, g_panel_h);
	if (now - m_panel_shown < 33 || !m_panel.draw(now)) return;
	m_panel_shown = now;
	const canvas &c = m_panel.image();
	// the picture at its own size: the system scales it to the screen
	ANativeWindow_setBuffersGeometry(g_panel_win, c.w, c.h, WINDOW_FORMAT_RGBX_8888);
	ANativeWindow_Buffer b;
	if (ANativeWindow_lock(g_panel_win, &b, nullptr) != 0) return;
	for (int y = 0; y < std::min(c.h, int(b.height)); y++)
	{
		uint32_t *d = static_cast<uint32_t *>(b.bits) + size_t(y) * b.stride;
		const uint32_t *src = &c.px[size_t(y) * c.w];
		for (int x = 0; x < std::min(c.w, int(b.width)); x++)
		{
			uint32_t const v = src[x];   // 0xAARRGGBB; the buffer is R, G, B, X in memory
			d[x] = 0xff000000u | (v & 0x00ff00u) | ((v >> 16) & 0xffu) | ((v & 0xffu) << 16);
		}
	}
	ANativeWindow_unlockAndPost(g_panel_win);
#else
	if (!m_panel_window) return;
	if (!m_panel_win)
	{
		// a 1240 x 1080 screen (the AYN Thor's bottom one) at half size; no GL in this window
		m_panel_win = SDL_CreateWindow("NBA JAM Recomp - panel", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 620, 540, SDL_WINDOW_RESIZABLE);
		if (!m_panel_win) { SDL_Log("panel window: %s", SDL_GetError()); m_panel_window = false; return; }
		m_panel_shown = 0;
	}
	int ww, wh;
	SDL_GetWindowSize(m_panel_win, &ww, &wh);
	m_panel.set_size(ww, wh);
	if (now - m_panel_shown < 33 || !m_panel.draw(now)) return;
	m_panel_shown = now;
	SDL_Surface *ws = SDL_GetWindowSurface(m_panel_win);
	const canvas &c = m_panel.image();
	SDL_Surface *src = SDL_CreateRGBSurfaceWithFormatFrom(const_cast<uint32_t *>(c.px.data()), c.w, c.h, 32, c.w * 4, SDL_PIXELFORMAT_ARGB8888);
	if (ws && src)
	{
		SDL_BlitScaled(src, nullptr, ws, nullptr);
		SDL_UpdateWindowSurface(m_panel_win);
	}
	if (src) SDL_FreeSurface(src);
#endif
}

// Each button runs what the pause menu or a key runs, with the same checks: Save, Load and
// Reset only offline, so nothing here can desync an online game (D3)
void app::panel_actions()
{
#ifdef __ANDROID__
	for (panel_touch t; g_panel_touches.pop(t);) m_panel.touch(t);
#endif
	bool video = false;
	for (panel_action a : m_panel.take_actions())
	{
		const bool game = m_mach && (m_screen == screen::game || m_screen == screen::pause);
		const bool mine = game && !m_net_game && !m_play.active();   // a game of this player alone
		switch (a)
		{
			case pa_pause: if (m_screen == screen::game && m_mach) open_pause(); break;
			case pa_resume: if (m_screen == screen::pause) resume_game(); break;
			case pa_shot:
				if (game)
				{
					int w = m_mach->width(), h = m_mach->height();
					canvas g(w, h);
					std::memcpy(g.px.data(), m_mach->frame(), size_t(w) * h * 4);
					save_screenshot(g.px.data(), w, h);
				}
				break;
			case pa_save: if (mine && m_cfg.save_states) save_slot(m_state_slot); break;
			case pa_load: if (mine && m_cfg.save_states && load_slot(m_state_slot) && m_screen == screen::pause) resume_game(); break;
			case pa_slot: m_state_slot = (m_state_slot + 1) % 3; break;
			case pa_reset: if (mine) reset_game(); break;
			case pa_quit: if (game) stop_game(); break;
			case pa_look: next_look(); video = true; break;
			case pa_shape: next_shape(); video = true; break;
			case pa_scaling: next_scaling(); video = true; break;
			case pa_scanlines: next_scanlines(); video = true; break;
			case pa_volume_down: change_volume(-1); video = true; break;
			case pa_volume_up: change_volume(1); video = true; break;
			case pa_online_menu: if (m_screen == screen::menu && !m_net.active()) open_online(); break;
			case pa_leave:
				// as Leave in the lobby, and Quit in the pause menu of an online game
				if (m_net_game && m_mach) stop_game();
				else if (m_net.active()) { m_net.stop(); if (m_screen == screen::net_lobby) m_screen = screen::net_menu; }
				break;
			default: break;
		}
	}
	if (video) save_config(m_cfgpath, m_cfg);
}

bool app::panel_event(const SDL_Event &e)
{
	if (!m_panel_win) return false;
	Uint32 const id = SDL_GetWindowID(m_panel_win);
	int ww = 1, wh = 1;
	SDL_GetWindowSize(m_panel_win, &ww, &wh);
	switch (e.type)
	{
		case SDL_WINDOWEVENT:
			if (e.window.windowID != id) return false;
			if (e.window.event == SDL_WINDOWEVENT_CLOSE)
			{
				SDL_DestroyWindow(m_panel_win);
				m_panel_win = nullptr;
				m_panel_window = false;
			}
			else m_panel_shown = 0, m_panel.set_size(ww, wh);
			return true;
		case SDL_MOUSEBUTTONDOWN:
		case SDL_MOUSEBUTTONUP:
			if (e.button.windowID != id) return false;
			if (e.button.button == SDL_BUTTON_LEFT)
			{
				m_panel_held = e.type == SDL_MOUSEBUTTONDOWN;
				m_panel.touch({ m_panel_held ? panel_touch::down : panel_touch::up, 0, float(e.button.x) / ww, float(e.button.y) / wh });
			}
			return true;
		case SDL_MOUSEMOTION:
			if (e.motion.windowID != id) return false;
			if (m_panel_held) m_panel.touch({ panel_touch::move, 0, float(e.motion.x) / ww, float(e.motion.y) / wh });
			return true;
		case SDL_MOUSEWHEEL:
			return e.wheel.windowID == id;
		case SDL_KEYDOWN:
		case SDL_KEYUP:
			return false;   // keys go to the game, whichever window has them
		default:
			return false;
	}
}

const char *app::screen_name() const
{
	if (m_editing) return "typing";
	switch (m_screen)
	{
	case screen::menu: return "menu";
	case screen::settings: return "settings";
	case screen::net_menu: return "online";
	case screen::net_lobby: return "lobby";
	case screen::game: return watching() ? "watch" : "game";
	case screen::about: return "about";
	case screen::mods: case screen::mod_detail: return "mods";
	case screen::controls: return "controls";
	case screen::news: return "news";
	case screen::replays: return "replays";
	case screen::pause: return m_take != take::off ? "take_over" : m_play.active() ? "watch_menu" : "pause";
	case screen::touch_arrange: return "touch_arrange";
	case screen::photo: return "photo";
	}
	return "?";
}

bool app::start_pad_script()
{
	std::vector<u8> text;
	std::string err;
	if (!read_whole_file(m_script_path, text)) { SDL_Log("pad script: cannot read %s", m_script_path.c_str()); return false; }
	if (!m_script.load(std::string(text.begin(), text.end()), err)) { SDL_Log("pad script: %s", err.c_str()); return false; }
	SDL_VirtualJoystickDesc d;
	SDL_zero(d);
	d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
	d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
	d.naxes = SDL_CONTROLLER_AXIS_MAX;
	d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
	d.name = "Scripted controller";
	int idx = SDL_JoystickAttachVirtualEx(&d);
	if (idx < 0 || !(m_vpad = SDL_JoystickOpen(idx))) { SDL_Log("pad script: no virtual controller: %s", SDL_GetError()); return false; }
	m_scripted = true;
	m_script_t0 = SDL_GetTicks();
	SDL_Log("pad script: %s, keyboard ignored", m_script_path.c_str());
	return true;
}

void app::script_tick()
{
	for (const pad_script::action &a : m_script.step(SDL_GetTicks() - m_script_t0))
		switch (a.kind)
		{
		case pad_script::action::press:
		case pad_script::action::release:
			for (int b : a.buttons)
			{
				if (b >= 100) SDL_JoystickSetVirtualAxis(m_vpad, b == 100 ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT, a.kind == pad_script::action::press ? 32767 : 0);
				else SDL_JoystickSetVirtualButton(m_vpad, b, a.kind == pad_script::action::press ? 1 : 0);
			}
			break;
		case pad_script::action::shot: m_shot = true; break;
		case pad_script::action::expect:
		{
			bool ok = a.text == screen_name();
			(ok ? m_script_pass : m_script_fail)++;
			SDL_Log("pad script line %d: %s expect %s (on %s)", a.line, ok ? "PASS" : "FAIL", a.text.c_str(), screen_name());
			break;
		}
		case pad_script::action::log: SDL_Log("pad script line %d: %s", a.line, a.text.c_str()); break;
		case pad_script::action::background: went_background(); break;
		case pad_script::action::foreground: came_foreground(); break;
		case pad_script::action::quit: m_quit = true; break;
		case pad_script::action::key:
		{
			// a key press as the keyboard gives it: "f9", "shift+f9", "ctrl+f9"
			SDL_Event e;
			SDL_zero(e);
			std::string name = a.text;
			Uint16 mod = 0;
			for (size_t p; (p = name.find('+')) != std::string::npos && p + 1 < name.size(); name = name.substr(p + 1))
			{
				std::string m = name.substr(0, p);
				if (m == "shift") mod |= KMOD_SHIFT; else if (m == "ctrl") mod |= KMOD_CTRL; else if (m == "alt") mod |= KMOD_ALT;
			}
			SDL_Keycode k = SDL_GetKeyFromName(name.c_str());
			e.type = SDL_KEYDOWN; e.key.windowID = 0xFFFFFFFFu; e.key.state = SDL_PRESSED; e.key.keysym.sym = k; e.key.keysym.mod = mod;
			e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
			SDL_PushEvent(&e);
			e.type = SDL_KEYUP; e.key.state = SDL_RELEASED;
			SDL_PushEvent(&e);
			SDL_Log("pad script line %d: key %s", a.line, a.text.c_str());
			break;
		}
		case pad_script::action::drop:
		{
			// the same events a drop from the desktop gives
			SDL_Event e;
			SDL_zero(e);
			e.type = SDL_DROPBEGIN; SDL_PushEvent(&e);
			e.type = SDL_DROPFILE; e.drop.file = SDL_strdup(a.text.c_str()); SDL_PushEvent(&e);
			SDL_zero(e);
			e.type = SDL_DROPCOMPLETE; SDL_PushEvent(&e);
			SDL_Log("pad script line %d: drop %s", a.line, a.text.c_str());
			break;
		}
		case pad_script::action::expect_ready:
		{
			int ready = 0;
			for (bool r : m_avail) ready += r;
			bool ok = ready == a.n;
			(ok ? m_script_pass : m_script_fail)++;
			SDL_Log("pad script line %d: %s expect_ready %d (%d ready)", a.line, ok ? "PASS" : "FAIL", a.n, ready);
			break;
		}
		default: break;
		}
	if (m_quit || m_script.done())
	{
		SDL_Log("pad script: done, %d passed, %d failed", m_script_pass, m_script_fail);
		m_scripted = false;
		m_quit = true;
	}
}

cabinet_inputs app::gather_inputs()
{
	cabinet_inputs in{};
	bool dribble[4] = {};
	const Uint8 *ks = SDL_GetKeyboardState(nullptr);
	// while a chat line is typed the keyboard types, and a controller still plays
	static const Uint8 none[SDL_NUM_SCANCODES] = {};
	if (m_chat_quiet && !m_chat_typing) { m_chat_quiet = false; for (int i = 0; i < SDL_NUM_SCANCODES; i++) if (ks[i]) m_chat_quiet = true; }
	if (m_chat_typing || m_chat_quiet) ks = none;
	for (int p = 0; p < 4; p++)
	{
		const key_map &k = m_cfg.keys[p];
		auto &q = in.p[p];
		q.up = ks[k.up]; q.down = ks[k.down]; q.left = ks[k.left]; q.right = ks[k.right];
		q.shoot = ks[k.shoot]; q.pass = ks[k.pass]; q.turbo = ks[k.turbo]; q.start = ks[k.start]; q.coin = ks[k.coin];
		dribble[p] = k.dribble != SDL_SCANCODE_UNKNOWN && ks[k.dribble];
	}
	for (size_t i = 0; i < m_pads.size() && i < 4; i++)
	{
		SDL_GameController *c = m_pads[i];
		unsigned m = active_profile(int(i)).buttons(c);      // shortcuts already expanded to cabinet buttons
		// while Start + Back is held for the pause menu, the game sees neither
		if (m_cfg.pause_buttons == 1 && pause_held(c)) m &= ~((1u << A_START) | (1u << A_COIN));
		// Start alone opens the pause menu when held a second: the game gets Start only when it
		// is let go sooner, as a short press of its own (a held Start joins nothing by itself)
		if (m_cfg.pause_buttons == 0)
		{
			bool const down = (m >> A_START) & 1u;
			m &= ~(1u << A_START);
			unsigned const now = SDL_GetTicks();
			if (down && !m_start_since[i]) m_start_since[i] = now ? now : 1;
			if (!down && m_start_since[i])
			{
				if (!m_start_used[i] && now - m_start_since[i] < kStartHoldMs) m_start_pulse[i] = 6;
				m_start_since[i] = 0;
				m_start_used[i] = false;
			}
			if (m_start_pulse[i] > 0) { m |= 1u << A_START; m_start_pulse[i]--; }
		}
		quick_pad_poll(c, i < 4 ? i : 3, m);
		auto &q = in.p[size_t(pad_player(i))];
		auto on = [&](int a) { return ((m >> a) & 1u) != 0; };
		q.up |= on(A_UP); q.down |= on(A_DOWN); q.left |= on(A_LEFT); q.right |= on(A_RIGHT);
		q.shoot |= on(A_SHOOT); q.pass |= on(A_PASS); q.turbo |= on(A_TURBO); q.start |= on(A_START); q.coin |= on(A_COIN);
		dribble[size_t(pad_player(i))] |= on(A_DRIBBLE);
	}
	if (touch_shown()) m_touch.apply(in.p[0]);           // the on-screen controls play as player 1 (R7.3)
	for (int p = 0; p < 4; p++) in.p[p].turbo = m_dribble[p].step(dribble[p], in.p[p].turbo);
	in.test = m_test;
	in.service = ks[SDL_SCANCODE_9] != 0;
	add_pulses(in);
	return in;
}

// Automatic: on a touch screen, while no controller is connected (a controller hides them,
// and its prompts take over); On and Off as set
bool app::touch_shown() const
{
	if (m_cfg.touch_mode == 2 || m_scripted || watching()) return false;
	if (m_cfg.touch_mode == 1) return true;
	return SDL_GetNumTouchDevices() > 0 && m_pads.empty();
}

void app::update_hud(bool touch)
{
	// the chat over the game is on the same layer (N6)
	const std::vector<chat::line> said = m_net_game && m_screen == screen::game ? chat_lines(SDL_GetTicks()) : std::vector<chat::line>();
	const bool show = touch || !said.empty();
	m_gl.show_hud(show);
	if (!touch) m_touch.clear();                 // fingers held when the controls go away are let go
	if (!show) return;
	int ww, wh;
	m_gl.drawable_size(ww, wh);
	std::string words;
	for (auto &l : said) words += "\n" + l.name + "\t" + l.text + char('A' + int(l.alpha * 12));
	const view_rect at = said.empty() ? view_rect() : view_for(ww, wh, m_pic_w, m_pic_h, true);
	if (!said.empty()) words += "@" + std::to_string(at.x) + "," + std::to_string(at.y) + "," + std::to_string(at.w) + "," + std::to_string(at.h) + (m_message_until > SDL_GetTicks() ? "m" : "");
	// drawn at most 1600 wide (it is stretched to the window, and soft edges hide that)
	int w = std::min(ww, 1600), h = std::max(1, wh * w / std::max(1, ww));
	cabinet_inputs::player p{};
	m_touch.apply(p);
	std::string key = m_touch.layout.save() + (m_touch.arranging ? "A" : "") + std::to_string(w) + "x" + std::to_string(h) +
	                  char('0' + p.up) + char('0' + p.down) + char('0' + p.left) + char('0' + p.right) + char('0' + p.shoot) + char('0' + p.pass) +
	                  char('0' + p.turbo) + char('0' + p.start) + char('0' + p.coin) + (touch ? 'T' : '-') + words;
	if (key == m_hud_key) return;
	m_hud_key = key;
	std::vector<uint8_t> rgba;
	if (touch) m_touch.render(rgba, w, h);
	else rgba.assign(size_t(w) * size_t(h) * 4, 0);
	if (!said.empty())
	{
		const float f = float(w) / float(std::max(1, ww));
		chat::box b{ int(float(at.x) * f), int(float(at.y) * f), int(float(at.w) * f), int(float(at.h) * f) };
		if (m_message_until > SDL_GetTicks()) b.h -= b.h * 15 / 254;       // above the program's message
		chat::draw(rgba, w, h, b, said);
	}
	m_gl.set_hud(rgba.data(), w, h);
}

// Settings, Touch, Arrange: the controls over a plain screen; a finger drags them; Back keeps
// the new places
void app::touch_arrange_frame()
{
	ui_frame_begin();
	ui::event ev;
	while (ui_next(ev)) {}
	if (m_menu_back)
	{
		m_touch.arranging = false;
		m_touch.clear();
		m_cfg.touch_layout = m_touch.layout.save();
		save_config(m_cfgpath, m_cfg);
		SDL_Log("touch layout saved: %s", m_cfg.touch_layout.c_str());
		message("Touch controls placed", 2500);
		m_screen = screen::settings;
		return;
	}
	canvas cv(ui::screen::kW, ui::screen::kH);
	cv.fill(0, 0, cv.w, cv.h, 0xff1a1a24);
	cv.text(120, 136, "Drag the controls", 0xffffffff);
	cv.text(96, 150, "where your thumbs rest.", 0xffffffff);
	cv.text(88, 172, "Swipe back (or Esc) to keep them.", 0xffa0a0b0);
	present(cv.px.data(), cv.w, cv.h, false);
	SDL_Delay(8);
}

// Coins and service credits from the pause menu go in as short presses, one after the
// other, while the game runs.
void app::add_pulses(cabinet_inputs &in)
{
	for (int p = 0; p < 4; p++) if (m_coin_pulse[p] % 8 >= 4) in.p[p].coin = true;
	if (m_service_pulse % 8 >= 4) in.service = true;
}

// What this computer sends while the pause menu is open online: nothing pressed, except a
// coin asked for in the menu. The others' games go on with that.
cabinet_inputs app::menu_inputs()
{
	cabinet_inputs in{};
	in.test = m_test;
	add_pulses(in);
	return in;
}

bool app::wide_symbols_of(wide_symbols &ws)
{
	const auto &sy = m_mods.symbols();
	auto get = [&](const char *n) { auto i = sy.find(n); return i == sy.end() ? 0u : i->second; };
	ws.display = get("DISPLAY"); ws.objlst = get("OBJLST"); ws.worldtlx = get("WORLDTLX"); ws.worldtly = get("WORLDTLY");
	ws.gndx = get("gndx"); ws.gndpos_t = get("gndpos_t"); ws.dtype = get("dtype"); ws.dpage = get("dpage"); ws.pcnt = get("PCNT"); ws.scrntl = get("SCRNTL"); ws.scrnlr = get("SCRNLR"); ws.ballobj = get("ballobj_p");
	return ws.complete();
}

int app::wide_columns() const
{
	int ww = 0, wh = 0;
	if (m_gl.ok()) m_gl.drawable_size(ww, wh);
	else if (m_ren) SDL_GetRendererOutputSize(m_ren, &ww, &wh);
	if (ww <= 0 || wh <= 0) return 400;
	// 400 columns fill a 4:3 shape; the window's shape needs this many
	int cols = int(std::lround(400.0 * (double(ww) / wh) / kOriginalAspect / 2.0)) * 2;
	// the player's limit (W5.2): 16:9 is 533 columns, 21:9 (64:27) is 711
	int const cap = m_cfg.max_wide == 1 ? 534 : m_cfg.max_wide == 2 ? 712 : 1000;
	return std::clamp(cols, 400, cap);
}

void app::update_wide()
{
	const bool full = m_cfg.shape == view_shape::full_court;
	if (!m_mach || !m_wide_possible || (m_cfg.shape != view_shape::widescreen && !full)) { m_wide.reset(); return; }
	if (m_cur_game < 0) return;
	const wide_game *wg = wide_game_for(game_list()[size_t(m_cur_game)].id);
	const std::string id = game_list()[size_t(m_cur_game)].id;
	const court_view view = court_now(id, full ? 100 : m_show_help ? std::max(kCourtNormal, m_cfg.zoom_of(id)) : m_cfg.zoom_of(id));   // the help needs every line
	int const cols = view.columns;
	if (m_wide && m_wide->columns() == cols && m_wide->lines() == view.lines) return;
	// from one view to another in play: the last picture stays until the new one has its first
	const bool shown = m_wide && (m_wide->show_wide() || m_wide_wait > 0);
	wide_symbols ws;
	if (!wide_symbols_of(ws)) { m_wide_possible = false; m_wide.reset(); return; }
	m_wide.reset();
	if (!wg) { m_wide_possible = false; return; }
	m_wide = std::make_unique<wide_view>(*m_mach, ws, cols, *wg);
	m_wide->set_crop(wide_view::HEIGHT - view.lines);
	m_wide->set_clock([this] { return m_mods.frame_count(); });
	m_wide_wait = shown ? 8 : 0;
	m_wide_asked = false;
	if (shown) m_wide->go_on();
}

// from: a replay to be watched; it gives the game what the recorded one started with
bool app::start_game(int index, bool net_client, const replay *from)
{
	const game_info &g = game_list()[size_t(index)];
	std::string err;
	SDL_SetWindowTitle(m_win, (std::string("NBA JAM Recomp - loading ") + g.title + "...").c_str());
	m_wide.reset();          // it watches the machine being replaced
	m_mach = m_cat->create(g, err);
	SDL_Log("game: %s (%s)%s%s", g.title, g.id, net_client ? ", online as a player" : m_net_game ? ", online as the host" : "", m_mach ? "" : (", FAILED: " + err).c_str());
	if (!m_mach)
	{
		message("Error: " + err, 5000);
		SDL_SetWindowTitle(m_win, "NBA JAM Recomp");
		return false;
	}
	if (from)
	{
		m_mach->set_nvram(from->nvram);
		m_mach->set_dips(from->dips);
	}
	else if (!net_client)
	{
		std::vector<u8> nv;
		if (read_whole_file(nv_path(g), nv)) m_mach->set_nvram(nv);
		m_mach->set_dips(m_cfg.dips);
	}
	// Lua mods patch the ROM / hook frames; they also count in the netplay fingerprint
	m_mods.set_netplay(from ? from->online : m_net_game);
	m_mods.set_rollback(!from && m_net_game && (net_client ? m_net.code() == netplay::netcode::rollback : m_cfg.net_rollback));
	m_rec = replay();
	m_rec.seed = from ? from->seed : u32(std::random_device{}());
	m_mods.set_seed(m_rec.seed);
	m_mods.outside() = { from ? mod_outside::play : mod_outside::record, from ? from->answers : std::vector<mod_answer>(), 0 };
	m_rec_on = m_rec_new = !from;
	m_rec_reset = false;
	m_rec_path.clear();
	for (rec_slot &r : m_rec_slot) r = rec_slot();
	m_guest = from != nullptr;
	m_mods.set_other_roms([this](const std::string &id, std::vector<u8> &prog, std::vector<u8> &gfx, bool &wolf, std::string &why) {
		rom_art::roms r;
		for (const game_info &o : game_list())
			if (id == o.id && m_cat->art_roms(o, r) && !r.program.empty() && !r.gfx.empty())
			{ prog = std::move(r.program); gfx = std::move(r.gfx); wolf = r.wolf; return true; }
		why = id + ": ROMs not found";
		return false;
	});
	m_mods.start(g.id, *m_mach);
	if (from) m_mach->set_nvram(from->nvram);   // the recording has it as the mods left it
	{
		// true widescreen: the T.E. and Hangtime games (wide_game_for), with their symbol files
		m_wide.reset();
		wide_symbols ws;
		std::string const id = g.id;
		m_wide_possible = wide_game_for(id.c_str()) && wide_symbols_of(ws);
	}
	bool const wide_missing = (m_cfg.shape == view_shape::widescreen || m_cfg.shape == view_shape::full_court) && !m_wide_possible;
	m_join = audio_join();
	m_mach->reset();
	m_cur_game = index;
	m_paused = false;
	m_test = false;
	m_screen = screen::game;
	if (m_msound) m_msound->silence();
	SDL_SetWindowTitle(m_win, (std::string("NBA JAM Recomp - ") + g.title + (m_net_game ? "   [ONLINE]" : "   [Esc: pause menu  F1: help]")).c_str());
	SDL_ClearQueuedAudio(m_audio);
	if (wide_missing) message(std::string(view_shape_name(m_cfg.shape)) + " is not available for this game: 4:3", 4000);
#ifdef __ANDROID__
	else if (!m_net_game) message("Back gesture: pause menu", 3000);
#else
	else if (!m_net_game) message("Press F1 to see the controls", 3000);
#endif
	if (m_mods.active_count() > 0 && m_cfg.mod_messages)
	{
		std::string log;
		for (const auto &l : m_mods.take_log()) log += (log.empty() ? "" : "  ") + l;
		message("Lua mods active: " + std::to_string(m_mods.active_count()) + (log.empty() ? "" : "  " + log), 5000);
	}
	else
	{
		auto log = m_mods.take_log(true);   // only errors, such as of mods that failed to load
		if (!log.empty()) message(log.front(), 6000);
	}
	return true;
}

void app::stop_game(bool keep_resume)
{
	if (m_screen == screen::photo) close_photo();
	if (m_mach) rec_save(m_rb_on ? m_rb_game.final_hash() : m_mach->state_hash());   // rollback: only its final frames are recorded
	m_rb_on = false;
	m_rec_on = false;
	m_rec = replay();
	for (rec_slot &r : m_rec_slot) r = rec_slot();
	m_play.end();
	m_take = take::off;
	m_watch_cmds.clear();
	if (!keep_resume) std::remove(resume_path().c_str());
	m_pic[0].clear(); m_pic[1].clear(); m_pic_pair = false;
	m_past.clear();
	for (double_tap &d : m_dribble) d = double_tap();
	m_wide.reset();
	m_wide_possible = false;
	m_presenting_wide = false;
	// a netplay client never overwrites its own NVRAM with the host's
	// (nor with the one of a replay)
	bool save = !m_guest && !(m_net_game && m_net.joined());
	if (m_mach && m_cur_game >= 0 && save)
		write_whole_file(nv_path(game_list()[size_t(m_cur_game)]), m_mach->nvram());
	m_mods.stop();
	m_mods.net_restore();   // a player's own Lua mod settings, after the host's set (1.7) or a replay's
	m_mods.outside() = mod_outside();
	if (m_guest) m_cat->set_mht_version(m_cfg.mht_version);
	m_guest = false;
	m_mach.reset();
	m_cur_game = -1;
	m_screen = screen::menu;
	if (m_net_game)
	{
		m_net_game = false;
		m_seat_start = 0;
		if (m_to_lobby && m_net.active()) m_screen = screen::net_lobby;
		else
		{
			std::string err = m_net.error();
			m_net.stop();
			if (!err.empty()) message("Network: " + err, 6000);
		}
	}
	m_to_lobby = false;
	SDL_ClearQueuedAudio(m_audio);
	SDL_SetWindowTitle(m_win, "NBA JAM Recomp");
}

// Who plays, over an online game or a replay of one
void app::draw_player_names(canvas &cv)
{
	if (!m_cfg.player_names || m_cur_game < 0 || (!m_net_game && !m_play.active())) return;
	const auto &sy = m_mods.symbols();
	const auto kit = sy.find("TWOPLAYERS");
	// set up as a two-player cabinet, controllers 1 and 2 have the seats 2 and 3: one a team
	const bool two = kit != sy.end() && m_mach->peek16(kit->second) != 0;
	std::vector<ui::name_tag> who;
	for (int s = 0; s < (two ? 2 : 4); s++)
	{
		ui::name_tag t;
		if (m_net_game) { if (m_net.gone(s)) continue; t.name = m_net.name_of(s); t.me = s == m_net.local_slot(); }
		else t.name = m_play.recording().name_at(s, m_play.pos());
		if (t.name.empty()) continue;
		t.seat = two ? s + 1 : s;
		who.push_back(std::move(t));
	}
	if (who.empty()) return;
	if (m_names_game != m_cur_game)
	{
		const std::string id = game_list()[size_t(m_cur_game)].id;
		m_names_theme = ui::make_theme(ui::load_theme_spec(ui::theme_id_for_game(id), m_base), art_of(id));
		m_names_game = m_cur_game;
	}
	ui::draw_names(cv, who, ui::names_at(m_cfg.player_names), m_names_theme, SDL_GetTicks());
}

void app::draw_overlay(canvas &cv)
{
	draw_player_names(cv);
	if (watching()) { draw_watch_inputs(cv); draw_watch(cv); }
	if (taking()) draw_take(cv);
	if (m_show_help && watching())
	{
		cv.blend(0, 0, cv.w, cv.h, 0xff000000, 200);
		int y = 20;
		for (const char *l : { "WATCHING A REPLAY", "", "Space, pad A      pause and play", "Left, Right       5 seconds back / on", "  with Shift      30 seconds",
		                       "Up, Down          speed, x1/4 to x8", ", and .  LB, RB   one frame back / on", "T, pad Y          take over and play", "Esc, pad Start    menu", "H, pad Back       hide or show the controls", "I, pad X          the players' inputs", "B, pad B          letters or controller buttons", "F12               screenshot" })
		{ cv.text(8, y, l, y == 20 ? 0xffffd040 : 0xffffffff); y += 14; }
	}
	else if (m_show_help)
	{
		cv.blend(0, 0, cv.w, cv.h, 0xff000000, 200);
		int y = 6;
		auto line = [&](const std::string &s, u32 c = 0xffffffff) { cv.text(8, y, s, c); y += 11; };
		line("CONTROLS (keyboard / pad)", 0xffffd040);
		y += 2;
		line("            shoot/pass/turbo start coin", 0xffb0b0b0);
		line("P1 arrows   Z / X / C         1     5");
		line("P2 WASD     F / G / V         2     6");
		line("P3 num8462  n0 / n. / nEnter 3     7");
		line("P4 IJKL     H / ; / U         4     8");
		{
			const pad_profile &pp = active_profile(0);
			line("Pad P1 (" + pp.name + "): " + pp.action_text(4) + " shoot " + pp.action_text(5) + " pass");
		}
		y += 3;
		line("Esc  pause menu            P  pause", 0xffa0e0ff);
		line("F2   TEST switch           F3 reset", 0xffa0e0ff);
		line("F4   video: sharp/smooth/scanl./CRT", 0xffa0e0ff);
		line("F5   scaling: integer/fit/smooth", 0xffa0e0ff);
		line("F6   scanline strength", 0xffa0e0ff);
		line(m_wide_possible ? "F7   shape: 4:3 / wide / full court / stretch" : "F7   shape: original 4:3 / stretch", 0xffa0e0ff);
		line("F8   sides: black / blur / overlays", 0xffa0e0ff);
		if (m_wide_possible) line("[ ]  court view: closer / wider", 0xffa0e0ff);
		line("F10  frame times (FPS)", 0xffa0e0ff);
		line("F11  fullscreen            - / +  volume", 0xffa0e0ff);
		line("F12  screenshot            9  service credit", 0xffa0e0ff);
		if (m_net_game && m_cfg.chat != 2) line("T, / chat: Enter sends, Esc closes", 0xffa0e0ff);
		y += 3;
		line(std::string("Video: ") + shader_name(m_cfg.shader) + ", " + view_scaling_name(m_cfg.scaling) + ", " + view_shape_name(m_cfg.shape), 0xffb0b0b0);
		line("Pads: Controls menu. Keys: nbajam_recomp.ini", 0xffb0b0b0);
	}
	if (m_net_game)
	{
		std::string tag = (m_net.seated() ? "NET P" + std::to_string(m_net.local_slot() + 1) : std::string("WATCHING")) + (m_cfg.net_name.empty() || m_cfg.player_names ? "" : " " + m_cfg.net_name) + " " + std::to_string(m_net.ping_ms()) + "ms";
		// at the bottom: the top right corner is player 4's name
		const bool under = !m_message.empty() && SDL_GetTicks() < m_message_until;
		const int ty = cv.h - 10 - (under ? 14 : 0);
		cv.blend(cv.w - cv.text_w(tag) - 6, ty, cv.text_w(tag) + 6, 10, 0xff000000, 140);
		cv.text(cv.w - cv.text_w(tag) - 3, ty + 1, tag, 0xff80ff80, 1, false);
		if (m_net.desynced())
		{
			cv.blend(0, 12, cv.w, 12, 0xff800000, 200);
			cv.text_wrap(4, 14, "DESYNC: restart the online game", 0xffffffff);
		}
		if (m_net.stall_ms() > 400)
			{
				std::string wt = "Waiting for the network...";
				cv.text(cv.w / 2 - cv.text_w(wt) / 2, cv.h / 2 - 4, wt, 0xffffff40);
			}
	}
	if (m_cfg.perf_hud) draw_perf_hud(cv);
	if (m_paused) { std::string pt = "PAUSED"; cv.text(cv.w / 2 - cv.text_w(pt, 2) / 2, cv.h / 2 - 8, pt, 0xffffff40, 2); }
	if (!m_message.empty() && SDL_GetTicks() < m_message_until)
	{
		const int up = watching() && !m_watch_spots.empty() ? ui::watch_bar_h(m_watch_bar) + 8 : 0;   // above a replay's bar
		cv.blend(0, cv.h - 14 - up, cv.w, 14, 0xff000000, 170);
		cv.text(4, cv.h - 11 - up, m_message.substr(0, size_t(cv.w / 8)), 0xffffffff);
	}
}

// The frame time display, in the menus' colours and lettering: frame rate, the time between
// frames against the game's own rate, the emulation time, the GPU time when measured, and a
// graph of the last kHud frames (a bar per frame; a red one was half a frame or more late).
void app::draw_perf_hud(canvas &cv)
{
	const ui::theme &t = m_theme;
	const double hz = m_mach ? std::clamp(m_mach->refresh_hz(), 30.0, 120.0) : 60.0, target = 1000.0 / hz;
	double gap_avg = 0, gap_max = 0, emu_avg = 0;
	for (int i = 0; i < m_hud.count; i++) { gap_avg += m_hud.gap[i]; emu_avg += m_hud.emu[i]; gap_max = std::max(gap_max, double(m_hud.gap[i])); }
	if (m_hud.count) { gap_avg /= m_hud.count; emu_avg /= m_hud.count; }
	auto num = [](double v, int dec) { char b[24]; snprintf(b, sizeof b, "%.*f", dec, v); return std::string(b); };
	const int W = 168, x0 = 3, y0 = 3, gh = 18, RH = 12;
	const bool gpu = m_gl.ok() && m_gl.gpu_timing();
	const int rows = gpu ? 4 : 3, H = 4 + rows * RH + gh + 4;
	cv.blend(x0, y0, W, H, t.panel, 230);
	cv.frame(x0, y0, W, H, t.panel_edge);
	int y = y0 + 3;
	auto row = [&](const std::string &label, const std::string &value, const std::string &unit, u32 vc)
	{
		cv.text(x0 + 5, y, label, t.header, 1, false);
		cv.text(x0 + 56, y, value, vc, 1, false);
		cv.text(x0 + 56 + cv.text_w(value) + 6, y, unit, t.status, 1, false);
		y += RH;
	};
	const bool slow = m_hud.fps > 0 && m_hud.fps < hz * 0.95;
	row("FPS", m_hud.fps > 0 ? num(m_hud.fps, 1) : "-", "/ " + num(hz, 1), slow ? 0xffff6060 : t.value);
	row("FRAME", num(gap_avg, 1), "MS MAX " + num(gap_max, 0), gap_max > target * 1.5 ? 0xffff6060 : t.value);
	row("EMU", num(emu_avg, 1), "MS", emu_avg > target ? 0xffff6060 : t.value);
	if (gpu) row("GPU", num(m_guard.last_avg, 1), "MS", t.value);
	// the graph: target frame time at the middle line, twice it at the top
	const int gx = x0 + 4, gy = y + 1, gw = W - 8;
	cv.blend(gx, gy, gw, gh, 0xff000000, 120);
	cv.fill(gx, gy + gh / 2, gw, 1, t.text_off);
	const int n = std::min(m_hud.count, gw);
	for (int k = 0; k < n; k++)
	{
		int i = ((m_hud.at - n + k) % kHud + kHud) % kHud;
		double v = m_hud.gap[i];
		int bh = std::clamp(int(v / (2 * target) * gh + 0.5), 1, gh);
		cv.fill(gx + gw - n + k, gy + gh - bh, 1, bh, v > target * 1.5 ? 0xffff4040 : t.bar);
	}
}

void app::draw_background(canvas &cv)
{
	for (int y = 0; y < cv.h; y++)
	{
		u32 r = 20 + y / 10, g = 10 + y / 14, b = 40 + y / 5;
		cv.fill(0, y, cv.w, 1, 0xff000000 | (r << 16) | (g << 8) | b);
	}
	u32 t = SDL_GetTicks();
	for (int i = 0; i < 6; i++)
	{
		int x = int((t / 30 + i * 80) % 520) - 60;
		cv.blend(x, 0, 18, cv.h, 0xffff6020, 18);
	}
}

void app::save_screenshot(const u32 *px, int w, int h)
{
	m_shot = false;
	std::vector<u8> rgb(size_t(w) * h * 3);
	for (size_t i = 0; i < size_t(w) * h; i++)
	{
		rgb[i * 3] = u8(px[i] >> 16); rgb[i * 3 + 1] = u8(px[i] >> 8); rgb[i * 3 + 2] = u8(px[i]);
	}
	size_t len = 0;
	void *png = tdefl_write_image_to_png_file_in_memory(rgb.data(), w, h, 3, &len);
	if (!png) { message("Could not create the screenshot", 3000); return; }
	std::time_t t = std::time(nullptr);
	char stamp[32];
	std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", std::localtime(&t));
	std::string name = std::string(m_cur_game >= 0 ? game_list()[size_t(m_cur_game)].id : "menu") + "_" + stamp;
	std::string dir = path_join(m_base, "screenshots"), path;
	for (int n = 0; n < 100; n++)
	{
		path = path_join(dir, name + (n ? "_" + std::to_string(n) : std::string()) + ".png");
		if (!file_exists(path)) break;
	}
	bool ok = write_whole_file(path, std::vector<u8>(static_cast<u8 *>(png), static_cast<u8 *>(png) + len));
	mz_free(png);
	message(ok ? std::string("Screenshot saved: screenshots/") + path.substr(dir.size() + 1)
	           : std::string("Could not save ") + path, 3000);
}

// message bar of the menu screens (two lines, word-wrapped)
static void menu_message(canvas &cv, const std::string &m)
{
	cv.blend(0, cv.h - 46, cv.w, 24, 0xff800000, 200);
	cv.text_wrap(4, cv.h - 43, m.substr(0, 96), 0xffffffff, 10, true);
}

// ---------------------------------------------------------------------------
// The game picker and Settings, on the menu toolkit (roadmap U3.1, U3.2; ui/screens.h)
// ---------------------------------------------------------------------------
bool app::ui_next(ui::event &ev)
{
	if (!m_ui_in.next(ev)) return false;
	if (m_msound)
	{
		using ui::act;
		if (ev.a == act::back) m_msound->play(menu_sound::back);
		else if (ev.a == act::confirm || ev.ptr == ui::event::click) m_msound->play(menu_sound::confirm);
		else if (ev.a == act::up || ev.a == act::down || ev.a == act::left || ev.a == act::right || ev.a == act::tab_prev || ev.a == act::tab_next ||
		         ev.a == act::page_up || ev.a == act::page_down)
			m_msound->play(menu_sound::cursor);
	}
	return true;
}

void app::ui_frame_begin()
{
	// the menus' music and sounds: the highlighted game's, and none while a game is loaded
	// (the pause menu, and the screens opened from it)
	if (m_msound)
	{
		const std::string id = m_mach ? std::string() : game_list()[size_t(std::clamp(m_sel, 0, int(game_list().size()) - 1))].id;
		const bool have = !id.empty() && size_t(m_sel) < m_avail.size() && m_avail[size_t(m_sel)];
		m_msound->want(have ? id : std::string(), m_cfg.menu_music, m_cfg.menu_sounds, m_cfg.menu_volume * m_cfg.volume);
	}
	int dw = 0, dh = 0;
	if (m_gl.ok()) m_gl.drawable_size(dw, dh); else if (m_ren) SDL_GetRendererOutputSize(m_ren, &dw, &dh);
	SDL_GetWindowSize(m_win, &m_ui_ww, &m_ui_wh);
	// the menu picture is as wide as the window's shape (4:3 to 21:9), 300 rows high
	if (dw > 0 && dh > 0)
	{
		int const hint = int(std::lround(300.0 * dw / dh)) & ~1;
		ui::screen::kW = std::clamp(hint, ui::screen::kMinW, ui::screen::kMaxW);
	}
	// the menu picture's place, in the units the mouse reports (window points, not pixels)
	m_ui_shown = view_for(dw, dh, ui::screen::kW, ui::screen::kH, false);
	if (dw > 0 && dh > 0)
	{
		m_ui_shown.x = m_ui_shown.x * m_ui_ww / dw; m_ui_shown.w = m_ui_shown.w * m_ui_ww / dw;
		m_ui_shown.y = m_ui_shown.y * m_ui_wh / dh; m_ui_shown.h = m_ui_shown.h * m_ui_wh / dh;
	}
	m_ui_in.tick(SDL_GetTicks());
}

const rom_art::art_set *app::art_of(const std::string &game_id)
{
	auto it = m_arts.find(game_id);
	if (it == m_arts.end())
	{
		// read from the ROMs the first time the game is highlighted; into memory only
		rom_art::roms roms;
		rom_art::art_set set;
		for (const game_info &g : game_list()) if (game_id == g.id && m_cat->art_roms(g, roms)) set = rom_art::read(roms);
		it = m_arts.emplace(game_id, std::move(set)).first;
	}
	return it->second.empty() ? nullptr : &it->second;
}

void app::follow_theme(const std::string &game_id, unsigned now)
{
	if (m_theme_w != ui::screen::kW) { m_theme_w = ui::screen::kW; m_theme_game.clear(); }   // the backdrop is made for one width
	if (game_id != m_theme_game)
	{
		m_theme_from = m_theme;
		m_theme_to = ui::make_theme(ui::load_theme_spec(ui::theme_id_for_game(game_id), m_base), art_of(game_id));
		m_theme_fading = !m_theme_game.empty();          // the first theme is simply there
		if (!m_theme_fading) m_theme = m_theme_to;
		m_theme_game = game_id;
		m_theme_start = SDL_GetTicks();                  // after the read, so the fade is seen whole
		now = m_theme_start;
	}
	if (m_theme_fading)
	{
		float t = float(now - m_theme_start) / float(ui::kThemeFadeMs);
		m_theme = t >= 1 ? m_theme_to : ui::mix_themes(m_theme_from, m_theme_to, t);
		m_theme_fading = t < 1;
	}
	m_theme.note = m_msound && m_msound->music_playing() ? "Music on" : "";
}

ui::picker_state app::picker_now()
{
	// the name in short lines for the large lettering
	static const std::map<std::string, std::vector<std::string>> big = {
		{ "nbajam", { "NBA JAM" } }, { "nbajamte", { "NBA JAM", "T.E." } }, { "nbajamse", { "NBA JAM", "T.E. SE" } },
		{ "nbahangt", { "NBA", "HANGTIME" } }, { "nbamht", { "MAXIMUM", "HANGTIME" } } };
	ui::picker_state st;
	const auto &list = game_list();
	for (size_t i = 0; i < list.size(); i++)
	{
		ui::picker_game g;
		g.title = list[i].title; g.revision = list[i].subtitle; g.board = list[i].hardware;
		g.available = m_avail[i]; g.why = m_why[i]; g.from_source = list[i].from_source;
		auto it = big.find(list[i].id);
		g.big = it != big.end() ? it->second : std::vector<std::string>{ list[i].title };
		st.games.push_back(g);
	}
	for (const auto &md : m_mods.mods()) { st.mods_total++; st.mods_on += md.enabled && md.error.empty(); }
	st.news_on = m_cfg.news; st.news_new = m_cfg.news && m_news_new; st.news_tag = m_news_item.tag;
	st.version = app_version();
	st.roms_dir = path_join(m_base, "roms");
	return st;
}

void app::open_online()
{
	m_screen = screen::net_menu;
	m_online_scr = ui::screen();
	m_local_ips = net_local_ipv4();
	net_local_ipv6(m_local6);
	{
		std::string l;
		for (const std::string &ip : m_local_ips) l += " " + ip;
		SDL_Log("online: local addresses:%s", l.empty() ? " none" : l.c_str());
	}
}

void app::menu_frame()
{
	m_back_to = screen::menu;
	const auto &list = game_list();
	const int ng = int(list.size());
	m_sel = std::clamp(m_sel, 0, ng - 1);
	poll_news();
	ui_frame_begin();
	const unsigned now = SDL_GetTicks();
	ui::picker_state st = picker_now();
	if (m_picker.tabs.empty())
	{
		m_picker = ui::make_picker(st);
		m_picker.tabs[0].panels[0].focus = m_sel;        // the first game that can be played
	}
	ui::event ev;
	while (ui_next(ev))
	{
		ui::result r = m_picker.handle(ev);
		m_sel = ui::picker_game_index(m_picker, m_sel);
		if (r.what == ui::result::back) m_picker.ask("Quit NBA JAM Recomp?", ui::pk_quit);
		else if (r.what == ui::result::yes && r.id == ui::pk_quit) { m_quit = true; return; }
		else if (r.what == ui::result::context && games_here()) { open_online(); return; }
		else if (r.what == ui::result::activated)
		{
			if (r.id >= ui::pk_game0 && r.id < ui::pk_game0 + ng)
			{
				int i = r.id - ui::pk_game0;
				if (m_avail[size_t(i)]) { if (start_game(i)) return; }
				else m_picker.toast("No ROMs for this game: see the panel on the right", now, 4000);
			}
			else if (r.id == ui::pk_online) { open_online(); return; }
			else if (r.id == ui::pk_settings)
			{
				m_overlays = list_overlays(m_base);          // pick up files added while the program runs
				m_settings = ui::make_settings(settings_now());
				m_screen = screen::settings;
				return;
			}
			else if (r.id == ui::pk_mods)
			{
				m_mods.scan(path_join(m_base, "mods"), path_join(m_base, "mods.ini"));   // pick up new scripts
				m_mod_sel = 0;
				m_mods_scr = ui::screen();
				m_screen = screen::mods;
				return;
			}
			else if (r.id == ui::pk_controls) { m_ctl_scr = ui::screen(); m_screen = screen::controls; return; }
			else if (r.id == ui::pk_news) { m_news_scr = ui::screen(); m_screen = screen::news; return; }
			else if (r.id == ui::pk_replays) { open_replays(); return; }
			else if (r.id == ui::pk_about) { m_about_scr = ui::screen(); m_screen = screen::about; return; }
			else if (r.id == ui::pk_romdir) open_rom_folder();
			else if (r.id == ui::pk_romtree) open_rom_folder(true);
			else if (r.id == ui::pk_rescan)
			{
				rescan_roms(now);
				int ready = 0;
				for (bool a : m_avail) ready += a;
				m_picker.toast(std::to_string(ready) + " of " + std::to_string(ng) + " games ready to play", now, 3000);
				st = picker_now();
			}
			else if (r.id == ui::pk_quit) m_picker.ask("Quit NBA JAM Recomp?", ui::pk_quit);
		}
	}
	// N on the keyboard still opens the online menu
	if (m_menu_net && !m_picker.asking() && games_here()) { open_online(); return; }

	ui::update_picker(m_picker, st, m_sel);
	follow_theme(list[size_t(m_sel)].id, now);
	canvas cv(ui::screen::kW, ui::screen::kH);
	m_picker.draw(cv, m_theme, m_ui_in.last_device(), now);
	if (!m_picker.asking()) ui::draw_picker_name(cv, m_picker, m_theme, st.games[size_t(m_sel)], art_of(list[size_t(m_sel)].id));
	if (!m_message.empty() && SDL_GetTicks() < m_message_until) menu_message(cv, m_message);
	present(cv.px.data(), cv.w, cv.h, false);
	SDL_Delay(8);
}

ui::settings_state app::settings_now()
{
	ui::settings_state st;
	st.shape = m_cfg.shape == view_shape::stretch ? 3 : m_cfg.shape == view_shape::full_court ? 2 : m_cfg.shape == view_shape::widescreen ? 1 : 0;
	st.full_height = m_cfg.full_tall ? 1 : 0;
	st.max_wide = m_cfg.max_wide;
	for (const game_info &g : game_list()) st.courts.push_back({ g.title, m_cfg.shape == view_shape::full_court ? 100 : m_cfg.zoom_of(g.id) });
	st.scaling = int(m_cfg.scaling);
	st.shader = m_cfg.shader;
	for (int i = 0; i < kNumShaders; i++) st.shaders.push_back(shader_name(i));
	st.scanlines = m_cfg.scan_strength;
	st.side_names = { "Black", "Blurred picture" };
	for (const overlay_entry &o : m_overlays) st.side_names.push_back(o.name);
	st.sides = m_cfg.side_fill == 1 ? 1 : 0;
	if (m_cfg.side_fill == 2)
		for (size_t i = 0; i < m_overlays.size(); i++) if (m_overlays[i].name == m_cfg.overlay) st.sides = int(i) + 2;
	st.fullscreen = m_cfg.fullscreen;
	st.tv_margins = m_cfg.tv_margins;
	st.frame_log = m_cfg.frame_log;
	st.perf_hud = m_cfg.perf_hud;
	st.mod_messages = m_cfg.mod_messages;
	st.player_names = m_cfg.player_names;
	st.chat = m_cfg.chat;
	st.chat_filter = m_cfg.chat_filter;
	st.frame_rate = m_cfg.frame_rate;
	st.volume = m_cfg.volume;
	st.free_play = m_cfg.dips.free_play; st.four_players = m_cfg.dips.four_players; st.video_clips = m_cfg.dips.video_clips; st.country = m_cfg.dips.country;
	st.news = m_cfg.news;
	st.save_states = m_cfg.save_states;
	st.mht_version = m_cfg.mht_version;
	st.pause_buttons = m_cfg.pause_buttons;
	st.quick_pad = m_cfg.quick_pad;
	st.menu_music = m_cfg.menu_music; st.menu_sounds = m_cfg.menu_sounds; st.menu_volume = m_cfg.menu_volume;
	st.dual_screen = m_cfg.dual_screen;
#ifdef __ANDROID__
	st.dual_status = android_dual_status();
#endif
	st.touch_mode = m_cfg.touch_mode; st.touch_size = m_touch.layout.size; st.touch_opacity = m_touch.layout.opacity;
	return st;
}

void app::apply_settings(const ui::settings_state &want)
{
	const ui::settings_state had = settings_now();
	m_cfg.full_tall = want.full_height == 1;
	m_cfg.shape = want.shape == 3 ? view_shape::stretch : want.shape == 2 ? view_shape::full_court : want.shape == 1 ? view_shape::widescreen : view_shape::original;
	m_cfg.max_wide = std::clamp(want.max_wide, 0, 2);
	for (size_t i = 0; i < want.courts.size() && i < game_list().size(); i++)
		if (want.courts[i].zoom != had.courts[i].zoom) set_court(game_list()[i].id, want.courts[i].zoom);
	m_cfg.scaling = view_scaling(std::clamp(want.scaling, 0, 2));
	if (want.shader != had.shader) m_guard.reset();
	m_cfg.shader = std::clamp(want.shader, 0, kNumShaders - 1);
	m_cfg.scan_strength = std::clamp(want.scanlines, 0.2f, 1.0f);
	m_cfg.volume = std::clamp(want.volume, 0.0f, 1.0f);
	m_cfg.dips.free_play = want.free_play; m_cfg.dips.four_players = want.four_players; m_cfg.dips.video_clips = want.video_clips;
	m_cfg.dips.country = std::clamp(want.country, 0, 2);
	m_cfg.pause_buttons = std::clamp(want.pause_buttons, 0, 2);
	m_cfg.quick_pad = std::clamp(want.quick_pad, 0, 2);
	m_cfg.save_states = want.save_states;
	if (want.mht_version != had.mht_version)
	{
		m_cfg.mht_version = std::clamp(want.mht_version, 0, 1);
		m_cat->set_mht_version(m_cfg.mht_version);
		rescan_roms(0);                    // menus and art from the chosen program
	}
	m_cfg.menu_music = want.menu_music; m_cfg.menu_sounds = want.menu_sounds; m_cfg.menu_volume = std::clamp(want.menu_volume, 0.0f, 1.0f);
	m_cfg.tv_margins = want.tv_margins;
	m_cfg.frame_log = want.frame_log;
	m_cfg.perf_hud = want.perf_hud;
	m_cfg.mod_messages = want.mod_messages;
	m_cfg.player_names = std::clamp(want.player_names, 0, 2);
	m_cfg.chat = std::clamp(want.chat, 0, 2);
	m_cfg.chat_filter = want.chat_filter;
	m_cfg.frame_rate = std::clamp(want.frame_rate, 0, 2);
	m_cfg.touch_mode = std::clamp(want.touch_mode, 0, 2);
	m_cfg.dual_screen = std::clamp(want.dual_screen, 0, 3);
#ifdef __ANDROID__
	if (want.dual_screen != had.dual_screen) android_dual_screen(m_cfg.dual_screen);
#endif
	m_touch.layout.size = std::clamp(want.touch_size, touch_layout::kMinSize, touch_layout::kMaxSize);
	m_touch.layout.opacity = std::clamp(want.touch_opacity, touch_layout::kMinOpacity, touch_layout::kMaxOpacity);
	m_cfg.touch_layout = m_touch.layout.save();
	if (want.fullscreen != had.fullscreen)
	{
		m_cfg.fullscreen = want.fullscreen;
		SDL_SetWindowFullscreen(m_win, m_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
	}
	if (want.news != had.news)
	{
		m_cfg.news = want.news;
		if (m_cfg.news) m_news.start();          // asks once per run; does nothing if it already did
	}
	if (want.sides != had.sides)
	{
		if (!m_gl.ok() && want.sides != 0) { m_cfg.side_fill = 0; message("Sides: need OpenGL (black)", 4000); }
		else if (want.sides <= 1) { m_cfg.side_fill = want.sides; if (want.sides == 0) m_gl.set_overlay(nullptr, 0, 0); }
		else if (size_t(want.sides - 2) < m_overlays.size() && use_overlay(m_overlays[size_t(want.sides - 2)].name))
		{
			m_cfg.side_fill = 2;
			m_cfg.overlay = m_overlays[size_t(want.sides - 2)].name;
		}
		else message("That image could not be read", 4000);
	}
	save_config(m_cfgpath, m_cfg);
}

void app::settings_frame()
{
	ui_frame_begin();
	const unsigned now = SDL_GetTicks();
	if (m_settings.tabs.empty()) m_settings = ui::make_settings(settings_now());
	ui::show_settings(m_settings, settings_now());       // a key (F4 to F8, F11, - and +) may have changed one
	ui::event ev;
	while (ui_next(ev))
	{
		ui::result r = m_settings.handle(ev);
		if (r.what == ui::result::back) { save_config(m_cfgpath, m_cfg); m_screen = m_back_to; return; }
		if (r.what == ui::result::activated && r.id == ui::st_touch_arrange) { m_touch.clear(); m_touch.arranging = true; m_screen = screen::touch_arrange; return; }
		if (r.what == ui::result::activated && r.id == ui::st_touch_reset)
		{
			touch_layout d = touch_layout::defaults();
			d.size = m_touch.layout.size; d.opacity = m_touch.layout.opacity;
			m_touch.layout = d;
			m_cfg.touch_layout = d.save();
			message("Touch controls back in their places", 2500);
		}
		if (r.what == ui::result::changed)
		{
			ui::settings_state want = settings_now();
			ui::read_settings(m_settings, want);
			apply_settings(want);
			ui::show_settings(m_settings, settings_now());   // what really took effect
		}
	}
	follow_theme(game_list()[size_t(std::clamp(m_sel, 0, int(game_list().size()) - 1))].id, now);
	canvas cv(ui::screen::kW, ui::screen::kH);
	m_settings.draw(cv, m_theme, m_ui_in.last_device(), now);
	if (const int g = ui::settings_court(m_settings); g >= 0)
	{
		const std::string id = game_list()[size_t(g)].id;
		const court_view v = court_now(id, m_cfg.shape == view_shape::full_court ? 100 : m_cfg.zoom_of(id));
		ui::draw_court_view(cv, m_settings, m_theme, v.columns, v.lines, court_now(id, 100).columns);
	}
	if (!m_message.empty() && SDL_GetTicks() < m_message_until) menu_message(cv, m_message);
	present(cv.px.data(), cv.w, cv.h, false);
	SDL_Delay(8);
}

// ---------------------------------------------------------------------------
// Lua mods menu: list of scripts in mods/, then one page per mod with
// on/off, "apply to: all games / selected games", a checkbox per game and the options
// ---------------------------------------------------------------------------
ui::mods_state app::mods_now()
{
	ui::mods_state st;
	st.folder = path_join(m_base, "mods");
	st.in_game = m_back_to == screen::pause && m_mach;
	for (const mod_script &m : m_mods.mods())
	{
		ui::mod_view v;
		v.name = m.name; v.description = m.description; v.error = m.error;
		v.enabled = m.enabled && m.error.empty(); v.all_games = m.all_games;
		for (const mod_option &o : m.options)
		{
			ui::mod_view::option vo;
			vo.label = o.label;
			vo.group = o.group;
			vo.kind = o.type == mod_option::toggle ? 1 : o.type == mod_option::players ? 2 : 0;
			for (size_t k = 0; k < o.values.size(); k++) vo.values.push_back(o.value_text(int(k)));
			vo.value = m.option_index(o);
			vo.greyed = m.option_greyed(o);
			vo.live = o.live;
			v.options.push_back(vo);
		}
		for (const game_info &g : game_list())
		{
			bool sup = m.supports(g.id);
			v.games.push_back({ g.title, sup, sup && (m.all_games || m.game_checked(g.id)) });
		}
		st.mods.push_back(v);
	}
	return st;
}

// Lua mods (U3.4): the scripts in mods/ in a list, and beside it the highlighted script's
// page: on or off, all games or selected ones, its options, a switch per game.
void app::mods_frame()
{
	ui_frame_begin();
	const unsigned now = SDL_GetTicks();
	auto &mods = m_mods.mods();
	const auto &games = game_list();
	if (m_mods_scr.tabs.empty()) m_mods_scr = ui::make_mods(mods_now());
	ui::event ev;
	while (ui_next(ev))
	{
		ui::result r = m_mods_scr.handle(ev);
		m_mod_sel = ui::mods_index(m_mods_scr, m_mod_sel);
		if (r.what == ui::result::back)
		{
			// from a script's page back to the list; from the list back to the menu
			if (m_mods_scr.cur_panel == 1) { m_mods_scr.cur_panel = 0; continue; }
			m_mods.save();
			m_screen = m_back_to;
			return;
		}
		if (m_mod_sel < 0 || m_mod_sel >= int(mods.size())) continue;
		mod_script &m = mods[size_t(m_mod_sel)];
		const bool in_list = r.id >= ui::md_mod0 && r.id < ui::md_enabled;
		if (r.what == ui::result::activated && in_list) ui::mods_open_page(m_mods_scr);
		else if (r.what == ui::result::context && in_list && m.error.empty()) { m.enabled = !m.enabled; m_mods.save(); }
		else if (r.what == ui::result::changed && m.error.empty())
		{
			const ui::item *it = m_mods_scr.find(r.id);
			if (!it) continue;
			const auto before = mod_manager::used_values(m);
			auto supported = [&]() { m.games.clear(); for (const auto &g : games) if (m.supports(g.id)) m.games.push_back(g.id); };
			if (r.id == ui::md_enabled) m.enabled = it->on;
			else if (r.id == ui::md_apply)
			{
				m.all_games = it->choice == 0;
				if (!m.all_games && m.games.empty()) supported();          // start from every supported game
			}
			else if (r.id >= ui::md_opt0 && r.id < ui::md_opt0 + int(m.options.size()))
			{
				const mod_option &o = m.options[size_t(r.id - ui::md_opt0)];
				m.opt[o.id] = o.type == mod_option::toggle ? (it->on ? 1 : 0) : it->choice;   // a toggle's values are { 0, 1 }
			}
			else if (r.id >= ui::md_ply0 && r.id < ui::md_ply0 + 4 * int(m.options.size()))
			{
				const mod_option &o = m.options[size_t((r.id - ui::md_ply0) / 4)];
				const int bit = 1 << ((r.id - ui::md_ply0) % 4);
				const int mask = m.option_index(o);                                     // a players option's values are 0 to 15
				m.opt[o.id] = it->on ? (mask | bit) : (mask & ~bit);
			}
			if (m_mach && m_back_to == screen::pause) m_mods.options_changed(m, before);   // live options act now
			else if (r.id >= ui::md_game0 && r.id < ui::md_game0 + int(games.size()))
			{
				const game_info &g = games[size_t(r.id - ui::md_game0)];
				// switching a game turns "apply to" to the selected games
				if (m.all_games) { m.all_games = false; supported(); }
				m.set_game(g.id, it->on);
			}
			m_mods.save();
		}
		ui::update_mods(m_mods_scr, mods_now(), m_mod_sel);
	}
	ui::update_mods(m_mods_scr, mods_now(), m_mod_sel);
	follow_theme(games[size_t(std::clamp(m_sel, 0, int(games.size()) - 1))].id, now);
	canvas cv(ui::screen::kW, ui::screen::kH);
	m_mods_scr.draw(cv, m_theme, m_ui_in.last_device(), now);
	if (!m_message.empty() && SDL_GetTicks() < m_message_until) menu_message(cv, m_message);
	present(cv.px.data(), cv.w, cv.h, false);
	SDL_Delay(8);
}

static const char *const act_en[kNumActions] = { "Up", "Down", "Left", "Right", "Shoot", "Pass", "Turbo", "Start", "Coin",
                                                 "Shove", "Turbo shot", "Shortcut 1", "Shortcut 2", "Dribble move" };

// The on-screen keyboard (U4.1) over the current screen. A physical keyboard types into
// it as well; Enter and Esc take or drop the text.
void app::kbd_open(ui::layout l, const std::string &title, const std::string &start, size_t max_len)
{
	m_kbd.open(l, title, start, max_len);
	m_editing = true;
#ifndef __ANDROID__
	SDL_StartTextInput();
#endif
	// on Android, SDL would open the system keyboard over this one (R7.8); a keyboard that is
	// plugged in types without it
}

int app::kbd_step()
{
	int r = m_menu_ok ? 1 : m_menu_back ? 2 : 0;
	ui::event ev;
	while (!r && ui_next(ev))
	{
		ui::keyboard::outcome o = m_kbd.handle(ev);
		if (o == ui::keyboard::done) r = 1;
		if (o == ui::keyboard::cancelled) r = 2;
	}
	if (r)
	{
		while (m_ui_in.next(ev)) {}     // nothing typed this frame reaches the screen under it
		m_editing = false;
		m_kbd.close();
		SDL_StopTextInput();
	}
	return r;
}

// The end of every rebuilt screen's frame: the theme of the highlighted game, the screen,
// a program message over it if there is one.
void app::ui_show(ui::screen &s)
{
	const unsigned now = SDL_GetTicks();
	follow_theme(game_list()[size_t(std::clamp(m_sel, 0, int(game_list().size()) - 1))].id, now);
	canvas cv(ui::screen::kW, ui::screen::kH);
	s.draw(cv, m_theme, m_ui_in.last_device(), now);
	m_kbd.draw(cv, m_theme, m_ui_in.last_device(), now);
	if (!m_message.empty() && now < m_message_until) menu_message(cv, m_message);
	present(cv.px.data(), cv.w, cv.h, false);
	SDL_Delay(8);
}

void app::poll_news()
{
	news_item n;
	if (m_news.poll(n))
	{
		m_news_item = n;
		m_news_new = version_is_newer(n.tag, app_version());
		SDL_Log("latest release: %s%s", n.tag.c_str(), m_news_new ? " (newer than this program)" : "");
	}
}

// News: the notes of the latest published release, and whether it is newer than this
// program. It only informs; nothing is downloaded.
void app::news_frame()
{
	poll_news();
	ui_frame_begin();
	// built when the screen opens, and again if the answer arrives while it is open
	const bool have = m_cfg.news && m_news_item.ok;
	if (m_news_scr.tabs.empty() || have != m_news_shown)
	{
		ui::news_state st;
		st.on = m_cfg.news;
		st.ok = m_news_item.ok;
		st.is_new = m_news_new;
		st.name = m_news_item.name;
		st.date = m_news_item.date;
		st.version = app_version();
		if (have)
		{
			st.lines = news_plain_lines(m_news_item.body);
			// the Releases page, without "https://" and the tag part, so that it fits on one line
			st.page = m_news_item.url;
			if (st.page.find("://") != std::string::npos) st.page = st.page.substr(st.page.find("://") + 3);
			if (st.page.find("/tag/") != std::string::npos) st.page = st.page.substr(0, st.page.find("/tag/"));
		}
		m_news_scr = ui::make_news(st);
		m_news_shown = have;
	}
	ui::event ev;
	while (ui_next(ev))
		if (ev.a == ui::act::confirm || m_news_scr.handle(ev).what == ui::result::back) { m_screen = screen::menu; return; }
	ui_show(m_news_scr);
}

// About and help (U3.6). The Controls tab is made from what is set now: the keys of the
// settings file and the controller profile each player has for the highlighted game.
ui::about_state app::about_now()
{
	ui::about_state st;
	st.version = app_version();
	st.build = std::string(app_commit()) + "  " + app_build_date();
	st.data_dir = m_base;
	st.portable = m_paths.portable;
	if (m_cfg.news && m_news_item.ok) { st.latest = m_news_item.tag; st.latest_new = m_news_new; }
	const int p = std::clamp(m_about_player, 0, 3);
	st.player = p;
	const game_info &g = game_list()[size_t(std::clamp(m_sel, 0, int(game_list().size()) - 1))];
	st.game = g.title;
	const std::string *name = &m_cfg.pad_profile[p];
	auto it = m_cfg.game_profiles.find(g.id);
	if (it != m_cfg.game_profiles.end() && !it->second[size_t(p)].empty() && m_profiles.find(it->second[size_t(p)]) >= 0) name = &it->second[size_t(p)];
	const pad_profile &prof = m_profiles.get(*name);
	st.profile = prof.name;
	if (size_t(p) < m_pads.size() && m_pads[size_t(p)]) { const char *pn = SDL_GameControllerName(m_pads[size_t(p)]); st.pad = pn ? pn : "?"; }
	for (int i = 0; i < kNumActions; i++)
	{
		const int a = i <= A_TURBO ? i : i == A_TURBO + 1 ? int(A_DRIBBLE) : i - 1;       // the dribble move right after turbo
		ui::about_state::row r;
		r.action = act_en[a];
		if (key_of_action(a) >= 0) r.key = SDL_GetScancodeName(key_at(m_cfg.keys[p], key_of_action(a)));
		r.binding = prof.action_text(a);
		// one of the two free shortcuts: which cabinet buttons it presses
		if ((a == A_CUSTOM1 || a == A_CUSTOM2) && prof.combo[a - kNumButtons]) r.action += " = " + combo_mask_text(prof.combo[a - kNumButtons]);
		st.controls.push_back(r);
	}
	return st;
}

void app::about_frame()
{
	poll_news();
	ui_frame_begin();
	if (m_about_scr.tabs.empty()) m_about_scr = ui::make_about(about_now());
	ui::event ev;
	while (ui_next(ev))
	{
		ui::result r = m_about_scr.handle(ev);
		if (r.what == ui::result::back) { m_screen = m_back_to; return; }
		if (r.what == ui::result::changed && r.id == ui::ab_player)
			if (const ui::item *it = m_about_scr.find(r.id)) m_about_player = it->choice;
	}
	ui::update_about(m_about_scr, about_now());
	ui_show(m_about_scr);
}

// applies a game setup bundle (from an import): the profile of each player for one game or all games
void app::apply_setup(const import_result &r)
{
	int gi = -1;
	if (!r.game.empty())
		for (size_t i = 0; i < game_list().size(); i++) if (r.game == game_list()[i].id) gi = int(i);
	if (!r.game.empty() && gi < 0) return;            // unknown game: keep just the profiles
	for (int p = 0; p < 4; p++)
		if (gi >= 0 || !r.players[p].empty()) profile_slot(gi, p) = r.players[p];
	save_config(m_cfgpath, m_cfg);
}

// A key of the keyboard for one of the player's actions. A key another of his actions has changes
// places with this one's; one of another player's, or of the program's own, is refused.
bool app::bind_key(int action, SDL_Scancode k)
{
	const int slot = key_of_action(action);
	if (slot < 0) { message("Shortcuts are for the controller"); return false; }
	const std::string name = SDL_GetScancodeName(k);
	if (name.empty()) return false;
	SDL_Scancode &mine = *key_slot(m_cfg.keys[m_ctl_player], slot);
	if (mine == k)
	{
		if (action == A_DRIBBLE) mine = SDL_SCANCODE_UNKNOWN;                     // pressed again: off, like a button
		return true;
	}
	bool own = (k >= SDL_SCANCODE_F1 && k <= SDL_SCANCODE_F12) || (k >= SDL_SCANCODE_LCTRL && k <= SDL_SCANCODE_RGUI && k != SDL_SCANCODE_LSHIFT && k != SDL_SCANCODE_RSHIFT);
	for (SDL_Scancode s : { SDL_SCANCODE_P, SDL_SCANCODE_PAUSE, SDL_SCANCODE_9, SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_KP_MINUS, SDL_SCANCODE_KP_PLUS,
	                         SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_PRINTSCREEN }) own = own || k == s;
	if (own) { message(name + " is a key of the program"); return false; }
	for (int p = 0; p < 4; p++)
		for (int i = 0; i < kKeys; i++)
		{
			SDL_Scancode &other = *key_slot(m_cfg.keys[p], i);
			if (other != k) continue;
			if (p == m_ctl_player && mine != SDL_SCANCODE_UNKNOWN) { std::swap(mine, other); return true; }
			message(name + " is player " + std::to_string(p + 1) + "'s " + kNames[i], 3500);
			return false;
		}
	mine = k;
	return true;
}

// Controls screen: choose all games or one game, pick a profile for each player,
// remap its pad inputs and shortcuts, and create / delete / export / import profiles.
// Controls (U3.3): who (game, player, profile), the buttons of that profile, and the
// profile itself. A button is bound by pressing it; waiting five seconds, or Esc, cancels,
// so a controller alone is enough.
void app::controls_frame()
{
	// button sets a custom shortcut can be given; any set can be written in the file
	static const unsigned kMasks[] = { 0, 1u << A_SHOOT, 1u << A_PASS, 1u << A_TURBO, (1u << A_SHOOT) | (1u << A_PASS),
	                                   (1u << A_TURBO) | (1u << A_SHOOT), (1u << A_TURBO) | (1u << A_PASS),
	                                   (1u << A_TURBO) | (1u << A_SHOOT) | (1u << A_PASS), (1u << A_START) | (1u << A_COIN) };
	const int nmask = int(sizeof(kMasks) / sizeof(kMasks[0]));
	ui_frame_begin();
	const unsigned now = SDL_GetTicks();
	auto &list = m_profiles.list();
	const int ng = int(game_list().size());
	if (m_ctl_game >= ng) m_ctl_game = -1;
	std::string &slot = profile_slot(m_ctl_game, m_ctl_player);
	if (!slot.empty() && m_profiles.find(slot) < 0) slot = m_ctl_game < 0 ? "Default" : "";
	const bool inherit = slot.empty();                 // per-game slot that follows the all-games choice
	const std::string &shown = inherit ? m_cfg.pad_profile[m_ctl_player] : slot;
	const int pi = std::max(0, m_profiles.find(shown));
	pad_profile &prof = list[size_t(pi)];
	const int extra = m_ctl_game >= 0 ? 1 : 0;         // "as all games" is a choice when one game is selected

	// what the screen shows
	ui::controls_state st;
	st.games.push_back("All games");
	for (const game_info &g : game_list()) st.games.push_back(g.title);
	st.game = m_ctl_game + 1;
	st.player = m_ctl_player;
	if (extra) st.profiles.push_back("As all games: " + m_cfg.pad_profile[m_ctl_player]);
	for (const pad_profile &p : list) st.profiles.push_back(p.name);
	st.profile = inherit ? 0 : m_profiles.find(slot) + extra;
	SDL_GameController *pad = size_t(m_ctl_player) < m_pads.size() ? m_pads[size_t(m_ctl_player)] : nullptr;
	if (pad) { const char *pn = SDL_GameControllerName(pad); st.pad = pn ? pn : "?"; }
	st.has_pad = pad != nullptr;
	st.plays_as = pad ? pad_player(size_t(m_ctl_player)) : m_ctl_player;
	const unsigned held = pad ? prof.buttons(pad) : 0;
	for (int a = 0; a < kNumActions; a++)
	{
		bool live = (pad && prof.pressed(pad, a)) || ((held >> a) & 1u);
		std::string key;
#ifndef __ANDROID__
		if (key_of_action(a) >= 0) key = SDL_GetScancodeName(key_at(m_cfg.keys[m_ctl_player], key_of_action(a)));
#endif
		st.actions.push_back({ act_en[a], prof.action_text(a), live, key });
	}
	st.capturing = m_capture;
	st.seconds = m_capture >= 0 ? int(m_capture_until - now) / 1000 + 1 : 0;
	for (int k = 0; k < nmask; k++) st.shortcut_sets.push_back(combo_mask_text(kMasks[k]));
	for (int c = 0; c < 2; c++)
	{
		const unsigned cm = prof.combo[int(A_CUSTOM1) - int(kNumButtons) + c];
		int k = 0;
		while (k < nmask && kMasks[k] != cm) k++;
		if (k >= nmask) { st.shortcut_sets.push_back(combo_mask_text(cm)); k = int(st.shortcut_sets.size()) - 1; }   // a set written by hand in the file
		st.shortcut[c] = k;
	}
	st.deadzone = std::clamp((prof.deadzone * 100 / 32767 + 2) / 5 * 5, 5, 95);
	st.naming = m_editing;
	st.name = m_edit;
	if (m_ctl_scr.tabs.empty()) m_ctl_scr = ui::make_controls(st);

	if (m_capture >= 0)
	{
		// the next press on the controller is the binding; pressing a bound input removes it
		if (m_captured && m_capture_key != SDL_SCANCODE_UNKNOWN)
		{
			if (bind_key(m_capture, m_capture_key)) { save_config(m_cfgpath, m_cfg); m_capture = -1; }
			m_captured = false;
			m_capture_key = SDL_SCANCODE_UNKNOWN;
		}
		else if (m_captured) { prof.add(m_capture, m_capture_in); m_profiles.save(prof); m_capture = -1; }
		else if (m_menu_back || now > m_capture_until) m_capture = -1;
	}
	else if (m_editing)
	{
		// the name of a new profile, on the on-screen keyboard or typed
		if (kbd_step() == 1)
		{
			std::string nm = m_edit;
			while (!nm.empty() && nm.back() == ' ') nm.pop_back();
			if (!valid_profile_name(nm)) message("Invalid name");
			else if (m_profiles.find(nm) >= 0) message("A profile with that name already exists");
			else
			{
				pad_profile np = prof;          // the new profile starts as a copy of the current one
				np.name = nm;
				if (m_profiles.save(np)) { profile_slot(m_ctl_game, m_ctl_player) = nm; save_config(m_cfgpath, m_cfg); message("Profile created: " + nm); }
			}
			return;
		}
	}
	else
	{
		ui::event ev;
		while (ui_next(ev))
		{
			ui::result r = m_ctl_scr.handle(ev);
			const ui::item *it = m_ctl_scr.find(r.id);
			const bool on_action = r.id >= ui::ct_act0 && r.id < ui::ct_act0 + int(kNumActions);
			if (r.what == ui::result::back) { save_config(m_cfgpath, m_cfg); m_screen = m_back_to; return; }
			if (r.what == ui::result::changed && it)
			{
				if (r.id == ui::ct_game) { m_ctl_game = it->choice - 1; return; }
				if (r.id == ui::ct_player) { m_ctl_player = std::clamp(it->choice, 0, 3); return; }
				if (r.id == ui::ct_slot)
				{
					if (pad)
					{
						int const want = std::clamp(it->choice, 0, 3);
						if (want == m_ctl_player) m_cfg.pad_slot.erase(pad_guid(pad));   // its own place: nothing to keep
						else m_cfg.pad_slot[pad_guid(pad)] = want;
						save_config(m_cfgpath, m_cfg);
						message(st.pad + " plays as player " + std::to_string(want + 1), 2500);
					}
					else message("Connect this controller first", 2500);
					return;
				}
				if (r.id == ui::ct_profile)
				{
					int c = it->choice - extra;
					profile_slot(m_ctl_game, m_ctl_player) = c < 0 || c >= int(list.size()) ? std::string() : list[size_t(c)].name;
					save_config(m_cfgpath, m_cfg);
					return;
				}
				if (r.id == ui::ct_dead) { prof.deadzone = std::clamp(int(it->value + 0.5f) * 32767 / 100, 1600, 32000); m_profiles.save(prof); }
				if (r.id == ui::ct_short0 || r.id == ui::ct_short0 + 1)
				{
					const int which = r.id == ui::ct_short0 ? 0 : 1;
					if (it->choice >= 0 && it->choice < nmask) prof.combo[int(A_CUSTOM1) - int(kNumButtons) + which] = kMasks[it->choice];
					m_profiles.save(prof);
					return;
				}
			}
			if (r.what == ui::result::context && on_action)
			{
				prof.bind[r.id - ui::ct_act0].clear();
				m_profiles.save(prof);
				if (r.id - ui::ct_act0 == A_DRIBBLE) { m_cfg.keys[m_ctl_player].dribble = SDL_SCANCODE_UNKNOWN; save_config(m_cfgpath, m_cfg); }
				return;
			}
			if (r.what != ui::result::activated) continue;
			if (on_action) { m_capture = r.id - ui::ct_act0; m_captured = false; m_capture_key = SDL_SCANCODE_UNKNOWN; m_capture_until = now + 5000; return; }
			std::string m, path;
			switch (r.id)
			{
				case ui::ct_new: kbd_open(ui::layout::text, "Name of the new profile", prof.name.substr(0, 18) + " copy", 24); return;
				case ui::ct_reset:
				{
					pad_profile d0 = pad_profile::defaults();
					d0.name = prof.name;
					prof = d0;
					m_profiles.save(prof);
					message("Profile reset: " + prof.name);
					return;
				}
				case ui::ct_delete:
				{
					std::string nm = prof.name;
					if (!m_profiles.remove(nm)) { message("The Default profile cannot be deleted"); return; }
					for (auto &p : m_cfg.pad_profile) if (p == nm) p = "Default";
					for (auto &g : m_cfg.game_profiles) for (auto &p : g.second) if (p == nm) p.clear();
					save_config(m_cfgpath, m_cfg);
					message("Profile deleted: " + nm);
					return;
				}
				case ui::ct_export:
				case ui::ct_export_setup:
				{
					bool ok;
					if (r.id == ui::ct_export) ok = m_profiles.export_profile(prof, path);
					else
					{
						std::string pl[4];
						for (int p = 0; p < 4; p++) pl[p] = profile_slot(m_ctl_game, p);
						ok = m_profiles.export_setup(m_ctl_game < 0 ? std::string() : game_list()[size_t(m_ctl_game)].id, pl, path);
					}
					if (ok)
					{
						SDL_SetClipboardText(path.c_str());
						message("Exported (path copied): " + path.substr(m_base.size()), 6000);
					}
					else message("Could not export " + path, 5000);
					return;
				}
				case ui::ct_import:
				{
					std::vector<import_result> setups;
					int n = m_profiles.import_folder(m, setups);
					for (auto &ir : setups) apply_setup(ir);
					if (m.empty()) message("Copy .ini profiles to controller_profiles/import or drop them on the window", 6000);
					else message(std::to_string(n) + " file(s) imported: " + m, 6000);
					return;
				}
			}
		}
	}

	ui::update_controls(m_ctl_scr, st);
	follow_theme(game_list()[size_t(std::clamp(m_sel, 0, ng - 1))].id, now);
	canvas cv(ui::screen::kW, ui::screen::kH);
	m_ctl_scr.draw(cv, m_theme, m_ui_in.last_device(), now);
	m_kbd.draw(cv, m_theme, m_ui_in.last_device(), now);
	if (m_capture >= 0) m_ctl_scr.toast(m_capture == A_DRIBBLE ? "Turbo twice, on one button or key: press it now" : "Press the button or key now. Esc: cancel", now, 200);
	if (!m_message.empty() && SDL_GetTicks() < m_message_until) menu_message(cv, m_message);
	present(cv.px.data(), cv.w, cv.h, false);
	SDL_Delay(8);
}

// Online (U3.5): host or join, the host's address, the port and the input delay.
void app::net_menu_frame()
{
	if (!m_net.active() && !m_chat.empty()) { m_chat.clear(); m_chat_names.clear(); }      // another lobby, another chat
	ui_frame_begin();
	const unsigned now = SDL_GetTicks();
	const game_info &g = game_list()[size_t(m_sel)];
	auto state = [&]()
	{
		ui::online_state st;
		st.game = g.title;
		st.available = games_here() != 0;
		st.address = m_cfg.net_host;
		st.port = m_cfg.net_port;
		st.delay = m_cfg.net_delay;
		st.local_ips = m_local_ips;
		st.typing = m_editing ? m_edit_what : 0;
		st.typed = m_edit;
		st.recent = m_cfg.net_recent;
		st.nickname = m_cfg.net_name;
		st.upnp = m_cfg.net_upnp;
		st.stun = m_cfg.net_stun;
		st.stun_server = m_cfg.net_stun_server;
		return st;
	};
	auto type = [&](int what, const std::string &start, bool join)
	{
		m_edit_what = what; m_edit_join = join;
		if (what == 1) kbd_open(ui::layout::text, "The host's code or address", start, 60);
		else if (what == 3) kbd_open(ui::layout::text, "Your nickname online", start, netplay::NICK_MAX);
		else kbd_open(ui::layout::number, "UDP port (1024 to 65535)", start, 5);
	};
	// the first time online: a nickname has to be chosen, then the game is hosted or joined
	auto need_name = [&](after_name then)
	{
		if (!m_cfg.net_name.empty()) return false;
		m_edit_what = 3; m_edit_join = false;
		kbd_open(ui::layout::text, "Choose a nickname to play online", "", netplay::NICK_MAX);
		m_after_name = then;
		return true;
	};
	if (m_online_scr.tabs.empty()) m_online_scr = ui::make_online(state());
	bool join_now = false, host_now = false;
	if (m_editing)
	{
		// the address or the port, on the on-screen keyboard or typed
		const int typed = kbd_step();
		const after_name then = m_after_name;
		if (typed) m_after_name = after_name::nothing;
		if (typed == 2 && then != after_name::nothing) message("Choose a nickname to play online", 4000);
		if (typed == 1)
		{
			if (m_edit_what == 1) { m_cfg.net_host = m_edit; join_now = m_edit_join && !m_edit.empty(); }
			else if (m_edit_what == 3)
			{
				m_cfg.net_name = netplay::clean_name(m_edit);
				save_config(m_cfgpath, m_cfg);
				SDL_Log("online: nickname \"%s\"", m_cfg.net_name.c_str());
				if (!m_cfg.net_name.empty()) message("Nickname: " + m_cfg.net_name, 3000);
				else message(then == after_name::nothing ? "No nickname: you choose one when you host or join" : "Type a nickname first", 4000);
				host_now = then == after_name::host;
				join_now = then == after_name::join;     // still without a name: asked again below
			}
			else
			{
				int port = 0;
				bool digits = !m_edit.empty() && m_edit.size() <= 5;
				for (char c : m_edit) digits = digits && c >= '0' && c <= '9';
				if (digits) port = atoi(m_edit.c_str());
				if (port >= 1024 && port <= 65535) m_cfg.net_port = port;
				else message("The port is a number from 1024 to 65535", 4000);
			}
		}
	}
	else
	{
		ui::event ev;
		while (ui_next(ev))
		{
			ui::result r = m_online_scr.handle(ev);
			if (r.what == ui::result::back) { m_screen = screen::menu; return; }
			if (r.what == ui::result::changed && r.id == ui::on_delay)
			{
				if (const ui::item *it = m_online_scr.find(r.id)) m_cfg.net_delay = std::clamp(int(it->value + 0.5f), 1, 10);
			}
			if (r.what == ui::result::changed && (r.id == ui::on_upnp || r.id == ui::on_stun))
				if (const ui::item *it = m_online_scr.find(r.id)) { (r.id == ui::on_upnp ? m_cfg.net_upnp : m_cfg.net_stun) = it->on; save_config(m_cfgpath, m_cfg); }
			if (r.what != ui::result::activated) continue;
			if (r.id == ui::on_host)
			{
				if (!games_here()) message("No game has its ROMs yet", 6000);
				else { host_now = true; break; }
			}
			else if (r.id == ui::on_join)
			{
				if (m_cfg.net_host.empty()) { type(1, "", true); break; }
				join_now = true;
				break;
			}
			else if (r.id == ui::on_address) { type(1, m_cfg.net_host, false); break; }
			else if (r.id == ui::on_port) { type(2, std::to_string(m_cfg.net_port), false); break; }
			else if (r.id == ui::on_name) { type(3, m_cfg.net_name, false); break; }
			else if (r.id >= ui::on_recent0 && r.id < ui::on_recent0 + int(m_cfg.net_recent.size()))
			{
				m_cfg.net_host = m_cfg.net_recent[size_t(r.id - ui::on_recent0)];
				join_now = true;
				break;
			}
		}
	}
	if (host_now && !need_name(after_name::host))
	{
		std::string err;
		m_net.set_nickname(m_cfg.net_name);
		if (!m_net.host(u16(m_cfg.net_port), err)) { SDL_Log("online: cannot host on port %d: %s", m_cfg.net_port, err.c_str()); message("Network: " + err, 6000); }
		else
		{
			// the next game: the one selected in the list, or the first with ROMs
			int next = m_sel;
			for (size_t i = 0; i < game_list().size() && !m_avail[size_t(next)]; i++) next = int(i);
			m_net.set_games(games_here());
			m_net.set_lobby_game(next);
			m_lobby_pick = -1;
			SDL_Log("online: a lobby on UDP port %d, delay %d, UPnP %d, STUN %d", m_cfg.net_port, m_cfg.net_delay, int(m_cfg.net_upnp), int(m_cfg.net_stun));
			net_traversal_start();
			m_lobby_scr = ui::screen();
			m_screen = screen::net_lobby;
			return;
		}
	}
	if (join_now && !need_name(after_name::join))
	{
		std::string err;
		m_net.set_nickname(m_cfg.net_name);
		if (!m_net.join(m_cfg.net_host, u16(m_cfg.net_port), err)) { SDL_Log("online: cannot join %s: %s", m_cfg.net_host.c_str(), err.c_str()); message("Network: " + err, 6000); }
		else
		{
			// remembered, the last one first, so it is typed once (U4.2)
			auto &rc = m_cfg.net_recent;
			rc.erase(std::remove(rc.begin(), rc.end(), m_cfg.net_host), rc.end());
			rc.insert(rc.begin(), m_cfg.net_host);
			if (rc.size() > 5) rc.resize(5);
			save_config(m_cfgpath, m_cfg);
			SDL_Log("online: joining %s (UDP port %d, STUN %d)", m_cfg.net_host.c_str(), m_cfg.net_port, int(m_cfg.net_stun));
			net_traversal_start();
			m_join_t = SDL_GetTicks();
			m_net.set_games(games_here());
			m_lobby_pick = -1;
			m_lobby_scr = ui::screen();
			m_screen = screen::net_lobby;
			return;
		}
	}
	ui::update_online(m_online_scr, state());
	ui_show(m_online_scr);
}

// N2: when hosting, the router is asked to forward the port (UPnP, else PCP or NAT-PMP); host and player both ask
// a STUN server for the address and port the internet sees, which is their code.
void app::net_traversal_start()
{
	if (m_cfg.net_upnp && m_net.role() == netplay::mode::host) m_upnp.start(u16(m_cfg.net_port));
	if (!m_cfg.net_stun || m_cfg.net_stun_server.empty()) return;
	const std::string &sv = m_cfg.net_stun_server;
	size_t c = sv.rfind(':');
	net_addr a;
	std::string err;
	if (udp_socket::resolve(sv.substr(0, c), c == std::string::npos ? 3478 : u16(atoi(sv.c_str() + c + 1)), a, err)) m_net.stun_begin(a);
}

// this computer's code and a line on how it was found
std::string app::net_code_note(std::string &code, std::string *longer)
{
	code.clear();
	if (longer) longer->clear();
	const bool host = m_net.role() == netplay::mode::host;
	// IPv6 has no router in the way of the address: this computer's own address and port
	net_addr six{};
	if (m_local6.v6 && m_net.socket().has_ipv6()) { six = m_local6; six.port = m_net.socket().local_port(); }
	std::string note = note_v4(code, host);
	if (six.v6)
	{
		// The short IPv4 code is the one to type. The one with IPv6 is far too long for that: it can
		// be copied, for when the short one does not connect, as on mobile data, where the IPv4
		// address is often shared by many phones
		if (code.empty())
		{
			if (longer) *longer = net_code(six);
			if (m_net.stun_status() != netplay::stun_state::asking) note += " Players with IPv6 can join with the backup code.";
		}
		else if (longer) *longer = net_code_pair(m_code4, six);
	}
	// N2.3: a player who cannot reach the host goes through a player already in
	net_addr relay = host ? m_net.relay_candidate() : net_addr{};
	if (relay.port && m_code4.ip && longer) *longer = net_code_full(m_code4) + "-" + net_code_full(relay);
	if (longer && !longer->empty() && !code.empty()) note += " If somebody still cannot connect, copy the backup code and send it to them.";
	return note;
}

std::string app::note_v4(std::string &code, bool host)
{
	m_code4 = {};
	net_addr ext{};
	if (host && m_upnp.status() == upnp_mapper::state::mapped)
	{
		std::string ip = m_upnp.external_ip();
		int a, b, c, d;
		if (sscanf(ip.c_str(), "%d.%d.%d.%d", &a, &b, &c, &d) == 4) ext = { u32(a) << 24 | u32(b) << 16 | u32(c) << 8 | u32(d), u16(m_cfg.net_port) };
		if (ext.ip) m_net.also_public(ext.ip);
		if (ext.ip && !net_ip_private(ext.ip)) { m_code4 = ext; code = net_code(ext); return "Your router's port is open (" + m_upnp.method() + "): anyone can join with this code."; }
	}
	if (m_net.stun_status() == netplay::stun_state::found)
	{
		m_code4 = m_net.public_addr();
		code = net_code(m_code4);
		if (host) return ext.ip ? "Your router is behind another one, so its open port does not reach the internet. Let each player in by their code."
		                        : "Players join with this code. If one cannot, let them in by their code.";
		return "If the host's code alone does not connect, send them this one.";
	}
	if ((host && m_upnp.status() == upnp_mapper::state::working) || m_net.stun_status() == netplay::stun_state::asking) return "Finding your public address...";
	if (!m_cfg.net_stun && !(host && m_cfg.net_upnp)) return "Codes are off (Online menu). Use an address.";
	return "No public address found. Forward the UDP port on your router, or use a virtual LAN.";
}

// the Lua mods the host runs for this game, for the lobby (roadmap 1.7)
std::string app::net_mod_names(const std::string &game_id)
{
	std::string names;
	for (const auto &n : m_mods.active_names(game_id)) names += (names.empty() ? "" : ", ") + n;
	return names.empty() ? "none" : names;
}

// the lobby (or the players of a game) as the screens show it
ui::lobby_state app::lobby_now()
{
	ui::lobby_state st;
	const bool host = m_net.role() == netplay::mode::host;
	st.host = host;
	st.local_ips = m_local_ips;
	st.port = m_cfg.net_port;
	st.delay = m_cfg.net_delay;
	st.rollback = m_cfg.net_rollback;
	st.address = m_cfg.net_host;
	st.me = m_net.local_slot();
	st.receiving = m_net.stage() == netplay::phase::transfer;
	st.code_note = net_code_note(st.code, &st.code_long);
	st.inviting = m_net.invites();
	st.no_answer = !host && st.me < 0 && SDL_GetTicks() - m_join_t > 5000;
	st.mods = m_net.lobby_mods();
	st.game_on = m_net.game_on();
	st.picked = m_lobby_pick;
	st.game = m_net.lobby_game();
	const auto links = m_net.links();
	for (int k = 0; k < netplay::PLACES; k++)
	{
		const netplay::person &p = m_net.place(k);
		auto &q = st.place[k];
		q.on = p.on; q.host = p.host; q.in_game = p.in_game;
		if (!p.on) continue;
		q.name = p.name.empty() ? "No name" : p.name;
		q.vote = int(p.vote) - 1;
		q.status = p.host ? "host" : "";
		for (auto &l : links) if (l.slot == k) q.status = (p.host ? "host, " : "") + std::to_string(l.ping) + " ms";
	}
	const auto &games = game_list();
	for (size_t g = 0; g < games.size(); g++)
	{
		std::string missing;
		for (int k = 0; k < netplay::PLACES; k++)
			if (m_net.place(k).on && !(m_net.place(k).games >> g & 1)) missing += (missing.empty() ? "" : ", ") + st.place[k].name;
		st.games.push_back({ games[g].title, missing });
	}
	for (const chat_entry &c : m_chat) st.chat.push_back(c.system ? "* " + c.text : c.name + ": " + chat_shown(c.text));
	st.chat_on = m_cfg.chat != 2;
	st.typing = m_chat_typing;
	st.typed = m_chat_text;
	st.vote = m_net.vote_on();
	st.vote_left = m_net.vote_seconds();
	if (st.vote)
	{
		for (size_t g = 0; g < games.size(); g++) if (!(m_net.vote_games() >> g & 1)) st.games[g].missing = "-";      // not offered
		if (st.me >= 0) st.my_vote = std::max(int(m_net.place(st.me).vote) - 1, -1);
	}
	// N2.4: the connection type and every link
	bool forwarded = host && m_upnp.status() == upnp_mapper::state::mapped && !st.code.empty() && st.code_note.find("port is open") != std::string::npos;
	if (m_net.stun_status() == netplay::stun_state::found)
		for (const std::string &ip : m_local_ips) forwarded = forwarded || ip == net_ip_str(m_net.public_addr().ip);   // no router in between
	st.connection = netplay::conn_name(m_net.connection(forwarded));
	for (auto &l : links)
	{
		std::string t = std::to_string(l.ping) + " ms, jitter " + std::to_string(l.jitter) + ", ";
		if (l.via_host) t += "via host";
		else if (l.relayed) t += l.through >= 0 ? "via " + m_net.name_of(l.through) : std::string("relayed");
		else t += l.v6 ? "direct IPv6" : "direct";
		const char *on = netplay::platform_name(m_net.platform_of(l.slot));      // R8.1
		st.links.push_back({ m_net.name_of(l.slot) + (*on ? std::string(" (") + on + ")" : std::string()), t });
	}
	return st;
}

u32 app::games_here() const
{
	u32 mask = 0;
	for (size_t i = 0; i < game_list().size() && i < 32; i++) if (m_avail[i]) mask |= 1u << i;
	return mask;
}

// ---------------------------------------------------------------- chat (N6)
// T (or /) opens a line at the bottom left of an online game, or in the lobby; Enter sends it,
// Esc drops it. With a controller: Say something, in the lobby and in the pause menu.
static constexpr unsigned kChatShown = 9000, kChatFade = 700;

std::string app::chat_hint() const
{
	bool t = true;
	for (const key_map &k : m_cfg.keys)
		for (int i = 0; i < kKeys; i++) t = t && key_at(k, i) != SDL_SCANCODE_T;
#ifdef __ANDROID__
	return "The menu has the chat";
#else
	return t ? "Press 'T' to chat..." : "Press '/' to chat...";
#endif
}

bool app::chat_opens(const SDL_KeyboardEvent &k) const
{
	if (m_cfg.chat == 2 || !m_net.active() || k.repeat || (k.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI))) return false;
	if (k.keysym.sym != SDLK_t && k.keysym.sym != SDLK_SLASH) return false;
	if (m_screen == screen::game ? !m_net_game : m_screen != screen::net_lobby || m_net.local_slot() < 0) return false;
	// a key that plays keeps playing
	if (m_screen == screen::game)
		for (const key_map &m : m_cfg.keys)
			for (int i = 0; i < kKeys; i++) if (key_at(m, i) == k.keysym.scancode) return false;
	return true;
}

void app::chat_open(char key)
{
	m_chat_typing = true;
	m_chat_where = m_screen;
	m_chat_first = key;
	m_chat_t = SDL_GetTicks();
	m_chat_text.clear();
	SDL_StartTextInput();
}

void app::chat_close()
{
	m_chat_typing = false;
	m_chat_quiet = true;
	m_chat_text.clear();
	SDL_StopTextInput();
}

void app::chat_kbd_close()
{
	m_chat_kbd = m_editing = false;
	m_kbd.close();
	SDL_StopTextInput();
}

void app::chat_type(const SDL_KeyboardEvent &k)
{
	const SDL_Keycode s = k.keysym.sym;
	if (s == SDLK_F12 || s == SDLK_PRINTSCREEN) m_shot = true;
	else if (s == SDLK_BACKSPACE) { if (!m_chat_text.empty()) m_chat_text.pop_back(); }
	else if (s == SDLK_v && (k.keysym.mod & (KMOD_CTRL | KMOD_GUI)))
	{
		if (char *t = SDL_GetClipboardText()) { m_chat_text = (m_chat_text + t).substr(0, chat::MAX_LEN); for (char &c : m_chat_text) if (c < 32 || c > 126) c = ' '; SDL_free(t); }
	}
	else if (s == SDLK_ESCAPE || s == SDLK_AC_BACK) chat_close();
	else if (s == SDLK_RETURN || s == SDLK_KP_ENTER || s == SDLK_SELECT)
	{
		const bool any = !chat::clean(m_chat_text).empty();
		chat_say(m_chat_text);
		// in the lobby the line stays open for the next one; Enter on an empty line ends it
		if (any && m_screen == screen::net_lobby) m_chat_text.clear();
		else chat_close();
	}
	else if (k.windowID == 0xFFFFFFFFu && s >= 32 && s < 127 && m_chat_text.size() < chat::MAX_LEN) m_chat_text += char(s);   // a pad script's `key`
}

void app::chat_say(const std::string &text)
{
	if (chat::clean(text).empty()) return;
	if (!m_net.say(text)) chat_system("Too fast: that was not sent");
}

void app::chat_system(const std::string &text)
{
	if (m_cfg.chat == 2) return;
	chat_entry c;
	c.name = "System"; c.text = text; c.color = chat::kSystem; c.system = true; c.until = SDL_GetTicks() + kChatShown;
	m_chat.push_back(c);
	if (m_chat.size() > 100) m_chat.erase(m_chat.begin());
}

void app::chat_poll()
{
	for (const netplay::chat_msg &m : m_net.take_chat())
	{
		if (m_cfg.chat == 2) continue;
		size_t n = 0;
		while (n < m_chat_names.size() && m_chat_names[n] != m.name) n++;
		if (n == m_chat_names.size()) m_chat_names.push_back(m.name);
		chat_entry c;
		c.name = m.name; c.text = m.text; c.color = chat::kColors[n % size_t(chat::kColorCount)];
		c.player = m.place < netplay::SEATS;
		c.until = SDL_GetTicks() + kChatShown + unsigned(m.text.size()) * 40;
		m_chat.push_back(c);
		if (m_chat.size() > 100) m_chat.erase(m_chat.begin());
		SDL_Log("chat: a message, %d characters", int(m.text.size()));      // what was said is not for the log file
	}
}

// what is over the game now: new lines for a while, and while typing the last few
std::vector<chat::line> app::chat_lines(unsigned now) const
{
	std::vector<chat::line> v;
	if (m_cfg.chat == 2) return v;
	for (size_t i = m_chat.size() > 8 ? m_chat.size() - 8 : 0; i < m_chat.size(); i++)
	{
		const chat_entry &c = m_chat[i];
		if (m_cfg.chat == 1 && !c.system && !c.player) continue;
		const int left = int(c.until - now);
		if (left <= 0 && !(m_chat_typing && !c.system)) continue;
		v.push_back({ c.name, c.color, chat_shown(c.text), m_chat_typing || left >= int(kChatFade) ? 1.0f : float(left) / float(kChatFade) });
	}
	if (m_chat_typing) v.push_back({ "Say", 0xffffff, m_chat_text + (now / 500 % 2 ? " " : "_") });
	return v;
}

// The lobby stays from one game to the next: people choose places (the first four are the
// players), the host moves or removes them and picks the game, or lets everybody vote.
void app::net_lobby_frame()
{
	m_net.set_games(games_here());
	m_net.poll();
	for (const std::string &l : m_net.take_notices()) { message(l, 4000); chat_system(l); }
	chat_poll();
	if (!m_net.active())
	{
		message("Network: " + m_net.error(), 6000);
		m_screen = screen::net_menu;
		return;
	}
	ui_frame_begin();
	const bool host = m_net.role() == netplay::mode::host;
	const int game = m_net.lobby_game();
	if (host)
	{
		m_net.set_lobby_mods(game >= 0 ? net_mod_names(game_list()[size_t(game)].id) : "");
	}
	if (game >= 0) m_sel = game;            // the look of the menus follows the next game
	if (m_lobby_pick >= 0 && (!host || !m_net.place(m_lobby_pick).on)) m_lobby_pick = -1;
	const bool voting = m_net.vote_on();
	if (m_lobby_voting && !voting && game >= 0) message(std::string("The vote: ") + game_list()[size_t(game)].title, 5000);
	m_lobby_voting = voting;
	if (m_lobby_scr.tabs.empty()) m_lobby_scr = ui::make_lobby(lobby_now());
	bool start = false;
	if (m_chat_kbd && !host && m_net.start_received()) chat_kbd_close();      // the others are not kept waiting
	if (m_editing && m_chat_kbd)
	{
		const int r = kbd_step();
		if (r) m_chat_kbd = false;
		if (r == 1) chat_say(m_edit);
		ui::update_lobby(m_lobby_scr, lobby_now());
		ui_show(m_lobby_scr);
		return;
	}
	if (m_editing)
	{
		// a player's code, to let them in
		if (kbd_step() == 1)
		{
			net_addr a, a6;
			if (net_code_parse(m_edit, a, &a6))
			{
				m_net.invite(a);
				if (a6.v6) m_net.invite(a6);
				message("Letting " + net_code(a) + " in for 60 seconds", 3000);
			}
			else message("That is not a code: letters and digits, like ABC-DEFG", 5000);
		}
		ui::update_lobby(m_lobby_scr, lobby_now());
		ui_show(m_lobby_scr);
		return;
	}
	ui::event ev;
	while (ui_next(ev))
	{
		ui::result r = m_lobby_scr.handle(ev);
		if (r.what == ui::result::back && m_lobby_pick >= 0) { m_lobby_pick = -1; continue; }
		if (r.what == ui::result::back || (r.what == ui::result::activated && r.id == ui::lb_leave))
		{
			// Back once by accident does not send everybody home
			if (r.what == ui::result::back && m_net.players() > 1) { m_lobby_scr.ask(host ? "Close the lobby? Everybody has to leave it." : "Leave the lobby?", ui::lb_leave); continue; }
			m_net.stop(); m_screen = screen::net_menu; return;
		}
		if (r.what == ui::result::yes && r.id == ui::lb_leave) { m_net.stop(); m_screen = screen::net_menu; return; }
		if (r.what == ui::result::yes && r.id == ui::lb_kick) { m_net.kick(m_lobby_pick); m_lobby_pick = -1; continue; }
		if (r.what == ui::result::changed)
		{
			const ui::item *it = m_lobby_scr.find(r.id);
			if (it && r.id == ui::lb_delay) m_cfg.net_delay = std::clamp(int(it->value + 0.5f), 1, 10);
			if (it && r.id == ui::lb_rollback) { m_cfg.net_rollback = it->on; save_config(m_cfgpath, m_cfg); }
			if (it && r.id == ui::lb_game && host) m_net.set_lobby_game(it->choice);
			continue;
		}
		if (r.what != ui::result::activated) continue;
		if (r.id == ui::lb_say)
		{
			// a controller or a finger types on the on-screen keyboard
			const ui::device d = m_ui_in.last_device();
			if (d == ui::device::keyboard || d == ui::device::mouse) { chat_open(0); continue; }
			m_chat_kbd = true;
			kbd_open(ui::layout::chat, "Say to everybody", "", chat::MAX_LEN);
			break;
		}
		if (r.id == ui::lb_invite) { kbd_open(ui::layout::text, "The player's code", "", 48); break; }
		if (r.id == ui::lb_copy)
		{
			std::string code;
			net_code_note(code);
			if (code.empty()) message("No code yet", 3000);
			else { SDL_SetClipboardText(code.c_str()); message("Copied: " + code, 3000); }
		}
		else if (r.id == ui::lb_backup)
		{
			std::string code, longer;
			net_code_note(code, &longer);
			if (!longer.empty()) { SDL_SetClipboardText(longer.c_str()); message("Copied the backup code: paste it into a chat", 4000); }
		}
		else if (r.id == ui::lb_start) start = true;
		else if (r.id == ui::lb_put) m_lobby_pick = -1;
		else if (r.id == ui::lb_kick) m_lobby_scr.ask("Remove " + m_net.name_of(m_lobby_pick) + "? They cannot come back to this lobby.", ui::lb_kick);
		else if (r.id == ui::lb_count) m_net.end_vote();
		else if (r.id == ui::lb_vote)
		{
			// the games everybody has
			u32 mask = games_here();
			for (int k = 0; k < netplay::PLACES; k++) if (m_net.place(k).on) mask &= m_net.place(k).games;
			if (!mask) message("There is no game that everybody has the ROMs for", 5000);
			else m_net.start_vote(mask);
		}
		else if (r.id >= ui::lb_vote0 && r.id < ui::lb_vote0 + int(game_list().size())) m_net.vote(r.id - ui::lb_vote0);
		else if (r.id >= ui::lb_place0 && r.id < ui::lb_place0 + netplay::PLACES)
		{
			const int k = r.id - ui::lb_place0;
			if (host && m_lobby_pick >= 0) { if (k != m_lobby_pick) m_net.move(m_lobby_pick, k); m_lobby_pick = -1; }
			else if (!m_net.place(k).on) m_net.want_place(k);                  // first come, first served
			else if (host) m_lobby_pick = k;
			else if (k != m_net.local_slot()) message(m_net.name_of(k) + " is there. The host can move people", 3000);
		}
	}

	if (host && start && m_net.stage() == netplay::phase::lobby)
	{
		if (game < 0 || !m_avail[size_t(game)]) { message(game < 0 ? std::string("Choose a game first") : m_why[size_t(game)], 6000); return; }
		if (!m_net.here()) { message("Nobody is a player: choose P1 to P4 first", 5000); return; }
		const game_info &g = game_list()[size_t(game)];
		m_net_game = true;
		m_rb_on = false;
		if (!start_game(game)) { m_net_game = false; m_screen = screen::net_lobby; return; }
		// the host's Lua mods run on every computer, under both netcodes
		const netplay::netcode code = m_cfg.net_rollback ? netplay::netcode::rollback : netplay::netcode::lockstep;
		std::string mods = m_mods.net_description(g.id);
		if (m_cfg.net_rollback) mods = mod_manager::rollback_description(mods);
		m_net.host_start(g.id, m_mods.net_fingerprint(m_mach->fingerprint()), m_cfg.dips, m_mach->nvram(), m_cfg.net_delay, mods, code);
		message("Online game: " + std::to_string(m_net.here()) + " players", 3000);
		chat_system(chat_hint());
		SDL_Log("online: game started, %d players, %d in the lobby, delay %d, %s, connection %s", m_net.here(), m_net.players(), m_cfg.net_delay, netplay::netcode_name(code), netplay::conn_name(m_net.connection(false)));
		return;
	}
	if (!host && m_net.start_received()) { net_load(); return; }

	ui::update_lobby(m_lobby_scr, lobby_now());
	ui_show(m_lobby_scr);
}

// The host has started a game, or one was running when we joined: load it. Whoever cannot stays
// in the lobby, the others play.
void app::net_load()
{
	int idx = -1;
	for (size_t i = 0; i < game_list().size(); i++) if (m_net.start_game_id() == game_list()[i].id) idx = int(i);
	std::string why;
	if (idx < 0) why = "unknown game: " + m_net.start_game_id();
	else if (!m_avail[size_t(idx)]) why = std::string("no ROMs for ") + game_list()[size_t(idx)].title;
	// exactly the host's Lua mods, with its options (roadmap 1.7); this computer's own
	// settings come back when the game ends
	if (why.empty()) m_mods.net_apply(game_list()[size_t(idx)].id, m_net.start_mods(), why);
	if (why.empty())
	{
		m_net_game = true;
		m_rb_on = false;
		if (!start_game(idx, true)) why = "the game could not be loaded";
		else if (m_mods.net_fingerprint(m_mach->fingerprint()) != m_net.start_fingerprint()) why = "the ROMs (or Lua mods) are not the same as the host's";
	}
	if (why.empty())
	{
		m_mach->set_nvram(m_net.start_nvram());
		m_mach->set_dips(m_net.start_dips());
		m_mach->reset();
		const std::vector<u8> state = m_net.start_state();
		if (!state.empty())
		{
			// it was running: go on from where it is. A replay needs the start, so there is none
			u32 saved = 0, now = 0;
			if (!read_state(state, why, saved, now)) why = "the running game could not be loaded: " + why;
			else if (saved != now) why = "the running game did not load as it was";
			m_rec_on = false;
			SDL_Log("online: came in at frame %u, game state %08x", m_net.start_frame(), now);
		}
	}
	if (!why.empty())
	{
		SDL_Log("online: this game cannot be played here: %s", why.c_str());
		m_net.client_ready(false, why);
		m_rec_on = false;
		if (m_mach) { m_to_lobby = true; stop_game(); }
		else m_mods.net_restore();
		m_net_game = false;
		m_screen = screen::net_lobby;
		message("You wait in the lobby: " + why, 8000);
		return;
	}
	m_net.client_ready(true, "");
	chat_system(chat_hint());
	if (!m_net.seated()) message("Watching. Start: take an open seat", 6000);
}

// host: somebody has come in during the game and needs it as it stands
void app::net_give_state()
{
	std::vector<u8> file;
	std::string err;
	u32 hash = 0;
	const u32 f = m_net.frame();
	bool ok = true;
	if (m_net.code() == netplay::netcode::rollback)
	{
		if (!m_rb_on || m_rb.confirmed() != f) return;     // in a moment
		ok = m_rb.at_confirmed(m_rb_game, [&] { return pack_state(file, err, hash); });
	}
	else ok = pack_state(file, err, hash);
	if (!ok) { m_net.refuse_state(err.empty() ? "the running game could not be copied" : err); return; }
	SDL_Log("online: the game at frame %u is sent, game state %08x, %d bytes", f, hash, int(file.size()));
	m_net.give_state(f, file);
}

// N9.2: one display frame under rollback. Every input the network has brought goes to the
// rollback, which corrects what it guessed wrong (loading a state and running the frames
// again) and runs the next frame with guesses for what has not come yet; this computer's
// input is sampled `delay` frames ahead, as in lockstep, and sent at once. netplay then
// counts the frames that are confirmed, with the hash of their final run (desync check).
bool app::step_rollback(const cabinet_inputs &local)
{
	if (m_net.stage() != netplay::phase::running) return false;   // a player waits for the host's first frames
	const int n = netplay::SEATS, me = m_net.seated() ? m_net.local_slot() : -1, delay = m_net.delay();
	if (!m_rb_on)
	{
		rec_begin();
		const u32 first = m_net.start_frame();      // not 0: came in while it ran
		m_rb_game.start(*m_mach, m_mods, first);
		m_rb.start(n, me, rollback_sync::MAX_PREDICT, first);
		if (!first) for (int s = 0; s < n; s++) for (int f = 0; f < delay; f++) m_rb.set_input(s, u32(f), 0);
		m_rb_on = true;
		m_rb_tick = 0;
	}
	m_rb.set_local(me);
	for (auto &c : m_net.take_seat_changes()) m_rb.forget(c.slot, c.from);
	{
		u8 empty = 0;
		for (int s = 0; s < n; s++) if (m_net.gone(s)) empty |= u8(1u << s);
		m_rb.set_vacant(empty);
	}
	u16 v;
	for (u32 f = m_rb.confirmed(); f < m_rb.confirmed() + u32(rollback_sync::RING) - 4; f++)
		for (int s = 0; s < n; s++)
			if (!m_rb.has_input(s, f) && m_net.slot_input(s, f, v)) m_rb.set_input(s, f, v);
	// GGPO's time sync: a computer ahead of the others lets a frame pass now and then
	const int half = int(std::lround(m_net.rtt_ms() / 2.0 * m_mach->refresh_hz() / 1000.0));
	const bool wait = m_rb.frame_advantage(half) >= 2 && (++m_rb_tick & 1);
	bool ran = false;
	const u32 before = m_rb.stats().rollbacks;
	// (the host: a seat is being taken, and not everybody knows of it yet)
	if (wait || (me >= 0 && m_net.held(m_rb.head() + u32(delay)))) m_rb.correct(m_rb_game);
	else
	{
		const u32 tf = m_rb.head() + u32(delay);
		if (me >= 0 && !m_rb.has_input(me, tf))
		{
			m_net.set_local_input(tf, local.p[0]);
			m_rb.set_input(me, tf, net_pack_input(local.p[0]));
		}
		ran = m_rb.advance(m_rb_game);
	}
	if (m_rb.failed())
	{
		SDL_Log("online: rollback stopped: %s", m_rb_game.why().c_str());
		m_net.stop("a player's game could not be corrected");
		stop_game();
		message("The online game had to stop: " + m_rb_game.why(), 6000);
		return false;
	}
	if (m_rb.stats().rollbacks != before) m_join.jump();      // the sound goes on from the corrected game: no click
	m_rb_game.confirm(m_rb, m_rec_on ? &m_rec : nullptr);     // final frames: recorded (N5.4), the scripts' files written
	m_net.flush();
	while (m_net.frame() < m_rb.confirmed() && m_net.can_run())
	{
		const u32 f = m_net.frame();
		if (m_net.merged_input(f) != m_rb.used_inputs(f) && !m_net.desynced())
			SDL_Log("online: rollback ran frame %u with other inputs than the merged ones", f);
		m_net.frame_done(m_rb.hash_of(f));
	}
	return ran;
}

// Online: who watches takes an open seat with Start, as at a cabinet. Once the seat is theirs,
// Start is pressed for them, so that the one press is enough.
cabinet_inputs app::net_seat_input(cabinet_inputs in)
{
	const bool start = in.p[0].start;
	if (!m_net.seated())
	{
		if (start && !m_wish_held)
		{
			bool open = false;
			for (int s = 0; s < netplay::SEATS; s++) open = open || m_net.gone(s);
			if (open) { m_net.want_place(netplay::ANY_SEAT); message("Taking a seat...", 3000); }
			else message("All four seats are taken: you are watching", 3000);
		}
		m_seat_start = 40;
	}
	else if (m_seat_start > 0)
	{
		m_seat_start--;
		in.p[0].start = m_seat_start < 20 && m_seat_start >= 10;
	}
	m_wish_held = start;
	return in;
}

// One frame of the game, when it is due. menu_open: the pause menu is up, so offline nothing
// runs and online this computer sends neutral inputs.
bool app::step_game(bool menu_open)
{
	bool ran = false;
	if (m_net_game)
	{
		m_net.poll();
		for (const std::string &l : m_net.take_notices()) { if (m_cfg.chat == 2) message(l, 5000); else chat_system(l); }
		chat_poll();
		if (!m_net.active()) { stop_game(); return false; }
		// the host has ended the game (or this computer fell so far behind that it gets it anew)
		if (m_net.stage() == netplay::phase::lobby || m_net.reload()) { m_to_lobby = true; stop_game(); return false; }
		if (m_net.wants_state()) net_give_state();
		if (m_net.code() == netplay::netcode::rollback)
		{
			ran = step_rollback(net_seat_input(menu_open ? menu_inputs() : gather_inputs()));
			if (!m_mach) return false;
		}
		else if (m_net.can_run())
		{
			cabinet_inputs local = net_seat_input(menu_open ? menu_inputs() : gather_inputs());
			if (!menu_open && m_net.seated()) m_mods.apply_presses(local, m_net.local_slot());   // nba.press (1.6), sent like the pad
			cabinet_inputs in = m_net.frame_inputs(local.p[0]);
			rec_frame(in);                                             // N5.4: the same on every computer
			m_mods.take_inputs(in);                                    // nba.input / nba.hold (6.F2)
			m_mach->set_inputs(in);
			m_mach->run_frame();
			m_mods.frame();
			m_net.frame_done(m_mach->state_hash());
			ran = true;
		}
	}
	else if (taking()) { if (!m_paused && !menu_open) ran = take_step(); }
	else if (m_play.active()) ran = watch_step();                             // N5.4
	else if (!m_paused && !menu_open)
	{
		cabinet_inputs in = gather_inputs();
		m_mods.apply_presses(in);                                          // nba.press (1.6)
		rec_frame(in);
		m_mods.take_inputs(in);                                            // nba.input / nba.hold (6.F2)
		past_note(in);
		m_mach->set_inputs(in);
		m_mach->run_frame();
		m_mods.frame();
		ran = true;
	}
	if (ran && m_net_game && m_rec_on)
		for (int s = 0; s < netplay::SEATS; s++) m_rec.note_name(s, m_net.gone(s) ? "" : m_net.name_of(s));
	for (const auto &l : m_mods.take_log(!m_cfg.mod_messages)) if (!m_play.seeking()) message(l, 4000);
	if (ran)
	{
		for (int &c : m_coin_pulse) c = std::max(0, c - 1);
		m_service_pulse = std::max(0, m_service_pulse - 1);
		m_abuf.clear();
		m_mach->take_audio(m_abuf);
		if (watching() && m_watch_quiet) { m_abuf.clear(); m_join.jump(); }   // sound at normal speed only
		m_join.apply(m_abuf);
		if (m_audio_ratio != 1.0 && m_abuf.size() > 1)
		{
			// Match display: a frame's sound in the time of a display refresh (linear resampling)
			// plus at most 0.5% either way to keep about 40 ms queued (the refresh is never exactly its
			// nominal rate)
			const double queued = m_audio ? double(SDL_GetQueuedAudioSize(m_audio)) / sizeof(float) * 1000.0 / 48000.0 : 40.0;
			const double trim = 1.0 + 0.005 * std::clamp((40.0 - queued) / 40.0, -1.0, 1.0);
			double want = double(m_abuf.size()) * m_audio_ratio * trim + m_audio_frac;
			size_t n = size_t(std::max(1.0, std::floor(want)));
			m_audio_frac = want - double(n);
			std::vector<float> out(n);
			double step = double(m_abuf.size() - 1) / double(std::max<size_t>(1, n - 1));
			for (size_t i = 0; i < n; i++)
			{
				double x = double(i) * step;
				size_t a = std::min(size_t(x), m_abuf.size() - 1), b = std::min(a + 1, m_abuf.size() - 1);
				float f = float(x - double(a));
				out[i] = m_abuf[a] * (1.0f - f) + m_abuf[b] * f;
			}
			m_abuf.swap(out);
		}
		if (m_audio && !m_abuf.empty())
		{
			for (float &v : m_abuf) v = std::clamp(v * m_cfg.volume * 1.6f, -1.0f, 1.0f);
			// keep latency bounded (about 120 ms)
			if (SDL_GetQueuedAudioSize(m_audio) < 48000 * 4 / 8)
				SDL_QueueAudio(m_audio, m_abuf.data(), Uint32(m_abuf.size() * sizeof(float)));
		}
	}
	return ran;
}

// A wide view draws along with the game, so one made while the game stands still (a paused game
// or replay, the shape or court view changed) would have no picture until it goes on. The game
// runs the frame or two that takes, and is then put back exactly as it was.
void app::draw_still_wide()
{
	if (!m_wide || m_wide->frames() > 0 || m_wide_asked || m_net_game || m_play.seeking()) return;
	m_wide_asked = true;
	std::vector<u8> now;
	if (!m_mach->save_state_to(now)) return;
	const u32 hash = m_mach->state_hash();
	const std::vector<u32> px(m_mach->frame(), m_mach->frame() + size_t(m_mach->width()) * m_mach->height());
	m_wide->go_on();
	for (int i = 0; i < 8 && m_wide->frames() < 1; i++) m_mach->run_frame();
	m_mach->load_state(now);
	m_mach->show_frame(px);
	m_abuf.clear();
	m_mach->take_audio(m_abuf);
	m_abuf.clear();
	m_wide->drop_unfinished();
	if (m_scripted) SDL_Log("picture drawn while paused: %d columns, %s", m_wide->columns(), m_mach->state_hash() == hash ? "the game state as it was" : "the game state is NOT as it was");
}

// the game's picture now, kept as the newest of two (the frame rate setting blends them)
void app::keep_picture(bool ran)
{
	update_wide();
	if (!ran) draw_still_wide();
	if (m_wide_wait > 0 && m_wide && m_wide->frames() < 1 && !m_pic[m_pic_cur].empty())
	{
		m_wide_wait -= ran;
		m_pic_pair = false;
		return;
	}
	m_wide_wait = 0;
	int w = m_mach->width(), h = m_mach->height();
	// in play, with Widescreen: the wide picture; on fixed screens the game's own 4:3 picture
	m_presenting_wide = m_wide && m_wide->show_wide() && m_mach->pens();
	if (m_presenting_wide) { w = m_wide->columns(); h = m_wide->lines(); }
	m_pic_crop = m_presenting_wide ? wide_view::HEIGHT - h : 0;
	m_pic_top = m_presenting_wide ? m_wide->top() : 0;
	m_pic_pair = !m_pic[m_pic_cur].empty() && w == m_pic_w && h == m_pic_h;
	m_pic_cur ^= 1;
	std::vector<u32> &px = m_pic[m_pic_cur];
	px.assign(size_t(w) * h, 0xff000000u);
	m_pic_w = w; m_pic_h = h;
	// the wide picture: 1 frame old, 2 when the game left out drawing in the last one
	m_pic_age = m_presenting_wide && m_mods.frame_count() - m_wide->done_at() <= 1 ? 1 : 2;
	m_pic_pan = m_presenting_wide ? m_wide->render_centre() - m_wide->game_centre() : 0;
	if (m_presenting_wide)
	{
		const u32 *pens = m_mach->pens();
		for (int y = 0; y < h; y++)
		{
			const u16 *src = m_wide->picture() + size_t(y) * m_wide->pitch();
			u32 *dst = &px[size_t(y) * w];
			for (int x = 0; x < w; x++) dst[x] = pens[src[x] & 0x7fff] | 0xff000000u;
		}
	}
	else
		std::memcpy(px.data(), m_mach->frame(), size_t(w) * h * 4);
}

// steps: game frames to run now (0 to 3: Smooth runs them on the game's own clock); blend:
// below 1, the picture shown is that far from the one before to the newest (Smooth)
bool app::game_frame(int steps, float blend)
{
	// Esc, the Guide button, or the held shortcut: the pause menu (U5.1)
	if (m_menu_back || pause_shortcut()) { open_pause(); return false; }
	for (watch w : std::vector<watch>(std::exchange(m_watch_cmds, {}))) if (watching() && m_screen == screen::game) do_watch(w);
	if (m_screen != screen::game) return false;
	bool ran = false;
	for (int i = 0; i < steps; i++)
	{
		bool r = step_game(false);
		if (m_screen != screen::game) return ran || r;
		if (!r) break;
		ran = true;
		keep_picture(true);
	}
	if ((!ran && steps > 0) || m_pic[m_pic_cur].empty()) { keep_picture(false); m_pic_pair = false; }
	const int w = m_pic_w, h = m_pic_h;
	canvas cv(w, h);
	const std::vector<u32> &cur = m_pic[m_pic_cur], &prev = m_pic[m_pic_cur ^ 1];
	const u32 a = u32(std::clamp(blend, 0.0f, 1.0f) * 256.0f);
	if (a < 256 && m_pic_pair)
		for (size_t i = 0; i < cv.px.size(); i++)
		{
			const u32 p = prev[i], c = cur[i];
			const u32 rb = (((p & 0xff00ff) * (256 - a) + (c & 0xff00ff) * a) >> 8) & 0xff00ff;
			const u32 g = (((p & 0x00ff00) * (256 - a) + (c & 0x00ff00) * a) >> 8) & 0x00ff00;
			cv.px[i] = 0xff000000u | rb | g;
		}
	else
		std::memcpy(cv.px.data(), cur.data(), size_t(w) * h * 4);
	const bool shot = m_shot;
	if (shot && !m_scripted) save_screenshot(cur.data(), w, h);   // the game picture, without the overlay
	draw_mod_overlay(cv, m_mods.draws(), (cv.w - 400) / 2, m_pic_age, m_pic_pan, m_pic_crop, m_pic_top);   // nba.text / rect / line (1.6)
	draw_overlay(cv);
	if (shot && m_scripted) save_screenshot(cv.px.data(), cv.w, cv.h);   // a scripted run shows what the player sees
	present(cv.px.data(), w, h, true);
	return ran;
}

// ---------------------------------------------------------------- save states (N1.4)
// Offline only: the pause menu shows Save and Load when save_states is on and the game is
// not online, and both check that again here. A slot holds the machine and the Lua
// scripts' state (state_file.h); it loads only into the same game and the same build.
std::string app::slot_path(int n) const
{
	return path_join(path_join(path_join(m_base, "states"), game_list()[size_t(m_cur_game)].id), "slot" + std::to_string(n + 1) + ".state");
}

void app::read_slots()
{
	for (int n = 0; n < 3; n++)
	{
		m_slot_info[n].clear();
		std::vector<u8> f;
		state_file::header h;
		if (!read_whole_file(slot_path(n), f)) continue;
		if (!state_file::read_header(f, h)) { m_slot_info[n] = "damaged"; continue; }
		if (h.build != app_version()) { m_slot_info[n] = "other version"; continue; }
		// the time when it was saved today, else the day (the menu's value column is narrow)
		std::time_t t = std::time_t(h.saved_at), now = std::time(nullptr);
		std::tm a = *std::localtime(&t), b = *std::localtime(&now);
		char when[32];
		std::strftime(when, sizeof(when), a.tm_yday == b.tm_yday && a.tm_year == b.tm_year ? "%H:%M" : "%d %b", &a);
		m_slot_info[n] = when;
	}
}

bool app::write_state(const std::string &path, std::string &err, u32 &hash)
{
	std::vector<u8> file;
	if (!pack_state(file, err, hash)) return false;
	if (!write_whole_file(path, file)) { err = "could not write " + path; return false; }
	return true;
}

// the running game as a state file
bool app::pack_state(std::vector<u8> &file, std::string &err, u32 &hash)
{
	std::vector<u8> mach, scripts;
	if (!m_mach->save_state_to(mach)) { err = m_mach->state_error(); return false; }
	if (!m_mods.save_state(scripts, err)) return false;
	state_file::header h;
	h.build = app_version();
	h.game = game_list()[size_t(m_cur_game)].id;
	h.saved_at = int64_t(std::time(nullptr));
	h.hash = hash = m_mach->state_hash();
	if (!state_file::pack(h, mach, scripts, file)) { err = "could not pack the state"; return false; }
	return true;
}

void app::save_slot(int n)
{
	std::string err;
	u32 hash = 0;
	if (!write_state(slot_path(n), err, hash)) { message("Could not save: " + err, 4000); return; }
	m_rec_slot[n] = { m_rec_on, m_rec_reset, hash, m_rec_on ? m_rec : replay() };
	m_rec_slot[n].rec.answers = m_mods.outside().list;
	SDL_Log("save state: slot %d saved, game state %08x", n + 1, hash);
	message("Saved in slot " + std::to_string(n + 1), 2000);
	read_slots();
}

// into the running game; err is empty when there is no file
bool app::read_state(const std::string &path, std::string &err, u32 &saved, u32 &now)
{
	std::vector<u8> file;
	err.clear();
	return read_whole_file(path, file) && read_state(file, err, saved, now);
}

bool app::read_state(const std::vector<u8> &file, std::string &err, u32 &saved, u32 &now)
{
	std::vector<u8> mach, scripts, before;
	state_file::header h;
	err.clear();
	if (!state_file::unpack(file, h, mach, scripts, err)) return false;
	if (h.game != game_list()[size_t(m_cur_game)].id) { err = "a state of another game"; return false; }
	if (h.build != app_version()) { err = "saved by another version (" + h.build + ")"; return false; }
	// a machine load that fails part way leaves the machine changed: keep it as it is now
	if (!m_mach->save_state_to(before)) { err = m_mach->state_error(); return false; }
	bool mach_ok = true;
	if (!m_mods.load_state(scripts, err, [&] { mach_ok = m_mach->load_state(mach); if (!mach_ok) err = m_mach->state_error(); return mach_ok; }))
	{
		if (!mach_ok) m_mach->load_state(before);
		if (err.empty()) err = "the state could not be loaded";
		return false;
	}
	if (m_audio) SDL_ClearQueuedAudio(m_audio);
	m_join.jump();
	saved = h.hash;
	now = m_mach->state_hash();
	return true;
}

bool app::load_slot(int n)
{
	std::string err;
	u32 saved = 0, now = 0;
	const u32 left_at = m_mach->state_hash();
	if (!read_state(slot_path(n), err, saved, now))
	{
		message(err.empty() ? "Slot " + std::to_string(n + 1) + " is empty" : "Could not load: " + err, err.empty() ? 2000 : 4000);
		return false;
	}
	m_past.clear();
	SDL_Log("save state: slot %d loaded, game state %08x%s", n + 1, now, now == saved ? ", as saved" : ", NOT as saved");
	message("Loaded slot " + std::to_string(n + 1), 2000);
	// the recording goes back to where the slot was saved. A slot of another session has no
	// way from power-on to it: what was recorded so far is kept, and the rest is not recorded
	if (m_rec_slot[n].ok && m_rec_slot[n].hash == saved && now == saved)
	{
		m_rec = m_rec_slot[n].rec;
		m_rec_reset = m_rec_slot[n].reset;
		m_mods.outside().list = m_rec.answers;
		m_rec_on = true;
	}
	else if (m_rec_on)
	{
		rec_save(left_at);
		m_rec_on = false;
		SDL_Log("replay: recording ends here, the loaded state is from another session");
		message("Loaded slot " + std::to_string(n + 1) + ". No replay from here", 3500);
	}
	return true;
}

// ---------------------------------------------------------------- replays: recording (N5.4)
void app::reset_game()
{
	m_mach->reset();
	m_past.clear();
	m_rec_reset = true;                  // it happened before the next frame
	message("Reset", 1500);
}

// before each frame, with the inputs it gets (before a mod holds any of them back)
// what the recorded game starts with, noted just before its first frame
void app::rec_begin()
{
	if (m_rec_on && m_rec_new)
	{
		m_rec_new = false;
		m_rec.game = game_list()[size_t(m_cur_game)].id;
		m_rec.mods = m_mods.net_description(m_rec.game);
		m_rec.started_at = int64_t(std::time(nullptr));
		m_rec.online = m_net_game;
		m_rec.players = u8(m_net_game ? m_net.here() : 1);
		m_rec.dips = m_net_game && m_net.joined() ? m_net.start_dips() : m_cfg.dips;
		m_rec.nvram = m_mach->nvram();
		m_rec.fingerprint = m_mach->fingerprint();
	}
}

void app::rec_frame(const cabinet_inputs &in)
{
	if (!m_rec_on) return;
	rec_begin();
	m_rec.record(in, m_rec_reset, *m_mach);
	m_rec_reset = false;
}

static std::string utf8_of(const std::filesystem::path &p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }

// into replays/<game>/<date>.njr, the 20 newest of each game; the same file when called again
void app::rec_save(u32 end_hash)
{
	if (!m_rec_on || m_cur_game < 0 || m_rec.count() < 600) return;
	if (taking() && !take_unlimited()) return;       // a short try is not kept
	m_rec.end_hash = end_hash;
	m_rec.build = app_version();
	m_rec.answers = m_mods.outside().list;
	const std::string dir = path_join(path_join(m_base, "replays"), m_rec.game);
	if (m_rec_path.empty())
	{
		std::time_t t = std::time_t(m_rec.started_at);
		char name[40];
		std::strftime(name, sizeof name, "%Y%m%d-%H%M%S.njr", std::localtime(&t));
		m_rec_path = path_join(dir, name);
	}
	const std::vector<u8> file = m_rec.encode();
	if (file.empty() || !write_whole_file(m_rec_path, file)) { SDL_Log("replay: could not write %s", m_rec_path.c_str()); return; }
	SDL_Log("replay: %u frames saved as %s (%d bytes), game state %08x", m_rec.count(), m_rec_path.c_str(), int(file.size()), end_hash);
	std::vector<std::string> all;
	std::error_code ec;
	for (auto &e : std::filesystem::directory_iterator(std::filesystem::u8path(dir), ec))
		if (e.path().extension() == ".njr") all.push_back(utf8_of(e.path()));
	std::sort(all.begin(), all.end());
	for (size_t i = 0; i + 20 < all.size(); i++) std::filesystem::remove(std::filesystem::u8path(all[i]), ec);
}

// ---------------------------------------------------------------- replays: watching
static constexpr double kWatchSpeed[] = { 0.25, 0.5, 1, 2, 4, 8 };

bool app::start_replay(const std::string &path)
{
	std::vector<u8> file;
	replay rp;
	std::string why;
	auto refuse = [&](const std::string &w) { SDL_Log("replay: %s not played: %s", path.c_str(), w.c_str()); message("Cannot play: " + w, 6000); return false; };
	if (!read_whole_file(path, file)) return refuse("the file cannot be read");
	if (!replay::decode(file, rp, why)) return refuse(why);
	int idx = -1;
	for (size_t i = 0; i < game_list().size(); i++) if (rp.game == game_list()[i].id) idx = int(i);
	if (idx < 0) return refuse("it is of a game this version does not have");
	if (!m_avail[size_t(idx)]) return refuse(std::string("you don't have ") + game_list()[size_t(idx)].title);
	// the Lua mods it was recorded with, with their options; the player's own come back after
	m_mods.scan(path_join(m_base, "mods"), path_join(m_base, "mods.ini"));
	if (!m_mods.net_apply(rp.game, rp.mods, why, "the replay")) return refuse(why);
	// Maximum Hangtime has two versions: the one that was recorded is used, whichever is set
	bool same = false;
	for (int k = 0; k < 2 && !same; k++)
	{
		if (k == 1) { if (rp.game != "nbamht") break; m_cat->set_mht_version(1 - m_cfg.mht_version); }
		if (!start_game(idx, false, &rp)) { m_mods.net_restore(); m_cat->set_mht_version(m_cfg.mht_version); m_screen = screen::replays; return false; }
		same = m_mach->fingerprint() == rp.fingerprint;
	}
	if (!same)
	{
		stop_game();
		m_screen = screen::replays;
		return refuse("your ROMs are not the ones it was recorded with");
	}
#ifdef __ANDROID__
	const size_t marks = 20;             // save states kept for going back, about 2.6 MB each
#else
	const size_t marks = 48;
#endif
	const std::string build = rp.build;
	m_play.begin(std::move(rp), *m_mach, m_mods, marks);
	for (const std::string &v : m_cfg.replay_views)
		if (m_mods.set_view(v, true)) SDL_Log("replay: %s is shown over it", v.c_str());
	m_watch_path = path;
	m_watch_paused = m_watch_quiet = m_watch_drift_said = false;
	m_watch_speed = 2;
	m_watch_acc = 0;
	m_take = take::off;
	m_take_player = -1;
	m_watch_cmds.clear();
	m_watch_hud_until = SDL_GetTicks() + 4000;
	SDL_SetWindowTitle(m_win, (std::string("NBA JAM Recomp - ") + game_list()[size_t(idx)].title + "   [REPLAY]").c_str());
	SDL_Log("replay: playing %s, %u frames, recorded by %s", path.c_str(), m_play.count(), build.c_str());
	return true;
}

// the Lua mods that can be shown over a replay of a game: those that only show something and
// that it was not recorded with
std::vector<ui::replays_state::row::view> app::watch_views(const std::string &game, const std::string &recorded)
{
	std::vector<ui::replays_state::row::view> v;
	for (const mod_script *m : m_mods.view_mods(game))
	{
		if (("\n" + recorded).find("\n" + m->file + "\t") != std::string::npos) continue;
		const bool on = m_play.active() ? m_mods.view_on(m->file) : std::count(m_cfg.replay_views.begin(), m_cfg.replay_views.end(), m->file) != 0;
		v.push_back({ m->file, m->name, on });
	}
	return v;
}

// one of them on or off, for this and every other replay
void app::set_watch_view(const std::string &file, bool on)
{
	if (m_play.active() && !m_mods.set_view(file, on)) on = false;
	auto &v = m_cfg.replay_views;
	v.erase(std::remove(v.begin(), v.end(), file), v.end());
	if (on) v.push_back(file);
	save_config(m_cfgpath, m_cfg);
	SDL_Log("replay: %s %s over replays", file.c_str(), on ? "shown" : "not shown");
}

void app::watch_seek(u32 frame)
{
	std::string why;
	if (!m_play.seek(frame, why)) { message("Cannot go back: " + why, 4000); return; }
	SDL_ClearQueuedAudio(m_audio);
	m_join.jump();
}

void app::do_watch(watch w)
{
	m_watch_hud_until = SDL_GetTicks() + 2500;
	const double hz = m_mach->refresh_hz();
	const u32 at = m_play.heading();
	auto by = [&](double seconds) { watch_seek(u32(std::clamp(double(at) + seconds * hz, 0.0, double(m_play.count())))); };
	switch (w)
	{
		case watch::toggle:
			if (m_play.at_end()) { watch_seek(0); m_watch_paused = false; }      // again from the start
			else m_watch_paused = !m_watch_paused;
			break;
		case watch::back: by(-5); break;
		case watch::forward: by(5); break;
		case watch::back_far: by(-30); break;
		case watch::forward_far: by(30); break;
		case watch::slower: m_watch_speed = std::max(0, m_watch_speed - 1); break;
		case watch::faster: m_watch_speed = std::min(int(std::size(kWatchSpeed)) - 1, m_watch_speed + 1); break;
		case watch::step_back: m_watch_paused = true; if (at > 0) watch_seek(at - 1); break;
		case watch::step_forward: m_watch_paused = true; watch_seek(at + 1); break;
		case watch::take_over: take_over(); break;
		case watch::menu:
			open_pause();
			m_combo_wait = true;               // Start still held is not the shortcut that closes it
			break;
		case watch::inputs:
			m_cfg.replay_inputs = !m_cfg.replay_inputs;
			save_config(m_cfgpath, m_cfg);
			break;
		case watch::style:
			m_cfg.replay_buttons = (m_cfg.replay_buttons + 1) % ui::kButtonStyles;
			save_config(m_cfgpath, m_cfg);
			break;
		case watch::bar:
			m_watch_bar = !m_watch_bar;
			if (!m_watch_bar)
			{
				m_watch_hud_until = 0;
				const ui::device d = m_ui_in.last_device();
				const bool pad = d == ui::device::xbox || d == ui::device::playstation || d == ui::device::nintendo;
				message(pad ? "Controls hidden. The same button shows them" : "Controls hidden. H shows them", 2500);
			}
			break;
	}
}

bool app::watch_key(SDL_Keycode k, Uint16 mod)
{
	const bool more = (mod & KMOD_SHIFT) != 0;
	watch w;
	switch (k)
	{
		case SDLK_SPACE: case SDLK_RETURN: case SDLK_SELECT: case SDLK_p: case SDLK_PAUSE: w = watch::toggle; break;
		case SDLK_LEFT: w = more ? watch::back_far : watch::back; break;
		case SDLK_RIGHT: w = more ? watch::forward_far : watch::forward; break;
		case SDLK_UP: w = watch::faster; break;
		case SDLK_DOWN: w = watch::slower; break;
		case SDLK_COMMA: w = watch::step_back; break;
		case SDLK_PERIOD: w = watch::step_forward; break;
		case SDLK_t: w = watch::take_over; break;
		case SDLK_h: w = watch::bar; break;
		case SDLK_i: w = watch::inputs; break;
		case SDLK_b: w = watch::style; break;
		default: return false;
	}
	m_watch_cmds.push_back(w);
	return true;
}

bool app::watch_button(int button)
{
	watch w;
	switch (button)
	{
		case SDL_CONTROLLER_BUTTON_A: w = watch::toggle; break;
		case SDL_CONTROLLER_BUTTON_DPAD_LEFT: w = watch::back; break;
		case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: w = watch::forward; break;
		case SDL_CONTROLLER_BUTTON_DPAD_UP: w = watch::faster; break;
		case SDL_CONTROLLER_BUTTON_DPAD_DOWN: w = watch::slower; break;
		case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: w = watch::step_back; break;
		case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: w = watch::step_forward; break;
		case SDL_CONTROLLER_BUTTON_Y: w = watch::take_over; break;
		case SDL_CONTROLLER_BUTTON_START: w = watch::menu; break;
		case SDL_CONTROLLER_BUTTON_BACK: w = watch::bar; break;
		case SDL_CONTROLLER_BUTTON_X: w = watch::inputs; break;
		case SDL_CONTROLLER_BUTTON_B: w = watch::style; break;
		default: return false;
	}
	m_watch_cmds.push_back(w);
	return true;
}

// a tap or a click: what the bar has there, or on the picture: the middle pauses, the sides
// go back or on
void app::watch_touch(float px, float py)
{
	int ww = 1, wh = 1, dw = 0, dh = 0;
	SDL_GetWindowSize(m_win, &ww, &wh);
	if (m_gl.ok()) m_gl.drawable_size(dw, dh); else if (m_ren) SDL_GetRendererOutputSize(m_ren, &dw, &dh);
	ww = std::max(1, ww);
	wh = std::max(1, wh);
	const view_rect v = view_for(dw, dh, m_watch_cw, m_watch_ch, true);
	const float cx = (px * float(dw) / float(ww) - float(v.x)) * float(m_watch_cw) / float(std::max(1, v.w));
	const float cy = (py * float(dh) / float(wh) - float(v.y)) * float(m_watch_ch) / float(std::max(1, v.h));
	for (const ui::bar_spot &s : m_watch_spots)
	{
		if (!s.r.has(cx, cy)) continue;
		switch (s.id)
		{
			case ui::wb_line: m_watch_hud_until = SDL_GetTicks() + 2500; watch_seek(u32(std::clamp((cx - s.r.x) / s.r.w, 0.0f, 1.0f) * float(m_play.count()))); return;
			case ui::wb_toggle: m_watch_cmds.push_back(watch::toggle); return;
			case ui::wb_back: m_watch_cmds.push_back(watch::back); return;
			case ui::wb_forward: m_watch_cmds.push_back(watch::forward); return;
			case ui::wb_step_back: m_watch_cmds.push_back(watch::step_back); return;
			case ui::wb_step_forward: m_watch_cmds.push_back(watch::step_forward); return;
			case ui::wb_slower: m_watch_cmds.push_back(watch::slower); return;
			case ui::wb_faster: m_watch_cmds.push_back(watch::faster); return;
			case ui::wb_take_over: m_watch_cmds.push_back(watch::take_over); return;
			case ui::wb_menu: m_watch_cmds.push_back(watch::menu); return;
			case ui::wb_inputs: m_watch_cmds.push_back(watch::inputs); return;
			case ui::wb_style: m_watch_cmds.push_back(watch::style); return;
			case ui::wb_hide: m_watch_cmds.push_back(watch::bar); return;
			default: break;
		}
	}
	const float x = px / float(ww);
	m_watch_cmds.push_back(x < 0.3f ? watch::back : x > 0.7f ? watch::forward : watch::toggle);
}

// one tick of the replay being watched
bool app::watch_step()
{
	bool ran = false;
	auto skip_sound = [&] { m_abuf.clear(); m_mach->take_audio(m_abuf); };
	if (m_play.seeking())
	{
		// as many frames as fit in a moment, so the picture and the menu keep moving
		const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(30);
		while (m_play.seek_step()) { ran = true; if (std::chrono::steady_clock::now() >= until) break; skip_sound(); }
		m_watch_quiet = true;
		m_watch_acc = 0;
		if (!m_play.seeking()) SDL_Log("replay: went to frame %u, game state %08x", m_play.pos(), m_mach->state_hash());
	}
	else if (!m_watch_paused && m_screen == screen::game)
	{
		m_watch_quiet = kWatchSpeed[m_watch_speed] != 1;
		m_watch_acc += kWatchSpeed[m_watch_speed];
		for (; m_watch_acc >= 1; m_watch_acc -= 1)
		{
			if (ran) skip_sound();
			if (!m_play.step()) break;
			ran = true;
		}
		if (m_play.at_end())
		{
			m_watch_paused = true;
			m_watch_acc = 0;
			SDL_Log("replay: ended at frame %u, game state %08x, %s", m_play.pos(), m_mach->state_hash(), m_play.drift() < 0 ? "as recorded" : "NOT as recorded");
			if (m_play.drift() < 0) message("The end. Y or T: play on from here", 5000);
		}
	}
	if (m_play.drift() >= 0 && !m_watch_drift_said)
	{
		m_watch_drift_said = true;
		const std::string at = ui::clock_text(int(double(m_play.drift()) / m_mach->refresh_hz()));
		SDL_Log("replay: differs from the recording at frame %d", int(m_play.drift()));
		message("Not as recorded since " + at + " (made by " + m_play.recording().build + ")", 8000);
	}
	return ran;
}

// who a person plays at this moment, a bit a controller; the game itself knows (see draw_watch_inputs)
unsigned app::replay_people()
{
	const auto &sy = m_mods.symbols();
	const auto who = sy.find("PSTATUS"), kit = sy.find("TWOPLAYERS");
	if (who == sy.end()) return 1;
	const unsigned seats = m_mach->peek16(who->second) & 15;
	return kit != sy.end() && m_mach->peek16(kit->second) ? seats >> 1 & 3 : seats;
}

// Asks which player, how long and the count; the replay waits meanwhile
void app::take_over()
{
	if (m_play.seeking()) { message("Wait until it is there", 1500); return; }
	std::string why;
	if (!m_play.hold(why)) { message("Cannot take over: " + why, 5000); return; }
	if (m_take_player < 0)
	{
		const unsigned people = replay_people();
		m_take_player = 0;
		for (int i = 3; i >= 0; i--) if (people >> i & 1) m_take_player = i;
	}
	m_watch_paused = true;
	m_take = take::setup;
	m_watch_scr = ui::make_takeover(take_state());
	m_screen = screen::pause;
	m_show_help = false;
	SDL_ClearQueuedAudio(m_audio);
}

ui::takeover_state app::take_state()
{
	ui::takeover_state st;
	st.when = m_take == take::setup ? ui::takeover_state::setup : m_take == take::over ? ui::takeover_state::over : ui::takeover_state::paused;
	st.game = game_list()[size_t(m_cur_game)].title;
	st.player = std::max(0, m_take_player);
	st.people = replay_people();
	st.limit = m_cfg.take_limit;
	st.count = m_cfg.take_count;
	st.left = take_unlimited() ? 0 : std::max(1, int(std::ceil(take_left())));
	return st;
}

// The replay as it was at the moment it was taken over. leave: and it is watched again, paused
bool app::take_back(bool leave)
{
	std::string why;
	m_rec_on = false;
	m_rec = replay();
	if (!m_play.back_to_held(why)) { SDL_Log("replay: %s", why.c_str()); stop_game(); open_replays(m_watch_path); message("Cannot go back: " + why, 5000); return false; }
	SDL_ClearQueuedAudio(m_audio);
	m_join.jump();
	SDL_Log("replay: back at frame %u, game state %08x", m_play.pos(), m_mach->state_hash());
	if (leave)
	{
		m_take = take::off;
		m_watch_paused = true;
		m_watch_acc = 0;
		m_watch_hud_until = SDL_GetTicks() + 4000;
		SDL_SetWindowTitle(m_win, (std::string("NBA JAM Recomp - ") + game_list()[size_t(m_cur_game)].title + "   [REPLAY]").c_str());
	}
	return true;
}

// The game goes on from here, offline, with the player's inputs. The recording goes on as well:
// the replay's inputs up to here, then what is played
void app::take_begin()
{
	m_rec = m_play.up_to_here();
	mod_outside &o = m_mods.outside();
	o.list = m_rec.answers;
	o.mode = mod_outside::record;
	m_rec.started_at = int64_t(std::time(nullptr));
	m_rec_path.clear();
	m_rec_on = true;
	m_rec_new = m_rec_reset = false;
	m_take_keep = false;
	m_take_frames = 0;
	m_take_t = SDL_GetTicks();
	m_take = ui::takeover_counts()[size_t(m_cfg.take_count)] ? take::count : take::playing;
	SDL_Log("replay: taken over at frame %u as P%d, %d s, count %d s, game state %08x", m_play.pos(), m_take_player + 1,
	        ui::takeover_limits()[size_t(m_cfg.take_limit)], ui::takeover_counts()[size_t(m_cfg.take_count)], m_mach->state_hash());
	m_test = m_paused = false;
	for (int &c : m_coin_pulse) c = 0;
	m_service_pulse = 0;
	m_join.jump();
	SDL_SetWindowTitle(m_win, (std::string("NBA JAM Recomp - ") + game_list()[size_t(m_cur_game)].title + "   [Esc: pause menu  F1: help]").c_str());
	m_screen = screen::game;
}

// one frame of a taken-over replay: this player's inputs for the seat he took, the recorded
// ones for the others until the recording ends
bool app::take_step()
{
	const unsigned now = SDL_GetTicks();
	if (m_take == take::over) return false;
	if (m_take == take::count)
	{
		if (now - m_take_t < unsigned(ui::takeover_counts()[size_t(m_cfg.take_count)]) * 1000u) return false;
		m_take = take::playing;
	}
	if (!take_unlimited() && take_left() <= 0)
	{
		SDL_Log("replay: the time is up after %u frames, game state %08x", m_take_frames, m_mach->state_hash());
		m_take = take::over;
		m_take_t = now;
		m_watch_scr = ui::make_takeover(take_state());
		m_screen = screen::pause;
		SDL_ClearQueuedAudio(m_audio);
		return false;
	}
	cabinet_inputs mine = gather_inputs(), in{};
	const u32 f = m_play.pos() + m_take_frames;
	const size_t me = size_t(m_take_player);
	auto add = [](cabinet_inputs::player &a, const cabinet_inputs::player &b) { net_unpack_input(u16(net_pack_input(a) | net_pack_input(b)), a); };
	if (f < m_play.count())
	{
		bool reset = false;
		in = m_play.recording().at(f, reset);
		cabinet_inputs::player p{};
		for (int s = 0; s < 4; s++) add(p, mine.p[s]);        // whichever controls he uses
		mine.p[me] = p;
	}
	else if (me) { add(mine.p[me], mine.p[0]); mine.p[0] = {}; }
	m_mods.apply_presses(mine);
	if (f < m_play.count()) in.p[me] = mine.p[me]; else in = mine;
	rec_frame(in);
	m_mods.take_inputs(in);
	m_mach->set_inputs(in);
	m_mach->run_frame();
	m_mods.frame();
	m_take_frames++;
	return true;
}

// the count in the middle, then who he is and the time left at the bottom
void app::draw_take(canvas &cv)
{
	const ui::ink gold = ui::ink_of(0xffffd040), white = ui::ink_of(0xffffffff);
	const std::string who = "PLAYER " + std::to_string(m_take_player + 1);
	auto middle = [&](int y, const std::string &s, ui::face f, const ui::ink &k) { ui::draw_text(cv, (cv.w - ui::text_w(s, f)) / 2, y, s, f, k); };
	if (m_take == take::count)
	{
		const int total = ui::takeover_counts()[size_t(m_cfg.take_count)] * 1000, gone = int(SDL_GetTicks() - m_take_t);
		cv.blend(cv.w / 2 - 60, cv.h / 2 - 30, 120, 56, 0xff000000, 150);
		middle(cv.h / 2 - 22, "YOU ARE " + who, ui::face::list, white);
		middle(cv.h / 2 - 4, std::to_string(std::max(1, (total - gone + 999) / 1000)), ui::face::title, gold);
		return;
	}
	if (m_take != take::playing) return;
	const bool free = take_unlimited();
	const std::string s = who + (free ? "" : "   " + ui::clock_text(std::max(0, int(std::ceil(take_left())))));
	const int w = ui::text_w(s, ui::face::list) + 12;
	cv.blend((cv.w - w) / 2, cv.h - 16, w, 13, 0xff000000, 150);
	middle(cv.h - 13, s, ui::face::list, !free && take_left() < 5 ? gold : white);
}

// before, during and after: see ui::takeover_state
bool app::take_menu_frame()
{
	ui_frame_begin();
	// the time is up in the middle of a play: buttons still being pressed must not choose
	const bool deaf = m_take == take::over && SDL_GetTicks() - m_take_t < 800;
	if (!deaf && m_take != take::over && m_take != take::setup && (m_menu_guide || pause_shortcut())) { m_take_t = SDL_GetTicks(); resume_game(); return false; }
	ui::event ev;
	while (ui_next(ev))
	{
		if (deaf) continue;
		const ui::result r = m_watch_scr.handle(ev);
		const ui::item *it = m_watch_scr.find(r.id);
		if (r.what == ui::result::back)
		{
			if (m_take == take::over) continue;
			if (m_take == take::setup) m_take = take::off;
			m_take_t = SDL_GetTicks();
			resume_game();
			return false;
		}
		if (r.what == ui::result::changed && it)
		{
			if (r.id == ui::to_player) m_take_player = std::clamp(it->choice, 0, 3);
			if (r.id == ui::to_limit) m_cfg.take_limit = std::clamp(it->choice, 0, int(ui::takeover_limits().size()) - 1);
			if (r.id == ui::to_count) m_cfg.take_count = std::clamp(it->choice, 0, int(ui::takeover_counts().size()) - 1);
			save_config(m_cfgpath, m_cfg);
		}
		if (r.what != ui::result::activated) continue;
		switch (r.id)
		{
			case ui::to_start: take_begin(); return false;
			case ui::to_resume: m_take_t = SDL_GetTicks(); resume_game(); return false;
			case ui::to_retry: if (take_back(false)) take_begin(); return false;
			case ui::to_back:
				if (m_take == take::setup) m_take = take::off;
				else if (!take_back(true)) return false;
				resume_game();
				return false;
			case ui::to_keep:
				m_take_keep = true;
				m_take = take::playing;
				resume_game();
				message("No limit. The menu goes back to the replay", 3000);
				return false;
			case ui::to_quit: stop_game(); open_replays(m_watch_path); return false;
			default: break;
		}
	}
	show_over_game(m_watch_scr);
	return false;
}

// The button a player has Shoot, Pass and Turbo on: a recording only has the game's own buttons,
// so this is the control profile of that player here. Of several, one of the four on the face.
ui::pad_names app::watch_names(int pad)
{
	ui::pad_names n;
	const pad_profile &pp = active_profile(pad);
	for (int i = 0; i < 3; i++)
	{
		const std::vector<pad_input> &b = pp.bind[A_SHOOT + i];
		n.of[i] = b.empty() ? "" : pad_input_name(b[0]);
		for (const pad_input &in : b)
			if (!in.axis && in.code <= SDL_CONTROLLER_BUTTON_Y) { n.of[i] = pad_input_name(in); break; }
	}
	return n;
}

// What each person in the game pressed, on the side of his team. The game itself knows who is a
// person and who the computer plays (PSTATUS, a bit a seat: 1 and 2 are the left team, 3 and 4
// the right), so nothing is shown in attract mode or for a computer player.
void app::draw_watch_inputs(canvas &cv)
{
	if (!m_cfg.replay_inputs) return;
	const auto &sy = m_mods.symbols();
	const auto who = sy.find("PSTATUS"), kit = sy.find("TWOPLAYERS");
	if (who == sy.end()) return;
	const unsigned people = m_mach->peek16(who->second);
	// set up as a two-player cabinet, controllers 1 and 2 have the seats 2 and 3: one a team
	const bool two = kit != sy.end() && m_mach->peek16(kit->second) != 0;
	std::vector<ui::input_list> all;
	for (int seat = 0; seat < 4; seat++)
	{
		const int pad = two ? seat - 1 : seat;
		if (!(people >> seat & 1) || pad < 0 || (two && pad > 1)) continue;
		ui::input_list l;
		l.name = "P" + std::to_string(pad + 1);
		l.right = seat >= 2;
		l.names = watch_names(pad);
		for (const replay::held &h : m_play.recording().history(pad, m_play.pos(), size_t(ui::kInputRows)))
			l.rows.push_back({ int(std::min(h.frames, 999u)), h.x, h.y, h.shoot, h.pass, h.turbo });
		all.push_back(std::move(l));
	}
	ui::draw_inputs(cv, all, ui::button_style(m_cfg.replay_buttons));
}

// The bar under the picture: the timeline and the controls. With the controls hidden, the
// timeline still shows when something was just pressed, while paused and on its way
void app::draw_watch(canvas &cv)
{
	m_watch_spots.clear();
	const bool still = m_watch_paused || m_play.seeking();
	if (!m_watch_bar && !still && SDL_GetTicks() > m_watch_hud_until) return;
	const double hz = m_mach->refresh_hz(), n = std::max(1u, m_play.count());
	ui::watch_bar b;
	b.at = m_play.pos() / n;
	b.to = m_play.heading() / n;
	b.pos = int(m_play.heading() / hz);
	b.length = int(m_play.count() / hz);
	b.state = m_play.seeking() ? "..." : m_play.at_end() ? "END" : m_watch_paused ? "PAUSED" : ui::watch_speeds()[size_t(m_watch_speed)];
	b.paused = m_watch_paused;
	b.controls = m_watch_bar;
	b.inputs = m_cfg.replay_inputs;
	b.style = ui::button_style(m_cfg.replay_buttons);
	b.names = watch_names(0);
	m_watch_spots = ui::draw_watch_bar(cv, b, m_ui_in.last_device());
	m_watch_cw = cv.w;
	m_watch_ch = cv.h;
}

ui::watch_state app::watch_now()
{
	const double hz = m_mach->refresh_hz();
	ui::watch_state st;
	st.game = game_list()[size_t(m_cur_game)].title;
	st.pos = int(m_play.heading() / hz);
	st.length = int(m_play.count() / hz);
	st.speed = m_watch_speed;
	st.volume = m_cfg.volume;
	st.inputs = m_cfg.replay_inputs;
	st.names = m_play.recording().names.empty() ? -1 : m_cfg.player_names;
	st.style = m_cfg.replay_buttons;
	st.views = watch_views(m_play.recording().game, m_play.recording().mods);
	return st;
}

// the menu over a replay; the picture behind it follows the timeline
bool app::watch_menu_frame()
{
	ui_frame_begin();
	const bool ran = step_game(true);
	if (m_menu_guide || pause_shortcut()) { resume_game(); return ran; }
	ui::event ev;
	while (ui_next(ev))
	{
		const ui::result r = m_watch_scr.handle(ev);
		const ui::item *it = m_watch_scr.find(r.id);
		if (r.what == ui::result::back) { resume_game(); return ran; }
		if (r.what == ui::result::changed && it)
		{
			if (r.id == ui::wt_volume) m_cfg.volume = std::clamp(std::round(it->value * 10.0f) / 10.0f, 0.0f, 1.0f);
			if (r.id == ui::wt_names) { m_cfg.player_names = std::clamp(it->choice, 0, 2); save_config(m_cfgpath, m_cfg); }
			if (r.id == ui::wt_inputs) { m_cfg.replay_inputs = it->on; save_config(m_cfgpath, m_cfg); }
			if (r.id == ui::wt_style) { m_cfg.replay_buttons = std::clamp(it->choice, 0, ui::kButtonStyles - 1); save_config(m_cfgpath, m_cfg); }
			if (r.id >= ui::wt_view0)
			{
				const auto v = watch_views(m_play.recording().game, m_play.recording().mods);
				if (size_t(r.id - ui::wt_view0) < v.size()) set_watch_view(v[size_t(r.id - ui::wt_view0)].file, it->on);
			}
			if (r.id == ui::wt_speed) m_watch_speed = std::clamp(it->choice, 0, int(std::size(kWatchSpeed)) - 1);
			if (r.id == ui::wt_pos) watch_seek(u32(double(it->value) * m_mach->refresh_hz()));
		}
		if (r.what != ui::result::activated) continue;
		switch (r.id)
		{
			case ui::wt_resume: if (!m_play.at_end()) m_watch_paused = false; resume_game(); return ran;
			case ui::wt_restart: watch_seek(0); m_watch_paused = false; resume_game(); return ran;
			case ui::wt_take_over: take_over(); if (m_take == take::setup) return ran; break;
			case ui::wt_export: export_replay(m_watch_path); break;
			case ui::wt_shot:
			{
				canvas g(m_mach->width(), m_mach->height());
				std::memcpy(g.px.data(), m_mach->frame(), g.px.size() * 4);
				save_screenshot(g.px.data(), g.w, g.h);
				break;
			}
			case ui::wt_photo: open_photo(); if (m_screen == screen::photo) return ran; break;
			case ui::wt_quit: stop_game(); open_replays(m_watch_path); return ran;
			default: break;
		}
	}
	ui::update_watch(m_watch_scr, watch_now());
	show_over_game(m_watch_scr);
	return ran;
}

// ---------------------------------------------------------------- the Replays screen
void app::open_replays(const std::string &select)
{
	namespace fs = std::filesystem;
	struct found { replay head; std::string path; bool imported; };
	std::vector<found> all;
	std::error_code ec;
	auto look = [&](const std::string &folder, bool imported) {
		for (auto &e : fs::directory_iterator(fs::u8path(path_join(path_join(m_base, "replays"), folder)), ec))
		{
			std::vector<u8> file;
			found f{ {}, utf8_of(e.path()), imported };
			std::string err;
			if (e.path().extension() != ".njr" || e.file_size(ec) > replay::kMaxFile || !read_whole_file(f.path, file)) continue;
			if (!replay::decode(file, f.head, err, true)) { SDL_Log("replay: %s: %s", f.path.c_str(), err.c_str()); continue; }
			all.push_back(std::move(f));
		}
	};
	for (const game_info &g : game_list()) look(g.id, false);
	look("imported", true);
	std::sort(all.begin(), all.end(), [](const found &a, const found &b) { return a.head.started_at > b.head.started_at; });
	if (all.size() > 800) all.resize(800);

	m_mods.scan(path_join(m_base, "mods"), path_join(m_base, "mods.ini"));      // to compare with what they were recorded with
	m_replays = ui::replays_state();
	m_replay_files.clear();
	m_replay_sel = 0;
	for (const found &f : all)
	{
		ui::replays_state::row r;
		r.game = f.head.game;
		r.why = "This version does not have the game.";
		for (size_t i = 0; i < game_list().size(); i++)
			if (f.head.game == game_list()[i].id) { r.game = game_list()[i].title; r.why = m_avail[i] ? "" : "The ROMs of this game are missing."; }
		std::time_t t = std::time_t(f.head.started_at);
		char when[40] = "";
		if (const std::tm *tm = std::localtime(&t)) std::strftime(when, sizeof when, "%d %b %Y %H:%M", tm);
		r.when = when;
		if (const std::tm *tm = std::localtime(&t)) std::strftime(when, sizeof when, "%d %b %H:%M", tm);
		r.when_short = when;
		r.length = ui::clock_text(int(f.head.length / 54.71));      // both boards run at about this rate
		r.version = f.head.build + (f.head.build == app_version() ? "" : " (not this one)");
		if (f.head.online) r.players = "Online, " + std::to_string(f.head.players) + " players";
		for (const mod_manager::recorded &m : m_mods.recorded_mods(f.head.mods))
		{
			static const char *const state[] = { "", "missing", "another version", "does not load" };
			r.mods.push_back({ m.name, state[m.state], m.options });
			if (r.why.empty() && m.state == mod_manager::recorded::missing) r.why = "The mod " + m.file + " is missing.";
			if (r.why.empty() && m.state == mod_manager::recorded::differs) r.why = "Your " + m.name + " mod is not the version it was recorded with.";
			if (r.why.empty() && m.state == mod_manager::recorded::broken) r.why = "Your " + m.name + " mod does not load.";
		}
		r.views = watch_views(f.head.game, f.head.mods);
		r.imported = f.imported;
		if (f.path == select) m_replay_sel = int(m_replay_files.size());
		m_replays.rows.push_back(std::move(r));
		m_replay_files.push_back(f.path);
	}
	m_replays_scr = ui::make_replays(m_replays);
	m_replays_scr.tabs[0].panels[0].focus = m_replay_sel;
	m_replays_scr.fix_focus();
	m_screen = screen::replays;
}

void app::replays_frame()
{
	ui_frame_begin();
	ui::event ev;
	while (ui_next(ev))
	{
		const ui::result r = m_replays_scr.handle(ev);
		m_replay_sel = ui::replays_index(m_replays_scr, m_replay_sel);
		const bool have = m_replay_sel >= 0 && size_t(m_replay_sel) < m_replay_files.size();
		if (r.what == ui::result::back) { m_screen = screen::menu; return; }
		if (r.what == ui::result::yes && r.id == ui::rp_delete && have)
		{
			std::error_code ec;
			std::filesystem::remove(std::filesystem::u8path(m_replay_files[size_t(m_replay_sel)]), ec);
			SDL_Log("replay: %s deleted", m_replay_files[size_t(m_replay_sel)].c_str());
			const size_t next = std::min(size_t(m_replay_sel) + 1, m_replay_files.size() - 1);
			open_replays(std::string(m_replay_files[next]));
			return;
		}
		if (r.what == ui::result::changed && have && r.id >= ui::rp_view0)
		{
			const auto &views = m_replays.rows[size_t(m_replay_sel)].views;
			const ui::item *it = m_replays_scr.find(r.id);
			if (it && size_t(r.id - ui::rp_view0) < views.size())
			{
				const std::string file = views[size_t(r.id - ui::rp_view0)].file;
				const bool on = it->on;
				set_watch_view(file, on);
				for (auto &row : m_replays.rows) for (auto &v : row.views) if (v.file == file) v.on = on;
			}
		}
		if (r.what != ui::result::activated) continue;
		if (r.id == ui::rp_import)
		{
#ifdef __ANDROID__
			android_call("pickReplay", "", "");
#else
			if (m_scripted) { SDL_Log("import: file window"); continue; }
			if (!m_dialog.active()) { m_dialog_saving = false; m_dialog.open("Import a replay", "NBA JAM Recomp replay", "njr"); }
#endif
		}
		else if (have && (r.id == ui::rp_watch || (r.id >= ui::rp_item0 && r.id < ui::rp_import)))
		{
			if (start_replay(std::string(m_replay_files[size_t(m_replay_sel)]))) return;
		}
		else if (have && r.id == ui::rp_export) export_replay(m_replay_files[size_t(m_replay_sel)]);
		else if (have && r.id == ui::rp_delete) m_replays_scr.ask("Delete this replay?", ui::rp_delete);
	}
	ui::update_replays(m_replays_scr, m_replays, m_replay_sel);
	ui_show(m_replays_scr);
}

// A file from somewhere else: read whole and checked, then kept in replays/imported/ (these
// are never removed to make room)
bool app::import_replay(const std::string &path)
{
	namespace fs = std::filesystem;
	std::error_code ec;
	std::vector<u8> file, had;
	replay rp;
	std::string why;
	const auto size = fs::file_size(fs::u8path(path), ec);
	if (ec || size > replay::kMaxFile || !read_whole_file(path, file)) why = ec ? "the file cannot be read" : "it is too large";
	else replay::decode(file, rp, why);
	if (!why.empty())
	{
		SDL_Log("replay: %s not imported: %s", path.c_str(), why.c_str());
		message("Not imported: " + why, 5000);
		return false;
	}
	const std::string dir = path_join(path_join(m_base, "replays"), "imported"), stem = utf8_of(fs::u8path(path).stem());
	std::string to = path_join(dir, stem + ".njr");
	for (int k = 2; file_exists(to); k++)
	{
		if (read_whole_file(to, had) && had == file) break;      // the same one again
		to = path_join(dir, stem + " (" + std::to_string(k) + ").njr");
	}
	if (!write_whole_file(to, file)) { message("Not imported: could not write to " + dir, 5000); return false; }
	SDL_Log("replay: %s imported as %s, %u frames", path.c_str(), to.c_str(), rp.count());
	if (!m_mach && !m_net.active() && !m_editing) { open_replays(to); message("Replay imported", 3000); }
	else message("Replay imported: see Replays in the main menu", 4000);
	return true;
}

void app::export_replay(const std::string &path)
{
	std::vector<u8> file;
	replay head;
	std::string err;
	if (!read_whole_file(path, file) || !replay::decode(file, head, err, true)) { message("The replay cannot be read", 4000); return; }
	std::string title = head.game;
	for (const game_info &g : game_list()) if (head.game == g.id) title = g.title;
	std::time_t t = std::time_t(head.started_at);
	char when[40] = "";
	if (const std::tm *tm = std::localtime(&t)) std::strftime(when, sizeof when, " %Y-%m-%d %H-%M", tm);
	std::string name;
	for (char c : title) if (isalnum((unsigned char)c) || c == ' ' || c == '-') name += c;
	m_export_from = path;
	m_export_name = name + when + ".njr";
#ifdef __ANDROID__
	android_call("shareReplay", path, m_export_name);
#else
	if (m_scripted) export_to_folder();                         // no file window in a scripted run
	else if (!m_dialog.active()) { m_dialog_saving = true; m_dialog.save("Export the replay", "NBA JAM Recomp replay", "njr", m_export_name); }
#endif
}

// where the system has no file window (a Linux without zenity or kdialog, the Steam Deck's game mode)
void app::export_to_folder()
{
	const std::string dir = path_join(path_join(m_base, "replays"), "exported"), to = path_join(dir, m_export_name);
	std::vector<u8> file;
	if (!read_whole_file(m_export_from, file) || !write_whole_file(to, file)) { message("Could not write to " + dir, 5000); return; }
	SDL_Log("replay: exported as %s", to.c_str());
	open_folder(dir);
}

void app::poll_dialog()
{
	if (!m_dialog.active()) return;
	std::string path;
	const file_dialog::answer a = m_dialog.poll(path);
	if (a == file_dialog::answer::waiting || a == file_dialog::answer::cancelled) return;
	if (a == file_dialog::answer::unavailable)
	{
		if (m_dialog_saving) export_to_folder();
		else message("No file window here: drop the .njr file on this window, or put it in " + path_join(path_join(m_base, "replays"), "imported"), 8000);
		return;
	}
	if (!m_dialog_saving) { import_replay(path); return; }
	std::vector<u8> file;
	const bool ok = read_whole_file(m_export_from, file) && write_whole_file(path, file);
	SDL_Log("replay: %s %s", ok ? "exported as" : "could not write", path.c_str());
	message(ok ? "Replay exported" : "Could not write " + path, 4000);
}

// ---------------------------------------------------------------- put away and brought back (R7.5)
std::string app::resume_path() const
{
	return path_join(path_join(m_base, "states"), "resume.state");
}

// Called on the main thread before the system stops the app (on Android the main loop is
// then held until the app comes back, and the system may close it meanwhile without warning).
void app::went_background()
{
	SDL_Log("lifecycle: put away, on %s", screen_name());
	if (m_audio) { SDL_ClearQueuedAudio(m_audio); SDL_PauseAudioDevice(m_audio, 1); }
	if (!m_mach || m_cur_game < 0) return;
	if (m_net_game)
	{
		// the others cannot wait for a phone that is put away: the game is left, as with
		// Leave, so their side ends at once instead of freezing (no seat is held: N4.7)
		SDL_Log("lifecycle: online game left");
		stop_game();
		message("You left the online game when the app was put away", 6000);
		return;
	}
	if (m_screen == screen::photo) close_photo();
	if (m_screen == screen::game) open_pause();
	rec_save(m_mach->state_hash());          // in case the system closes the app; written again when the game ends
	if (m_guest) return;                     // a replay, or a game taken over from one, is not kept
	std::string err;
	u32 hash = 0;
	if (write_state(resume_path(), err, hash)) SDL_Log("lifecycle: game kept, game state %08x", hash);
	else SDL_Log("lifecycle: the game could not be kept: %s", err.c_str());
}

void app::came_foreground()
{
	SDL_Log("lifecycle: back, on %s", screen_name());
	if (m_audio) SDL_PauseAudioDevice(m_audio, 0);
	std::remove(resume_path().c_str());      // the app was not closed: the game is still here
}

// On start: a game kept when the app was put away and then closed by the system goes on,
// paused, from where it was.
void app::resume_saved_game()
{
	std::vector<u8> file, mach, scripts;
	state_file::header h;
	std::string err;
	const std::string path = resume_path();
	if (!read_whole_file(path, file)) return;
	bool ok = state_file::unpack(file, h, mach, scripts, err);
	int index = -1;
	for (size_t i = 0; ok && i < game_list().size(); i++)
		if (game_list()[i].id == h.game && i < m_avail.size() && m_avail[i]) index = int(i);
	u32 saved = 0, now = 0;
	if (index >= 0 && start_game(index, false) && read_state(path, err, saved, now))
	{
		SDL_Log("lifecycle: game resumed, game state %08x%s", now, now == saved ? ", as kept" : ", NOT as kept");
		m_rec_on = false;                // not from power-on
		open_pause();
		message("Your game goes on from where you left it", 4000);
	}
	else
	{
		if (m_mach) stop_game();
		SDL_Log("lifecycle: the kept game could not go on: %s", err.empty() ? "its game is not ready" : err.c_str());
	}
	std::remove(path.c_str());
}

// ---------------------------------------------------------------- quick save and load on a controller
// Back is held as a modifier and a second input is the trigger: L3 saves and R3 loads, or the
// right stick pushed left saves and right loads. None of these is bound to the game by default
// (the game uses the d-pad and left stick, A/B/X/Y, the shoulders, Start and Back), and Back's
// coin is held back while the combo is used. Acts on the current slot (the pause menu changes it).
void app::quick_pad_poll(SDL_GameController *c, size_t i, unsigned &m)
{
	if (!m_cfg.quick_pad || !c) return;
	auto b = [&](SDL_GameControllerButton x) { return SDL_GameControllerGetButton(c, x) != 0; };
	if (!b(SDL_CONTROLLER_BUTTON_BACK)) { m_quick_prev[i] = 0; return; }
	int now = 0;
	if (m_cfg.quick_pad == 1) now = b(SDL_CONTROLLER_BUTTON_LEFTSTICK) ? 1 : b(SDL_CONTROLLER_BUTTON_RIGHTSTICK) ? 2 : 0;
	else
	{
		int rx = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_RIGHTX);
		now = rx < -20000 ? 1 : rx > 20000 ? 2 : 0;
	}
	if (now && now != m_quick_prev[i]) m_quick_req = now;
	// Back is a modifier for a moment: no coin while the second input is down, or just after
	if (now || m_quick_prev[i]) m &= ~(1u << A_COIN);
	m_quick_prev[i] = now;
}

// ---------------------------------------------------------------- pause menu (U5)
bool app::pause_held(SDL_GameController *c)
{
	auto b = [&](SDL_GameControllerButton x) { return SDL_GameControllerGetButton(c, x) != 0; };
	if (m_cfg.pause_buttons == 2) return b(SDL_CONTROLLER_BUTTON_LEFTSTICK) && b(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
	if (m_cfg.pause_buttons == 1) return b(SDL_CONTROLLER_BUTTON_START) && b(SDL_CONTROLLER_BUTTON_BACK);
	return b(SDL_CONTROLLER_BUTTON_START);
}

// The held shortcut, on any controller: true once it has been held half a second (Start alone:
// one second), then not again until its buttons are let go.
bool app::pause_shortcut()
{
	bool held = false;
	for (size_t i = 0; i < m_pads.size(); i++)
		if (pause_held(m_pads[i]))
		{
			held = true;
			if (i < 4 && m_combo_since && SDL_GetTicks() - m_combo_since >= (m_cfg.pause_buttons == 0 ? kStartHoldMs : 500u)) m_start_used[i] = true;
		}
	const unsigned now = SDL_GetTicks();
	if (!held) { m_combo_since = 0; m_combo_wait = false; return false; }
	if (m_combo_wait) return false;
	if (!m_combo_since) m_combo_since = now ? now : 1;
	if (now - m_combo_since < (m_cfg.pause_buttons == 0 ? kStartHoldMs : 500u)) return false;
	m_combo_wait = true;
	return true;
}

// online: who is at the table, for the pause menu
void app::net_pause(ui::pause_state &st)
{
	if (!m_net_game) return;
	st.names = m_cfg.player_names;
	st.chat = m_cfg.chat != 2;
	st.can_kick = m_net.role() == netplay::mode::host;
	st.watching = !m_net.seated();
	const auto links = m_net.links();
	for (int k = 0; k < netplay::PLACES; k++)
	{
		if (k < netplay::SEATS && m_net.gone(k)) st.open_seats |= 1 << k;
		if (!m_net.place(k).on) continue;
		std::string s = m_net.place(k).host ? "host" : "";
		for (auto &l : links) if (l.slot == k) s = std::to_string(l.ping) + " ms";
		st.people.push_back({ k, m_net.name_of(k), s, k == m_net.local_slot() });
	}
}

void app::open_pause()
{
	if (m_play.active())
	{
		m_watch_scr = taking() ? ui::make_takeover(take_state()) : ui::make_watch(watch_now());
		m_screen = screen::pause;
		m_show_help = false;
		SDL_ClearQueuedAudio(m_audio);
		return;
	}
	ui::pause_state st;
	st.game = game_list()[size_t(m_cur_game)].title;
	st.online = m_net_game;
	st.zoom = !m_wide_possible ? -1 : m_cfg.shape == view_shape::full_court ? 100 : m_cfg.zoom_of(game_list()[size_t(m_cur_game)].id);
	st.states = m_cfg.save_states && !m_net_game;
	if (st.states) read_slots();
	st.slot = m_state_slot;
	for (int n = 0; n < 3; n++) st.slots[n] = m_slot_info[n];
	net_pause(st);
	m_pause_scr = ui::make_pause(st);
	m_screen = screen::pause;
	m_show_help = false;
	if (!m_net_game) SDL_ClearQueuedAudio(m_audio);     // offline the game stops: so does its sound
	SDL_Log("pause menu opened, game state %08x", m_mach->state_hash());
}

void app::resume_game()
{
	save_config(m_cfgpath, m_cfg);                        // the volume may have changed
	SDL_Log("pause menu closed, game state %08x", m_mach->state_hash());
	m_screen = screen::game;
}

bool app::pause_frame()
{
	if (m_take != take::off) return take_menu_frame();
	if (m_play.active()) return watch_menu_frame();
	ui_frame_begin();
	const unsigned now = SDL_GetTicks();
	// online the game goes on for everybody, with nothing pressed here
	bool ran = m_net_game ? step_game(true) : false;
	if (m_screen != screen::pause || !m_mach) return ran;     // the online game ended
	auto state = [&]()
	{
		ui::pause_state st;
		st.game = game_list()[size_t(m_cur_game)].title;
		st.online = m_net_game;
		st.volume = m_cfg.volume;
		st.zoom = !m_wide_possible ? -1 : m_cfg.shape == view_shape::full_court ? 100 : m_cfg.zoom_of(game_list()[size_t(m_cur_game)].id);
		st.test = m_test;
		for (int p = 0; p < 4; p++) st.coins[p] = (m_coin_pulse[p] + 7) / 8;
		st.service = (m_service_pulse + 7) / 8;
		st.states = m_cfg.save_states && !m_net_game;
		st.slot = m_state_slot;
		for (int n = 0; n < 3; n++) st.slots[n] = m_slot_info[n];
		net_pause(st);
		return st;
	};
	if (m_editing && m_chat_kbd)
	{
		const int r = kbd_step();
		if (r) m_chat_kbd = false;
		if (r == 1 && m_net_game) { chat_say(m_edit); resume_game(); return ran; }
		ui::update_pause(m_pause_scr, state());
		show_over_game(m_pause_scr);
		return ran;
	}
	if (m_menu_guide || pause_shortcut()) { resume_game(); return ran; }
	ui::event ev;
	while (ui_next(ev))
	{
		ui::result r = m_pause_scr.handle(ev);
		const ui::item *it = m_pause_scr.find(r.id);
		if (r.what == ui::result::back) { resume_game(); return ran; }
		if (r.what == ui::result::yes && r.id == ui::ps_quit) { stop_game(); return ran; }
		if (r.what == ui::result::yes && r.id == ui::ps_lobby) { m_net.end_round(); m_to_lobby = true; stop_game(); return ran; }
		if (r.what == ui::result::yes && r.id == ui::ps_person0) { m_net.kick(m_kick_place); continue; }
		if (r.what == ui::result::changed && it)
		{
			if (r.id == ui::ps_names) { m_cfg.player_names = std::clamp(it->choice, 0, 2); save_config(m_cfgpath, m_cfg); }
			if (r.id == ui::ps_zoom) set_court(game_list()[size_t(m_cur_game)].id, int(std::lround(it->value)));
			if (r.id == ui::ps_volume) m_cfg.volume = std::clamp(std::round(it->value * 10.0f) / 10.0f, 0.0f, 1.0f);
			if (r.id == ui::ps_test && !m_net_game) { m_test = it->on; message(m_test ? "TEST switch: ON (service menu)" : "TEST switch: OFF", 2000); }
			if (r.id == ui::ps_slot) m_state_slot = std::clamp(it->choice, 0, 2);
		}
		if (r.what != ui::result::activated) continue;
		switch (r.id)
		{
		case ui::ps_resume: resume_game(); return ran;
		case ui::ps_say:
			if (!m_net_game) break;
			if (m_ui_in.last_device() == ui::device::keyboard || m_ui_in.last_device() == ui::device::mouse) { resume_game(); chat_open(0); return ran; }
			m_chat_kbd = true;
			kbd_open(ui::layout::chat, "Say to everybody", "", chat::MAX_LEN);
			ui::update_pause(m_pause_scr, state());
			show_over_game(m_pause_scr);
			return ran;
		case ui::ps_shot:
		{
			int w = m_mach->width(), h = m_mach->height();
			canvas g(w, h);
			std::memcpy(g.px.data(), m_mach->frame(), size_t(w) * h * 4);
			save_screenshot(g.px.data(), w, h);           // the game picture, without the menu
			break;
		}
		case ui::ps_photo: open_photo(); if (m_screen == screen::photo) return ran; break;
		case ui::ps_quit:
			if (m_net_game) m_pause_scr.ask("Leave the lobby? The game ends for you.", ui::ps_quit);
			else { stop_game(); return ran; }
			break;
		case ui::ps_service: if (!m_net_game) m_service_pulse += 8; break;
		case ui::ps_state_save: if (!m_net_game && m_cfg.save_states) save_slot(m_state_slot); break;
		case ui::ps_state_load: if (!m_net_game && m_cfg.save_states && load_slot(m_state_slot)) { resume_game(); return ran; } break;
		case ui::ps_reset: if (!m_net_game) { reset_game(); resume_game(); return ran; } break;
		// the full screens, offline only; Back there returns here
		case ui::ps_video:
			m_overlays = list_overlays(m_base);
			m_settings = ui::make_settings(settings_now());
			m_back_to = screen::pause; m_screen = screen::settings; return ran;
		case ui::ps_controls: m_ctl_scr = ui::screen(); m_back_to = screen::pause; m_screen = screen::controls; return ran;
		case ui::ps_mods: m_mod_sel = 0; m_mods_scr = ui::screen(); m_back_to = screen::pause; m_screen = screen::mods; return ran;
		case ui::ps_help:
			m_about_scr = ui::make_about(about_now());
			m_about_scr.cur_tab = 1;
			m_about_scr.fix_focus();
			m_back_to = screen::pause; m_screen = screen::about; return ran;
		case ui::ps_lobby: m_pause_scr.ask("End the game? Everybody goes back to the lobby.", ui::ps_lobby); break;
		default:
			if (r.id >= ui::ps_seat0 && r.id < ui::ps_seat0 + 4) { m_net.want_place(r.id - ui::ps_seat0); resume_game(); return ran; }
			if (r.id >= ui::ps_person0 && r.id < ui::ps_person0 + netplay::PLACES)
			{
				m_kick_place = r.id - ui::ps_person0;
				m_pause_scr.ask("Remove " + m_net.name_of(m_kick_place) + "? They cannot come back to this lobby.", ui::ps_person0);
				break;
			}
			if (r.id >= ui::ps_coin0 && r.id < ui::ps_coin0 + 4 && (!m_net_game || r.id == ui::ps_coin0)) m_coin_pulse[r.id - ui::ps_coin0] += 8;
			break;
		}
	}
	ui::update_pause(m_pause_scr, state());
	if (m_net_game && m_net.desynced()) m_pause_scr.toast("DESYNC: restart the online game", now, 500);
	show_over_game(m_pause_scr);
	return ran;
}

// ---------------------------------------------------------------- photo mode (W7.2)
// The picture is drawn by a look ahead: the machine runs a few frames with a view of the whole
// court watching it, and is then put back to where it was. A replay really moves when it is
// stepped; an offline game only looks ahead, and goes on from where it was paused.
void app::past_note(const cabinet_inputs &in)
{
	if (m_past.in.size() % PHOTO_MARK == 0)
	{
		std::vector<u8> s;
		if (m_past.in.size() >= size_t(PHOTO_BACK + 1 + PHOTO_MARK))
		{
			s = std::move(m_past.marks.front());         // its memory is used again
			m_past.marks.pop_front();
			m_past.in.erase(m_past.in.begin(), m_past.in.begin() + PHOTO_MARK);
		}
		if (!m_mach->save_state_to(s)) { m_past.clear(); return; }
		m_past.marks.push_back(std::move(s));
	}
	if (!m_past.marks.empty()) m_past.in.push_back(in);
}

void app::open_photo()
{
	if (!m_mach || m_net_game || taking()) return;
	if (m_play.active() && m_play.seeking()) { message("Wait until it is there", 1500); return; }
	m_photo = photo_state();
	photo_state &p = m_photo;
	p.replay = m_play.active();
	if (!m_mach->save_state_to(p.here)) { message("Photo mode does not work here: " + m_mach->state_error(), 5000); return; }
	p.here_frame.assign(m_mach->frame(), m_mach->frame() + size_t(m_mach->width()) * m_mach->height());
	p.here_hash = m_mach->state_hash();
	if (!m_past.in.empty()) p.here_in = m_past.in.back();
	p.marks = { p.here };
	p.look = std::clamp(m_cfg.shader, 0, kNumShaders - 1);
	if (p.replay) m_watch_paused = true;
	SDL_ClearQueuedAudio(m_audio);
	m_screen = screen::photo;
	m_photo.last = SDL_GetTicks();
	photo_take();
	photo_do(ui::pb_reset);
	SDL_Log("photo mode opened, game state %08x, %s, %d frames back", p.here_hash, p.court ? "the whole court" : "the game's screen", p.replay ? 0 : past_back());
}

void app::close_photo()
{
	photo_state &p = m_photo;
	if (!p.replay)
	{
		m_mach->load_state(p.here);
		m_mach->show_frame(p.here_frame);
	}
	m_abuf.clear();
	m_mach->take_audio(m_abuf);
	m_abuf.clear();
	SDL_ClearQueuedAudio(m_audio);
	m_join.jump();
	m_gl.show_hud(false);
	m_hud_key.clear();                       // the touch controls are drawn again
	SDL_Log("photo mode closed, game state %08x%s", m_mach->state_hash(), p.replay ? "" : m_mach->state_hash() == p.here_hash ? ", as before" : ", NOT as before");
	m_photo = photo_state();
	m_screen = screen::pause;
}

void app::photo_take()
{
	photo_state &p = m_photo;
	const int bw = m_mach->width(), bh = m_mach->height();
	const std::vector<u32> screen_px(m_mach->frame(), m_mach->frame() + size_t(bw) * bh);
	const int was = p.w;
	p.stale = false;
	p.court = false;
	std::vector<u8> now;
	const wide_game *wg = m_cur_game >= 0 ? wide_game_for(game_list()[size_t(m_cur_game)].id) : nullptr;
	wide_symbols ws;
	if (wg && wide_symbols_of(ws) && m_mach->save_state_to(now))
	{
		{
			wide_view v(*m_mach, ws, wide_view::full_court_columns(*wg), *wg);
			v.set_clean(!p.score);
			for (int i = 0; i < 8 && v.frames() < 1; i++) m_mach->run_frame();
			if (v.frames() >= 1 && v.is_wide() && m_mach->pens())
			{
				p.court = true;
				p.w = v.columns();
				p.h = wide_view::HEIGHT;
				p.px.resize(size_t(p.w) * p.h);
				const u32 *pens = m_mach->pens();
				for (int y = 0; y < p.h; y++)
					for (int x = 0; x < p.w; x++) p.px[size_t(y) * p.w + x] = pens[v.picture()[size_t(y) * v.pitch() + x] & 0x7fff] | 0xff000000u;
			}
		}
		m_mach->load_state(now);
		m_mach->show_frame(screen_px);
		m_abuf.clear();
		m_mach->take_audio(m_abuf);
		m_abuf.clear();
		if (m_wide) m_wide->attach();
	}
	if (!p.court) { p.px = screen_px; p.w = bw; p.h = bh; }
	p.cam.w = p.w;
	p.cam.h = p.h;
	int ww, wh;
	photo_window(ww, wh);
	if (was && was != p.w) photo_do(ui::pb_reset);          // from the court to a fixed screen, or back
	else if (p.cam.x == p.game_x) photo_follow(ww, wh);     // another moment: the play may be elsewhere
	else p.cam.clamp(ww, wh);
}

// frames on or back, seen at once
void app::photo_step(int dir)
{
	photo_state &p = m_photo;
	if (p.replay)
	{
		if (m_play.seeking()) return;
		const int to = std::clamp(int(m_play.pos()) + dir, 0, int(m_play.count()));
		if (to == int(m_play.pos())) return;
		watch_seek(u32(to));
		p.stale = true;                      // the picture is taken when it is there
		return;
	}
	const int to = std::clamp(p.step + dir, -past_back(), PHOTO_MOST);
	if (to == p.step) { message(dir > 0 ? "No further from here" : past_back() < PHOTO_BACK ? "Nothing before this was kept" : "Ten seconds back is the most", 1500); return; }
	// the game's own wide view stays at the moment it goes on from
	m_mach->watch_pc(0, nullptr);
	m_mach->observe_dma(nullptr);
	if (to < 0)
	{
		// from the last mark before it: every picture is one the machine draws, also on a fixed screen
		const int count = int(m_past.in.size()), at = count + to, mark = (at - 1) / PHOTO_MARK;
		int i = count + p.step;
		if (p.step >= 0 || i >= at || i < mark * PHOTO_MARK)
		{
			i = mark * PHOTO_MARK;
			m_mach->load_state(m_past.marks[size_t(mark)]);
		}
		for (; i < at; i++) { m_mach->set_inputs(m_past.in[size_t(i)]); m_mach->run_frame(); }
		if (at % PHOTO_MARK == 0 && size_t(at / PHOTO_MARK) < m_past.marks.size())
		{
			// the machine as it was, with what a Lua mod had written into it since the last mark
			const u32 ran = m_mach->state_hash();
			const std::vector<u32> px(m_mach->frame(), m_mach->frame() + size_t(m_mach->width()) * m_mach->height());
			m_mach->load_state(m_past.marks[size_t(at / PHOTO_MARK)]);
			m_mach->show_frame(px);
			if (m_scripted) SDL_Log("photo: %d frames back, %s", -to, ran == m_mach->state_hash() ? "the game state as it was" : "the game state is NOT as it was");
		}
		p.step = to;
	}
	else
	{
		if (to < p.step || p.step < 0)
		{
			p.step = to / PHOTO_MARK * PHOTO_MARK;
			if (size_t(p.step / PHOTO_MARK) >= p.marks.size()) p.step = int(p.marks.size() - 1) * PHOTO_MARK;
			m_mach->load_state(p.marks[size_t(p.step / PHOTO_MARK)]);
			if (p.step == 0) m_mach->show_frame(p.here_frame);
		}
		m_mach->set_inputs(p.here_in);           // with what was pressed when it stopped
		while (p.step < to)
		{
			m_mach->run_frame();
			p.step++;
			if (p.step % PHOTO_MARK == 0 && p.marks.size() == size_t(p.step / PHOTO_MARK)) p.marks.push_back(m_mach->save_state());
		}
	}
	if (m_wide) m_wide->attach();
	photo_take();
}

void app::photo_line(double x, int ww)
{
	photo_state &p = m_photo;
	const double f = std::clamp((x * p.bar_cv.w / ww - 8.0) / std::max(1, p.bar_cv.w - 16), 0.0, 1.0);
	const int back = p.replay ? 0 : past_back(), end = p.replay ? int(m_play.count()) : p.line_end;
	p.want = int(std::lround(f * (end + back))) - back;
	p.wanted = true;
}

void app::photo_window(int &ww, int &wh) const
{
	ww = wh = 0;
	if (m_gl.ok()) m_gl.drawable_size(ww, wh);
	else if (m_ren) SDL_GetRendererOutputSize(m_ren, &ww, &wh);
	ww = std::max(1, ww);
	wh = std::max(1, wh);
}

// To where the game's own camera is at this moment
void app::photo_follow(int ww, int wh)
{
	photo_state &p = m_photo;
	p.cam.x = p.w / 2.0;
	wide_symbols ws;
	if (p.court && wide_symbols_of(ws)) p.cam.x += s16(m_mach->peek16(ws.gndx + 16));
	p.cam.clamp(ww, wh);
	p.game_x = p.cam.x;
}

void app::photo_do(int id)
{
	photo_state &p = m_photo;
	int ww, wh;
	photo_window(ww, wh);
	switch (id)
	{
	case ui::pb_zoom_in: p.cam.zoom(1.25, ww / 2.0, wh / 2.0, ww, wh); break;
	case ui::pb_zoom_out: p.cam.zoom(0.8, ww / 2.0, wh / 2.0, ww, wh); break;
	case ui::pb_step_back: photo_step(-1); break;
	case ui::pb_step_forward: photo_step(1); break;
	case ui::pb_score:
		if (!p.court) { message("Only during play", 1500); break; }
		p.score = !p.score;
		photo_take();
		break;
	case ui::pb_look: p.look = (p.look + 1) % kNumShaders; break;
	case ui::pb_save: photo_present(ww, wh, true); break;
	case ui::pb_hide:
		p.bar = !p.bar;
		if (!p.bar)
		{
			const ui::device d = m_ui_in.last_device();
			message(d == ui::device::touch ? "Tap to show the controls" : d == ui::device::keyboard || d == ui::device::mouse ? "H shows the controls" : "The same button shows the controls", 2000);
		}
		break;
	case ui::pb_reset:
		// what the game's own camera sees, the picture as high as the window
		p.cam.lines = p.h;
		p.cam.y = p.h / 2.0;
		photo_follow(ww, wh);
		break;
	case ui::pb_back: close_photo(); break;
	default: break;
	}
}

bool app::photo_event(const SDL_Event &e)
{
	photo_state &p = m_photo;
	int ww, wh, lw = 1, lh = 1;
	photo_window(ww, wh);
	if (m_win) SDL_GetWindowSize(m_win, &lw, &lh);
	const double sx = double(ww) / std::max(1, lw), sy = double(wh) / std::max(1, lh);     // high-DPI windows
	auto spot = [&](double x, double y) {
		if (!p.bar) return int(ui::pb_none);
		const float cx = float(x * p.bar_cv.w / ww), cy = float(y * p.bar_cv.h / wh);
		for (const ui::bar_spot &s : p.spots) if (s.id != ui::pb_none && s.r.has(cx, cy)) return s.id;
		return cy >= float(p.bar_cv.h - ui::kPhotoBarH) ? -1 : int(ui::pb_none);
	};
	switch (e.type)
	{
	case SDL_KEYDOWN:
	{
		const SDL_Keycode k = e.key.keysym.sym;
		const bool alt = (e.key.keysym.mod & (KMOD_ALT | KMOD_GUI)) != 0;
		if (k == SDLK_ESCAPE || k == SDLK_AC_BACK || k == SDLK_F11 || (k == SDLK_RETURN && alt) || (k == SDLK_f && alt)) return false;
		m_ui_in.saw(ui::device::keyboard);
		const bool second = (e.key.keysym.mod & KMOD_SHIFT) != 0;     // a second at a time
		if (k == SDLK_COMMA || k == SDLK_LESS) photo_step(second ? -PHOTO_SECOND : -1);           // held down: it goes on
		else if (k == SDLK_PERIOD || k == SDLK_GREATER) photo_step(second ? PHOTO_SECOND : 1);
		else if (k == SDLK_MINUS || k == SDLK_KP_MINUS) photo_do(ui::pb_zoom_out);
		else if (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS) photo_do(ui::pb_zoom_in);
		else if (e.key.repeat) return true;
		else if (k == SDLK_n) photo_do(ui::pb_score);
		else if (k == SDLK_l || k == SDLK_F4) photo_do(ui::pb_look);
		else if (k == SDLK_r) photo_do(ui::pb_reset);
		else if (k == SDLK_h) photo_do(ui::pb_hide);
		else if (k == SDLK_SPACE || k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_F12 || k == SDLK_PRINTSCREEN) photo_do(ui::pb_save);
		return true;                                               // nothing else acts on the game here
	}
	case SDL_CONTROLLERBUTTONDOWN:
		m_ui_in.saw(ui::pad_family(SDL_GameControllerFromInstanceID(e.cbutton.which)));
		switch (e.cbutton.button)
		{
		case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_GUIDE: return false;     // back
		case SDL_CONTROLLER_BUTTON_A: photo_do(ui::pb_save); break;
		case SDL_CONTROLLER_BUTTON_X: photo_do(ui::pb_look); break;
		case SDL_CONTROLLER_BUTTON_Y: photo_do(ui::pb_score); break;
		case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: photo_do(ui::pb_step_back); break;
		case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: photo_do(ui::pb_step_forward); break;
		case SDL_CONTROLLER_BUTTON_RIGHTSTICK: photo_do(ui::pb_reset); break;
		case SDL_CONTROLLER_BUTTON_BACK: photo_do(ui::pb_hide); break;
		default: break;
		}
		return true;
	case SDL_MOUSEBUTTONDOWN:
	{
		if (e.button.which == SDL_TOUCH_MOUSEID) return true;
		m_ui_in.saw(ui::device::mouse);
		if (e.button.button != SDL_BUTTON_LEFT) return true;
		const int s = spot(e.button.x * sx, e.button.y * sy);
		if (s == ui::pb_none) p.drag = true;
		else if (s == ui::pb_line) { p.line_end = std::max(0, p.step); p.line_drag = true; photo_line(e.button.x * sx, ww); }
		else if (s > 0) photo_do(s);
		return true;
	}
	case SDL_MOUSEBUTTONUP: p.drag = p.line_drag = false; return true;
	case SDL_MOUSEMOTION:
		if (e.motion.which != SDL_TOUCH_MOUSEID && p.line_drag) photo_line(e.motion.x * sx, ww);
		if (e.motion.which != SDL_TOUCH_MOUSEID && p.drag) p.cam.move(-e.motion.xrel * sx, -e.motion.yrel * sy, ww, wh);
		return true;
	case SDL_MOUSEWHEEL:
	{
		int mx = 0, my = 0;
		SDL_GetMouseState(&mx, &my);
		const double n = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
		p.cam.zoom(std::pow(1.15, n), mx * sx, my * sy, ww, wh);
		return true;
	}
	case SDL_FINGERDOWN:
	case SDL_FINGERMOTION:
	case SDL_FINGERUP:
	{
		if (SDL_GetTouchDeviceType(e.tfinger.touchId) != SDL_TOUCH_DEVICE_DIRECT) return true;
		const float x = e.tfinger.x * float(ww), y = e.tfinger.y * float(wh);
		auto &f = p.fingers;
		auto it = std::find_if(f.begin(), f.end(), [&](const photo_state::finger &i) { return i.id == (long long)e.tfinger.fingerId; });
		if (p.line_drag && p.line_finger == (long long)e.tfinger.fingerId)
		{
			if (e.type == SDL_FINGERUP) p.line_drag = false; else photo_line(x, ww);
			return true;
		}
		if (e.type == SDL_FINGERUP) { if (it != f.end()) f.erase(it); return true; }
		if (e.type == SDL_FINGERDOWN)
		{
			m_ui_in.saw(ui::device::touch);
			if (!p.bar) { p.bar = true; return true; }
			const int s = spot(x, y);
			if (s == ui::pb_none) f.push_back({ (long long)e.tfinger.fingerId, x, y });
			else if (s == ui::pb_line) { p.line_end = std::max(0, p.step); p.line_drag = true; p.line_finger = (long long)e.tfinger.fingerId; photo_line(x, ww); }
			else if (s > 0) photo_do(s);
			return true;
		}
		if (it == f.end()) return true;
		if (f.size() == 1) p.cam.move(it->x - x, it->y - y, ww, wh);
		else
		{
			// two fingers: nearer as they go apart, and the picture goes along with their middle
			const photo_state::finger &o = &f[0] == &*it ? f[1] : f[0];
			const double before = std::hypot(it->x - o.x, it->y - o.y), after = std::hypot(x - o.x, y - o.y);
			const double mx = (x + o.x) / 2.0, my = (y + o.y) / 2.0;
			p.cam.move((it->x - x) / 2.0, (it->y - y) / 2.0, ww, wh);
			if (before > 1 && after > 1) p.cam.zoom(after / before, mx, my, ww, wh);
		}
		it->x = x;
		it->y = y;
		return true;
	}
	default: return false;
	}
}

// 1:05.32: the 32nd frame of that second
static std::string replay_moment(u32 frame, double hz)
{
	const int second = int(frame / hz), in = int(frame - std::ceil(second * hz)) + 1;
	return ui::clock_text(second) + (in < 10 ? ".0" : ".") + std::to_string(in);
}

// the bar and the message, drawn again only when they change
void app::photo_bar_draw(int ww, int wh)
{
	photo_state &p = m_photo;
	const unsigned now = SDL_GetTicks();
	const std::string note = !m_message.empty() && now < m_message_until ? m_message : "";
	const ui::device d = m_ui_in.last_device();
	ui::photo_bar b;
	b.look = shader_name(p.look);
	b.look = b.look.substr(0, b.look.find(" ("));
	b.moment = p.replay ? replay_moment(m_play.pos(), m_mach->refresh_hz())
	         : p.step < 0 ? [&] { char t[24]; snprintf(t, sizeof(t), "%.2f s back", -p.step / m_mach->refresh_hz()); return std::string(t); }()
	         : p.step ? "+" + std::to_string(p.step) + (p.step == 1 ? " frame" : " frames") : "This moment";
	const int back = p.replay ? 0 : past_back(), end = p.replay ? int(m_play.count()) : std::max({ 0, p.step, p.line_drag ? p.line_end : 0 });
	if (back + end > 0)
	{
		b.at = double((p.replay ? int(m_play.pos()) : p.step) + back) / (back + end);
		b.now = p.replay ? b.at : double(back) / (back + end);
	}
	const std::string key = std::to_string(ww) + "x" + std::to_string(wh) + "|" + std::to_string(int(d)) + (p.bar ? "B" : "") + "|" + b.look + "|" + b.moment + "|" + std::to_string(end) + "|" + note;
	if (key == p.bar_key) return;
	p.bar_key = key;
	p.bar_scale = std::max(1, std::min(ww / 400, wh / 270));
	const int f = p.bar_scale;
	p.bar_cv = canvas((ww + f - 1) / f, (wh + f - 1) / f);
	std::fill(p.bar_cv.px.begin(), p.bar_cv.px.end(), 0u);
	p.spots.clear();
	if (p.bar) p.spots = ui::draw_photo_bar(p.bar_cv, b, d);
	if (!note.empty())
	{
		const int h = 15, y = p.bar_cv.h - (p.bar ? ui::kPhotoBarH : 0) - h - 4;
		const std::string t = note.substr(0, size_t(std::max(10, p.bar_cv.w / 8 - 2)));
		p.bar_cv.fill(4, y, int(t.size()) * 8 + 8, h, 0xc0000000);
		p.bar_cv.text(8, y + 4, t, 0xffffffff);
	}
	if (!m_gl.ok()) return;
	std::vector<uint8_t> rgba(size_t(ww) * wh * 4);
	for (int y = 0; y < wh; y++)
		for (int x = 0; x < ww; x++)
		{
			const u32 c = p.bar_cv.px[size_t(y / f) * p.bar_cv.w + size_t(x / f)];
			uint8_t *o = &rgba[(size_t(y) * ww + x) * 4];
			o[0] = uint8_t(c >> 16); o[1] = uint8_t(c >> 8); o[2] = uint8_t(c); o[3] = uint8_t(c >> 24);
		}
	m_gl.set_hud(rgba.data(), ww, wh);
}

// save: what is in the window, without the bar, goes to a file as large as the window
void app::photo_present(int ww, int wh, bool save)
{
	photo_state &p = m_photo;
	const photo_cam::part c = p.cam.crop(ww, wh);
	std::vector<u32> px(size_t(c.w) * c.h);
	for (int y = 0; y < c.h; y++) std::copy_n(&p.px[size_t(c.y + y) * p.w + c.x], c.w, &px[size_t(y) * c.w]);
	const int sides = m_cfg.side_fill == 1 ? 1 : 0;
	if (m_gl.ok())
	{
		m_gl.show_hud(!save);
		m_gl.present(px.data(), c.w, c.h, p.look, c.to, m_cfg.scan_strength, !save, sides);
		if (!save) return;
		std::vector<uint8_t> rgb;
		int w = 0, h = 0;
		if (!m_gl.capture(rgb, w, h)) { message("Could not create the picture", 3000); return; }
		std::vector<u32> out(size_t(w) * h);
		for (size_t i = 0; i < out.size(); i++) out[i] = 0xff000000u | u32(rgb[i * 3]) << 16 | u32(rgb[i * 3 + 1]) << 8 | rgb[i * 3 + 2];
		save_screenshot(out.data(), w, h);
		return;
	}
	if (!m_ren) return;
	if (save)
	{
		// no OpenGL: each point of the window is the game's pixel under it
		std::vector<u32> out(size_t(ww) * wh, 0xff000000u);
		for (int y = std::max(0, c.to.y); y < std::min(wh, c.to.y + c.to.h); y++)
			for (int x = std::max(0, c.to.x); x < std::min(ww, c.to.x + c.to.w); x++)
				out[size_t(y) * ww + x] = px[size_t(s64(y - c.to.y) * c.h / c.to.h) * c.w + size_t(s64(x - c.to.x) * c.w / c.to.w)];
		save_screenshot(out.data(), ww, wh);
		return;
	}
	SDL_SetRenderDrawColor(m_ren, 0, 0, 0, 255);
	SDL_RenderClear(m_ren);
	auto draw = [&](const std::vector<u32> &from, int w, int h, const SDL_Rect &to, bool over) {
		SDL_Texture *t = SDL_CreateTexture(m_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
		if (!t) return;
		SDL_UpdateTexture(t, nullptr, from.data(), w * 4);
		SDL_SetTextureBlendMode(t, over ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
		SDL_RenderCopy(m_ren, t, nullptr, &to);
		SDL_DestroyTexture(t);
	};
	draw(px, c.w, c.h, SDL_Rect{ c.to.x, c.to.y, c.to.w, c.to.h }, false);
	draw(p.bar_cv.px, p.bar_cv.w, p.bar_cv.h, SDL_Rect{ 0, 0, p.bar_cv.w * p.bar_scale, p.bar_cv.h * p.bar_scale }, true);
	SDL_RenderPresent(m_ren);
}

void app::photo_frame()
{
	photo_state &p = m_photo;
	ui_frame_begin();
	ui::event ev;
	while (m_ui_in.next(ev)) {}                                    // photo_event has done what they mean
	if (m_menu_back || m_menu_guide) { close_photo(); return; }
	if (p.replay && p.stale)
	{
		if (m_play.seeking()) watch_step();
		if (!m_play.seeking()) photo_take();
	}
	const unsigned now = SDL_GetTicks();
	if (p.wanted && !(p.replay && m_play.seeking()))
	{
		p.wanted = false;
		const int by = p.want - (p.replay ? int(m_play.pos()) : p.step);
		if (by) photo_step(by);
	}
	// LB or RB held: on and on, and faster after a while
	int hold = 0;
	for (SDL_GameController *c : m_pads) hold += SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) - SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
	hold = std::clamp(hold, -1, 1);
	if (hold != p.hold) { p.hold = hold; p.hold_since = p.hold_last = now; }
	else if (hold && now - p.hold_since > 400 && now - p.hold_last >= 40)
	{
		p.hold_last = now;
		const int at = p.replay ? int(m_play.pos()) : p.step, by = hold * (now - p.hold_since > 1500 ? 5 : 1);
		if (p.replay || (at + hold >= -past_back() && at + hold <= PHOTO_MOST)) photo_step(by);
	}
	int ww, wh;
	photo_window(ww, wh);
	const double dt = std::min(0.1, (now - p.last) / 1000.0);
	p.last = now;
	double mx = 0, my = 0, nearer = 0;
	if (!m_scripted)
	{
		const Uint8 *k = SDL_GetKeyboardState(nullptr);
		mx += (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) - (k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A]);
		my += (k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S]) - (k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W]);
	}
	for (SDL_GameController *c : m_pads)
	{
		auto stick = [&](SDL_GameControllerAxis a) { const double v = SDL_GameControllerGetAxis(c, a) / 32767.0; return std::abs(v) < 0.2 ? 0.0 : v; };
		mx += stick(SDL_CONTROLLER_AXIS_LEFTX) + SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) - SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
		my += stick(SDL_CONTROLLER_AXIS_LEFTY) + SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN) - SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP);
		nearer += stick(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) - stick(SDL_CONTROLLER_AXIS_TRIGGERLEFT);
	}
	// a window's height a second, whatever the zoom
	if (mx || my) p.cam.move(std::clamp(mx, -1.0, 1.0) * dt * wh, std::clamp(my, -1.0, 1.0) * dt * wh, ww, wh);
	if (nearer) p.cam.zoom(std::exp(std::clamp(nearer, -1.0, 1.0) * dt * 1.2), ww / 2.0, wh / 2.0, ww, wh);
	p.cam.clamp(ww, wh);                                           // the window may have changed
	if (m_shot) { m_shot = false; photo_present(ww, wh, true); }
	photo_bar_draw(ww, wh);
	photo_present(ww, wh, false);
	SDL_Delay(8);
}

// a menu drawn over the game picture, darkened
void app::show_over_game(ui::screen &scr)
{
	const unsigned now = SDL_GetTicks();
	follow_theme(game_list()[size_t(m_cur_game)].id, now);
	ui::theme th = m_theme;
	const int w = m_mach->width(), h = m_mach->height();
	const u32 *src = m_mach->frame();
	// the game's 4:3 picture in the middle, black at the sides of a wider menu
	const int gw = 400, gx = (ui::screen::kW - gw) / 2;
	th.backdrop.assign(size_t(ui::screen::kW) * ui::screen::kH, 0xff000000);
	for (int y = 0; y < ui::screen::kH; y++)
		for (int x = gx; x < gx + gw; x++)
		{
			u32 c = src[size_t(y * h / ui::screen::kH) * size_t(w) + size_t((x - gx) * w / gw)];
			th.backdrop[size_t(y) * ui::screen::kW + size_t(x)] = 0xff000000 | ((c >> 1) & 0x7f7f7f);
		}
	th.panel_alpha = 215;
	canvas cv(ui::screen::kW, ui::screen::kH);
	scr.draw(cv, th, m_ui_in.last_device(), now);
	if (m_shot) save_screenshot(cv.px.data(), cv.w, cv.h);
	if (!m_message.empty() && now < m_message_until) menu_message(cv, m_message);
	present(cv.px.data(), cv.w, cv.h, false);
}

// Where the user's files live (R1.4): next to the executable for a portable copy, the
// per-user folder otherwise. An installed copy that finds an older setup next to the
// executable offers to move it, once.
#ifdef __ANDROID__
// R7.1: the shipped scripts, overlays and read-me files are APK assets (listed in
// shipped.txt). They are unpacked into <private storage>/shipped on every start, which then
// plays the part of the program's folder: seed_data_dir copies the scripts the user does
// not have, as on the desktop.
static std::string unpack_android_assets(const std::string &user)
{
	std::string base = user + "shipped/";
	SDL_RWops *list = SDL_RWFromFile("shipped.txt", "rb");
	if (!list) return user;
	std::string names(size_t(SDL_RWsize(list) > 0 ? SDL_RWsize(list) : 0), '\0');
	if (!names.empty()) SDL_RWread(list, names.data(), 1, names.size());
	SDL_RWclose(list);
	std::error_code ec;
	size_t pos = 0;
	while (pos < names.size())
	{
		size_t e = names.find('\n', pos);
		std::string n = names.substr(pos, (e == std::string::npos ? names.size() : e) - pos);
		pos = e == std::string::npos ? names.size() : e + 1;
		if (n.empty()) continue;
		SDL_RWops *in = SDL_RWFromFile(("shipped/" + n).c_str(), "rb");
		if (!in) continue;
		std::vector<char> buf(size_t(SDL_RWsize(in) > 0 ? SDL_RWsize(in) : 0));
		if (!buf.empty()) SDL_RWread(in, buf.data(), 1, buf.size());
		SDL_RWclose(in);
		std::filesystem::path dst = std::filesystem::u8path(base + n);
		std::filesystem::create_directories(dst.parent_path(), ec);
		std::ofstream(dst, std::ios::binary).write(buf.data(), std::streamsize(buf.size()));
	}
	return base;
}
#endif

void app::choose_data_folder()
{
	char *bp = SDL_GetBasePath();
	std::string exe = bp ? bp : ".";
	SDL_free(bp);
	const char *env = getenv("NBAJAM_DATA_DIR");
	std::string user;
	// SDL_GetPrefPath creates the folder, so only ask for it when it will be used
	if (!(env && *env) && !file_exists(path_join(exe, "portable.txt")))
		if (char *pp = SDL_GetPrefPath("", "NBAJamRecomp")) { user = pp; SDL_free(pp); }
#ifdef __ANDROID__
	// R7.1: an app has no folder of its own beside the program (the working folder is the
	// system root); everything lives in its private storage, so there is nothing to move
	// (the shipped files are unpacked there). The user's own folder is the app's folder on
	// shared storage, Android/data/<app id>/files, which a computer sees over USB, so ROMs can
	// be copied in; the private folder only when shared storage is not there (removed card).
	if (!user.empty()) exe = unpack_android_assets(user);
	if (!(env && *env) && (SDL_AndroidGetExternalStorageState() & SDL_ANDROID_EXTERNAL_STORAGE_WRITE))
		if (const char *ext = SDL_AndroidGetExternalStoragePath()) user = std::string(ext) + "/";
#endif
	m_paths = resolve_paths(exe, user, env);
	if (legacy_setup_present(m_paths))
	{
		std::string text =
			"Your settings, saves, mods and ROMs are next to the program. This version keeps them in your user folder:\n\n"
			+ m_paths.data_dir + "\n\n"
			"Move: takes them there (recommended).\n"
			"Keep here: everything stays in this folder (portable mode).\n"
			"Later: nothing changes and you are asked again.";
		const SDL_MessageBoxButtonData buttons[] = {
			{ SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Move" },
			{ 0, 2, "Keep here" },
			{ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Later" },
		};
		const SDL_MessageBoxData box = { SDL_MESSAGEBOX_INFORMATION, nullptr, "NBA JAM Recomp", text.c_str(), 3, buttons, nullptr };
		int choice = 0;
		if (SDL_ShowMessageBox(&box, &choice) != 0) choice = 0;
		if (choice == 1)
		{
			auto failed = migrate_legacy_setup(m_paths);
			if (!failed.empty())
			{
				std::string names;
				for (const auto &f : failed) names += (names.empty() ? "" : ", ") + f;
				SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "NBA JAM Recomp",
					("Could not be moved: " + names + "\nThey are still in: " + m_paths.exe_dir).c_str(), nullptr);
			}
		}
		else if (choice == 2)
		{
			if (make_portable(m_paths)) m_paths = resolve_paths(exe, user, env);
			else SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "NBA JAM Recomp",
				"The program folder cannot be written; the user folder is used.", nullptr);
		}
		else
		{
			// asked again next time; until then keep using the old setup where it is, if it can be written
			app_paths old = m_paths;
			old.data_dir = old.exe_dir;
			std::string probe = path_join(exe, ".write_test");
			if (write_whole_file(probe, {})) { remove(probe.c_str()); m_paths = old; m_paths.portable = true; }
		}
	}
	std::vector<std::string> seeded;
	seed_data_dir(m_paths, &seeded);
	m_base = m_paths.data_dir;
	install_crash_dumps(m_base);
	// NBAJAM_CRASH_TEST=1: crash here on purpose, to check that a dump is written
	if (const char *ct = getenv("NBAJAM_CRASH_TEST")) if (*ct == '1') *(volatile int *)nullptr = 1;
	applog::open(m_base);
	SDL_Log("data folder: %s%s", m_base.c_str(), m_paths.portable ? " (portable)" : "");
	for (const auto &l : seeded) SDL_Log("%s", l.c_str());
#ifdef __ANDROID__
	{
		// online needs the INTERNET permission: a socket that cannot be made shows here (R7.1)
		std::string l;
		for (const std::string &ip : net_local_ipv4()) l += " " + ip;
		SDL_Log("network: local addresses:%s", l.empty() ? " none" : l.c_str());
	}
#endif
}

// The widget gallery of the menu toolkit (roadmap U1), driven by the real devices through
// the unified input layer: controller, keyboard, mouse and touch. Back leaves it.
void app::gallery_loop()
{
	// the last tab tries the theme of each game family (U2.3), with the art of the user's ROMs
	std::vector<ui::theme_spec> specs;
	std::vector<std::string> names;
	for (const std::string &id : ui::theme_ids()) { specs.push_back(ui::load_theme_spec(id, m_base)); names.push_back(specs.back().name); }
	std::map<std::string, rom_art::art_set> arts;          // read when a theme first asks for a game
	ui::screen scr = ui::make_gallery(names);
	ui::input in;
	ui::theme th, from, to;                                 // th is what is drawn; a change fades from `from` to `to`
	unsigned fade_start = 0;
	bool fading = false;
	while (true)
	{
		int dw = 0, dh = 0, ww = 0, wh = 0;
		if (m_gl.ok()) m_gl.drawable_size(dw, dh); else if (m_ren) SDL_GetRendererOutputSize(m_ren, &dw, &dh);
		SDL_GetWindowSize(m_win, &ww, &wh);
		// the menu picture's place, in the units the mouse reports (window points, not pixels)
		view_rect shown = menu_rect(dw, dh, ui::screen::kW, ui::screen::kH);
		if (dw > 0 && dh > 0)
		{
			shown.x = shown.x * ww / dw; shown.w = shown.w * ww / dw;
			shown.y = shown.y * wh / dh; shown.h = shown.h * wh / dh;
		}
		unsigned now = SDL_GetTicks();
		SDL_Event e;
		while (SDL_PollEvent(&e))
		{
			if (e.type == SDL_QUIT) return;
			if (e.type == SDL_CONTROLLERDEVICEADDED) SDL_GameControllerOpen(e.cdevice.which);
			if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F11)
			{
				m_cfg.fullscreen = !m_cfg.fullscreen;
				SDL_SetWindowFullscreen(m_win, m_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
				continue;
			}
			if (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_F12 || e.key.keysym.sym == SDLK_PRINTSCREEN)) { m_shot = true; continue; }
			ui::raw_event raw;
			if (ui::from_sdl(e, shown, ww, wh, raw)) in.feed(raw, now);
		}
		in.tick(now);
		ui::event ev;
		while (in.next(ev))
		{
			ui::result r = scr.handle(ev);
			if (r.what == ui::result::activated && r.id >= ui::g_theme0 && r.id < ui::g_theme0 + int(specs.size()))
			{
				const ui::theme_spec &sp = specs[size_t(r.id - ui::g_theme0)];
				const rom_art::art_set *art = nullptr;
				for (const std::string &gid : sp.games)
				{
					if (!arts.count(gid))
					{
						rom_art::roms roms;
						arts[gid] = rom_art::art_set();
						for (const game_info &g : game_list()) if (gid == g.id && m_cat->art_roms(g, roms)) arts[gid] = rom_art::read(roms);
					}
					if (!arts[gid].empty()) { art = &arts[gid]; break; }
				}
				from = th; to = ui::make_theme(sp, art);
				fade_start = now; fading = true;
				scr.toast(art || sp.games.empty() ? sp.name : sp.name + ": no ROMs, so the neutral theme", now);
			}
			if (ui::gallery_react(scr, r, now)) return;
		}
		if (fading)
		{
			float t = float(now - fade_start) / float(ui::kThemeFadeMs);
			th = ui::mix_themes(from, to, t);
			fading = t < 1;
		}
		canvas cv(ui::screen::kW, ui::screen::kH);
		scr.draw(cv, th, in.last_device(), now);
		present(cv.px.data(), cv.w, cv.h, false);
		SDL_Delay(8);
	}
}

// The test screen of the ROM art reader (roadmap U2.2): lettering, team logos and
// backgrounds read from each game's ROMs, or the project lettering where there are none.
// Left and right change game, up and down change page, Back leaves.
void app::rom_art_loop()
{
	ui::input in;
	ui::theme th;
	std::map<int, rom_art::art_set> sets;       // read when a game is first shown
	int game = m_sel, page = 0;
	const int games = int(game_list().size());
	while (true)
	{
		unsigned now = SDL_GetTicks();
		SDL_Event e;
		while (SDL_PollEvent(&e))
		{
			if (e.type == SDL_QUIT) return;
			if (e.type == SDL_CONTROLLERDEVICEADDED) SDL_GameControllerOpen(e.cdevice.which);
			if (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_F12 || e.key.keysym.sym == SDLK_PRINTSCREEN)) { m_shot = true; continue; }
			ui::raw_event raw;
			if (ui::from_sdl(e, view_rect(), 1, 1, raw)) in.feed(raw, now);
		}
		in.tick(now);
		if (!sets.count(game))
		{
			rom_art::roms roms;
			sets[game] = m_cat->art_roms(game_list()[size_t(game)], roms) ? rom_art::read(roms) : rom_art::art_set();
		}
		const rom_art::art_set &set = sets[game];
		ui::event ev;
		while (in.next(ev))
		{
			if (ev.a == ui::act::back) return;
			if (ev.a == ui::act::left) { game = (game + games - 1) % games; page = 0; }
			if (ev.a == ui::act::right) { game = (game + 1) % games; page = 0; }
			if (ev.a == ui::act::up) page = std::max(0, page - 1);
			if (ev.a == ui::act::down) page = std::min(ui::art_pages(set) - 1, page + 1);
		}
		if (!sets.count(game)) continue;         // the game changed: read it first
		canvas cv(ui::screen::kW, ui::screen::kH);
		ui::draw_art_page(cv, th, game_list()[size_t(game)].title, sets[game], page, in.last_device());
		present(cv.px.data(), cv.w, cv.h, false);
		SDL_Delay(8);
	}
}

int app::run()
{
	applog::install();
	m_net.on_log = applog::line;
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	// Windows: draw at the real resolution of each monitor instead of being enlarged by the
	// system at 150% or 200% display scaling (W1.4)
	SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
	SDL_Log("%s", app_version_line().c_str());
#ifdef __ANDROID__
	// R7.1: the game is 4:3 and wider; SDL would otherwise follow the phone (portrait)
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	// the back gesture goes to the menus as Back (SDLK_AC_BACK) instead of closing the app
	SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
#endif
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "NBA JAM Recomp", SDL_GetError(), nullptr);
		return 1;
	}
	choose_data_folder();
	m_cfgpath = path_join(m_base, "nbajam_recomp.ini");
	load_config(m_cfgpath, m_cfg);
#ifdef __ANDROID__
	android_dual_screen(m_cfg.dual_screen);   // D1: the activity may have read an older file
#endif
	if (!m_cfg.touch_layout.empty()) m_touch.layout.load(m_cfg.touch_layout);   // the saved places (R7.3); defaults otherwise
	if (m_cfg.news) m_news.start();          // background; the menu never waits for it
	m_cat = std::make_unique<game_catalog>(m_base);
	m_cat->set_mht_version(m_cfg.mht_version);
	m_mods.scan(path_join(m_base, "mods"), path_join(m_base, "mods.ini"));
	m_profiles.init(m_base);

	open_window();
	// overlays / borders: what is in overlays/ in the data folder, and the one chosen last time
	m_overlays = list_overlays(m_base);
	m_gl.set_overlay_opacity(m_cfg.overlay_opacity);
	if (m_cfg.side_fill == 2 && !use_overlay(m_cfg.overlay)) m_cfg.side_fill = 0;
	SDL_StopTextInput();
	SDL_AudioSpec want{}, have{};
	want.freq = 48000;
	want.format = AUDIO_F32SYS;
	want.channels = 1;
	want.samples = 1024;
	m_audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
	if (m_audio && have.freq > 0) m_audio_dev_ms = int(have.samples * 1000 / have.freq);
	SDL_Log("system: %s, %d CPUs, %d MB RAM; video %s, audio %s (%s, %d Hz, %d ms buffer)", SDL_GetPlatform(), SDL_GetCPUCount(), SDL_GetSystemRAM(),
	        SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "none", SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "none",
	        m_audio ? "open" : SDL_GetError(), have.freq, m_audio_dev_ms);
	if (m_audio) SDL_PauseAudioDevice(m_audio, 0);
	if (m_audio)
		m_msound = std::make_unique<menu_sound>(
			[this](const std::string &id) -> std::unique_ptr<arcade_machine>
			{
				for (const game_info &g : game_list())
					if (g.id == id) { std::string err; return m_cat->create(g, err); }
				return nullptr;
			},
			[this] { return size_t(SDL_GetQueuedAudioSize(m_audio) / sizeof(float)); },
			[this](const float *p, size_t n) { SDL_QueueAudio(m_audio, p, Uint32(n * sizeof(float))); });

	refresh_availability();
	// start on the first available game
	for (size_t i = 0; i < m_avail.size(); i++) if (m_avail[i]) { m_sel = int(i); break; }

	read_safe_area();
	if (!m_script_path.empty() && !start_pad_script()) return 2;
#ifdef __ANDROID__
	g_bg_done = SDL_CreateSemaphore(0);
	SDL_AddEventWatch(lifecycle_watch, nullptr);
#endif
	if (!m_gallery && !m_rom_art) resume_saved_game();
	if (m_gallery) { gallery_loop(); m_quit = true; }
	if (m_rom_art) { rom_art_loop(); m_quit = true; }

	using clock = std::chrono::steady_clock;
	auto next = clock::now();
	auto acc_last = next;             // Smooth: when the game clock last advanced
#ifdef _WIN32
	timeBeginPeriod(1);               // sleeps to the millisecond (the frame rate setting times short waits)
#endif
	while (!m_quit)
	{
		poll_events();
		if (m_quit) break;
		poll_dialog();
		if (!m_net.active() && m_upnp.status() != upnp_mapper::state::off) m_upnp.stop();   // N2.1: the forward goes with the session
		switch (m_screen)
		{
			case screen::menu: menu_frame(); next = clock::now(); continue;
			case screen::settings: settings_frame(); next = clock::now(); continue;
			case screen::net_menu: net_menu_frame(); next = clock::now(); continue;
			case screen::net_lobby: net_lobby_frame(); next = clock::now(); continue;
			case screen::about: about_frame(); next = clock::now(); continue;
			case screen::news: news_frame(); next = clock::now(); continue;
			case screen::replays: replays_frame(); next = clock::now(); continue;
			case screen::mods: mods_frame(); next = clock::now(); continue;
			case screen::mod_detail: m_screen = screen::mods; continue;
			case screen::controls: controls_frame(); next = clock::now(); continue;
			case screen::touch_arrange: touch_arrange_frame(); next = clock::now(); continue;
			case screen::photo: photo_frame(); next = clock::now(); continue;
			case screen::game: case screen::pause: break;
		}
		check_power_save();
		auto const t0 = clock::now();
		// the frame rate setting; online games keep the game's own rate, so that all players stay in step
		const int mode = m_net_game ? 0 : m_cfg.frame_rate;
		set_vsync(mode != 0);
		double ghz = m_mach->refresh_hz();
		if (ghz < 30 || ghz > 120) ghz = 60;
		const double dhz = display_hz();
		const bool locked = mode == 1 && dhz >= 49.0 && dhz <= 61.5;   // a game frame each refresh
		m_audio_ratio = locked ? ghz / dhz : 1.0;
		int steps = 1;
		float blend = 1.0f;
		if (mode != 0 && !locked && m_screen == screen::game)
		{
			// Smooth, or Match display on a screen far from 60 Hz: the game on its own clock, shown
			// at each refresh (Smooth blends the last two pictures by how far the clock is between them)
			const double dt = std::chrono::duration<double>(t0 - acc_last).count();
			m_acc += dt > 0.25 ? 1.0 / ghz : dt;      // back from a menu: one frame, no burst
			const double period = 1.0 / ghz;
			steps = 0;
			while (m_acc >= period && steps < 3) { m_acc -= period; steps++; }
			if (m_acc > period) m_acc = 0;      // after a stall: no catching up
			blend = mode == 2 ? float(m_acc / period) : 1.0f;
		}
		else m_acc = 0;
		acc_last = t0;
		bool ran = m_screen == screen::pause ? pause_frame() : game_frame(steps, blend);
		if (ran && m_screen == screen::game && m_mach)
			perf_frame(std::chrono::duration<double, std::milli>(clock::now() - t0).count(), locked ? dhz : ghz);
		if (m_screen != screen::game && m_screen != screen::pause) continue;
		if (m_net_game && !ran)
		{
			// waiting for the network: don't advance the clock, poll again shortly
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
			continue;
		}
		auto now = clock::now();
		if (mode != 0)
		{
			const auto per = std::chrono::nanoseconds(static_cast<long long>(1e9 / dhz));
			// vsync paces these; where the swap did not wait (a windowed OpenGL program on some drivers),
			// the refresh is timed instead, at up to 144 pictures a second so as not to keep a core busy
			if (now - t0 < per / 2) wait_until(t0 + std::chrono::nanoseconds(static_cast<long long>(1e9 / std::min(dhz, 144.0))));
			next = clock::now();
			continue;
		}
		// pace to the game's own refresh rate (~54.7 Hz on these boards)
		next += std::chrono::nanoseconds(static_cast<long long>(1e9 / ghz));
		// netplay: if frames are piling up (we are behind the others), skip the wait
		bool behind = m_net_game && m_net.buffered() > m_net.delay() + 1;
		if (next > now && !behind) wait_until(next);
		else if (now - next > std::chrono::milliseconds(100)) next = now;
	}
#ifdef _WIN32
	timeEndPeriod(1);
#endif
	if (m_mach) stop_game(true);            // a game kept when put away stays kept (R7.5)
	m_net.stop();
	save_config(m_cfgpath, m_cfg);
	for (auto *c : m_pads) SDL_GameControllerClose(c);
	m_msound.reset();
	if (m_audio) SDL_CloseAudioDevice(m_audio);
	if (m_tex) SDL_DestroyTexture(m_tex);
	m_gl.shutdown();
	if (m_ren) SDL_DestroyRenderer(m_ren);
	SDL_DestroyWindow(m_win);
	SDL_Quit();
	return 0;
}

int main(int argc, char **argv)
{
	// --version: print what this build is and leave (CI uses it to check a tagged build)
	if (argc > 1 && std::string(argv[1]) == "--version")
	{
		printf("%s\n", app_version());
		fprintf(stderr, "%s\n", app_version_line().c_str());
		return 0;
	}
	SDL_SetMainReady();
	try
	{
		app a;
		if (argc > 1 && std::string(argv[1]) == "--ui-gallery") a.show_gallery();
		if (argc > 1 && std::string(argv[1]) == "--rom-art") a.show_rom_art();
		if (argc > 2 && std::string(argv[1]) == "--pad-script") a.use_pad_script(argv[2]);
		for (int i = 1; i < argc; i++) if (std::string(argv[i]) == "--panel-window") a.use_panel_window();   // D2: the second screen as a window
		return a.run();
	}
	catch (const std::exception &e)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "NBA JAM Recomp", e.what(), nullptr);
		return 1;
	}
}
