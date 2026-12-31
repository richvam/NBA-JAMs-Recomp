// screens.h - the program's screens rebuilt on the menu toolkit (roadmap U3). No SDL and no
// emulator in here: main.cpp fills a plain description of what there is to show, these
// functions turn it into a toolkit screen and back, and the headless tests walk and draw
// the same screens.
//
//   U3.1  the game picker: the games in a list, greyed when they cannot be played; beside
//         it the highlighted game's name in its own lettering, its revision and, when it
//         cannot be played, why; under it the rest of the program.
//         With no game playable at all it says where the ROMs go.
//   U3.3  Controls: who (game, player, profile), the profile's buttons, and the profile
//         itself. A button is bound by pressing it.
//   U3.4  Lua mods: the scripts in a list; beside it the highlighted script's page (on or
//         off, which games, its options).
//   U3.5  Online: host or join, the address, port and input delay; then the lobby with
//         the players and, for the host, the delay and the start.
//   U3.6  About and help: the program, the controls as they are set now, the program's
//         keys, the credits. News: the notes of the latest release.
//   U5    the pause menu, over the running game.
//   U3.2  Settings: Video, Sound, Game and Program tabs. Everything on it is also on a key
//         (F4 to F8, F11, - and +), which keep working.
#pragma once
#include "ui.h"
#include <string>
#include <vector>

namespace ui
{

// ---------------------------------------------------------------- game picker (U3.1)
struct picker_game
{
	std::string title, revision, board;
	std::vector<std::string> big;        // the name in one or two short lines, for the large lettering
	bool available = false, from_source = false;
	std::string why;                     // when not available: what is missing
};

struct picker_state
{
	std::vector<picker_game> games;
	int mods_on = 0, mods_total = 0;
	bool news_on = true, news_new = false;
	std::string news_tag, version, roms_dir;
};

enum picker_id { pk_game0 = 1, pk_online = 50, pk_settings, pk_mods, pk_controls, pk_news, pk_about, pk_romdir, pk_rescan, pk_quit, pk_romtree, pk_replays };

screen make_picker(const picker_state &st);
// The game the screen is about: the focused one, or the one last focused while focus is in
// the menu under the list. `last` is kept by the caller between frames.
int picker_game_index(const screen &s, int last);
// Refreshes what depends on the state and on the highlighted game: the list's status
// column, the menu's values and the panel beside the list.
void update_picker(screen &s, const picker_state &st, int game);
// The highlighted game's name in large lettering at the top of the side panel: in the
// game's own font when the theme's art has one that fits, else the project lettering.
void draw_picker_name(canvas &cv, const screen &s, const theme &th, const picker_game &g, const rom_art::art_set *art);

// ---------------------------------------------------------------- settings (U3.2)
struct settings_state
{
	int shape = 0;                       // 0 original 4:3, 1 widescreen, 2 full court, 3 stretch
	int max_wide = 0;                    // the widest Widescreen view: 0 widest, 1 16:9, 2 21:9 (W5.2)
	int full_height = 0;                 // Full court: 0 its true shape, 1 stretched to the window's height
	// how much of the court each game shows: 0 the closest, 50 as wide as the window, 100 all of it
	struct court { std::string game; int zoom = 50; };
	std::vector<court> courts;
	int scaling = 1;                     // 0 integer, 1 fit, 2 smooth
	int shader = 3;
	std::vector<std::string> shaders;
	float scanlines = 0.6f;              // 0.2 to 1
	int sides = 0;                       // index into side_names
	std::vector<std::string> side_names; // "Black", "Blurred picture", then one per overlay image
	bool fullscreen = false;
	bool tv_margins = false;              // the menus kept inside the safe area of a TV (U7.2)
	bool frame_log = false;               // frame_times.log in the data folder (W5.3, R7.6)
	bool perf_hud = false;                // frame rate and frame times drawn over the game (F10)
	int player_names = 2;                 // a names_at
	int chat = 0;                         // online chat over the game from: 0 everybody, 1 the players only, 2 no chat at all (N6)
	bool chat_filter = true;              // rude words as ****
	bool mod_messages = false;            // what Lua mods report, at the bottom of the game
	int frame_rate = 0;                  // 0 original, 1 match the display, 2 smooth (blended)
	float volume = 0.8f;
	bool free_play = true, four_players = true, video_clips = true;
	int country = 0;
	bool news = true;
	bool save_states = true;             // N1.4: Save and Load in the pause menu of an offline game
	int mht_version = 0;                 // Maximum Hangtime when both are there: 0 = 1.3, 1 = 1.03
	int quick_pad = 1;                   // controller shortcut for quick save / load: index into quick_pad_names()
	int pause_buttons = 0;               // what is held on a controller for the pause menu: index into pause_button_names()
	bool menu_music = true, menu_sounds = true;   // in the menus, from the highlighted game's sound board (U6)
	float menu_volume = 0.6f;
	int touch_mode = 2;                  // on-screen touch controls (R7.3): 0 automatic, 1 on, 2 off
	float touch_size = 1.0f, touch_opacity = 0.5f;
	int dual_screen = 0;                 // D1, Android: 0 automatic, 1 this screen, 2 the other screen, 3 one screen only
	std::string dual_status;             // what the activity found, e.g. "Second screen: 1240 x 1080, in use"
};

enum settings_id { st_shape = 1, st_scaling, st_shader, st_scanlines, st_sides, st_fullscreen, st_volume, st_free_play, st_players, st_country, st_clips, st_news, st_pause, st_menu_music, st_menu_sounds, st_menu_volume, st_tv, st_save_states, st_quick_pad, st_max_wide, st_touch, st_touch_size, st_touch_opacity, st_touch_arrange, st_touch_reset, st_frame_log, st_perf_hud, st_dual_screen, st_frame_rate, st_mht_version, st_mod_messages, st_names, st_full_height, st_chat, st_chat_filter, st_zoom0 = 80 };

// The controller buttons held for half a second to open the pause menu (U5.1). There is no
// "none": Esc and the Guide button always open it as well, so it can never be unbound.
const std::vector<std::string> &pause_button_names();
const std::vector<std::string> &quick_pad_names();

screen make_settings(const settings_state &st);
void show_settings(screen &s, const settings_state &st);        // the widgets take the state's values (a key changed one)
// On the Court view tab: a drawing of the court with what the highlighted game shows of it; columns,
// lines and full as court_view_for gives them
int settings_court(const screen &s);                             // the game it is about, -1 on another tab
void draw_court_view(canvas &cv, const screen &s, const theme &th, int columns, int lines, int full);
void read_settings(const screen &s, settings_state &st);        // the state takes the widgets' values

// ---------------------------------------------------------------- Lua mods (U3.4)
struct mod_view
{
	std::string name, description, error;    // error: the script could not be read; nothing on its page can be changed
	bool enabled = false, all_games = true;
	// kind: 0 a list of values (also a range), 1 on/off, 2 a tick per player (value = bit mask)
	struct option { std::string label, group; int kind = 0; std::vector<std::string> values; int value = 0; bool greyed = false; bool live = false; };
	std::vector<option> options;
	struct game { std::string title; bool supported = true, on = false; };
	std::vector<game> games;
};

struct mods_state
{
	std::vector<mod_view> mods;
	std::string folder;                  // where the scripts go
	bool in_game = false;                // opened from the pause menu: say what applies next game (roadmap 1.4)
};

enum mods_id { md_mod0 = 1, md_enabled = 500, md_apply, md_opt0 = 600, md_game0 = 700, md_ply0 = 800 };   // md_ply0 + 4 * option + player

screen make_mods(const mods_state &st);
int mods_index(const screen &s, int last);                 // the script the page is about
void update_mods(screen &s, const mods_state &st, int mod);
// Confirm on a script in the list: focus goes to its page, if there is anything to change there
bool mods_open_page(screen &s);

// ---------------------------------------------------------------- Controls (U3.3)
struct controls_state
{
	std::vector<std::string> games;      // "All games" first
	int game = 0, player = 0;
	std::vector<std::string> profiles;   // the choices of the Profile row, as shown
	int profile = 0;
	std::string pad;                     // the player's controller, empty: none connected
	bool has_pad = false;
	int plays_as = 0;                    // the cabinet player that controller plays as (0-3)
	struct action { std::string name, binding; bool held = false; std::string key; };   // key: on the keyboard
	std::vector<action> actions;
	int capturing = -1, seconds = 0;     // the action waiting for a press, and how long it still waits
	std::vector<std::string> shortcut_sets;
	int shortcut[2] = { 0, 0 };          // what Shortcut 1 and 2 press: index into shortcut_sets
	int deadzone = 35;                   // percent
	bool naming = false;                 // a new profile's name is being typed
	std::string name;
};

enum controls_id { ct_game = 1, ct_player, ct_profile, ct_slot, ct_act0 = 100, ct_short0 = 200, ct_dead = 210, ct_new, ct_reset, ct_delete, ct_export, ct_export_setup, ct_import };

screen make_controls(const controls_state &st);
void update_controls(screen &s, const controls_state &st);

// ---------------------------------------------------------------- Online (U3.5)
struct online_state
{
	std::string game;                    // the highlighted game: the one a host starts
	bool available = true;               // its ROMs are there, so it can be hosted
	std::string address;                 // of the host to join
	int port = 7845, delay = 4;
	std::vector<std::string> local_ips;
	int typing = 0;                      // 1: the address is being typed, 2: the port, 3: the nickname
	std::string typed;
	std::string nickname;                // what the other players see this player as
	std::vector<std::string> recent;     // hosts joined before, the last one first (U4.2)
	bool upnp = true, stun = true;       // N2: ask the router to open the port; ask a STUN server for the public address
	std::string stun_server;
};

enum online_id { on_host = 1, on_join, on_address, on_port, on_delay, on_upnp, on_stun, on_name, on_recent0 = 20 };

screen make_online(const online_state &st);
void update_online(screen &s, const online_state &st);

// The lobby: the host sees who has joined, sets the input delay and starts; a player who
// joined sees how the connection stands and waits.
struct lobby_state
{
	bool host = true;
	static constexpr int PLACES = 12, SEATS = 4;      // places 0..3 are the players 1..4, the others wait and watch
	struct person
	{
		bool on = false, host = false, in_game = false;
		std::string name, status;            // status: the ping, or "host"
		int vote = -1;                       // the game it voted for, an index into games
	};
	person place[PLACES];
	int me = -1, picked = -1;            // me: our place, -1 until the host answers; picked: whom the host is moving
	struct game { std::string title, missing; };       // missing: who has no ROMs for it, "" nobody
	std::vector<game> games;
	int game = 0;                        // the next one, an index into games
	bool vote = false, game_on = false;  // everybody chooses; a game is running (we wait)
	int vote_left = 0, my_vote = -1;
	std::vector<std::string> local_ips;
	int port = 7845, delay = 4;
	bool rollback = false;               // N9.2: the host's choice of netcode for this table
	std::string address;                 // joining: the host's address
	bool receiving = false;              // joining: the game data is coming
	// N2: this computer's connection code, as the internet sees it, and how it was found
	std::string code, code_note;
	std::string code_long;                // a backup for when the short code does not connect (with IPv6, or through a player): too long to show, only copied
	int inviting = 0;                    // host: players being let in by their code
	bool no_answer = false;              // joining: no answer for a few seconds
	std::string mods;                    // the Lua mods the host runs (roadmap 1.7), "none"
	// N2.4: this computer's connection type (open, moderate, strict), and one line per
	// other person: ping, jitter and whether the path is direct or relayed
	std::string connection;
	struct link { std::string name, status; };
	std::vector<link> links;
	// N6: what was said, the oldest first; typing: a line is being typed on a keyboard, typed: it so far
	std::vector<std::string> chat;
	bool chat_on = true, typing = false;
	std::string typed;
	int people() const { int n = 0; for (auto &p : place) n += p.on; return n; }
};

enum lobby_id { lb_start = 1, lb_delay, lb_leave, lb_invite, lb_copy, lb_rollback, lb_game, lb_vote, lb_count, lb_kick, lb_put, lb_backup, lb_say, lb_place0 = 20, lb_vote0 = 40 };

screen make_lobby(const lobby_state &st);
void update_lobby(screen &s, const lobby_state &st);

// ---------------------------------------------------------------- About and help (U3.6)
struct about_state
{
	std::string version, build, data_dir;
	bool portable = false;
	std::string latest;                  // the latest release's tag; empty: not known
	bool latest_new = false;
	// the Controls tab: what each action is on now, for one player, from the keys in the
	// settings file and from the player's controller profile
	int player = 0;
	std::string game, profile, pad;      // pad: the player's controller, empty: none connected
	struct row { std::string action, key, binding; };
	std::vector<row> controls;           // key is empty for actions the keyboard does not have
};

enum about_id { ab_player = 1 };

screen make_about(const about_state &st);
void update_about(screen &s, const about_state &st);

// ---------------------------------------------------------------- News
struct news_state
{
	bool on = true, ok = false, is_new = false;
	std::string name, date, version, page;
	std::vector<std::string> lines;      // the release notes as plain lines; a line all in capitals is a heading
};

screen make_news(const news_state &st);

// ---------------------------------------------------------------- Replays (N5.4)
struct replays_state
{
	struct row
	{
		std::string game, when, length, version, players;
		std::string when_short;              // for the list: no year
		struct mod { std::string name, state; std::vector<std::string> options; };   // state: "" as here, or what is wrong
		std::vector<mod> mods;               // the Lua mods it was recorded with, and plays with
		struct view { std::string file, name; bool on = false; };
		std::vector<view> views;             // mods that only show something, to add to it
		bool imported = false;
		std::string why;                     // when it cannot be watched here: what is missing
	};
	std::vector<row> rows;
};

enum replays_id { rp_item0 = 1, rp_import = 900, rp_watch, rp_export, rp_delete, rp_view0 = 920 };

screen make_replays(const replays_state &st);
int replays_index(const screen &s, int last);              // the replay the page is about
void update_replays(screen &s, const replays_state &st, int sel);

// The menu over a replay being watched
// The players' names over the game, online and in replays of it. top: one line in the middle,
// "A & B VS C & D", under the score; seats: each under that player's own plate
enum class names_at { off, top, seats };
const std::vector<std::string> &names_choices();
struct name_tag { int seat = 0; std::string name; bool me = false; };   // seat: 0 to 3 as the game shows them, 0 and 1 the left team
// a name too long for its place scrolls; now_ms moves it
void draw_names(canvas &cv, const std::vector<name_tag> &who, names_at where, const theme &t, unsigned now_ms);

struct watch_state
{
	std::string game;
	int names = 2;                       // a names_at; -1: the replay has none
	int pos = 0, length = 0;             // seconds
	int speed = 2;                       // index into watch_speeds()
	float volume = 0.8f;
	bool inputs = true;
	int style = 0;                       // a button_style
	std::vector<replays_state::row::view> views;               // mods that can be shown over it
};

enum watch_id { wt_resume = 1, wt_pos, wt_speed, wt_restart, wt_take_over, wt_export, wt_volume, wt_inputs, wt_style, wt_shot, wt_quit, wt_names, wt_photo, wt_view0 = 50 };

const std::vector<std::string> &watch_speeds();
std::string clock_text(int seconds);                       // 1:05, 1:02:05
screen make_watch(const watch_state &st);
void update_watch(screen &s, const watch_state &st);

// Taking over a replay: which player, for how long, and the count before it starts. The same
// screen asks before (setup), is the menu while playing on (paused) and comes up when the
// time is over (over).
struct takeover_state
{
	enum when_t { setup, paused, over } when = setup;
	std::string game;
	int player = 0;                      // 0-3
	unsigned people = 0;                 // a bit a player: who was played by a person
	int limit = 1, count = 1;            // index into takeover_limits() and takeover_counts()
	int left = 0;                        // seconds left (paused)
};
enum takeover_id { to_start = 1, to_resume, to_retry, to_back, to_keep, to_player, to_limit, to_count, to_quit };
const std::vector<int> &takeover_limits();                 // seconds; 0: no limit
const std::vector<int> &takeover_counts();                 // seconds; 0: at once
screen make_takeover(const takeover_state &st);

// How Shoot, Pass and Turbo are drawn for a player: S P T, or the buttons of a controller. Which
// button each one is on comes from the player's control profile, by SDL's names for them ("a",
// "leftshoulder", "+righttrigger"); one that has no picture is drawn as its letter.
enum class button_style { letters, xbox, playstation };
constexpr int kButtonStyles = 3;
struct pad_names { std::string of[3] = { "a", "b", "x" }; };

// The bar along the bottom of the picture while watching: the timeline, and every control
// with the button that does it, drawn as it looks on the device used last. All of it can be
// clicked or tapped.
struct watch_bar
{
	double at = 0, to = 0;               // 0..1: where it is, and where it is going
	int pos = 0, length = 0;             // seconds
	std::string state;                   // at the right: x1, PAUSED, END
	bool paused = false;
	bool controls = true;                // false: only the timeline
	bool inputs = true;                  // the players' inputs are shown (its switch is lit)
	button_style style = button_style::letters;                // how they are drawn (its switch shows it)
	pad_names names;
};
enum watch_bar_id { wb_none, wb_line, wb_toggle, wb_back, wb_forward, wb_step_back, wb_step_forward, wb_slower, wb_faster, wb_take_over, wb_menu, wb_hide, wb_inputs, wb_style };
struct bar_spot { rectf r; int id; };                      // in pixels of the canvas it was drawn on
std::vector<bar_spot> draw_watch_bar(canvas &cv, const watch_bar &b, device d);
int watch_bar_gap(device d, int width, bool paused);       // pixels between two controls
int watch_bar_h(bool controls);                            // rows it takes from the bottom

// The bar of photo mode (W7.2), at the bottom of the window: what it shows is drawn on a clear
// canvas, and a press on a spot does what is there.
struct photo_bar
{
	std::string moment;                  // "This moment", "+12 frames", or a replay's time
	std::string look;                    // the look's name
	double at = -1, now = 1;             // the timeline, 0 to 1: this picture, and where the game was paused; below 0: none
};
enum photo_bar_id { pb_none, pb_zoom_out, pb_zoom_in, pb_step_back, pb_step_forward, pb_score, pb_look, pb_save, pb_reset, pb_hide, pb_back, pb_line };
constexpr int kPhotoBarH = 38;
std::vector<bar_spot> draw_photo_bar(canvas &cv, const photo_bar &b, device d);
int photo_bar_gap(device d, int width);                    // pixels between two controls

// What the players press, down the sides of the picture: the newest at the top, each row with
// how many frames it was held. A player is on the side his team is on; two on one side share it.
struct input_row { int frames = 0, x = 0, y = 0; bool shoot = false, pass = false, turbo = false; };
struct input_list { std::string name; bool right = false; std::vector<input_row> rows; pad_names names; };
constexpr int kInputRows = 13;                             // the most that fit
void draw_inputs(canvas &cv, const std::vector<input_list> &players, button_style style = button_style::letters);

// ---------------------------------------------------------------- pause menu (U5)
// Over the running game. Offline the game is paused while it is open; online it keeps
// running for everybody, and what would change the game is greyed.
struct pause_state
{
	std::string game;
	bool online = false;
	float volume = 0.8f;
	bool test = false;                   // the cabinet's TEST switch
	int coins[4] = { 0, 0, 0, 0 };       // coins waiting to go in when the game resumes
	int service = 0;
	// online: who is at the table (places 1..4 are the seats). can_kick: this is the host;
	// watching: an open seat can be taken
	struct person { int place = 0; std::string name, status; bool me = false; };
	std::vector<person> people;
	bool can_kick = false, watching = false;
	int zoom = -1;                       // how much of the court is seen, 0 to 100; -1: this game cannot
	int names = 2;                       // a names_at
	bool chat = true;                    // online chat is on (N6)
	int open_seats = 0;                  // a bit each
	// save states (roadmap N1.4): shown only when they are on in the settings and the game
	// is offline; slots[n] says what is in slot n ("" when it is empty)
	bool states = false;
	int slot = 0;
	std::string slots[3];
};

enum pause_id { ps_resume = 1, ps_volume, ps_shot, ps_video, ps_controls, ps_mods, ps_help, ps_quit, ps_coin0 = 20, ps_service = 30, ps_test, ps_reset,
                ps_slot = 40, ps_state_save, ps_state_load, ps_lobby = 50, ps_leave, ps_names, ps_photo, ps_say, ps_zoom, ps_seat0 = 60, ps_person0 = 70 };

screen make_pause(const pause_state &st);
void update_pause(screen &s, const pause_state &st);

} // namespace ui
