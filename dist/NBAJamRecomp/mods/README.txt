NBA JAM Recomp - Lua mods
=========================

Every .lua file in this folder appears in the main menu under "Lua mods".
X (Delete) turns the highlighted mod on or off. A (Enter) opens its page:
  * Apply to: All games / Selected games (then tick the games you want)
  * the mod's own options
Settings are saved in mods.ini next to the program.
The page is only in the main menu, not in the pause menu during a game: changing mods in the
middle of a game could leave it in a state the scripts do not expect.
A new version of the program updates the included scripts (and this file) in your mods
folder, but only those you have not changed: a script you edited is kept as it is. To get the
new version of one you edited, delete it and start the program again.

Included scripts
----------------
Each file's first lines say how it works and what it changes. "Not online": the script does
nothing in an online game (it says so in the log); all the others run online too.

  auto_initials.lua  T.E., SE                initials and birthday on the record screen. Not online.
  codes_jam.lua      NBA JAM 1993            the cabinet codes, as options.
  codes_mht.lua      Hangtime, Max. Hangtime the cabinet codes, as options.
  codes_te.lua       T.E., SE                the cabinet codes, as options.
  cpu_difficulty.lua T.E., SE                the computer players' skill and catch-up.
  cpu_vs_cpu.lua     all five                whole games between computer teams. Not online.
  fantasy_draft.lua  T.E., SE                pick teams, then draft players (faces, ratings), the whole league too; ladder. Not online.
  fast_boot.lua      all five                skips the power-on tests.
  alley_oop.lua      NBA JAM, T.E., SE       a pass under the basket becomes a lob, caught and dunked (Hangtime style).
  spin_move.lua      NBA JAM, T.E., SE       double-tap turbo while running: Hangtime's spin move, with its frames (needs nbahangt.zip).
  fire_rules.lua     T.E., SE                baskets needed to catch fire; always or never on fire.
  full_game.lua      all five                a started game is paid through all four quarters.
  handicap.lua       all five                a head start in points for a side.
  hitboxes.lua       T.E., SE                the game's collision boxes on the overlay.
  hitboxes_hangtime.lua Hangtime, Max. Hangtime  the same boxes for the two Hangtime games.
  hot_spots.lua      Max. Hangtime 1.03      each player's hidden hot spot on the court.
  hot_zones.lua      Max. Hangtime 1.3       adds 1.03's hot spots, with their shooting bonus.
  no_select_timer.lua all five                no countdown on team select (and initials). On by default.
  operator_settings.lua T.E., SE                the service menu adjustments, as options.
  panel_info.lua     all five                second screen: box score (not 1993), clock.
  practice.lua       all five                practice or shootaround: 1 player, one team or all, no clocks.
  quarter_length.lua all five                the length of a quarter.
  random_matchup.lua T.E., SE                random teams and player pairs. Not online.
  rules.lua          T.E., SE                shot clock, goaltending and injuries.
  show_info.lua      T.E., SE                shooting, turbo and fire on the overlay.
  sound_options.lua  T.E., SE                music during play, or the announcer, off.
  stats_export.lua   T.E., SE                the box score of each game saved to stats/.
  target_score.lua   all five                first to N points wins; a mercy rule.
  turbo_rules.lua    T.E., SE                infinite turbo, drain and refill.
  unlock_players.lua all five                hidden players by name, and expanded rosters.
Libraries in lib/ (records, codes, hidden players, the draft's player list, ...) are used by
the scripts and are not listed as mods; sym/ holds each game revision's symbol table.

Writing a mod
-------------
Lua 5.4 with the base, string, table, math and utf8 libraries (no io/os/require/load).
Declare the mod in a global table, then use the hooks:

  mod = {
    name = "My mod",
    description = "Shown in the mod menu.",
    games = { "nbajamte", "nbajamse" },   -- optional; omit = any game
    options = {
      { id = "speed", label = "Speed", values = { 1, 2, 3 },
        labels = { "Slow", "Normal", "Fast" }, default = 2 },  -- default is a value
    },
  }

  function on_load()      -- game loaded, before reset: patch the program ROM here
  end
  function on_frame(n)    -- after every emulated frame (n = frame number)
  end

Option types
------------
Each option may have a type (the default is a list of values, as above):
  { id = "ot", type = "toggle", label = "Overtime", default = true }
      on or off; nba.option gives true or false
  { id = "speed", type = "range", label = "Speed", min = 0.5, max = 2, step = 0.1, default = 1 }
      a number from min to max by step (at most 1001 values)
  { id = "fire", type = "players", label = "Always on fire", default = 5 }
      a tick per player 1 to 4; nba.option gives a bit mask: player p is ticked
      when (mask >> (p - 1)) & 1 == 1. default = 5 ticks players 1 and 3.
Every type can also have:
  group = "Rules"           a heading above the option; options of one group go together
  conflicts = { "fire" }    this option is greyed out while one of those options is set away
                            from its default, and nba.option then gives this option's default
                            (the choice is kept for when the other is set back)

Live options
------------
  { id = "fast", type = "toggle", label = "Fast mode", live = true }
  function on_option(id, value)   -- called when a live option is changed during a game
    if id == "fast" then ... end
  end
value is what nba.option(id) now gives. If a change greys out a live option (conflicts), it is
called for that option too, with its default. Options without live = true are read by the
script at the next game's start, as before.

Game ids: nbajam, nbajamte, nbajamse (T-Unit), nbahangt, nbamht (Wolf Unit).

The nba table
-------------
Addresses are TMS34010 *bit* addresses (byte address * 8), as in the game source.
The program ROM is at nba.ROM_BASE (0xFF800000); a word is 16 bits = 0x10 apart.

  nba.game                     id of the running game
  nba.option(id)               current value of one of your options
  nba.log(...)                 message on screen and on stderr
  nba.frame()                  frames since the game started
  nba.rom_size()               program ROM size in 16-bit words
  nba.rom_read16(a) / nba.rom_write16(a, v)
  nba.rom_read32(a) / nba.rom_write32(a, v)     low word first, like the CPU
  nba.rom_find({w1, w2, -1, ...} [, start [, max]])
                               list of addresses where the word pattern occurs;
                               -1 matches any word
  nba.read8/16/32(a), nba.write8/16/32(a, v)
                               (a write to NVRAM, 0x01400000-0x014FFFFF, stops the script with an
                               error: saved records, audits and adjustments are not for scripts)
                               live memory (RAM, I/O) as the main CPU sees it

Buttons and drawing
-------------------
  nba.press(player, buttons [, frames])
                               holds buttons for player 1-4 for `frames` frames (default
                               1), from the next frame on, together with the real ones.
                               buttons: a name or a table of names: up, down, left,
                               right, shoot, pass, turbo, start, coin.
  nba.input(player)            player 1-4's buttons in the frame just run, as a table
                               { up = true, shoot = false, ... } (the same names), also
                               while they are held.
  nba.hold(player [, frames])  the game does not get player 1-4's buttons (coin excepted)
                               for the next `frames` frames (default 1); nba.input still
                               does. Call it every frame to keep the game from seeing them,
                               for example while a script's own menu is open.
  nba.text(x, y, str [, color [, scale [, depth]]])
  nba.rect(x, y, w, h [, color [, filled [, depth]]])
  nba.line(x1, y1, x2, y2 [, color [, depth1 [, depth2]]])
                               draw over the game picture, in the game's own pixels
                               (0,0 is the top left of the game picture, 400 x 254 on
                               T.E., SE and Maximum Hangtime). Colors are 0xRRGGBB (opaque, white
                               by default) or 0xAARRGGBB (AA = 80 is half transparent). The
                               drawing is on the program's overlay, never in the game's
                               memory, and screenshots (F12) leave it out. Draw again in every
                               on_frame: the drawings are cleared before each one.
                               depth is for drawings on something in the arena (a player, a
                               rim): how many pixels it moves on the screen when the camera
                               moves one. In widescreen the camera stops earlier at the ends
                               of the court, and the drawing is moved by it. Without a depth
                               it stays where it is on the screen. A line has one for each
                               end (depth2 is depth1 when left out).
  nba.image(x, y, header [, w, h])
                               draws a picture of the running game's own ROMs (a face, a
                               logo, a name) with its top left corner at x, y. header is the
                               address of its image header in the program ROM, as the
                               game's tables hold it (nba.rom_read16(header) is its width,
                               the next word its height). With w and h it is drawn at that
                               size. Returns true, or false when there is no picture there.
                               See fantasy_draft.lua.
  nba.picture([age])           the picture is older than the memory on_frame reads: 2 frames,
                               or 1 in widescreen. The drawings after nba.picture(1) are
                               shown only on a picture 1 frame old, those after
                               nba.picture(2) only on one 2 frames old; nba.picture() ends
                               it. To follow fast players, draw the last frame's boxes after
                               nba.picture(1) and those of the frame before after
                               nba.picture(2), as hitboxes_hangtime.lua does.
  nba.panel(label [, value [, color]])
                               a row on the Info page of a second screen (dual-screen
                               handhelds such as the AYN Thor, or --panel-window on a
                               computer): the label on the left, the value on the right; a
                               row with no value is a heading. At most 32 rows; cleared
                               before each on_frame, like the drawings.
  nba.panel_box{ title = t, score = { a, b }, names = { 4 names }, who = { 4 },
                 rows = { { label, v1, v2, v3, v4 [, low = true] }, ... } }
                               the Info page drawn like the game's halftime stats screen: the
                               score and title across the top, players 1-2 in a blue panel and
                               3-4 in a red one, a row per stat (at most 12). In each team the
                               larger first number of a row is green, or red when low = true
                               (turnovers, injuries). Takes the place of nba.panel rows;
                               cleared before each on_frame.
Example:
  function on_frame(f)
    if f == 2000 then nba.press(1, "start", 4) end
    nba.rect(8, 8, 120, 14, 0x80000000, true)
    nba.text(12, 11, "FRAME " .. f, 0xffff00)
  end
Online, a press counts only for this computer's own player, and is sent to the others like
the pad. With Rollback on, it counts for every player, as offline: all computers press it.

Saving files
------------
  nba.save(name, text [, { append = true, header = h }])
                               writes text to stats/<name> next to the program, replacing
                               the file; with append it is added at the end, and h is
                               written first when the file is new. name is a plain file name
                               (letters, digits, _ - .) ending .csv, .json, .jsonl or .txt:
                               no folders. At most 1 MB per call, 16 calls in 600 frames, and
                               64 MB for a file that is appended to. Returns true, or nil and
                               the reason if the file could not be written. Scripts cannot
                               read files.
  nba.load(name)               the text of stats/<name> (a file nba.save wrote; the same
                               name rules, at most 1 MB), or nil and the reason; nil in an
                               online game, where files differ between computers.
  nba.date()                   the local date and time, "2026-11-20 19:40:38"; nil in an
                               online game.

Shared code
-----------
  nba.include("lib/name.lua")  runs mods/lib/name.lua (sub-folders allowed) and returns
                               what it returns, like require. A file runs once per script,
                               however often it is included. Only paths starting with lib/
                               and ending in .lua are accepted: nothing outside mods/lib/.
Files in lib/ are not listed as mods. Online, a library counts as part of every script that
includes it (see Online play).

Symbols
-------
  nba.sym("name")              the bit address of a name from the game's source, for the
                               revision that is running, or nil.
  nba.sym_name(address)        the name of a symbol at that address, or nil; where several
                               share it, one in capital letters (an image's label, such as
                               the name picture PIPPEN) is preferred.
They come from mods/sym/<game>_<crc>.lua, where <crc> is the CRC-32 of the program ROM, so
a symbol file is only used on the exact revision it was made from. For a game built from
its source the file is made by tools/map2sym.py from the assembler's .map; it holds names
and addresses only. An entry can also be { addr = a, pattern = { words }, at = b }: it is
used only when the ROM holds those words at b (the code that proves the address).
Shipped now: T.E. 4.0 (4144 names), T.E. Special Edition 5.02 (4176) and Maximum
Hangtime 1.3 (8089), the three games built from source. Example:
  local scores = nba.sym("scores")      -- 0x010EAFD0 on T.E. 4.0, nil on a revision without a file
  if scores then nba.log(nba.read16(scores)) end

Another game's ROMs and new pictures
------------------------------------
A script can read the ROMs of another of the five games, when they are in the roms folder too,
and add pictures to the running game's graphics in memory (spin_move.lua takes Hangtime's spin
frames this way). Nothing is written to any file.
  nba.other_game(id)           loads that game's program and graphics ROMs, in on_load only
                               (they are freed after it): true, or false and the reason
  nba.other_read16(id, a) / nba.other_read32(id, a)
                               a word or long of its program ROM (bit address, as nba.rom_read16)
  nba.other_sym(id, name)      a symbol of that game (its own mods/sym file), or nil
  nba.other_image(id, header)  an uncompressed picture of that game, from its image header:
                               width, height and a string of one byte a pixel (its colour index);
                               nil and the reason for a compressed one
  nba.gfx_rom_size()           bytes of the running game's graphics ROMs
  nba.gfx_end()                where a new picture can go: after the ROMs and what mods added
  nba.gfx_capacity()           how far pictures can be added (32 MB on the T-unit games)
  nba.gfx_add(offset, data)    writes the bytes at that offset (only past the ROMs) and returns
                               the address an image header's ISAG field gives the picture
                               (on the T-unit games, the hardware's -0x2000000 bits included)
The new pictures last until the game is left; a script adds them again in on_load. Not on
the Dreamcast build, whose graphics memory is the ROMs' size.

Game events
-----------
lib/jam.lua watches the game's own state and calls functions of your script:
  local jam = nba.include("lib/jam.lua")
  function on_frame() jam.update() end          -- needed: the events are checked here
  function on_matchup() end                     -- the matchup screen before a game
  function on_game_start() end                  -- the tip-off (the clock starts)
  function on_quarter(n) end                    -- the clock starts in quarter n (5+: overtime)
  function on_game_end() end                    -- the final buzzer, or the game is over
Each is called once per game, in that order; define only the ones you need. Demo games in
attract mode give none. jam.quarter() is the current quarter (0 before tip-off) and
jam.scores() the two teams' points. jam.available is false, and nothing is called, on a game
without a symbol file (see Symbols): today T.E. 4.0, T.E. Special Edition 5.02, Maximum
Hangtime 1.3 and 1.03, NBA Hangtime L1.3 and L1.1, and NBA JAM 1993 rev 3.01 have events.
The library only reads RAM.

Cabinet codes
-------------
lib/codes_<game>.lua lists each game's cabinet codes (what each sets, how it is entered, when
the game clears it); lib/codes.lua turns them into switches:
  local codes = nba.include("lib/codes.lua")
  local T = codes.table("nbajamte")                   -- lib/codes_nbajamte.lua
  mod = { name = "...", options = codes.options(T, { "tournament", "big_head" }) }
  local drive
  function on_load() drive = codes.driver(codes.table(nba.game)) end
  function on_frame() drive.update() end
codes.options makes a toggle of a code the game keeps as one flag (or for both teams) and a
players option (a tick per player) of one it keeps per player or counts in a player's taps.
"secret_players" in the list gives four list options, secret_p1 to secret_p4: none or a secret
player, by name. codes.options(T, ids, extra) also takes more conflicts, { id = { ids } }: a
switch is greyed while one of those is on. The driver writes each switched-on code's value on
every frame of its window, so the game finds it whenever it looks, and nothing outside it: from
the start of the matchup screen until a second after tip-off for most codes, team select for
the expanded roster, the halftime team select for the team switch. A switch that is off is
never written: with all of them off the game runs exactly as without the mod. For four
seconds from tip-off the driver shows "CODES ACTIVE:" and the codes that are on, at the top
of the picture (codes.SHOW frames; 0 hides it). codes_te.lua is the example.

Each instruction of the original source assembles to fixed words (e.g. "movi X,a0" is
09E0 followed by X, low word first), so a mod can find the code it wants by pattern
and works on every revision that shares that code. See quarter_length.lua and
no_select_timer.lua.

Online games: the program ROM is part of the netplay fingerprint, so all players need
the same mods turned on with the same options.

Online play
-----------
In an online game the host's Lua mods run on every computer, with the host's options: the
host sends the list with the game start, and each player runs exactly that set for the game
(their own settings come back afterwards; nothing is saved). The lobby shows the host's mods.
Every player needs the same files: each script, and every library it names, is compared by
a hash (line ends do not matter). When a file is missing or differs, that player does not
start, and the message names the file. Mods may write RAM and use on_frame online.
With Rollback on, a frame can run more than once (the others' buttons were guessed wrong).
The program puts back everything a script holds before that, and files and messages wait
until the frame is final, so a script needs nothing special for it.
  nba.netplay                  true in an online game: a script that should not run online
                               can check it in on_load and do nothing.
