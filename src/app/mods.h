// mods.h - Lua mod support. Scripts live in <app>/mods/*.lua; each one can be turned on
// for all games or for a chosen set of games, and may expose options for the mod menu.
// Settings are kept in <app>/mods.ini.
//
// A script declares itself with a global table and two optional hooks:
//
//   mod = {
//     name = "Quarter length", description = "...",
//     games = { "nbajamte", "nbajamse" },       -- optional: games the mod supports
//     options = { { id = "minutes", label = "Minutes per quarter",
//                   values = { 1, 2, 3, 4, 5 }, default = 3, format = "%d min" } },
//   }
// Option types (roadmap 1.3): type = "list" (the default: values/labels), "toggle" (on/off),
// "range" (min, max, step) and "players" (a tick per player 1 to 4, a bit mask). group = "..."
// puts a heading above the option; conflicts = { ids } greys it out while one of those options
// is away from its default, and then the script reads its default.
//   function on_load() ... end     -- game loaded, before the first reset (patch ROM here)
//   function on_frame(n) ... end   -- after every emulated frame
//   function on_option(id, v) ... end  -- a live = true option was changed during the game
//
// The `nba` table gives scripts access to the running game (see mods.cpp / mods/README.txt).
//
// Shared code (roadmap 1.1): nba.include("lib/name.lua") runs a file from mods/lib/ once per
// script and returns what it returns. Files in lib/ are not mods themselves.
// Symbols (roadmap 1.2): nba.sym("name") is the bit address of a name of the game's source
// for the running revision, from mods/sym/<game>_<program CRC-32>.lua, or nil.
// Saving (roadmap Phase 6, stats_export.lua): nba.save("name.csv", text) writes a file into
// <app>/stats/ and nothing else: a plain name (letters, digits, _ - .) ending .csv, .json,
// .jsonl or .txt, no folders, at most 1 MB, at most 16 saves per script in 600 frames. Scripts cannot
// read files back. { append = true, header = h } adds to the end instead (h first when it
// creates the file), up to 64 MB a file. nba.date() is the local date and time (nil online).
#pragma once
#include "panel.h"
#include "lua_arena.h"
#include "machine.h"
#include "rom_art.h"
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

struct lua_State;

struct mod_option
{
	enum kind { list, toggle, range, players };
	kind type = list;
	std::string id, label, format, group;
	std::vector<std::string> conflicts;  // option ids that grey this one out when set
	bool live = false;                   // live = true: changed during a game through on_option (roadmap 1.4)
	std::vector<double> values;
	std::vector<std::string> labels;     // optional text for each value
	int def = 0;                         // index into values
	std::string value_text(int i) const;
};

// Drawing on the frontend overlay (roadmap 1.6), in game-screen pixels. The list is emptied
// before each on_frame, so a script draws again every frame; the game's frame buffer is never
// touched. Drawn by draw_mod_overlay (mod_draw.h).
struct mod_draw
{
	enum kind { text, rect, fill, line, image } type = text;
	int x = 0, y = 0, x2 = 0, y2 = 0, scale = 1;   // rect/fill: x2, y2 are the width and height
	u32 color = 0xffffffff;                        // 0xAARRGGBB
	std::string s;
	// a drawing on something in the arena (the depth arguments): how many pixels each end moves when
	// the camera moves one. The wide view's camera is not always the game's (draw_mod_overlay)
	float depth = 0, depth2 = 0;
	std::shared_ptr<const rom_art::picture> pic;   // image: the picture, at the size it is drawn
	int age = 0;                                   // nba.picture: only on a picture this many frames old; 0 = any
};

struct mod_script
{
	std::string file;                    // file name inside mods/ (the settings key)
	std::string path;
	std::string name, description, error;
	std::vector<std::string> supported;  // empty = any game
	std::vector<mod_option> options;
	// found when the script is scanned (the 0.3 netplay guard used them; 1.7 replaced it)
	bool has_frame = false;              // defines on_frame
	bool writes_ram = false;             // mentions nba.write8 / write16 / write32
	bool only_shows = false;             // draws over the game, and mentions nothing a view may not use (set_view)
	// user settings
	bool enabled = false;
	bool all_games = true;
	std::vector<std::string> games;      // used when !all_games
	std::map<std::string, int> opt;      // option id -> index into values

	bool supports(const std::string &game) const;
	bool applies_to(const std::string &game) const;
	bool game_checked(const std::string &game) const;
	void set_game(const std::string &game, bool on);
	int option_index(const mod_option &o) const;    // the stored choice
	bool option_greyed(const mod_option &o) const;  // a conflicting option is away from its default
	int option_used(const mod_option &o) const;     // what the script reads: the default while greyed
	const mod_option *find_option(const std::string &id) const;
};

// Replays (replay.h): what a script gets from outside the game (nba.date, nba.load, whether an
// nba.save worked). Recorded in the order the scripts asked; played back, they get the same
// answers again and nothing is written.
struct mod_answer { bool ok = false; std::string text; };
struct mod_outside
{
	enum { off, record, play } mode = off;
	std::vector<mod_answer> list;
	size_t at = 0;                           // the next one, when played back
};

// where a script's messages and errors also go (the program's log file); null: only stderr
inline void (*g_mod_log)(const char *line) = nullptr;

class mod_manager
{
public:
	void scan(const std::string &mods_dir, const std::string &ini_path);
	// the symbols of the running game (roadmap 1.2): loaded when a script first asks
	const std::map<std::string, u32> &symbols();
	std::string symbols_file() const;                            // the file they come from, for this game and revision
	static bool lib_path_ok(const std::string &rel);             // "lib/name.lua", nothing that leaves mods/lib/
	void save() const;
	std::vector<mod_script> &mods() { return m_mods; }

	// game session
	void start(const std::string &game_id, arcade_machine &m);  // runs on_load for every applicable mod
	void frame();                                                // runs on_frame
	// Changing options during a game (roadmap 1.4). Take used_values() before a change and
	// pass it to options_changed() after: on_option(id, value) runs for every live option
	// whose value as the script reads it has changed (a conflict can change another one).
	// Other options, and turning mods on or off, apply next game.
	static std::map<std::string, int> used_values(const mod_script &m);
	void options_changed(mod_script &m, const std::map<std::string, int> &before);
	bool is_running(const mod_script &m) const;
	// Input and drawing (roadmap 1.6). nba.press queues buttons; apply_presses ORs them into
	// the inputs of the next frame (before set_inputs) and counts them down. Online, pass
	// local_slot: only presses for that player are applied, into in.p[0], the local player's
	// input that the game sends to the others.
	void apply_presses(cabinet_inputs &in, int local_slot = -1);
	// After apply_presses and, online, after the players' inputs are merged (the same on every
	// computer), just before set_inputs: keeps each player's buttons for nba.input and clears
	// those of a player a script holds with nba.hold (roadmap 6.F2), so the game does not see them.
	// A controller the computer plays (cabinet_inputs::player::cpu) is handed over here too.
	void take_inputs(cabinet_inputs &in);
	// can the computer take over a seat in this game? (the game's symbol file says where)
	u32 net_fingerprint(u32 roms) { return can_hand_over() ? roms : ~roms; }   // the players of an online game must agree on that too
	bool can_hand_over() { return symbols().count("PSTATUS") && symbols().count("GAMSTATE"); }
	const std::vector<mod_draw> &draws() const { return m_draw; }
	u32 frame_count() const { return m_frame; }                  // on_frame rounds since the start (or the loaded state)
	// nba.panel(label, value [, color]): a row on the Info page of the second-screen panel
	// (docs/DUALSCREEN.md, D5), cleared before each frame as the drawings are
	struct panel_row { std::string label, value; u32 color = 0xffffffff; };
	const std::vector<panel_row> &panel_rows() const { return m_panel; }
	// nba.panel_box{...}: the Info page as the game's stats screen (panel.h), cleared each frame
	const panel_box &panel_box_now() const { return m_box; }
	void stop();

	// Save states (roadmap N1.2): the running scripts' data (see lua_state.ipp) and the
	// manager's own (frame count, queued presses, held players). load_state() first checks
	// that the same scripts run and that each one's state can be matched, changing nothing;
	// then it calls `between` (the machine's own load) and, only if that returns true, writes
	// the scripts' state. On false nothing has changed, and err says why.
	bool save_state(std::vector<u8> &out, std::string &err) const;
	bool load_state(const std::vector<u8> &in, std::string &err, const std::function<bool()> &between = {});
	// Rollback (roadmap N9.2, rollback_machine.h). set_rollback(true) before start(): the scripts
	// then keep their memory where rb_save() can copy it every frame, whatever they hold.
	// rb_load() puts it back within the same game, and a script stopped by an error in a frame
	// that is run again runs again. nba.save and messages wait until rb_confirm(n) says that the
	// first n frames are final; what was only guessed is dropped by rb_load(), stop() or never done.
	void set_rollback(bool on) { m_rollback = on; }
	void rb_save(std::vector<u8> &out) const;
	bool rb_load(const std::vector<u8> &in);
	void rb_confirm(u32 frames);
	std::vector<std::string> take_log(bool errors_only = false);  // messages for the UI since the last call; errors_only: without what scripts log themselves
	int active_count() const { int n = 0; for (const auto &r : m_running) n += !r.dead; return n; }

	// Online games (roadmap 1.7; replaces the 0.3 guard). The host sends net_description()
	// with the game start: one line per script it runs for the game, with a hash of the
	// script and every library it names, and its option choices. A player calls net_apply()
	// before starting the game: exactly that set runs, with the host's options, or err names
	// the file that is missing or differs. Its own settings are kept aside, not saved, and
	// net_restore() puts them back after the game. set_netplay(true) gives scripts
	// nba.netplay = true.
	std::string net_description(const std::string &game_id) const;
	// For a rollback table with Lua mods: a line after the description that net_apply() skips and
	// that a version without scripts under rollback takes for a script it does not have, so its
	// player is refused with that name instead of playing on without what the others run.
	static constexpr const char *kRollbackLine = "(rollback with Lua mods: needs a newer NBA JAM Recomp)";
	static std::string rollback_description(const std::string &d) { return d.empty() ? d : d + kRollbackLine + "\t0\t\n"; }
	std::vector<std::string> active_names(const std::string &game_id) const;
	// whose: who the set comes from, in the messages ("the host", "the replay")
	bool net_apply(const std::string &game_id, const std::string &desc, std::string &err, const char *whose = "the host");
	void net_restore();
	// What a description lists, compared with the scripts here: for the list of replays
	struct recorded
	{
		enum { same, missing, differs, broken } state = same;
		std::string file, name;              // name: the file's when the script is not here
		std::vector<std::string> options;    // "label: value", those away from their default
	};
	std::vector<recorded> recorded_mods(const std::string &desc) const;
	// Views: scripts that only show something (hitboxes, on-screen numbers), added while a
	// replay is watched although it was recorded without them. A view cannot change the game or
	// take an answer meant for a recorded script: every function that could is refused, whatever
	// its text says. Views are no part of a save state; after load_state they start afresh.
	std::vector<const mod_script *> view_mods(const std::string &game_id) const;
	bool set_view(const std::string &file, bool on);             // false: there is no such view, or it failed (logged)
	bool view_on(const std::string &file) const;
	static u32 source_hash(const std::string &path, const std::string &dir);
	void set_netplay(bool on) { m_netplay = on; }
	// Replays: the seed of the scripts' math.random in an offline game (an online one has its
	// own), and the answers from outside. Both are set before start().
	void set_seed(u32 seed) { m_seed = seed; }
	mod_outside &outside() { return m_outside; }
	// where nba.save writes: <mods folder>/../stats unless set (headless tests)
	void set_save_dir(const std::string &d) { m_save_dir = d; }
	const std::string &save_dir() const { return m_save_dir; }
	static bool save_name_ok(const std::string &name);
	// nba.other_game: how the host loads another game's program and graphics ROMs (both
	// little-endian 16-bit words, as the machines take them); wolf: Wolf-unit picture
	// addresses. Without a loader nba.other_game answers false.
	using other_loader = std::function<bool(const std::string &game_id, std::vector<u8> &program, std::vector<u8> &gfx, bool &wolf, std::string &why)>;
	void set_other_roms(other_loader f) { m_other_loader = std::move(f); }
	struct other_roms { bool ok = false, wolf = false, syms_loaded = false; std::vector<u8> program, gfx; std::string why; std::map<std::string, u32> syms; };
	const std::map<std::string, u32> &other_symbols(const std::string &id);

private:
	struct running
	{
		mod_script *mod;
		lua_State *L;
		bool has_frame;
		bool dead = false;                     // rollback: stopped by an error, kept in case the frame is run again
		std::shared_ptr<lua_arena> arena;      // rollback: L's memory (freed after lua_close)
	};
	// rollback: what a script did outside the game in a frame that may still be run again
	struct effect { u32 frame; bool save, error; std::string text, name, header; bool append; const mod_script *mod; };
	std::vector<effect> m_effects;
	bool m_rollback = false;
	bool holding() const { return m_rollback && m_frame > 0; }
	bool write_save(const std::string &name, const std::string &text, bool append, const std::string &header, bool &too_big);
	void put_log(bool error, const std::string &line);
	std::vector<mod_script> m_mods;
	std::vector<running> m_running;
	struct view { running r; std::vector<mod_draw> draws; };
	std::vector<view> m_views;
	size_t m_own_draws = 0;                    // in m_draw, before those of the views
	mutable std::map<std::string, u32> m_hashes;   // recorded_mods: source_hash by file, until the next scan
	std::string m_ini, m_dir;
	std::string m_save_dir;
	void hand_over(const cabinet_inputs &in);
	std::map<std::string, u32> m_syms;
	bool m_syms_loaded = false;
	std::string m_game;
	arcade_machine *m_mach = nullptr;
	other_loader m_other_loader;
	std::map<std::string, other_roms> m_other;
	bool m_other_closed = false;               // after on_load: nba.other_game refuses
	size_t m_gfx_end = 0;                     // end of the pictures added by nba.gfx_add this session     // loaded by nba.other_game, until stop()
	u32 m_frame = 0;
	bool m_netplay = false;
	u32 m_seed = 0x4e42414a;
	mod_outside m_outside;
	std::vector<std::pair<bool, std::string>> m_log;             // error or not, the line
	struct press { int player; u32 buttons; int frames; };
	std::vector<press> m_press;
	u32 m_seen[4] = {};      // each player's buttons this frame (nba.input)
	int m_hold[4] = {};      // frames each player's buttons are still kept from the game (nba.hold)
	std::vector<mod_draw> m_draw;
	// nba.image: pictures read from the running game's ROMs, by header address and size; null = none there
	using image_key = std::tuple<u32, int, int>;
	std::map<image_key, std::shared_ptr<const rom_art::picture>> m_images;
	int m_draw_age = 0;      // nba.picture, for the drawings that follow; 0 again before each on_frame
	std::vector<panel_row> m_panel;
	panel_box m_box;
	struct saved { bool enabled, all_games; std::vector<std::string> games; std::map<std::string, int> opt; };
	std::vector<saved> m_saved;      // a player's own settings during an online game

	lua_State *new_state(mod_script *mod, bool with_game, bool as_view = false, lua_arena *arena = nullptr);
	bool open_script(mod_script &m, bool as_view, running &out);
	bool run_view(size_t i);
	bool load_meta(mod_script &m);
	void load_settings();
	void report(const mod_script &m, const std::string &s, bool error = false);
	friend struct mod_api;
};
