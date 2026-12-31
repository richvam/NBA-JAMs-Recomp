# NBA JAM Recomp roadmap

This file is the working plan for the project. Part 1 (widescreen and display), Part 2
(interface overhaul), Part 3 (Lua scripts), Part 4 (online) and Part 5 (releases and
platforms) are specified below.

**Order of work:**

1. Phase 0 (in Part 3): merge the two open pull requests. Everything touches
   `src/app/main.cpp`, so this goes first. **0.1 is done:** both are on `main`.
2. R1 and R2 (Part 5): automated builds, release pages and patch notes. They depend on
   nothing else, and every later milestone ships through them.
3. W1 (Part 1): scaling and border fixes. Small; can be released on its own.
4. Part 2, phases U1 to U7: the interface overhaul.
5. W2 to W6 (Part 1): true widescreen and ultrawide.
6. Part 3 from Phase 1 on: Lua scripts.
7. Part 4, phases N1 to N9: online rooms, spectating, queues and chat.
8. Part 5, phases R3 to R8: installers, macOS, Android and the first full release.

Two notes on doing R1 and R2 this early:

* The CI job in 0.2 and the pull request builds in R1.1 are the same workflow; build
  them together.
* R2.3 (news in the app) draws on the home screen, which Part 2 rebuilds. Do the feed
  reader and the setting in step 2 and put the notice on the current menu; U3 carries it
  over to the new one.

The interface comes before the Lua work so that the mod, controller and pause menus are
built once, in the new style. Each task names the model that should do it:

| Model | Use it for |
|---|---|
| **Opus** | Engine and netplay C++ changes, API design, reading the game sources, reverse engineering the ROM-only games, anything where a wrong address or a desync is possible |
| **Sonnet** | Writing scripts on a pattern Opus has already proven, headless tests, menu work, porting a finished script to the next game |
| **Haiku** | Mechanical work: tables, Spanish/English strings, README and `mods/README.txt` updates, regenerating symbol files, release notes |
| **Advisor** | Review at the end of every phase (the "Gate" line) before the next phase starts |

A task is done only when its check passes. If a check cannot be run (for example the ROM
is not available in the session), say so in the pull request instead of marking it done.

## Rules for every task

1. **No game data in the repository.** Addresses, symbol names and short opcode patterns
   are fine. ROM bytes, art, sound and text copied from the games are not.
2. **Scripts never change files on disk.** They patch the loaded copy of the program ROM
   or write live memory. The byte-identical builds stay byte-identical.
3. **Addresses are found, not hard-coded, where possible.** Use the symbol file for the
   revision, or an opcode pattern as `quarter_length.lua` does. A script that cannot find
   what it needs logs that and changes nothing.
4. **English only, for now.** The Spanish interface, `README.es.md` and `LEEME.txt` were
   removed at the owner's request; every user-visible string is written in English. Tasks
   below that say "Spanish/English" or "both languages" mean English only until a second
   language is brought back, at which point strings go through one table again (U1.5).
5. **Each script declares the games it supports**, and is tested on every one it declares.
6. **Tournament mode wins.** When a game's own tournament mode is on, scripts that grant
   power-ups or secret characters stay off, as the original does.
7. One pull request per task or small group of tasks, as a draft, with the test output.

## Where things stand

* Pull request
  [richvam/NBA-JAMs-Recomp#2](https://github.com/richvam/NBA-JAMs-Recomp/pull/2) is
  merged: `main` has Lua 5.4.6, the `nba` API, the **Lua mods** menu, `mods.ini`,
  `tools/headless/modtest`, and two scripts: `quarter_length.lua` and `no_select_timer.lua`.
* Pull request [richvam/NBA-JAMs-Recomp#1](https://github.com/richvam/NBA-JAMs-Recomp/pull/1)
  (controller remapping) is merged on top of it. The main menu now lists Lua mods,
  language, controls and about.
* Limits of the engine from pull request 2 that Part 3 has to remove:
  * Options are value lists only. There is no plain on/off switch, no per-player choice,
    no grouping, and no way to change anything while a game is running.
  * Scripts cannot share code (no `require`), so every script would repeat the same
    address lookups and game-state checks.
  * No named symbols. Scripts find addresses by opcode pattern only.
  * The netplay fingerprint covers the program ROM only. Two players with different
    scripts that write RAM pass the lobby check and desync later.
  * No input injection, no on-screen drawing, no events (game start, quarter, game end).
* Display, checked in `src/app/gl_present.cpp` and `src/app/main.cpp` and against a 16:9
  screenshot of Maximum Hangtime:
  * Every game renders 400 x 254 pixels, meant for a 4:3 tube. The 16:9 and 16:10 modes
    (F7) only stretch that picture sideways. Nothing extra is shown, and everything is a
    third too wide at 16:9.
  * With integer scaling on (the default), the height is the largest whole multiple of
    254 that fits: 1016 of 1080 lines, 2032 of 2160. The width follows from it, so the
    picture has a black border on all four sides even in a "widescreen" mode.
  * There are four fixed choices (4:3, 16:9, 16:10, fill). Nothing matches an ultrawide
    monitor except "fill", which stretches further still.
  * The game draws into video memory 512 pixels wide, of which 400 are shown. A true 16:9
    view at this pixel shape needs about 533 columns and 21:9 about 700, so real
    widescreen cannot be had by showing more of the existing memory.

---

# Part 1: Widescreen and display

Goal: every game fills 16:9, 16:10, 21:9 and 32:9 screens up to 4K correctly. "Correctly"
means two separate things, and the roadmap treats them separately:

* **Presentation:** whatever picture the game produces is scaled without distortion and
  without needless borders, at any window size.
* **True widescreen:** during play the game shows *more court* to the left and right
  instead of a stretched picture, with round players and a round ball.

## Phase W1: presentation fixes

No game changes. All in `src/app/`.

| ID | Model | Task | Check |
|---|---|---|---|
| W1.1 | Opus | Replace the four aspect choices with: **Original 4:3**, **Widescreen** (true widescreen where the game supports it, otherwise 4:3 centred; see W3), **Stretch** (today's behaviour, named honestly). The target shape comes from the window, not a fixed list, so any monitor works. Old `aspect=` values in the `.ini` map to the nearest new one. | Unit test of `output_rect` over the resolution list below |
| W1.2 | Opus | Scaling modes: **Integer** (as now), **Fit** (fills the height exactly; whole-number prescale followed by a linear step so pixels stay crisp at 4.25x or 8.5x), **Smooth**. Default becomes Fit. Integer never picks a size that leaves more than a set share of the screen empty without saying so. | Screenshots at 1080p and 4K: no top or bottom border in Fit; pixel columns even |
| W1.3 | Sonnet | Shaders at high resolution: scanlines, CRT mask and curvature are computed from the output size, so they look the same at 1080p, 1440p and 4K, and still line up when the picture is wider than 4:3. | Screenshot set per shader at three sizes |
| W1.4 | Sonnet | Fullscreen: borderless at the desktop resolution, correct on high-DPI displays (drawable size, not window size), multi-monitor aware. Overlay text and menus scale with the output instead of staying tiny at 4K. | Run under Xvfb at each size; menu text height is a fixed share of the screen |
| W1.5 | Sonnet | Side-fill choice for anything shown 4:3 on a wider screen: black, dimmed blur of the picture, or a user-supplied bezel image. | Screenshot of each |
| W1.6 | Sonnet | `tools/headless/viewtest`: renders one frame through the presenter at a given window size and writes a PNG, so every later check is one command. Resolution list used by all Part 1 checks: 1024x768, 1280x720, 1280x800, 1920x1080, 1920x1200, 2560x1080, 2560x1440, 2560x1600, 3440x1440, 3840x1600, 3840x2160, 5120x1440. | Runs in CI on a synthetic test pattern (no ROM) |
| W1.7 | Sonnet | **Overlays and borders** (added at the owner's request): PNGs in `overlays/` in the data folder are shown around the 4:3 picture as RetroArch does, over the game where they have a transparent opening, scaled to the screen height and centred. RetroArch border overlays (`.cfg` + `.png`) are read for their image. F8 goes through black, blur and each overlay. | `viewtest --fills` and `--rects` |

**Status:** W1.1, W1.2 and W1.6 are done. `src/app/view.cpp` places the picture from the window shape (Original 4:3, Widescreen, Stretch; Integer, Fit, Smooth; Fit is the default), and `tools/headless/viewtest` checks it: `--rects` over the resolution list without a display, and real frames of a test pattern through the presenter under Xvfb, both in CI with the PNGs as an artifact. The frames were drawn off-screen with software OpenGL; no real 1080p or 4K monitor was used. After the owner pointed out that "Widescreen" showed a 4:3 picture, F7 no longer offers it: the shape exists in `view.cpp` and is tested, but the app only cycles Original 4:3 and Stretch until a game really draws a wider picture (W3 switches it on per game). W1.3 is done: the CRT mask stripe follows the output height and starts at the picture's left edge; `viewtest --shaders` measures the mask period at 1080p, 1440p, 4K and 3440x1440 (3, 3, 6 and 3 pixels). W1.5 is done: F8 chooses black, the blurred and dimmed picture, or the user's `bezel.png` (read by a small PNG reader), checked by `viewtest --fills`. W1.4 is partly done: Windows per-monitor DPI awareness, a window sized from the screen, and fullscreen at the desktop resolution were added or confirmed, and menu and overlay text scale with the picture by construction (they are drawn into the 400-line picture). W1.7 is done: `src/app/overlay.cpp` lists the folder and reads RetroArch `.cfg` files, the presenter draws the image with its transparency, two original borders ship in `dist/NBAJamRecomp/overlays`; checked on rendered frames at 1920x1080, 2560x1080 and 5120x1440 and in a game on Windows. No overlay pack made for RetroArch by someone else was tried. The owner has asked for true widescreen (W2 to W5) to be looked into later, after the interface work, as the order of work already has it. Not checked for W1.4: a display at 150% or 200% scaling, and a second monitor; this machine has one 2560x1440 screen at 100%.

**Gate:** advisor compares screenshots at 1080p, 4K and 3440x1440 in all three modes. W1
can be released here.

**Gate passed (2026-11-23):** the owner checked the W1 screenshots and found them good.

## Phase W2: how the games draw (research)

Opus. No code ships from this phase; the output is a design note in the pull request.

| ID | Task |
|---|---|
| W2.1 | Trace the T.E. display path from the sources: the screen constants in `DISP.EQU` (`SCRNST`, `SCRNEND`, `SCRNMID`, the 56-pixel left pad), the blitter clip window, the object list's off-screen culling, the court scroll limits (`WRLDMID`, the player and scroll minimum and maximum in `PLYR.ASM`), and the background block drawing in `BAKGND.ASM`. List every place that assumes 400 columns. |
| W2.2 | Sort those places into **view only** (changing them shows more but the game plays the same) and **affects play** (for example anything the CPU players or the off-screen arrows decide from screen position). The aim is a widescreen that is view only, so a widescreen player and a 4:3 player can share a netplay game. If that proves impossible, say where and why. |
| W2.3 | Measure how much court art exists beyond the 4:3 view at each scroll position, per game. That sets the widest true view (it may be narrower than 32:9) and what happens at the ends of the court. |
| W2.4 | Classify every screen of each game: gameplay, or fixed screen (attract, team select, versus, halftime, stats such as "Best overall player", initials, test menu). Fixed screens are drawn for 400 columns and stay 4:3. |
| W2.5 | Repeat W2.1 to W2.4 for Hangtime and Maximum Hangtime from the sources, and note the Wolf Unit differences. NBA JAM 1993 by pattern match against T.E. and disassembly. |
| W2.6 | Choose the engine approach and justify it: a wider host-side video memory (the emulated pitch grows past 512 and the patched game addresses it), or keeping the game at 400 and capturing its draw list to re-render wider in the frontend. State the cost of each in game patches and in risk. |

**Gate:** advisor approves the design note before W3 starts. This is the decision the
rest of Part 1 rests on.

**Status:** W2.1 to W2.6 are written in `docs/WIDESCREEN.md`, waiting for the owner's approval
(the gate). The camera (`WORLDTLX`) is game logic: collisions are checked only from it to +400
(`COLL2.ASM`), so a widescreen must keep it and only draw wider. The arena backdrop spans
mid-court -512 to +675 (measured in a CPU game), exactly enough for a 4:3 view at the game's
furthest camera (+-310), so a wide view needs its own render centre that stops short of the
ends: 16:9 to -246..+409, 21:9 to -162..+325, 32:9 nearly fixed; the art allows 1187 columns
at most. The court floor `COURT` is a 1277 x 138 trapezoid (899 to 1277 pixels wide), the same
in NBA JAM 1993 at 6 bits per pixel. `dtype` tells gameplay (3D) from fixed screens (2D, kept
4:3). Recommended engine approach: the program draws the wide picture from the game's own
object lists, read-only, with the existing blitter code, instead of patching the games, so a
widescreen and a 4:3 player stay in sync. Not measured yet: the Hangtime backdrop and floor
(W4.2) and the NBA JAM 1993 backdrop (W4.4).

## Phase W3: true widescreen on T.E. 4.0

| ID | Model | Task | Check |
|---|---|---|---|
| W3.1 | Opus | Engine: variable visible width in `src/board/midway_video.cpp` and `tunit.cpp` per the W2.6 choice, off by default. With it off, output is bit-for-bit what it is today. | Frame hashes of a 4:3 headless run unchanged |
| W3.2 | Opus | The wide gameplay picture for T.E. 4.0, drawn by the program from the game's lists (the W2.6 choice; no game patches): floor, background, culling, the wide camera's limits. The view width is a parameter, not a fixed 16:9. | Headless tip-off at 533 columns: court drawn edge to edge, no garbage columns, players round |
| W3.3 | Opus | Screen switching: gameplay uses the wide view; fixed screens return to 400 columns centred with the W1.5 side fill. No flicker or one-frame stretch on the change. | Scripted run through attract, team select, game, halftime, stats |
| W3.4 | Sonnet | HUD: score, clock, turbo bars, player arrows and messages keep their place relative to the screen edges or centre as designed in W2. | Screenshot at 16:9 and 21:9 |
| W3.5 | Opus | Netplay: if W2.2 held, prove a 4:3 peer and a 16:9 peer stay in sync and keep widescreen out of the fingerprint. If not, add the view width to the fingerprint and the lobby. | `nettest`, 10 000 frames, equal hashes |

**Gate:** advisor plays a full game at 16:9 and 21:9.

**Gate passed (2026-11-23):** the owner verified the W3 gate.

**Status:** W3.1 is done, as the engine side of the W2.6 choice (the program draws the wide
picture itself; the game is not patched). The blitter's command decode is split out of
`dma_w` (`midway_video.cpp`), so `blit_to()` draws any command into a picture of the caller's,
up to 1024 pixels wide (every x the blitter can address has its own column), with the board's
own drawing code and without touching video RAM, interrupts or timing. The CPU can watch one
address (`emu.h`: the call runs just before that instruction, to read the game's lists when
`DISPLAY` starts); with no watch set it runs its usual loop. `arcade_machine` gets `watch_pc`,
`observe_dma`, `wide_blit` and `pens`. Off by default: nothing calls them yet. Checks:
`widetest` (needs the ROMs) plays 3000 frames of each game in two machines, one with every
hook on, and finds every frame hash equal, the watch run (about 2300 times, 300 000 objects
read, on the four games with a `DISPLAY` symbol) and every one of 290 000 to 430 000 blitter
commands drawn the same in a 512- and a 1024-wide picture; `nettest` gives the same state hash
as before (900 `bb96002f`) and `statetest` passes on all five games.

W3.2 is done for the drawing; the program does not show the picture yet (W3.3). `src/board/wide_view.cpp`
draws the wide gameplay picture of Tournament Edition 4.0 at any width from 400 to 1000 columns,
read-only, when the game's `DISPLAY` starts and from the blitter commands it issues:
* each floor line is drawn again as wide as the view from the same line of the court picture,
  with the floor's perspective worked out for the wide camera (`gndpos_t`, as `gnd_dodma` does);
* flat objects (the stands, banners, courtside crowd and tables) are drawn whole from the object
  list, cut at the top as the game cuts them, so their parts past the 400 columns appear;
* every other command (players, ball, hoops, shadows) is matched to its object in list order and
  moved by that object's own depth (the game's 3D projection worked out for both cameras);
* the wide camera follows the game's and stops where the game's own view would stop
  (±510 from mid-court, and the backdrop's −512 to +675): at 16:9 it stays within ±244.
Score, clock and messages stay on the game's 400 columns in the middle (W3.4 places them).
Checks (`widetest`, needs the ROMs, 3000 frames, T.E. 4.0 and T.E. Special Edition): the machine
drawing the wide view gives the same frame hashes as the plain one at 400, 533 and 700 columns;
in all 1108 frames of play every column of the view holds a drawn pixel; at 400 columns the view
is exactly the game's own picture of the same display pass in all 1108 frames. Hangtime and
Maximum Hangtime have a wider court and are W4.2. Not checked: a full game, the end of every
quarter, overtime, and how it looks on a real wide screen.

W3.3 is done. With the shape set to Widescreen (F7 offers it only on T.E. 4.0 and Special
Edition, when their symbol file is there), the app makes a `wide_view` as wide as the window's
shape (400 to 1000 columns) and shows it during play; fixed screens show the game's own 400
columns, 4:3 with the W1.5 side fill. The wide view is shown only after 30 frames in play in a
row (`show_wide`): at every tip-off the game is in play for 10 frames, on a fixed screen for 25,
then in play again, and showing those 10 would flash the shape. Back to 4:3 at once when play
stops. Each frame is presented at its own shape, so no frame is stretched. A window resize
remakes the view at the new width. Checks: `widetest`, 30 000 frames (attract mode, a scripted
one-player game through halftime and the third quarter) on T.E. 4.0 and Special Edition: the game state is the same as without the wide view, all
about 12 000 frames of play are drawn edge to edge, and the view changes 18 times each way with
no short flash; with `WIDETEST_QUARTER=30` (30-second quarters) a whole game and the attract mode
after it give 25 changes each way, all clean.
In the app on Windows (owner's PC, 2560 x 1440 window): team select and initials stay 4:3 and
the tip-off fills the window at 533 columns. Not checked: a whole game to the final stats in the
app, 21:9 and 32:9 monitors.

W3.4 is done. Screen-relative pieces (`B_SCRNREL`: names, turbo bars, the shot clock) and the
game's extra queue (messages, arrows) are placed by the game's four 100-column player strips:
each strip moves as a whole so that its centre keeps its share of the width (`hud_shift`), so one
player's pieces keep their spacing; pieces centred on 150 to 249 (the free-play sign, centred
messages) do not move. The scoreboard is part of the arena and moves with it. Checked on
`widetest` pictures at 533 and 700 columns (tip-off, play near a basket); the hashes stay equal.
Not checked: every message the game shows, and 32:9.

W3.5 is done: W2.2 held. The wide view only reads the game, so it is not part of the game state,
the fingerprint or the lobby, and each player picks their own shape. `nettest` with
`WIDE=<columns>` has a peer draw the wide view as it plays. 10 000 frames on the loopback, delay 4:
T.E. 4:3 host and 4:3 client, a 533-column host and 4:3 client, a 700-column host and 533-column
client, and on SE a 4:3 host and 1000-column client. All finished with desync=0, and every peer
ended on the same state hash as the all-4:3 game (T.E. `486f6c98` at frame 9900). The wide peers
showed the wide view in about 8 600 frames each. Not checked: two machines over the internet.

## Phase W4: the other games

Sonnet ports, on the pattern W3 proved; Opus only where a game differs.

| ID | Model | Task |
|---|---|---|
| W4.1 | Sonnet | T.E. SE 5.02 (same code base; confirm patch sites by pattern). |
| W4.2 | Opus | Wolf Unit engine side (`wunit.cpp`), then Maximum Hangtime 1.3 from the sources. |
| W4.3 | Sonnet | Hangtime L1.3 / L1.1 and Maximum Hangtime 1.03 by pattern from W4.2. |
| W4.4 | Opus | NBA JAM 1993. |

Check for each: the W3.2 and W3.3 checks on that game.

**Status:** W4.1, W4.2 and W4.3 are done. T.E. SE 5.02 shares T.E.'s code and was already
checked with W3. Hangtime and Maximum Hangtime needed no engine change on the Wolf Unit (the
W3.1 hooks are on both boards). `wide_game_for` holds what differs per game, taken from their
sources (`WORLD.EQU`, `NDSP1.ASM`):
* the court picture is 1762 x 144, line 0 at screen row 110;
* the floor table is 184 entries and has a different slope (DIVSLP);
* the 3D projection is PRJX2Z;
* the camera goes to ±375, so the wide view to ±575;
* the camera also scrolls up and down, so a floor line is named by its screen row, and the
  game's text objects (`M_CHARGEN`) are not drawn flat.
The symbol files of the two Hangtime revisions and the two Maximum Hangtime revisions have
every name needed. Checks (`widetest`, 3000 frames, `nbahangt`, `nbamht`): at 400 columns 982 of
982 frames of play are exactly the game's own picture; at 533 and 700 columns the hashes stay
equal and every column of all 982 frames is drawn. Only the revisions in the owner's ROM sets
were run (one each). Not checked: the outdoor court (a power-up).

W4.4 is done. There are no NBA JAM 1993 sources, but its symbol file matches its display code to
T.E.'s by pattern (the same 178-entry floor table and court size, at 6 bits a pixel), and it runs
on T.E.'s profile. The test tools now read symbols written as `{ addr = ..., pattern = ... }`,
as 1993's are; the app always could. Checks (`widetest`, 3000 frames): the first floor line
lands on court row 0, as on T.E.; at 400 columns 1109 of 1109 frames of play are exactly the game's
own picture; at 533 and 700 columns the hashes stay equal and every column is drawn. Not
checked: the 3D projection against 1993's own code (it only matters at the court's ends, where
the wide camera stops short of the game's), and the other 1993 revisions.

## Phase W5: ultrawide

| ID | Model | Task | Check |
|---|---|---|---|
| W5.1 | Opus | 21:9 (about 700 columns) and 32:9 (about 1067) on every game. Where W2.3 found the art runs out, cap the view at the widest clean width and side-fill the rest. | Screenshots at 2560x1080, 3440x1440, 3840x1600, 5120x1440 at both ends of the court |
| W5.2 | Sonnet | Menu: a "Maximum view width" setting (16:9, 21:9, widest available) for players who find the widest view too zoomed out for play. | Setting round-trips through the `.ini` |
| W5.3 | Sonnet | Performance at 4K and 5120x1440 with the CRT shaders: full speed on integrated graphics, or the shader steps down and says so. | Frame time log |

**Status:** W5.1 and W5.2 are done.
* **W5.1:** the view is as wide as the window up to 1000 columns (the art allows about 1020 on
  T.E.); a wider window gets the F8 sides around it. `widetest`, 6000 frames, all five games, at
  711, 716, 720 and 1000 columns (the 2560x1080, 3440x1440, 3840x1600 and 5120x1440 shapes): the
  hashes stay equal and every column of every frame of play is drawn, including the frames where
  the game's camera was furthest left and right (T.E. -300 to +297, Hangtime -365 to +363);
  `WIDETEST_PNG` saves those two frames as `<game>_<columns>_left_end.png` and `_right_end.png`.
  At 1000 columns the end-of-quarter banner was torn apart by the W3.4 strips, so only rows above
  48 (names and turbo bars) spread now; lower pieces stay together in the middle.
* **W5.2:** Settings, Video, "Widest view": Window (the default), 16:9 (534 columns) or 21:9
  (712). It is saved as `max_view_width=` in the `.ini`. The Shape picker there now offers
  Widescreen too; before, saving the Settings screen reset Widescreen to Original 4:3. `uitest`
  checks the widget both ways.
* At 1000 columns the owner saw a hoop pole missing and courtside photographers sitting on the
  court. Two causes: the game leaves out 3D objects (players, ball, poles, padding, shadows)
  beyond its 400 columns and cuts those across its edge; and a copy of the game's command moved
  past column 1023 wraps round to the other side. Now `wide_view` works out every object for the
  wide camera: 3D ones whole (the game's projection, `Z/2 - Z/8 + GND_Y` rows, the scale table by
  Z/16, shadows shimmering with PCNT's low bit), flat ones cut to the game's screen box rows
  (SCRNTL/SCRNLR). It draws them itself, in list order, wherever the game's copy is missing, cut
  or for another camera. A whole copy from the game with the same camera is kept. Every command
  is cut at the view's edges as the game cuts at its own (start further into the image, skip the
  same count at the row's end), so nothing wraps. To know which object a command draws, the
  match takes the control word, palette, colour, width, an address inside the object's image and
  its place (or the game's screen edge where it was cut): the crowd has mirrored twins and
  repeated panels with the same image. Objects whose command has no go bit are hidden and not
  drawn. At 400 columns all five games are exactly the game's own picture in every frame of play
  (3000 frames each); at 1000 columns every column is drawn in all 4000 or so frames of play per
  game. A hoop the game itself has removed from its list (Hangtime's far one) cannot be drawn.
* Not checked: real monitors of those sizes, and the `.ini` round trip in the running app (only
  read in the code).
* **W5.3:** the presenter times each game frame's picture on the GPU with timer queries
  (`GL_TIME_ELAPSED`), which leave out any wait for the screen's refresh, so a driver that forces
  vsync does not look slow. `frame_guard.h`: when the average over 120 frames is above 12 ms twice
  in a row, the look steps down one step (Curved CRT, CRT, Scanlines, Smooth, Sharp) and the
  player is told. A window resize or choosing a look starts again from the choice. Without timer
  queries the guard is off. `frame_time_log=1` writes one line per 120 frames to
  `frame_times.log`. Checks: `viewtest --rects` tests the guard's rules (6 checks). On the owner's
  PC (2560 x 1440 fullscreen, Widescreen, T.E. in play, every look for about 12 s, 48 windows):
  0.03 to 0.11 ms of GPU time a frame, Curved CRT and CRT the most, no step down.
  `viewtest --timing` measures every look at 1080p, 1440p, 4K and 5120 x 1440. Under WSL's software
  OpenGL it shows only the whole frame (15 to 92 ms): software rendering works at the swap, so its
  GPU times mean nothing. Not checked: a real 4K or 5120 x 1440 monitor and integrated graphics.
  By pixel count those would be about 0.25 ms on the owner's card.

## Phase W7: the whole court and photo mode

Asked for by the owner on 2026-12-30.

| ID | Model | Task |
|---|---|---|
| W7.1 | Opus | An experiment: a fourth Shape, "Full court", with both baskets in view and a camera that stays still. Its own shape with bars by default, or stretched to the window's height. |
| W7.2 | Opus | An experiment: photo mode. Freeze an offline game or a replay, and slide and zoom a flat camera to any point on the court. Hide the score and names, step frame by frame, pick a look. |
| W7.3 | Opus | Photo mode goes back about 10 seconds before the pause, with a timeline. |
| W7.4 | Opus | Court view: a slider for each game from closer than Widescreen to the whole court. |
| W7.5 | Opus | A dribble move action: turbo twice on one button or key. Keyboard keys set in Controls. |
| W7.6 | Opus | Every box in the menus scrolls, and every arrow does what it shows. |

**Status:**
* **W7.1:** the view is as wide as the court's art: 1020 columns on the three JAM games, 1148 on
  the two Hangtime games. The blitter addresses 1024, so the picture is drawn in two halves and
  joined. The camera stays at mid-court and the arrows that point at players outside the screen
  are left out, as nobody is outside. Only play is drawn this way; the rest stays 4:3. The game
  itself still runs its own camera, so online play and replays are not touched. Checks:
  `WIDETEST_COLS=full widetest` on all five games (3000 frames each: same frame hashes as without
  the view, no empty column, the camera does not move); 70 of 70 pictures at 1000 columns are
  the same bytes as before the change. The far Hangtime hoop that W5.1 below 1000 columns could
  not show is drawn: it was outside the view, not removed by the game.
* **W7.2:** `screen::photo` in main.cpp, its camera in `src/app/photo_cam.h`. The picture comes from
  a look ahead: the machine's state is kept, a wide view of the whole court watches the next few
  frames, and the state goes back. "Clean" leaves out what is fixed to the screen, commands of no
  object (messages) and the signs over the players (the 3D objects that are not scaled and have no
  collision). Offline steps are a look ahead too, with a state every 15 frames for going back;
  in a replay a step seeks. Checks: `WIDETEST_PHOTO=1 widetest` on all five games (same frame
  hashes, picture and sound as a machine that was never photographed), `viewtest --rects` (the
  camera), `uitest` (the bar on every device).
* **W7.3:** while an offline game runs, `past_frames` keeps the inputs of the last ten seconds and a
  machine state every 15 frames. Going back loads the state before the wanted frame and runs up to
  it. Checks: scripted runs of NBA JAM and Hangtime, where every kept state that was reached
  again had the same hash, and the game was unchanged after leaving.
* **W7.4:** `court_view_for` in `view.cpp` turns 0 to 100 into columns and lines of the wide view. A
  closer view cuts rows: it shows the floor and goes up after the ball, and on-screen text is
  drawn last, at the edges of what is seen. Never under the game's own 400 columns, so a 4:3
  window has nothing closer. Checks: `WIDETEST_CROP=64 WIDETEST_COLS=400 widetest` and four other
  settings on all five games (same frame hashes, no empty column).
* **W7.5:** `double_tap.h` turns one press into off, on, off, on. Checks: `dribbletest` on all five
  games. A press gives elbows (or Hangtime's spin) when the game would take the double tap: about
  two thirds of the presses in the test, which also presses when he cannot (right after the
  tip-off, no turbo left).
* **W7.6:** `uitest` walks every screen: each box that overflows is scrolled to its end by wheel,
  marks and directions, and each arrow is clicked.

## Phase W6: release

| ID | Model | Task |
|---|---|---|
| W6.1 | Haiku | READMEs and in-package docs: the new modes, keys, `.ini` settings, which games support true widescreen and how wide. |
| W6.2 | Sonnet | Full screenshot matrix: every game, every listed resolution, every mode, attached to the release pull request. |

**Gate:** advisor sign-off.

**Status:** W6.1 is done: README.md has a Widescreen section (how to turn it on, the width per
screen shape, what stays 4:3, Widest view, the shader step-down and `frame_time_log`), and the
package README.txt has the same in its Video part (it also lost an old line saying F7 skips
Widescreen on some games, and gained its missing "Look (F4)" heading). W6.2: the pictures are made
from the owner's ROMs, so they are not attached to a pull request or kept in the repository (rule
of the project); they were sent to the owner. One contact sheet per game, from a `widetest` frame
of play (frame 3000) at the widths of 1920x1080 / 2560x1440 / 3840x2160 (534 columns),
2560x1080 (712), 3440x1440 (716), 3840x1600 (720) and 5120x1440 (1000), each laid out as Original
4:3 (with black sides), Widescreen and Stretch in the window's shape. The layout is drawn by
`tools/w6_sheet.py` with plain scaling, as `compute_view` places the picture, not through the
OpenGL presenter (which `viewtest --fills` and `--shaders` cover with a test pattern).

## Part 1 risks

* **True widescreen is a change to each game, not to the scaler.** The ROM-only games
  (NBA JAM 1993, Hangtime L1.3 / L1.1, Maximum Hangtime 1.03) are the hardest, as in Part 3.
* **The court may not be wide enough for 32:9.** W2.3 answers this; the fallback is a
  capped view with side fill.
* **Play could change.** If culling or scroll limits feed game logic, a wide view plays
  slightly differently and cannot mix with 4:3 online. W2.2 exists to find that early.
* **Part 3 depends on this.** The Lua overlay (`nba.text`, `nba.rect`) and the hitbox
  script use game-screen coordinates, which must follow the wide view.

---

# Part 2: Interface overhaul

Goal: every screen of the application looks like an NBA JAM menu and can be reached and
used with a controller alone. Layout and lettering follow the Sigil Jam T.E. editor
shown as the reference: tabs along the top, panelled lists with a solid highlight bar,
chunky gradient lettering, a status line along the bottom.

## Decisions

* **Font and art:** an original chunky gradient font, drawn for this project, ships with
  the application, so the menus always work. When the user's ROMs are present, the real
  lettering, team logos and backgrounds are read from them at run time and used instead.
  None of that art is ever stored in the repository or in a release. Real lettering is
  decoded only for the games with source (T.E., SE, Maximum Hangtime 1.3). NBA JAM 1993
  borrows the T.E. lettering when a T.E. ROM is present and Hangtime borrows Maximum
  Hangtime's; otherwise they use the project font. No font reverse engineering is done
  for the ROM-only games.
* **Theme per game:** one layout everywhere; colours, background and lettering follow the
  highlighted game (NBA JAM 1993, T.E. and SE, Hangtime, Maximum Hangtime). A neutral
  theme is used when a game's ROM is missing.
* **Inputs:** controller, keyboard, mouse and touch all work on every screen. A
  controller is enough for everything, including text entry.
* **Included:** menu music and sounds, a pause menu during play, an on-screen keyboard.

## What exists today

* Screens: game picker, online menu, lobby, about; plus Lua mods (pull request 2) and
  Controls (pull request 1). All are drawn as plain 8x8 text in `src/app/main.cpp`.
* A controller can move, confirm and go back in the picker, and Y opens the online menu.
  Everything else needs a keyboard: video mode, scaling, aspect, scanlines, fullscreen,
  screenshot, help, test switch, reset, pause, volume, service credit (F1 to F12, P, 9,
  - and +), typing the host's IP address, and language choice.

## Phase U1: menu toolkit

Opus. New files under `src/app/ui/`; `main.cpp` shrinks instead of growing.

| ID | Task | Check |
|---|---|---|
| U1.1 | **Widgets:** tab bar, panel with title strip, scrolling list with group headers (as the team headers in the reference), highlight bar, toggle, value picker, slider, button grid, status line, confirm dialog, toast message. Layout is in fractions of the screen, so it holds from 1024x768 to 5120x1440 using the W1 scaling. | `viewtest` screenshots of a widget gallery at four sizes |
| U1.2 | **Focus navigation:** every widget is reachable by direction pad or stick, with one rule for moving between panels and tabs (shoulder buttons change tab). Hold-to-repeat with acceleration in long lists. Focus is never lost and never lands on a disabled item. | Automated walk: from any screen, every item is reached by directions alone and Back always returns to the picker |
| U1.3 | **Unified input layer:** one set of menu actions (move, confirm, back, tab left/right, page up/down, context action) fed by controller, keyboard, mouse (hover, click, wheel) and touch (tap, drag to scroll). The Controls profiles from pull request 1 are respected in game; menus always use a fixed, standard mapping so a bad remap cannot lock anyone out. | Each input type drives the gallery in a scripted test |
| U1.4 | **Button prompts:** the status line shows what each button does on the current screen, with glyphs that match the connected controller (Xbox, PlayStation, Nintendo, keyboard) and switch when the last-used device changes. | Screenshot per controller family |
| U1.5 | **Strings:** every label goes through the Spanish/English table; text that does not fit is shortened or scrolled, never clipped mid-letter. | Both languages rendered on every screen |

**Status:** U1.1 to U1.5 are written in `src/app/ui/`: widgets, the one navigation rule (at the top of `ui.h`), the unified input layer with hold-to-repeat, text prompts per device family, and text fitting. `tools/headless/uitest` (67 checks, in CI) includes the automated walk: every usable item of the gallery is reached by directions and tab buttons alone, focus never rests on a header or a disabled item, and Back is reported from every state. `viewtest --gallery` draws the gallery at four sizes. `NBAJamRecomp --ui-gallery` opens it in the program. Open: no real controller, mouse or touch screen has been used (scripted input only, keyboard by hand); prompts are words, not glyph pictures; no string table, since the program is English only for now (rule 4).

**Gate:** advisor reviews the gallery and the navigation rule before any screen is rebuilt.

**Gate passed (2026-11-23):** the owner checked the gallery with a real controller; it works.

## Phase U2: lettering and themes

| ID | Model | Task | Check |
|---|---|---|---|
| U2.1 | Opus | **Project font:** an original bitmap font in the chunky, bevelled, gradient style: capitals, digits, punctuation, accented Spanish letters, in three sizes (title, list, small). Drawn new; not traced from the games. Gradient and outline colours come from the theme. | Full character sheet screenshot |
| U2.2 | Opus | **ROM art reader:** find and decode the lettering, team logos, backgrounds and menu palettes in each game's graphics ROM, using the image tables (`IMGTBL.ASM`, the `.TBL` files and `tools/imgfile.py`). Source games only; the ROM-only games borrow a sibling's lettering or use the project font. Decoded at run time into memory only. Any image that fails to decode falls back to the project art without an error on screen. | Each game: logos and lettering decoded and shown in a test screen; removing the ROM shows the fallback |
| U2.3 | Sonnet | **Themes:** a small theme file per game family (colours, gradient, background, highlight, which ROM images to use). The picker changes theme as the highlighted game changes, with a short cross-fade. | Screenshot of the picker on each game |
| U2.4 | Sonnet | Glyphs missing from a game's own font (accents, symbols, lower case if absent) come from the project font, matched in size and colour. | Spanish strings render fully in every theme |

**Status:** U2.1 is done, in English (rule 4): `src/app/ui/lettering.{h,cpp}` holds the project's own lettering, drawn for it on a pixel grid: capitals, digits and all ASCII punctuation, with a dark outline, a bevel and a top-to-bottom gradient, in three sizes (7, 8 and 16 pixels on the 400 x 300 menu canvas). The toolkit draws all its text with it and measures text in pixels, since the letters have their own widths; the gradient of the title and the outline colour are in the theme. `uitest` (79 checks) covers it and writes `font_sheet.png`, the full character sheet; `viewtest --gallery` shows the gallery in it at four sizes. Limits, so nobody assumes more: the title size is the list drawing doubled with smoothed corners, not a third drawing; lower-case letters are shown as capitals; the accented Spanish letters are not drawn and show as `?` until a second language returns (U2.4 is where missing glyphs are handled). Seen only in the test PNGs, not yet on a monitor in the program. U2.2 is done: `src/app/rom_art.{h,cpp}` reads lettering, team logos and backgrounds, with their palettes, from the user's program and graphics ROMs into memory; nothing is written to disk and no game art is in the repository. The lettering (the games' 128-entry ASCII font tables) and the screen-sized background modules are found by their shape, with no addresses, so the same code reads all five games; pictures are decoded as the blitter does (1 to 8 bits a pixel, with and without row compression). The team logo table could not be told from tables of players' faces by shape, so its place is listed per program revision (seven revisions, by CRC-32) and checked before use; an unlisted revision gets no logos. On the owner's ROMs every game is read: NBA JAM, T.E. and SE give 4 fonts, 27 logos and 8, 5 and 5 backgrounds; Hangtime and Maximum Hangtime 12 fonts, 29 logos and 7 backgrounds, in under two seconds for all five, and the pages were looked at one by one. `NBAJamRecomp --rom-art` is the test screen (lettering, logos, each background per game; the project lettering when a game has no ROM), `tools/headless/arttest` checks the reader on a made-up ROM (26 checks, in CI) including wrong, cut and missing ROMs, and `arttest --roms` lists what it reads from real ones. Different from the plan, for the owner to accept or reverse: the ROM-only games are read like the others instead of borrowing a sibling's lettering, because the shape search needed no reverse engineering. Not done or not checked: nothing in the menus uses this art yet (U2.3 chooses per theme, and must choose, since some backgrounds are photographs of people); T.E. was read from the `ROMKIT` `.IRW` files of the source ZIP, not from a MAME `nbajamte.zip`; the test screen was drawn headless and not opened in the program; the logos' team order is the games' own and is not yet named. U2.3 is written but its check waits for U3.1: `src/app/ui/themes.{h,cpp}` holds a theme per game family (NBA JAM; T.E. and SE; Hangtime; Maximum Hangtime) and a neutral one, as small `key = value` files that name colours, which ROM background to use (by size, optionally a part of it repeated, and how much to darken it) and which ROM fonts (by height) for titles and rows. `make_theme` puts that together with what U2.2 read, and `mix_themes` is the cross-fade (250 ms). Without ROM art the neutral theme is used whole. The gallery (`--ui-gallery`) has a Themes tab that repaints it in each theme with the fade. On the owner's ROMs every game gets its background and its own title lettering; Hangtime and Maximum Hangtime also draw rows and tabs in their own 9-pixel font, while NBA JAM, T.E. and SE keep the project lettering for rows because their smallest font (13 pixels) is taller than a row. Limits: the five theme files are built into the program in the file format, and `themes/<id>.theme` in the data folder replaces one; no theme files ship as separate files. The check "screenshot of the picker on each game" cannot be made until U3.1 rebuilds the picker; that is also where the theme starts to follow the highlighted game. The colours are first choices, for the owner to judge at the gate. U2.4 is done within rule 4: a character a game's font lacks is drawn from the project lettering at that font's height and in colours taken from it (`ink_from`), and `uitest` checks that every printable ASCII character shows something in a game's font. Lower case is shown as capitals, as the games' own tables do; the accented Spanish letters are not drawn (see U2.1), so the check "Spanish strings render fully" was not run. `uitest` has 98 checks and `arttest` 33. Not checked: any of it in the running program (headless PNGs only), and a real controller on the Themes tab. Added at the owner's request after U2, so the program shows the new look before U3 rebuilds each screen: the screens not yet rebuilt draw their text in the project lettering, in the same 8-pixel cells as before so no layout moved (`canvas::text`); words that need their lower case (file names, folders, web addresses) stay in the plain font. Checked by `uitest` and on a sample picture, not screen by screen in the program.

## Phase U3: rebuild the existing screens

Sonnet, on the U1 toolkit. Each screen replaces its plain-text version; behaviour stays.

| ID | Screen | Notes |
|---|---|---|
| U3.1 | **Game picker** | Games as a list with logo, year, board and status; missing games greyed with the reason in the side panel; the first-run case (no ROMs) explains where to put files. |
| U3.2 | **Settings** (new) | Tabs: Video (mode, scaling, shader, scanlines, side fill, fullscreen), Sound (volume, menu music, menu sounds), Game (free play, players, country, video clips), Language. Replaces the F4 to F7, F11 and volume keys, which keep working as shortcuts. |
| U3.3 | **Controls** | The profile editor from pull request 1 in the new style; binding a button is done by pressing it, with a controller-only way to cancel. |
| U3.4 | **Lua mods** | The mod list and mod pages from pull request 2 in the new style; this is the screen Part 3 extends. |
| U3.5 | **Online** | Host, join, lobby with player list and delay setting. |
| U3.6 | **About and help** | Controls reference generated from the current bindings, not fixed text. |

Check for each: `viewtest` screenshots in both languages, and the U1.2 automated walk.

**Status:** U3.1 and U3.2 are done, in English (rule 4). Both screens are built in `src/app/ui/screens.{h,cpp}` from a plain description that `main.cpp` fills, so the headless tests walk and draw the very screens the program shows. **Game picker (U3.1):** the games in a list, greyed when they cannot be played but still highlightable; beside it the highlighted game's name in that game's own large lettering, its revision, its board and either "ready to play" or the reason it is not; under the list the rest of the program (Online game, Settings, Lua mods, Controls, News, About, Look for ROMs again, Quit). With no game playable the side panel says where the ROM sets go. The theme follows the highlighted game with the U2.3 cross-fade, which also completes that task's check (the picker drawn on each game, from the owner's ROMs). Back asks before quitting. N and the context button still open the online menu for the highlighted game. **Settings (U3.2):** tabs Video (shape, scaling, look, scanlines, sides, fullscreen), Sound (volume), Game (free play, four players, country, video clips) and Program (check for new versions, which moved here from the menu). F4 to F8, F11, - and + keep working and the widgets follow them. Different from the plan: no picture logo per game (no game emblem is read from the ROMs; the name in the game's lettering stands in), year and board are in the side panel rather than in the list row, the Sound tab has no menu music or menu sounds because the program has none until U6, and there is no Language tab while there is one language. Checks: `uitest` (116 checks) runs the U1.2 walk on both screens and writes their PNGs; `arttest --roms` writes the picker on each game in its theme. The Linux build was also run under Xvfb and driven with scripted key presses: picker, theme change, Settings changed by widget and by F4, back, the quit question, starting T.E. and returning with Esc, the old Lua mods screen, and N for online. Not checked: the Windows build in use, a real controller, mouse or touch on these screens, and the first-run case in the running program (headless picture only). U3.3 and U3.4 are done the same way. **Controls (U3.3):** a Who panel (game, player, profile), the buttons of that profile with their bindings (a held one is marked), and a panel for the profile itself (what the two shortcuts press, dead zone, new, reset, delete, export, import). Confirm on an action waits for a press on the controller; the context button clears it; waiting five seconds or Esc cancels, so a controller alone is enough. A new profile's name can be typed, or taken as suggested with Enter or A. **Lua mods (U3.4):** the scripts in a list with on, off or error, and beside it the highlighted script's page: its whole description wrapped, the switch, all games or selected ones, its options, a switch per game. The context button switches a script on or off from the list; Confirm goes to its page and Back returns to the list. Checks: the U1.2 walk on both in `uitest` (129 checks) with their PNGs, and the Linux build under Xvfb with scripted keys: a script switched from the list and "apply to" changed on its page (both written to `mods.ini`), the game changed on Controls, an action waiting for a press and cancelled, a profile created. Not checked: binding with a real controller (no controller in the test run), export and import from the new screen, the Windows build in use. U3.5 and U3.6 are done the same way, and with them News, so no screen of the old layout is left. **Online (U3.5):** Host a game, Join a game, the host's address, the UDP port and the input delay, with this computer's local address under them and a short explanation beside them. The address and the port are typed (Enter or A takes them, Esc or B cancels; Ctrl+V pastes). The lobby lists the players with their address and ping; the host can still change the delay there, starts the game or closes it; a player who joined sees which player they are, the ping and what is being waited for, and can leave. **About and help (U3.6):** four tabs. About (version, build, latest release, where the files are, what the program is), Controls (for the chosen player, every action with its key from the settings file and its binding from the controller profile that player has for the highlighted game, so it is made from the current bindings and not fixed text), Keys (the program's own keys) and Credits. **News:** the notes of the latest release with their headings, scrolled with the directions. For these the toolkit gained one thing: a panel with nothing to select is scrolled by the directions, the page buttons and the wheel. Also fixed on the way: in a game's own lettering an apostrophe was drawn at the foot of the line like a comma. Different from before: the port is typed, not stepped by one with Left and Right; with only a controller the address and the port cannot be typed until the on-screen keyboard of U4. Checks: the U1.2 walk on Online, both lobbies, About and News in `uitest` (146 checks) with their PNGs; the Linux build under Xvfb with scripted keys: an address and a port typed, joining an address where nobody hosts (waits for an answer, then left), hosting, the delay changed in the lobby, a game started alone and left, News with no connection, the four About tabs with player 2 chosen. Not checked: two programs connected to each other through the new lobby (the netplay code is unchanged and `nettest` does not use the screens), News with real release notes in the running program (headless picture only), a real controller, the Windows build in use.

## Phase U4: on-screen keyboard

| ID | Model | Task | Check |
|---|---|---|---|
| U4.1 | Sonnet | A letter grid in the style of the games' initials entry, with layouts for text, numbers and IP addresses (digits and dot only). Opens wherever text is needed: host address, profile names, save-slot names. A physical keyboard still types directly, and paste still works. | Enter an IP address and a profile name with a controller only |
| U4.2 | Sonnet | Recent hosts list on the join screen, so an address is typed once. | Rejoin from the list in a scripted test |

**Status:** U4.1 and U4.2 are done. **On-screen keyboard (U4.1):** `src/app/ui/keyboard.{h,cpp}`, a grid of keys drawn over the screen in the theme, with three layouts: text (capitals, a key for small letters, digits, space and `. - _`), number (digits, for the port) and address (digits and a dot). The directions move over the keys and wrap at the edges, Confirm presses one, the context button deletes, the next-tab button is OK and Back cancels; the mouse and touch press a key directly. While it is open a physical keyboard still types into it, Enter and Esc take or drop the text, and Ctrl+V pastes. It opens for the host's address, the UDP port and a new profile's name. **Recent hosts (U4.2):** a host that was joined is remembered (the last five, `recent_hosts` in the settings file) and listed on the Online screen under "Join again"; Confirm on one joins it. Checks: `uitest` (156 checks) types an IP address and a profile name with directions and Confirm alone, walks every key of the three layouts, checks the limits of each layout, a mouse click, and rejoining from the list, and writes PNGs of the keyboard; the Linux build under Xvfb typed 127.0.0.1 by mouse clicks on the keyboard, joined it, rejoined it from "Join again", and named a new profile on the physical keyboard (the profile file was written). Different from the plan: there are no save-slot names yet to open it for (they come with the ladder saves of Part 3); the keyboard is drawn in the project's grid, not copied from the games' initials screens. Not checked: a real controller (none under Xvfb; the mouse goes through the same toolkit events), touch, the Windows build in use.
## Phase U5: pause menu

| ID | Model | Task | Check |
|---|---|---|---|
| U5.1 | Opus | A controller shortcut opens the menu over the running game. Default: hold Start and Back together for half a second (and the Guide button, and Esc on the keyboard); the shortcut is configurable and can never be unbound entirely. The game is paused while it is open, offline. | Open and close in a headless run; game state hash unchanged across the pause |
| U5.2 | Sonnet | Contents: Resume, Video, Sound, Controls, Lua mods, Screenshot, Insert coin, Service credit, Test switch, Reset game, Quit to picker. This covers every function the F-keys and other keyboard-only keys have today. | Checklist: each old key has a menu entry |
| U5.3 | Opus | Online: the menu opens without pausing the game for anyone; items that would change the game (reset, test switch, mods) are disabled; Leave game asks for confirmation. | `nettest`: one peer opens the menu for 600 frames, hashes stay equal |

**Status:** U5.1 to U5.3 are done. **Opening it (U5.1):** Esc, the Guide button, or holding Start and Back together for half a second on any controller opens the pause menu over the game; the same closes it, as does Back. The held pair can be changed to L3 and R3 in Settings (Program tab, `pause_buttons` in the settings file); there is no choice of none, and Esc and Guide always work, so it cannot be unbound. While Start and Back are held for it the game sees neither. Offline the game stops while it is open, sound included. Esc no longer leaves the game at once: "Quit to the game list" in the menu does. **Contents (U5.2):** Resume, volume, screenshot (of the game, without the menu), Video and sound (the Settings screen), Controls, Lua mods, Help (the controls tab of About and help), Quit to the game list; a coin for each player and a service credit (they go in as short presses when the game resumes), the TEST switch, Reset. `uitest` checks the list against every key a game takes today (Esc, P, F1 to F8, F11, F12, - and +, 9, 5 to 8). The keys themselves still work. **Online (U5.3):** the game goes on for everybody while the menu is open, and this computer sends nothing pressed; reset, the TEST switch, Lua mods, the service credit, the other players' coins and the full settings screens are greyed (the full screens would stop drawing a game that keeps running); your own coin, the volume and the screenshot work; "Leave the online game" asks first. Checks: `uitest` (164 checks: the walk offline and online, the key checklist, the greyed items, the question, the shortcut setting) with PNGs; `nettest` with a new `MENU=<frame>` setting on one peer (nothing pressed for 600 frames from frame 600): 3000 frames on T.E., hashes equal on both peers at every check, and different from a run without it, so the game did go on; the Linux build under Xvfb with keys: the menu opened during attract mode, the game state the same when it was closed after more than ten seconds (the program logs it), a coin queued, the volume changed and saved, Settings opened from the menu and back, resumed, quit to the game list. Not checked: the held Start and Back and the Guide button on a real controller (no controller under Xvfb), the menu in a real online game between two programs, the Windows build in use.
## Phase U6: menu music and sounds

| ID | Model | Task | Check |
|---|---|---|---|
| U6.1 | Opus | Play menu music and cursor, confirm and back sounds from the user's ROMs by running the game's own sound board with the right command numbers (T-Unit ADPCM board, Wolf Unit DCS), per theme. Nothing is extracted to disk. | Each game: a tune and three sounds play in a headless audio capture |
| U6.2 | Sonnet | Fallback when no ROM is present: short original sounds made for the project, or silence. Switches for music and sounds, separate volume, and the "Music on" indicator in the status line. | Settings round-trip; silence with both off |

**Status:** U6.1 and U6.2 are done. **From the ROMs (U6.1):** `src/app/menu_sound.{h,cpp}` runs a second machine of the highlighted game with its main CPU held, on a worker thread, and sends its sound board the bytes the game itself sends on its record-keeping and team select screens; the samples go to the same audio device as the game's. The bytes were found with the new `tools/headless/sndlog`, which logs every byte a game sends its sound board during a scripted start and team select, and plays bytes on the board alone. T-Unit games (one byte a sound): tune 01, cursor 80 (a move on the YES / NO question), confirm 84 (a team chosen), back a7 (a player joining in). Wolf Unit games (two bytes): tune 00 0d, cursor 01 bd (a move on the initials grid), confirm 03 97 (a choice on team select), back 02 60 (pass on team select). The bytes are the same for the three T-Unit games and for both Wolf Unit games. Nothing is extracted or written. The music and sounds follow the highlighted game; they stop when a game starts, and the pause menu and the screens opened from it are silent. **Fallback and settings (U6.2):** without the game's ROMs the menus are silent (no project sounds were made). Settings, Sound tab: menu music, menu sounds, menu volume (`menu_music`, `menu_sounds`, `menu_volume` in the settings file); "Music on" shows at the right of the status line while the tune plays. Checks: `sndlog <data> <game> menu` on all five games with the owner's ROMs: the tune still plays 5 to 10 seconds after it starts, each of the three sounds plays with the music off, nothing plays with the music off before a sound, and no sample at all comes out with both off; `uitest` (167 checks): the three settings round-trip, and the note is drawn only when set; the Linux build under Xvfb: "Music on" on the picker, changing games, a game started and the note gone, the pause menu silent, back on the picker, the Sound tab. Not checked: listening to it. The checks measure loudness, and the test runs used SDL's silent audio driver, so whether the tune and the three sounds suit a menu is for the owner to judge; the choice of bytes is a first choice from what the games play on those screens. Also not checked: the Windows build in use.
## Phase U7: finish

| ID | Model | Task |
|---|---|---|
| U7.1 | Opus | **Controller-only audit:** unplug the keyboard in a scripted run and complete every flow: first start with no ROMs, pick a game, change every setting, rebind a controller, enable a mod, host and join online, pause and quit. Anything that needs a key is a bug. |
| U7.2 | Sonnet | Steam Deck and small screens: 1280x800 touch and controller check, minimum text size, safe margins for TVs. |
| U7.3 | Haiku | READMEs and in-package docs rewritten around the menus instead of the F-keys; strings reviewed in both languages. |

**Status:** U7.1 to U7.3 are done, in English (rule 4). **Controller-only audit (U7.1):** `NBAJamRecomp --pad-script <file>` (`src/app/pad_script.{h,cpp}`) attaches a virtual SDL game controller, presses its buttons from a script and ignores the keyboard entirely; `expect <screen>` lines log PASS or FAIL. The scripts are in `tools/audit/`. Run on the Linux build under Xvfb: (A) first start with no ROMs, every setting on every Settings tab changed and saved, quit; (B) with the owner's ROMs, a Lua mod switched and saved, a button bound to Shoot and saved, News, About and help, T.E. started, the pause menu opened by holding Start and Back, a coin, resume, the pause menu again by Guide, quit to the game list, quit; (C) two programs at once: one hosts, the other types 127.0.0.1 on the on-screen keyboard and joins, both play, the host opens the pause menu while the game goes on and leaves, the other is sent back to the game list with the reason. 13, 7 and 7 + 6 screen checks, all PASS. Bug found and fixed: one mouse motion on its own (a window that moves or goes fullscreen under a still pointer) took the focus and the button names from the controller; now two motions within a quarter of a second are needed. Not a bug, but noted: pressing a button already bound to an action removes it, as designed (Y is bound to Shoot by default). Still needing a key or a mouse: the first-start question about moving an older setup is a system message box (only shown when an old portable setup is found next to an installed copy). **Small screens and TVs (U7.2):** Settings, Video, "Menus inside a TV's safe area" (`tv_margins`) keeps the menus 5 % in from each edge. `viewtest --rects` checks where the menus go at 1280 x 800, 1280 x 720, 1024 x 600, 1920 x 1080 and 3840 x 2160, with and without it: at 1280 x 800 (Steam Deck) the smallest text is 18.7 pixels and a row 32 (16.8 and 28.8 inside the safe area); every size up to 1280 keeps text at 12 pixels or more and rows at 24 or more (the safe area is only judged from 720 lines, which TVs are). Audit A also ran at 1280 x 800. Not checked: a Steam Deck or a TV themselves, and touch (Xvfb has none; the mouse goes through the same toolkit events). **Docs (U7.3):** `README.md`, `dist/NBAJamRecomp/README.txt`, `mods/README.txt` and `overlays/README.txt` now describe the menus, the pause menu, the on-screen keyboard and "Join again" first, and the F-keys as shortcuts for what the menus have; the online steps no longer say Y (the button is X). Strings were reviewed in English only: there is one language (rule 4).
**Gate:** advisor sign-off on the audit and on screenshots of every screen in every theme.

**Gate passed (2026-11-17):** the owner signed off Part 2 on the controller-only audit (pull request 30) and on the sheets of every screen in each game's theme drawn from their ROMs (`arttest --roms`). Still open from earlier phases, for the owner: the release page (R2.2), the README read-through (R2.4), the W1 screenshots and the U1 gallery with a real controller.

**After the gate (owner requests, 2026-11-23):** the pause shortcut is Start held one second by default (Start + Back opened a Windows menu); Lua mods are only in the main menu; the online game can be chosen with a controller. Controls, "This controller", **Plays as** puts a controller on any cabinet player 1 to 4 (`plays_as=<GUID>:<n>` in the ini), so two controllers can play on the same team; online the host still gives each computer its seat. Checked by uitest (greyed without a controller, the panel fits); not yet tried with two real controllers. **Wide menus:** the menu picture is as wide as the window's shape, 400 columns at 4:3 up to 712 at 21:9 (`screen::kW`, set each frame from the window), 300 rows high with square pixels; panels are placed as fractions of the width, so they spread, and the yes/no box and on-screen keyboard are centred. The pause menu keeps the game's 4:3 picture behind it, with black sides. `ARTTEST_MENU_W=<n> arttest --roms` draws every screen at that width.

## Part 2 risks

* **The real lettering and logos depend on decoding each game's art.** Only the source
  games are decoded, from their image tables. The others borrow or use the project font.
* **Team logos and player likenesses are NBA property.** They are only ever shown from the
  user's own ROM, never redrawn or shipped.
* **Not a copy of Sigil.** The reference sets the layout and feel; the font, colours and
  code are this project's own.
* **Later parts add screens.** The Lua option types (Part 3, task 1.3), the mods page in
  the pause menu (1.4), the draft screen and the hitbox switches must use the U1 widgets,
  so they inherit controller support.

---

# Part 3: Lua scripts

## Phase 0: land the foundation

| ID | Model | Task | Check |
|---|---|---|---|
| 0.1 | Sonnet | Rebase pull request 2 on `main`, resolve conflicts, get it ready to merge. Then rebase pull request 1 on top. | Linux app and `modtest` build; both existing scripts still pass their headless runs on T.E. 4.0 and SE 5.02 |
| 0.2 | Sonnet | Add a CI job that builds `libcore.a`, the Linux app and `modtest`, and runs the Lua engine tests that need no ROM (sandbox, budget, option parsing). | Job green on a pull request |
| 0.3 | Opus | Interim netplay guard: while netplay is active, refuse to start if any enabled script has an `on_frame` hook or writes RAM, with a clear message. Removed again in 1.7. | `nettest` with a RAM-writing mod enabled refuses to start |

**Status:** 0.1 is done. The merged tree builds the Linux app and `modtest`, and both
scripts pass their headless runs on NBA JAM rev 3.01, Hangtime L1.1 and Maximum Hangtime
1.03 (`quarter_length` at 1:30 starts every quarter at 1:30). T.E. 4.0 and SE 5.02 were
not rerun, because their program ROMs were not in the session. They have since been run
on a Windows machine (modtest built with clang, program ROMs from the user's source zips):
`quarter_length` at 1:30 starts the clock at 1:30 on both, and `no_select_timer` keeps the
game on team select where the unmodded game starts by itself. 0.2 is built together with
R1.1: `.github/workflows/release.yml`, the scripts in `tools/ci/` and the ROM-free
`tools/headless/luatest` are written and run by hand under WSL (Linux and Windows builds,
33 Lua engine checks, both packages). **0.2 and R1.1 are done:** the workflow is green on
pull request 5 (merged), and the test tag `v0.0.0-test1` produced a draft release with the
Windows zip, the Linux archive and `SHA256SUMS.txt`.

0.3 is done: `mod_manager::netplay_blockers` lists the enabled scripts that define
`on_frame` or mention `nba.write8/16/32`; host and client refuse to start an online game
while it is not empty, naming the scripts, and as a backstop RAM writes raise a script
error online. `nettest` (now with `MODS=<dir>`) refuses to start with a RAM-writing or
`on_frame` script, and still runs in sync with a ROM-only script on both sides. Note that
the shipped `quarter_length.lua` has an `on_frame` hook (for quarters over 9 minutes), so
it cannot be used online until 1.7.

**Gate:** pull request 2 merged; CI green.

## Phase 1: engine extensions

All Opus unless marked. Each one extends `src/app/mods.{h,cpp}` and `mods/README.txt`.

| ID | Task | Check |
|---|---|---|
| 1.1 | **Shared libraries.** `nba.include("lib/name.lua")`, limited to `mods/lib/`, no path escapes. Files in `lib/` are not listed as mods. | A mod using a lib runs; `../` is rejected |
| 1.2 | **Symbols.** `nba.sym("name")` returns the bit address for the running revision, or nil. Source-built games: `tools/gspasm` already writes a `.map`; add `tools/map2sym.py` to turn it into `mods/sym/<game>_<program CRC32>.lua` (names and addresses only). ROM-only games: the same file format, filled by hand in Phase 2, each entry carrying the opcode pattern that proves it. | `nba.sym("scores")` equals the `.map` value on T.E. 4.0, SE 5.02 and Maximum Hangtime 1.3 |
| 1.3 | **Option types.** Using the menu widgets from U1, add `type = "toggle"`, `type = "players"` (a tick per player 1 to 4, stored as a bit mask), `type = "range"` (min, max, step), and `group = "..."` headings. Options can declare `conflicts = { ids }`; the menu greys out the loser. Existing value-list options keep working. | Menu screenshot under Xvfb; `mods.ini` round-trips every type |
| 1.4 | **In-game mods menu.** The mods page is reachable from the pause menu built in U5, offline only. Options marked `live = true` apply at once through an `on_option(id, value)` hook; the others say "applies next game". | Toggle a live option mid-game in `modtest` and see the write |
| 1.5 | **Events.** `mods/lib/jam.lua` watches the game's own state variables and calls `on_matchup()`, `on_game_start()`, `on_quarter(n)`, `on_game_end()`. One implementation per game family, selected by `nba.game`. | Headless run to tip-off logs each event once, in order |
| 1.6 | **Input and drawing.** `nba.press(player, buttons, frames)` queues cabinet inputs (merged with the real ones before `set_inputs`, and part of the netplay input stream). `nba.text(x, y, str)`, `nba.rect(x, y, w, h, color)` and `nba.line(...)` draw on the frontend overlay in game-screen coordinates, never in the game's frame buffer. | Scripted start press reaches team select; overlay text and a box in a screenshot |
| 1.7 | **Netplay sync.** The host sends its enabled scripts, their options and a hash of each script and lib file with the game start. Clients apply exactly that set, or are told which file differs. The lobby lists the active scripts. Remove the 0.3 guard. Scripts get `nba.netplay` so a script can refuse to run online. | `nettest`: two peers with different local settings run 10 000 frames with a RAM-writing script and equal state hashes |
| 1.8 (Sonnet) | **Test harness.** Extend `modtest` with a `--expect` file: after N frames, assert that symbol X holds value Y. Add `tools/build_program_roms.sh`, which builds only the program ROMs of the three source games with `gspasm` (no art, no emu2), so any session can test against them. | One command builds the three program ROMs and runs every script's expectations |

**Status:** 1.1 is done: `nba.include("lib/name.lua")` runs a file from `mods/lib/` once per script and returns what it returns; anything not starting with `lib/` and ending in `.lua`, or containing `..`, `//` or a backslash, is refused; files in `lib/` are not listed as mods; a library that writes RAM makes every script that includes it block an online game (the 0.3 guard follows `lib/` names in the text); the program copies `mods/lib/` into the user folder like the scripts. 1.2 is done: `nba.sym("name")` reads `mods/sym/<game>_<program CRC-32>.lua`, made by the new `tools/map2sym.py` from gspasm's `.map`; entries may carry the opcode pattern that proves them (checked against the ROM, left out when it does not match), ready for the ROM-only games of Phase 2. `luatest` (48 checks) covers both, ROM-free. `tools/build_roms.sh` (with emu2 and Midway's LOAD2 for the image tables) built all three source games from the owner's source ZIPs byte-identical to the original program ROMs; the symbol files were made from its `.map` files: T.E. 4.0 (4144 names), SE 5.02 (4176) and Maximum Hangtime 1.3 (8089). `modtest` on the original ROM files gives `nba.sym("scores")` = 0x010EAFD0 (T.E.), 0x010F2F30 (SE) and 0x01137B40 (MHT), each the `.map` value; on MHT also `pup_tournament` = 0x01136C20, the `.map` value. Their CRCs are the ones the program already uses for those revisions (team logo table).

**Status:** 1.3 is done: options take `type = "toggle"`, `"range"` (min, max, step) and `"players"` (a tick per player, a bit mask), plus `group = "..."` headings and `conflicts = { ids }`. The loser of a conflict is the option that names the other: it is greyed out and cannot be changed while that option is away from its default, and the script reads its default meanwhile. `nba.option` gives a toggle as a boolean and players as the mask. Value lists work as before. `luatest` (56 checks) parses every type and round-trips each through `mods.ini` (a 0.1 range step included); `uitest` (172) checks the headings, switch, player ticks and the greyed option; `arttest` draws a mods page with every type in each game's theme (rendered off-screen in software, the same canvas the program shows; not a separate Xvfb window capture).

**Status:** 1.4 is done: the mods page opens from the pause menu during an offline game (not online, as in U5). An option with `live = true` calls the script's `on_option(id, value)` at once, also when a conflict greys it out or frees it; the page marks every other option, and turning mods on or off, as "applies next game". `luatest` (62 checks) covers the hook, a non-live option and the conflict case ROM-free; `uitest` (174) the page notes. `modtest` has `LIVE=<frame>:<id>=<value>`: on SE 5.02 (the program built from source, byte-identical to the original) a live toggle set at frame 600 wrote 0x1234 to `nba.sym("scores")`, read back at frame 1000. Not checked in the program with a controller.

**Status:** 1.5 is done: `mods/lib/jam.lua` reads `GAMSTATE`, `inmatchup`, `gmqrtr`, `game_time` and `scores` through `nba.sym` and calls the script's `on_matchup()`, `on_game_start()` (the clock first runs: tip-off), `on_quarter(n)` (the clock runs in quarter n; 5 and up are overtimes) and `on_game_end()` (the clock runs out in quarter 4 or later with the scores apart, or the game is over), each once, in that order. A script calls `jam.update()` from `on_frame`. Demo games in attract mode give none. The families are chosen by `nba.game` (T.E. and SE share one; Maximum Hangtime the other; the state values are the same in both). Maximum Hangtime moves the quarter counter before the clock reaches 0:00, so the clock's last tick is never taken for a start. NBA Jam and NBA Hangtime have no symbol files yet, so they have no events: the library says so and calls nothing. Check: `modtest` with `PLAY=1` and `tools/modtests/events.lua`, 60 000 frames on the owner's program ROMs, logs each event once, in order, on all three games: T.E. 4.0 matchup 1907, tip-off and quarter 1 2618, quarters 2-4 at 10983, 19155, 27543, end 34409; SE 5.02 1907, 2387, 10203, 18873, 26343, 32960; Maximum Hangtime 1.3 2077, 2861, 11688, 20936, 29447, 37148. `luatest` (65 checks) drives a made-up game through RAM, ROM-free: demo, matchup, four quarters, a tied 4th, overtime, the buzzer, a second game, game over. Not checked in the program with a controller.

**Status:** 1.6 is done: `nba.press(player, buttons, frames)` holds buttons (a name or a table of names) for player 1 to 4, ORed into the inputs before `set_inputs` from the next frame on. Online, only presses for this computer's player are applied, into its own input, which the game sends to the others like the pad; on_frame does not run online until 1.7, so today only a press from `on_load` can happen there. `nba.text`, `nba.rect` (outline, or filled with a sixth argument) and `nba.line` draw on the program's overlay canvas, which has the game picture's size, so game-screen pixels map 1:1 (`src/app/mod_draw.h`); 0xRRGGBB is opaque, 0xAARRGGBB blends; the list is emptied before each on_frame; the game's frame buffer and F12 screenshots are untouched. `modtest` applies presses and has `SHOT=<frame>:<file.png>` (the picture with the mods' overlay). Check: `tools/modtests/press_draw.lua` on the owner's program ROMs presses start every 200 frames from frame 1000 until `in_team_select` is set: team select at frame 2374 after 7 presses on T.E. 4.0 and SE 5.02, at 2514 after 8 on Maximum Hangtime 1.3; without the presses, no team select in 3200 frames. In `modtest` the game waits at power-on (GAMSTATE 0) until a button is seen, so the first press only starts attract mode and the second the intro. The `SHOT` picture shows the text, the box and the line; the game picture under them is black because `modtest` loads only the program ROMs. `luatest` (71 checks) covers presses (held frames, players, errors, online), the queued drawings, their pixels on a canvas and the clearing, ROM-free. Not checked in the program with a controller.

**Status:** 1.7 is done: the host sends `mod_manager::net_description()` with the game start (after the NVRAM in the same chunked data; online protocol version 2): per script it runs for the game, its file, an FNV-1a hash of the script and every library it names (line ends ignored), and its option choices. The player calls `net_apply()` before starting the game: exactly that set runs with the host's options, its own settings are kept aside without saving and come back when the game ends; a missing or different file stops that player with a message naming it (and the host shows it). The lobby lists the host's mods on both sides. The 0.3 guard is removed: on_frame and RAM writes run online. Scripts get `nba.netplay`. Check, `nettest` on the owner's T.E. ROMs with `tools/modtests/net_ram.lua` (writes the clock every 7th frame, by an option): host with the script on and step 3, player with no mods on: the player ran the host's set and all 34 state hashes over 10 000 frames were equal; control with `NOSYNC=1` (the player keeps its own set): desync, final hashes 3ace06cd / 486f6c98; a player whose copy differs is refused: "your Lua mod net_ram.lua (or a library it uses) is not the same as the host's". `luatest` (69 checks; the 9 guard checks replaced) covers the description, applying and restoring, a differing and a missing file, line ends, a library change, nba.netplay and RAM writes online; `uitest` (178) the lobby line on both sides. Not checked: two real computers.

**Status:** 1.8 is done: `modtest --expect <file>` checks lines `expect <frame> <symbol>[:bits] <op> <value>` after that frame (symbols from `mods/sym/`), exit code 4 on a failure. `tools/build_program_roms.sh <repos> <emu2> <out> [--run]` builds only the three program ROMs (`PROGRAM_ONLY=1` mode of `build_roms.sh`: no graphics or sound; emu2 is still needed, because the T.E. and Maximum Hangtime sources include image tables LOAD2 writes from the art), and `--run` runs `tools/modtests/run_all.sh`, which runs each `<name>.lua` with its `<name>.expect` (games, frames, env, options) from a fresh folder with `lib/` and `sym/`. Check: the one command built T.E. 4.0, SE 5.02 and Maximum Hangtime 1.3, each identical to the original, and ran 3 scripts on 3 games, 9 of 9 passed, in 2 min 24 s; a wrong value and an unknown symbol each fail with the line named and exit code 1. Not in CI: it needs the source repositories.

**Gate:** advisor reviews the API as documented in `mods/README.txt` before any Phase 3
script is written. API changes after this point cost every script.

**Gate passed (2026-11-18):** the owner closed Phase 1 on the review in pull request 40: a test per task (`tools/modtests/p1_*.lua`, `events`, `press_draw`, `net_ram`) on all five games, 31 of 31 runs passed; the symbol files equal a fresh build's; nettest kept T.E., SE and Maximum Hangtime in sync. Not checked: a real controller, two real computers, online play on NBA Jam and NBA Hangtime.

## Phase 2: code inventory

The scripts in Phases 3 to 5 are table-driven, so this phase produces the tables. Output:
one `mods/lib/codes_<game>.lua` per game, with one entry per code:

```lua
{ id = "tournament", label = { es = "...", en = "Tournament mode" },
  original = "111",            -- how the cabinet takes it, shown in the menu
  sym = "pup_tournament", kind = "flag",       -- or "players" for a bit per player
  when = "matchup", conflicts = { ... } }
```

| ID | Model | Task |
|---|---|---|
| 2.1 | Opus | **T.E. 4.0 and SE 5.02** from the sources (`SCORE.ASM`, `PLYR.ASM`, `SELECT.ASM`, `ATTRACT.ASM`). Record for each code the variable it sets, when the game clears it, and what tournament mode overrides. Diff SE against T.E. for added or changed codes. |
| 2.2 | Opus | **Maximum Hangtime 1.3** from the sources (`SELECT3.ASM`, `BB3.ASM`, `PLYR.ASM`, `COMBOS.DOC`). Note the rule that in human against human both sides must enter a number code. |
| 2.3 | Opus | **Hangtime L1.3 / L1.1 and Maximum Hangtime 1.03** (no source). Carry the 2.2 symbols over by opcode pattern; verify each in the disassembly (`tools/dasm`). |
| 2.4 | Opus | **NBA JAM 1993 rev 3.01** (no source). Start from the T.E. patterns for shared code, then disassemble. Slowest item in Part 3; needs the user's `nbajam.zip` in the session. |
| 2.5 | Haiku | Spanish and English labels for every entry; a table of all codes per game in the README. |

**Status:** 2.1 is done: `mods/lib/codes_nbajamte.lua` and `codes_nbajamse.lua` (written by `tools/codes_from_source.py`) list 11 codes each, with the variable, how the cabinet takes it, when it is read, when the game clears it and what tournament mode does to it, plus the secret players (initials and birth date: 61 in T.E., 68 in SE, read from `SELECT2.ASM`). SE against T.E.: the codes are the same (`SCORE.ASM`, `PLYR.ASM`, `SELECT.ASM` differ only in formatting); SE adds the secret players Sub-Zero, Raiden, Reaper, Kongo, Elvis, Scorpion and Reptile, and replaces Ray Gay and I. Thomas with Griffey and Gary Payton. Check: `tools/modtests/codes_te.lua` plays to the matchup screen in `modtest` and enters each code for player 1 as the cabinet takes it; on the owner's program ROMs tournament, maximum power, shot percentage, goaltending, big head, huge head and baby mode set their variable on both games, quick hands on T.E.; `codes_table.lua` loads both tables and finds every symbol. Not explained yet, pinned as seen in `codes_te.expect`: quick hands does not set `stlpower` on SE (same source, instructions and addresses as T.E.); assistance off is never set on T.E. in modtest, and is set on SE with or without the 10 taps (its factory adjustment means off). Not checked in the game: the secret players, expanded rosters and the halftime team switch (`bigroster1`, `team1_switch` are local variables, not in the symbol files).

**Status:** 2.2 is done: `mods/lib/codes_nbamht.lua` (written by `tools/codes_from_source.py` from the 1.3 source, the repository's `SRC/` with `BACKUP/CODE113M/` over it) lists the 13 number codes, read from `SELECT3.ASM`'s `combination_tbl`, and 10 stick and button codes (`BB3.ASM` `#special_moves`). The number code's digits count turbo, shoot and pass presses on the versus screen. Corrections to the table above: a number code does not stay a bit per player; when the versus screen ends (`set_plyrs_powerup_ram`) each variable becomes 0 or 0xF for all four players, and with a human on each team it needs the code from both teams, otherwise from any one player. Tournament mode (111) stays per player, is taken from either side, and is refused with one human. Show hot spots is not in 1.3 (`pup_showhotspots` is only cleared; its code 030 is commented out). The special combo sets ABA ball, outdoor court, shot percentage and big head. Tournament mode clears the gameplay codes and keeps big and huge head, shot percentage, ABA ball, the court and no music. Check: `tools/modtests/codes_mht.lua` builds the inputs from the table and enters each code for player 1 in `modtest` on the owner's program ROM: all 23 set their variable (cabinet player 1 is the game's slot 1); with player 2 on the other team, one side's 025 or 802 is not applied, both sides' is, and 111 is taken from one side (`tournament=2`) or both (`6`). Not traced: the outdoor-court vortex and Rodman's hair colour.

**Status:** 2.3 is done. Hangtime L1.3 and L1.1 do have source after all: the repository's `BACKUP/CODE113L` and `CODE111L` (also 112L, 111M, 112M) over the 1.3 tree build identical to `ROMS/7M_13L`, `7M_11L` (and 7M_12L, 7M_11M, 7M_12M), so their symbol files come from their own `.map` (`tools/hangtime_symbols.sh`); the owner's MAME `nbahangt.zip` is L1.1. Maximum Hangtime 1.03 (the owner's `nbamht.zip`) has none: the new `tools/sym_carry.py` finds the instructions that use each 1.3 name's address in the 1.03 program (other addresses as "any word"), needs two places that agree, fills RAM names between two neighbours that moved by the same amount, and keeps only names a second carry from 1.1 gives the same address: 6383 of 8088 names, each with its proving words. Measured on the five revisions with source (carried from 1.3, compared with their `.map`): 6799 to 6882 names each, 0 wrong. For 1.03, the 31 names the mods use (`jam.lua` and the power-ups) were each checked in the disassembly (`tools/dasm`): the proof is the same instruction as in 1.3 with the new address. The code entry of Hangtime L1.x is the same as Maximum Hangtime 1.3's (`SELECT3.ASM`, `BB3.ASM`, `PLYR.ASM` identical), so `codes_nbahangt.lua` has the same 23 codes. Check: the mod tests on L1.1, L1.3 and 1.03 in `modtest` (events once in order through a whole game, start presses to team select, the overlay, `nba.sym`, every code on the versus screen and the two-team rule): all pass, except that 1.03 has an older set of stick codes: ABA ball also sets the outdoor court, and the outdoor-court and special combos do nothing (recorded in the table as `revisions`). Not checked: the other names of 1.03 one by one.

**Status:** 2.4 is done: `mods/sym/nbajam_13680337.lua` holds 918 names for NBA JAM 1993 rev 3.01 (the owner's `nbajam.zip`): 916 T.E. 4.0 names carried by `tools/sym_carry.py` and confirmed by a second carry from SE 5.02 (0 differ), plus `show_shot` and `assistance_off`, found by hand in the disassembly (`--extra`, each proved by the instruction that writes it). Far fewer than for the Hangtime revisions (916 of 4143): T.E. rewrote much of the 1993 code. `jam.lua` gives NBA JAM 1993 the T.E. family's events. `mods/lib/codes_nbajam.lua` lists its 5 codes, read from the disassembly: shot percentage (15 taps and a stick circle), computer assistance off (10 taps), powerup goaltending (8 taps; T.E. needs 24), quick hands (5 taps, then turbo, pass, shoot and down at tip-off; T.E. only shoot and down) and big head (up, turbo and pass at tip-off). There is no tournament mode, maximum power, huge head or baby mode: T.E. added them. Check in `modtest` on the owner's ROM: a whole game gives each event once, in order (matchup 1907, tip-off 2617, quarters at 11531, 19984, 28144, end 35139, 14-38); shot percentage, goaltending, quick hands and big head set their variable; the T.E.-only codes and T.E.'s quick hands set nothing. Not explained, pinned as on T.E.: assistance off is never set in modtest. Not checked: the secret players (initials) of NBA JAM 1993, and the other carried names one by one.

**Status:** 2.5 is done: every entry of the five `mods/lib/codes_<game>.lua` tables has `label = { es = ..., en = ... }` (the secret players keep their name in both); `tools/codes_from_source.py` holds the Spanish labels and also writes the README section "Cabinet codes" (under Controls: one table per game, from the same lists, between `codes:start`/`codes:end` markers) and `docs/CODES.md` (the secret players of T.E. and SE). Check: `codes_table` now also requires both labels, on all five games (203 mod test runs pass). **Phase 2 is done** (it has no gate of its own; Phase 3's gate reviews the code toggles built on these tables).

Already confirmed from the sources while preparing this roadmap:

**Hangtime and Maximum Hangtime, number codes on the versus screen**

| Code | Effect | Variable |
|---|---|---|
| 025 | Baby-sized players | `pup_baby` |
| 048 | No music during play | `pup_nomusic` |
| 111 | Tournament mode | `pup_tournament` |
| 120 | Fast turbo passes | `pup_fastpass` (bit per player) |
| 273 | Stealth turbo | `pup_trbstealth` (bit per player) |
| 284 | Maximum speed | `pup_maxspeed` (bit per player) |
| 390 | No pushing | `pup_nopush` (bit per player) |
| 461 | Infinite turbo | `pup_trbinfinite` (bit per player) |
| 552 | Hyper speed | `pup_hypspeed` (bit per player) |
| 616 | Shot blocking | `pup_maxblock` (bit per player) |
| 709 | Maximum steals | `pup_maxsteal` (bit per player) |
| 802 | Maximum power | `pup_maxpower` |
| 937 | Goaltending allowed | `pup_goaltend` (bit per player) |

**Hangtime and Maximum Hangtime, stick and button codes on the versus screen:** big head
(`pup_bighead`), huge head (`pup_hugehead`), show hot spots (`pup_showhotspots`), show shot
percentage (`pup_showshotper`), no tag arrows (`pup_notag`), no drift (`pup_nodrift`), no
computer assistance (`pup_noassistance`), ABA ball (`pup_aba`), outdoor court (`pup_court`),
the "special combo" and the vortex on the outdoor court (both to be traced in 2.2).

**T.E. 4.0, held or tapped on the matchup screen:** tournament mode (`plyr_tourn`, which
also resets `special_heads`), maximum power (`plyr_maxpower`), quick hands (`stlpower`),
big heads (`plyrbighead`), baby mode (`baby_flag`), shot percentage (`show_shot`), computer
assistance off (`assistance_off`), plus the tap-count power-ups read from `p1taps` to
`p4taps` and the `secret_1` to `secret_3` processes, which 2.1 must trace. Expanded
rosters and team switching are tap power-ups on team select (`SELECT.ASM`).

## Phase 3: code toggles

One script per game family, `codes_te.lua`, `codes_hangtime.lua`, `codes_jam.lua`, each
driven by its Phase 2 table. Every code is a switch in the menu; codes that the game
stores per player use the `players` option type so each player can be ticked.

How a code is forced: **write the variable at the moment the game would have set it**
(the `on_matchup` end for versus-screen codes), and write it again each frame only for
variables the game itself clears mid-game. Typing the code through injected inputs was
considered and rejected: it works on one screen only, cannot express "player 3 only",
and breaks the both-sides rule in Hangtime.

| ID | Model | Task | Check |
|---|---|---|---|
| 3.1 | Opus | `mods/lib/codes.lua`: the shared driver that turns a table into menu options and writes. Prove it on T.E. 4.0 with tournament mode, big heads and maximum power. | Headless: each variable holds the forced value at tip-off; with every switch off, RAM at tip-off equals an unmodded run |
| 3.2 | Sonnet | T.E. 4.0 and SE 5.02: all remaining codes. | Same check for every entry |
| 3.3 | Sonnet | Maximum Hangtime 1.3: all number and stick codes. | Same |
| 3.4 | Sonnet | Hangtime L1.3 / L1.1, Maximum Hangtime 1.03. | Same, on the user's ROMs |
| 3.5 | Sonnet | NBA JAM 1993. | Same, on the user's ROMs |
| 3.6 | Haiku | "Codes active" line on the overlay at tip-off; README section. | Screenshot |

**Status:** 3.1 is done: `mods/lib/codes.lua` makes menu options of a Phase 2 table (`codes.options`: a flag code is a toggle, a per-player code a players option) and forces the codes that are on (`codes.driver`): it writes each value on every frame from the start of the matchup screen until 60 frames after tip-off, then stops, so the game reads it whenever it looks (the T.E. head size is chosen when the players are created at tip-off, after `plyr_start` has reset `plyrbighead`). `mods/codes_te.lua` (T.E., SE) has tournament mode, big head and maximum power. Check (`tools/modtests/codes_force_te.expect`, `modtest` with `PLAY=1` on the owner's T.E. 4.0 and SE 5.02): each variable holds the forced value at frame 2650 (just after tip-off) and 2900; the big head is the real one: player 1's head image pointer (`ODATA_p` of the head object, read by `head_probe.lua`) is FF824BD0, the one the cabinet code gives, against FF825A50 without; with every switch off the RAM hash at 2650, 2700 and 2900 equals an unmodded run (empty mods folder) on both games. Not checked: the menu in the program with a controller; the effect of tournament mode and maximum power during play.

**Status:** 3.2 is done: `mods/codes_te.lua` has every T.E./SE code. `lib/codes.lua` gained the other kinds: a taps code (goaltending) is a players option that writes the player's `p<n>taps`; huge head writes `plyrbighead` and taps 6; a team code is a toggle for both teams; `"secret_players"` gives `secret_p1` to `secret_p4`, list options of the secret players by name (`codes.secret_list` merges T.E. and SE, whose numbers differ), which write `special_heads[player]`. Writes have a window: the game one (matchup to 60 frames after tip-off), team select (expanded roster: `bigroster<n>` = `team<n>`) or halftime team select (team switch: `team<n>_switch` = 120). `bigroster1` and `team1_switch` are local to SELECT.ASM, so they are found from `special_heads` by the file's `.bss` order (`codes.LOCAL`); the game's own clears at team select start agree (-1 and 0). `codes.options` takes extra conflicts: while tournament mode is on, the codes it blocks in the game are greyed. Checks (`codes_force_te2.expect`, `codes_switch_te.expect`, `codes_probe.lua`, both games): shot percentage, assistance off, baby, quick hands (on SE too, where the entered code does not set it), huge head and goaltending hold 4 s and 20 s into the game; the huge head image is the cabinet code's (FF824FD0); a secret player's attribute table is `spechds_t` + number × 0x170 and the head changes; `bigroster1` is player 1's team on team select; the team switch is 120 for both teams at halftime (frame 40000 run) and not written on the first team select; tournament mode leaves goaltending unforced. Not checked: the menu with a controller; what the expanded roster and team switch let a player do (they need input on team select), and the other effects during play.

**Status:** 3.3 is done: `mods/codes_mht.lua` (Maximum Hangtime 1.3) has the 12 number codes, tournament mode and the stick codes big head, huge head, shot percentage, no tag arrows, no drift, computer assistance off, ABA ball and outdoor court. A number code is a toggle forced as 0xF (what entering it leaves); a per-player code maps the ticked cabinet players to the game's player numbers, which on a two-player cabinet (`TWOPLAYERS`) are 1 and 2 (BB.ASM `plyr_strtb1/2`). Left out: the number code lock (it only stops the icons while a number is entered) and the special combo (its four parts have switches). Codes that tournament mode clears are greyed while it is on. Check (`codes_force_mht.expect`, `codes_probe_mht.lua`, owner's 1.3 ROM): every number code is 0xF and the stick codes 2 for cabinet player 1 and 4 for player 2, 4 s and 20 s into the game, the values entering them gives (`codes_mht.expect`); with tournament on, baby is not forced; with every switch off nothing is forced. Not checked: the menu with a controller; the effects during play; a four-player cabinet (its mapping is from the source only).

**Status:** 3.4 is done: `codes_mht.lua` also runs on Hangtime L1.3 and L1.1 and Maximum Hangtime 1.03, with the game's own table (`codes_nbahangt.lua`, the same codes and labels) and symbols. On 1.03 the switches set ABA ball and outdoor court one each (entering the ABA code there sets both, and the court code does nothing; the forced court holds). Check: `codes_force_mht.expect` runs on all four revisions with the same results as 1.3, and with every switch off nothing is forced. Found on the way: headless runs of the Wolf-unit games are not repeatable (two unmodded runs of the same revision can end with different RAM at frame 4000), so the RAM hash check of 3.3 is dropped for this family; the T.E. one (T-unit) stays. Not checked: as for 3.3.

**Status:** 3.5 is done: `mods/codes_jam.lua` (NBA JAM 1993 rev 3.01) has its five codes: big head, quick hands, goaltending (taps 8), shot percentage, computer assistance off. The game clears `assistance_off` at its own check about 335 frames after tip-off, so `codes.driver` takes a per-code hold (`holds`) and this one is written for 600 frames. Check (`codes_force_jam.expect`, `codes_probe_jam.lua`, owner's rev 3.01): all five hold 4 s and 20 s into the game; player 1's head image is FF8143D0, the cabinet code's, against FF814DD0 without; with every switch off the RAM hash at 2650 and 2900 equals an unmodded run (T-unit, repeatable: two unmodded runs agree). Not checked: the menu with a controller; the effects during play.

**Status:** 3.6 is done: `lib/codes.lua` draws "CODES ACTIVE:" and the English labels of the forced codes (secret players as "P<n> <name>") at the top of the picture for 240 frames from tip-off, wrapped at 46 characters, over a dark box; nothing when no switch is on. `modtest` gained `APP=<program folder>`: the whole game from that folder's ROMs, as the program loads it, so a `SHOT` picture shows the game behind the overlay. Check: `codes_line.expect` (draw counts at frame 2310 with 0, 2 and 6 codes); screenshots on T.E., Maximum Hangtime and NBA JAM from the owner's ROMs with `APP=`, given to the owner (not in the repository or the pull request: they are pictures of the game). Not checked: the running program on Windows. **Phase 3 is done; its gate is next.**

**Gate:** advisor plays through the check output for one game per family and confirms
tournament mode suppresses what it should.

**Gate status:** deferred: the owner merged 3.2 to 3.6 (#47 to #51) on 2026-11-19 and will play the gate checks later with a controller (owed, with R2.2, R2.4, W1 and U1).

**Gate passed (2026-11-23):** the owner verified the Phase 3 gate.

## Phase 4: unlock all hidden players

`unlock_players.lua`, with one implementation per family.

| ID | Model | Task | Check |
|---|---|---|---|
| 4.1 | Opus | Trace how each game admits secret characters: T.E. and SE through `special_heads` and the initials and birthday table; Hangtime through its secret-name and PIN table and the create-a-player `privileges` bits; NBA JAM 1993 by disassembly. Pick the mechanism per game. | Written note in the pull request |
| 4.2 | Sonnet | **Picker mode:** a menu option per player slot, "Normal" or any hidden character by name, applied at team select. No initials needed. | Chosen head and stats are in memory at tip-off |
| 4.3 | Sonnet | **Expanded rosters on** for T.E. and SE (the roster power-up), and **all create-a-player privileges on** for Hangtime and Maximum Hangtime. | Extra roster entries selectable in a scripted run |
| 4.4 | Opus | Make sure nothing here writes NVRAM records: a forced hidden player must not create or alter a saved player record. | NVRAM hash before and after a scripted game is unchanged apart from audits |

**Status:** 4.1 is done (note in the pull request). **T.E. 4.0 / SE 5.02:** SELECT2.ASM compares the initials and birth date entered with `#team_inits` (61 / 68 rows) and stores the row number in `special_heads[player]`; PLYRAT2.ASM then takes that player's attributes from `spechds_t` + number × 0x170 and his head; -1 is a normal player; tournament mode (adjustment or code) resets them. 3.2 already forces it (`secret_p1` to `secret_p4`). **Hangtime / Maximum Hangtime:** the same `special_heads` / `spechds_t`, filled by SELECT2.ASM from `#team_data`, 61 rows of name and PIN (`JAPPLE 7771`, ...), not for a record that is a created player, and not in tournament mode. **NBA JAM 1993:** no source, but the same code (byte for byte around it): the initials table is at FF963740 with 13 rows, 11 of them T.E.'s first rows in the same places and two of its own (row 10 `HOW` 07/15 and row 12 `TON` 07/03, where T.E. has Lasko and Mednick); `special_heads` is 010F8BA0 and `spechds_t` FF89FBB0 with 0x140 per row (not in `nbajam_13680337.lua` yet). Checked in modtest: writing 0, 3, 10 or 12 there from the matchup screen gives player 1 the table entry FF89FBB0 + n × 0x140 and another head. **Mechanism chosen for 4.2:** write `special_heads[player]` from the matchup screen to just after tip-off, as `lib/codes.lua` does, on every game; names from the tables (T.E./SE comments; Hangtime's table comments; the two NBA JAM 1993 rows only by their initials, since nothing names them). **Hangtime privileges (4.3):** not a global switch: `PR_PRIVILEGES` (7 bits, two may be ticked) is a field of the player's record, read in play from the in-RAM record of `player_data[player]` and only when the record is a created player (value > 0). Bits: 0 no tag arrow, 1 stealth turbo, 2 big head, 3 "HA" (not traced yet), 4 big head for the drone teammate, 5 super auto-rebound, 6 smarter drone. Forcing them means writing the in-RAM record, which the game saves to NVRAM at the end of a game, so 4.3 must restore it before that (4.4).

**Status:** 4.2 is done: `mods/unlock_players.lua` (all five games) has an option per player, Normal or a hidden player by name, from `lib/hidden.lua`: T.E./SE from the code tables, NBA JAM 1993's 13 rows (two named only by initials), Hangtime's 61 rows (L1.1, L1.3 and Maximum Hangtime 1.3 have the same table in the ROM) and Maximum Hangtime 1.03's own 64 (four staff rows of its own, no Spud Webb; told apart by where its table is). It writes `special_heads[player]` from the matchup screen to 60 frames after tip-off. `nbajam_13680337.lua` gained `special_heads` and `spechds_t` (`--extra`, proved by the instruction that uses each). Check (`unlock_players.expect`, `hidden_probe.lua`, owner's ROMs of all seven revisions): the player's attribute table at tip-off is the chosen row of `spechds_t` (0x170 a row on T.E./SE, 0x140 on NBA JAM 1993, 0x1F0 on Hangtime, 0x200 apart on 1.03); a name the game lacks is skipped; with Normal nothing is written. Not checked: the menu with a controller; the heads on the Wolf-unit games (the probe's head offset is the T-unit one).

**Status:** 4.3, first part (T.E. expanded rosters) is done: `unlock_players.lua` option `expanded_rosters` writes `bigroster<n>` = `team<n>` on team select (addresses confirmed from the team select setup, which clears `special_heads+30h`, then `+40h`, `+50h` and the rest in source order). Check (`roster_te.expect`, `roster_probe.lua`, owner's T.E. 4.0): turbo on team select for six cursor positions; off, every team wraps after pair 5; on, teams 21 and 24 reach pair 11 and team 22 pair 19 (team 20 has no more players). **SE 5.02 is left out (owner's choice):** its ROM, unlike the released SE source, asks the operator adjustment `ADJROSTER` (29) first and opens the rosters cleanly only when it is 0; with it on, the power-up path pops a register twice and never reaches the extra players (the cabinet code too, as far as read); the adjustment is read from NVRAM, which these scripts do not write. On SE the switch only logs that. **Skipped (owner's choice, 2026-11-19):** the Hangtime create-a-player privileges, the second part of 4.3 (they only act on a loaded created-player record, which the game saves after a game; see 4.1).

**Status:** 4.4 is done: `nba.write8/16/32` refuse NVRAM (0x01400000-0x014FFFFF, both boards) with an error, so no script can write a record, an audit or an adjustment (luatest check). `modtest` gained `NVHASH=<frames>`: an NVRAM hash, the byte ranges changed since the first of those frames, and the last one. On T.E. the NVRAM is one flat block (`SET_PAGE` only changes a RAM copy on the T-unit): audits first (98 x 6 words, dump bytes 0-497h), the packed player records later (2Ah bytes each, from 1004h). Checks, owner's ROMs: a whole scripted game with `unlock_players.lua` forcing hidden players leaves the NVRAM after the audit area exactly as the same game without (`nvram_unlock.expect`, `records_probe.lua`: T.E., SE, NBA JAM 1993), **Corrected in 5.3:** the initials case claimed here (`nvram_initials.expect`, `initials_probe.lua`) was not shown: "AAA" entered from the cursor's first place is not stored (the initials stay -1), and that game ended after one quarter for want of credit, before the record save; the test is replaced by `records_unlock.expect` (5.3), which plays whole games with initials BBB. Not covered: the Wolf-unit games byte for byte (their headless runs are not repeatable), though the write guard holds there too. **Phase 4 is done** (4.3 privileges skipped); it has no gate of its own.

## Phase 5: handicap

`handicap.lua`: a head-start score for each team, 0 to 50, applied once at tip-off.

| ID | Model | Task | Check |
|---|---|---|---|
| 5.1 | Opus | Write `scores` at `on_game_start` and find what else the game derives from it (quarter score table `kp_qscrs`, the scoreboard refresh, the catch-up logic that reads the point gap, the end-of-game stats). Decide whether head-start points appear in the first-quarter box score. | Scoreboard shows the head start at tip-off; final stats screen is consistent |
| 5.2 | Sonnet | Menu: "Team 1 head start", "Team 2 head start", and "Only against the CPU" so it can stay on without affecting two-player games. Port to all games. | Headless on every supported game |
| 5.3 | Sonnet | Records protection: a game played with a handicap, or with any power-up script, does not count toward player records and win streaks. Offer it as a switch, default on. | NVRAM record unchanged after a scripted win |

**Status:** 5.1 is done (T.E., SE): `mods/handicap.lua` writes `scores` (team 1, team 2) once, 60 frames after tip-off, and only when both are still 0. **Found:** not before tip-off: `plyr_setseq` stops the game (`LOCKUP`, `trap 29`) when the tip-off sequence starts with a score that is not 0. The scoreboard digits are objects whose image the game sets only when someone scores (`prt_top_scores`: `score_imgs[team]` `OSAG` = `LED_0[score]`); the script sets them the same way, with both addresses read from the start of `prt_top_scores` and checked against `scores`. **Decided:** the head start is real points: it shows in the first-quarter box score (the game takes quarter 1 as the score at the end of the quarter), the quarters still add up to the final score, no player is credited with it on the final stats screen, and the late-game speed-up for the losing team (`PLYR.ASM`, under 50 seconds) and the audits see it as score. Check (`handicap.expect`, `score_probe.lua`, owner's T.E. 4.0 and SE 5.02): scoreboard 12-30 at tip-off; quarter table and final score consistent through a whole game to the end-of-game screen; nothing written with no head start; screenshots of the scoreboard and the final stats (`APP=`) given to the owner. Not checked: the menu with a controller.

**Status:** 5.2 is done: `handicap.lua` runs on every game and has "Only against the CPU" (`cpu_only`, on by default): a team gets its head start only when `PSTATUS` shows nobody on the other team (bits 0-1 team 1, 2-3 team 2). The scoreboard addresses are now found by pattern from `prt_top_scores`: the `score_imgs` load just before the `scores` load, `LED_0` at the first ADDI after it (Hangtime caps the score at 151 first, so the offsets differ); NBA JAM 1993 has no `prt_top_scores` symbol, so it is found by its first instructions (FF900490, the same code as T.E.). Check (`handicap.expect`, all seven revisions, whole games): scoreboard 12-30 with the option off and 12-0 with it on (player 1 is a person on team 1); every game reaches the end-of-game screen; the quarters add up to the final score (pinned on the T-unit games; seen on all four Wolf-unit revisions, whose runs vary); nothing written with no head start. Not checked: the menu with a controller; a game with people on both teams (the option then gives nothing, by the same `PSTATUS` test).

**Status:** 5.3 is done (T.E., SE, Hangtime; not NBA JAM 1993, whose symbol file does not name the player records): `mods/lib/records.lua` and a "Protect records" switch, on by default, in `handicap.lua`, `unlock_players.lua`, `codes_te.lua`, `codes_mht.lua` and `codes_jam.lua`. A game the script changed (a head start given, a hidden player forced, a code on) is marked; from the end of the fourth quarter (or overtime) until attract mode the guard sets `PR_INIT1` (T.E./SE) or `PR_NAME1` (Hangtime), the fifth word of each player's in-RAM record, to -1, so `save_player_records` skips every player (T.E. saves only when it is not negative, Hangtime only when it is above 0). Nothing is written to NVRAM. As agreed with the owner, the game still ages every saved record by a game ("last played") after any game. **Found on the way:** the save comes before the end-of-game screen (`GAMSTATE` 8), so the guard acts at the end of regulation; in free play two start presses at the join buy one quarter only, and a game cut short that way never reaches the save; "AAA" from the cursor's first place is not stored. Check (`records_protect.expect` with `handicap.lua`, `records_unlock.expect` with `unlock_players.lua`, `record_win_probe.lua`, owner's T.E. 4.0 and SE 5.02): two whole games as player 1 with initials BBB; with the switch off the record BBB loads on the next team select counts each game (1, then 2); with it on it stays at 0. Not checked: Hangtime (the same guard; its record test would need its name and PIN entry scripted); a win (BBB lost both games here despite 50 points; wins and win streaks are kept by the same skipped save).

## Phase 6: more scripts

Ordered by value for effort. Each is a separate small pull request, Sonnet unless marked.

**Rules and game flow**

| Script | What it does |
|---|---|
| `operator_settings.lua` (Opus first) | Every operator adjustment from the service menu (difficulty, game speed, head size, tournament default, hot spots, and so on) as menu options, without entering the test menu or changing NVRAM |
| `cpu_difficulty.lua` (Opus) | Drone skill level, and a switch for the rubber-band catch-up ("computer assistance") separate from the game's own code |
| `fire_rules.lua` | Baskets needed to catch fire (the game's `ball_numforfire`), always on fire, never on fire, per team |
| `turbo_rules.lua` | Infinite turbo per player on the games that have no code for it; turbo drain and refill rate |
| `rules.lua` | Shot clock off or its length, goaltending off, injuries off (T.E.), substitutions always offered |
| `full_game.lua` | A started game is paid through all four quarters, so no buy-in screens between quarters |
| `target_score.lua` | First to N points wins, and an optional mercy rule |
| `fast_boot.lua` | Skips the power-on ROM and RAM tests and goes straight to attract mode |
| ~~`skip_screens.lua`~~ | Dropped: the initials timer is already in `no_select_timer.lua`, halftime clips are off in the T.E. code or with the `video_clips` setting, and the Hangtime trivia contest is an operator setting |

**Practice and analysis**

| Script | What it does |
|---|---|
| `practice.lua` | Frozen game clock, no shot clock, optional idle opponents, instant ball reset on a button |
| `show_info.lua` | Always-on shot percentage, turbo values, on-fire counters and an input display on the overlay |
| `stats_export.lua` (Opus for the API) | Writes the box score of each finished game to `stats/` as CSV and JSON. Needs a new write-only, folder-limited `nba.save()` |
| `cpu_vs_cpu.lua` | Full four-quarter game between two CPU teams for watching or streaming |
| `hitboxes.lua` (Opus first) | Fighting-game style boxes on the overlay: each player's body box, the reach used for steals, shoves and blocks while the move is active, the ball, the rim and the goaltending zone. Colours per type, a switch for each, and frame-step while paused. Opus traces the collision code (`COLL2.ASM` in T.E., the player and ball collision routines in Hangtime) and the world-to-screen projection; Sonnet ports it to the other games |

**Convenience**

| Script | What it does |
|---|---|
| `auto_initials.lua` | Enters each player's saved initials and PIN at the record screen through `nba.press`, so records load without typing |
| `random_matchup.lua` | Random team and player pairings, with an option to exclude teams |
| `sound_options.lua` | In-game music off and announcer off on games that have no code for them |

**Down the road: Fantasy Draft**

`fantasy_draft.lua` is the largest script in Part 3 and comes after everything above,
because it depends on the picker from Phase 4, the events from 1.5 and netplay sync from 1.7.
The draft happens inside the game session, and it has three ways to play:

* **Versus, offline:** 2 to 4 people at one machine draft, then play each other.
* **Versus, online:** the same over netplay.
* **Ladder, offline:** one or two people on the same side draft a pair, then take it
  through the game's normal run against every CPU team, exactly as a stock team would:
  the same opponent order, defeated-teams tracking, difficulty ramp and ending.

| ID | Model | Task | Check |
|---|---|---|---|
| 6.F1 | Opus | Trace how a selected team becomes two players on court: the roster tables, attribute tables, head and body art pointers, name plates and announcer name calls. Decide what can be mixed freely (any two players on one side) and what cannot (for example uniforms and team name on the scoreboard). | Written note; a hand-made mixed pair plays a headless quarter with correct heads, names and stats |
| 6.F2 | Opus | Draft screen shown in game, in place of team select: 1 to 4 drafters, snake order, a pick timer, the full player pool with attributes, hidden characters included when `unlock_players.lua` allows them. Picks are made with the normal controls. | Scripted four-player draft ends with four distinct legal picks |
| 6.F3 | Sonnet | Options: draft order (random, loser picks first, fixed), pool (current rosters, expanded rosters, everyone), no duplicate players, and saved draft results that can be replayed. Port to every game. | Headless on each supported game |
| ~~6.F4~~ | Opus | Netplay: the draft runs in lockstep as part of the game's input stream, so all peers see the same picks. | `nettest` draft with four peers, equal hashes |
| 6.F5 | Opus | **Ladder mode.** Trace how the game tracks the run against the CPU: the teams-defeated record tied to the player's initials, the next-opponent choice, the difficulty ramp and the end sequence. Make a drafted pair count as one entrant in that run, kept for the whole ladder (the pair is stored with the script's settings, not in the game's NVRAM record format). Options: CPU opponents keep their real rosters, or the CPU drafts too from what is left. | Scripted run: drafted pair wins two games in a row, the second opponent is the one the stock game would pick, and the pair is unchanged |
| 6.F6 | Sonnet | Ladder save slots: several drafted pairs, each with its own progress, resumable from the mods menu. Port to every game. | Quit and resume mid-ladder in a headless run |

Each script gets the same treatment as Phase 3: symbols from the table, a headless
expectation, both languages, the README list updated by Haiku.

**Status:** `operator_settings.lua` is done (T.E., SE). The game reads every adjustment through `GET_ADJ`, which reads NVRAM with `CALLA RC_LONG`; when an option is set, the script points that call at a 13-word routine of its own in the FFFF fill after the program (FFFE0000, patched in memory at load with `nba.rom_write16`, never in a file) with a 64-word table: the value + 1, or 0 for "read NVRAM as before". It touches only A0 and A1 (saved by `GET_ADJ`); a first version that used A14 broke SE's team select, which keeps the pair number there across the call. Options: the nine game adjustments of T.E.'s service menu, with the menu's values and names (computer assistance and tournament mode store 0 for "enabled"), and on SE adjustment 29, which in SE 5.02's ROM (not its released source) opens every team's extra players when 0: the SE case 4.3 left out. Check (`operator_settings.expect`, `op_probe.lua`, `operator_rosters.expect`, owner's ROMs): nothing patched and the RAM hash equal to an unmodded run with nothing set; head size 2 gives every player the big head; the game timer runs slower at speed 1 and faster at speed 5 than with the game's setting on T.E. (on SE speed 5 equals the game's setting, probably the test NVRAM's value); SE expanded rosters reach pairs 11 and 19. Not checked: what difficulty, tournament mode, credits, win bonus, attract sound and free play change in play; the menu with a controller.

**Status:** `cpu_difficulty.lua` is done (T.E., SE). Each player process has `plyr_d_skill` (PDATA+0x360, +0x460 from the process) and `plyr_ptsdown` (+0x440). DRONE.ASM sets the skill again and again in play from the difficulty adjustment, the quarter and the score gap, so the computer improves when behind; `plyr_ptsdown` (the points the team is behind) feeds the catch-up, given to computer players always and to people unless assistance is off (PLYR2.ASM). The script holds `plyr_d_skill` of the computer players (no person in that `PSTATUS` slot) at the chosen value, -15 to +15, and with "Catch-up help" off holds `plyr_ptsdown` at 0 for all four; it marks the game for "Protect records". Check (`cpu_difficulty.expect`, `cpu_probe.lua`, whole games): with the game's settings the opponents sit at -15 (T.E.) or -6 (SE), the teammate at 0; with the option every computer player holds the value and player 1 never; catch-up off holds 0 for all. Not shown: an effect on the score (single games do not follow the skill); the menu with a controller.

**Status:** `fire_rules.lua` is done (T.E., SE). The game counts a player's baskets in a row (`ballnumscored`, `ballpnumscored`) and sets `plyrnumonfire` (one player, or -1) at 3, or 4 after a first fire; the 3 and the 4 are instruction constants (`SUBK 3` / `SUBK 4` after the load of `ballnumscored`, PLYR2.ASM, one match on each game), which the script changes in memory for "Baskets to catch fire". "Always on fire" keeps `plyrnumonfire` on a player of the team; "Never on fire" keeps the team's count at 0 (clearing `plyrnumonfire` alone is undone the next frame, the first version showed it). The game is marked for "Protect records". Check (`fire_rules.expect`, `fire_probe.lua`, whole games): the game's rule 1-2 fires a game, 1 basket 8-9, 8 baskets none; always: that team on fire nearly the whole game, the other never; never: that team 0 frames on fire. The real roadmap name `ball_numforfire` is a ball process field the game does not use (its write is commented out). Not checked: the menu with a controller.

**Status:** `turbo_rules.lua` is done (T.E., SE). The meter is in each player's PxDATA block (GAME.EQU: `ply_turbo` +0x40, 0x2F full; `ply_turbo_dl` +0x50; `used_turbo` +0xE0; the lit-up image at `ply_meter_imgs`+0x40, whose `OFSET` hides the used part); the player process points at it (`plyr_PDATA_p`, +0x130). "Infinite turbo" keeps the ticked players full as `refill_turbo` does; "Turbo drain" changes the `MOVK 8,A2` that sets the frames per unit (PLYR.ASM, one match on each game, in memory); "Turbo refill" Fast adds a unit every 4 frames to a meter not in use, as `replenish_turbo` does, and Instant fills it. Marked for "Protect records". Check (`turbo_rules.expect`, `turbo_probe.lua`: player 1 holds turbo for 600 frames): infinite stays full; drain every 32 frames keeps it nearly full where the game's rate empties it (SE 0); every 2 frames empties it faster on T.E.; on SE fast and instant refill are back to full 180 frames after release where the game's refill reaches 38 of 47. Single runs vary (the meter only drains while running), so the values are pinned as measured, not as a rate. Not checked: Infinite turbo for players 2 to 4 (same code); the menu with a controller.

**Status:** `rules.lua` is done (T.E., SE) without substitutions. Shot clock: each possession `shot_clock` starts a `clock24` process (`sc_proc`) with `shotimer` = 1,0 (tens, ones); it waits about 14 seconds, then shows and counts that down, so 24 = 14 + 10; "Off" holds 1,0 while a clock runs, a length sets length - 14 when a new clock starts. Goaltending: the game lets a player with the goaltending code (24 taps) get away with a goaltend 70% of the time (PLYR2.ASM `CMPI 24` / `JRNE` / `MOVI 700` / `RNDPER`); "not called" makes the `JRNE` a `NOP` and 700 a 1000, in memory. Injuries: `seq_injury` (it adds to the injury stat) returns at once. Marked for "Protect records". Check (`rules.expect`, `rules_probe.lua`, whole games): off holds the clock at 10, 35 seconds starts each clock at 21, injuries off keeps every injury stat at 0 (the game's own up to 39-47). Not shown: the goaltending change in play (the game reaches that check rarely; none of the test games did, an unchanged game shows it); substitutions (how T.E. decides to offer them is not traced, so there is no option for it); the menu with a controller.

**Status:** `full_game.lua` is done (every game). The game keeps the quarters each player bought in `qtr_purchased`; its own `monitor_fullgame` treats 4 as a bought full game (purchased bit, full timer, "full game purchased" plaque). The script writes 4 for each joined player (`PSTATUS`) outside attract mode. Credits are not touched; the game counts the game in its own "full games purchased" audit. Check (`full_game.expect`, `fullgame_probe.lua`, all five games: join with two start presses, which buy one quarter): without the script the game ends after the first quarter, with it all four quarters are played. Not checked: Hangtime L1.3 and Maximum Hangtime 1.03 (same symbol); a four-player game.

**Status:** `target_score.lua` is done (every game). When a team reaches the target, or leads by the mercy margin, in play, the script makes the quarter the fourth (`gmqrtr` 3, never lowering it) and sets `game_time` to a tenth of a second, held there until the game's own clock runs it out: the game then ends through its own end-of-game screens with that score. Found on the way: written once, a quarter that ended on its own at that moment started a fresh fourth quarter (SE); set to 0, Hangtime's clock never ended the quarter (it ends one only when it ticks down to 0 itself). Marked for "Protect records". Check (`target_score.expect`, whole games, all five games): first to 11 and mercy 10 end the game at the triggering score and reach the end-of-game screen. The quarter table puts the points of the shortened game in the quarter that was played. In overtime the clock is held in that period instead (the first version held it only in the fourth quarter and would have done nothing). Check in overtime (`target_score_ot.expect`, `ot_probe.lua`: regulation held tied at 73-73, overtime bought with one start press): without a target overtime is played out (T.E. to frame 43296), with "first to 75" the game ends as soon as a team reaches 75 (T.E. at 36636; NBA JAM 1993, Maximum Hangtime and Hangtime likewise). Not checked: SE in overtime (a basket counts at the buzzer in every run there, so regulation never ends tied); the menu with a controller.

**Status:** `fast_boot.lua` is done (every game). The power-up self-test is already off with the program's default DIP switches; what is left is `POWERCMOS` (DIAG.ASM), which shows the version and coinage and then waits in a fixed loop (`MOVI 200H,A0` ... `DSJS A0,CTMP_WAIT`). The script makes that count 1. After a blank NVRAM the game instead waits for a button; with "Error prompt: Continue" the script makes the `JRZ CTMP0` before the loop a `JRUC`. Measured with `boot_probe.lua` (first process created) from a valid NVRAM (new modtest option `NVPREP`): attract mode at frame 5 instead of 60 on the T-unit games, 210 instead of 375 on the Wolf-unit games with program ROMs only (52 instead of 217 with the full ROM sets). Screenshots confirm the title screen. The script acts only at power-on, so it needs a reset after it is turned on.

**Status:** `practice.lua` is done (every game) for the game clock and the shot clock. The script keeps `game_time` at its value from the first frame of play in each quarter, so the quarter never ends, and holds `shotimer` at 1,0 while a shot clock runs (as `rules.lua`). Measured over 16000 played frames on all five games: the clock stays at 3:00.0 in the first quarter and the shot clock never runs out; without the script the shot clock runs out by frame 3594 to 7224. Not done: idle opponents and a ball reset on a button. The script API has no way to read a button, and stopping the computer players needs the drone code traced.

**Status:** `show_info.lua` is done for T.E. and SE: field goals with percentage (from `player_stats`; dunks are counted as 2-point shots, checked against the score), threes, the turbo meter (`ply_turbo`) as a bar, and the baskets in a row (`ballnumscored`) or ON FIRE (`plyrnumonfire`). Drawn on the overlay only, during play only (checked: 5 draws in play, 0 in attract). Not done: the input display, since the script API has no way to read a button; and the other three games, whose fire and stat symbols are not mapped.

**Status:** `stats_export.lua` is done for T.E. and SE, with the new `nba.save()`: a script can write only into `stats/` next to the program, plain file names ending .csv, .json, .jsonl or .txt, at most 1 MB a call and 16 calls in 600 frames, and cannot read files back; `{ append = true, header = h }` adds to a file (up to 64 MB). `nba.date()` gives the local time for the rows, nil online. At the end-of-game screen (GAMSTATE 8 after play) the script appends one CSV row per player and one JSON line per game: date, game number, periods, team names (from the ROM's team name list in RECORD.ASM, found by its first name), score, and each player's points, shots, threes, dunks, free throws, rebounds, assists, steals, blocks and human or CPU. Checked on whole games on both: the players' points add up to the score, and the teams match the match-up screen. The other three games are not done: their stat and team-name tables are not mapped.

**Status:** `cpu_vs_cpu.lua` is done (every game). The attract-mode demo is only a 60-second show (ATTRACT.ASM `demogame`), so the script starts a real game from attract mode with `nba.press` (Start for player 1, a coin if that starts nothing, then Shoot through team select and initials; "Random" moves the team cursor first while `in_team_select` is set, which NBA JAM 1993's symbols lack). During play it clears `PSTATUS`, so the drones run all four players; between quarters it puts the bit back, because with no player in the game it ends after the first quarter (measured). Measured from power-on with nobody at the controls: a whole game to its end-of-game screen on all five games (Hangtime into overtime), then the next one, with `PSTATUS` 0 again in attract mode. Records are protected through `lib/records.lua`. Not in online games.

**Status:** `hitboxes.lua` is done for T.E. and SE. It draws what the game tests, in world units, projected the way NDSP1.ASM `dma_objlst` draws 3D objects (screen x = (X − (WORLDTLX + 200)) · (Z − 75) / 819.2 + 200, screen y = Y − WORLDTLY + 3/8 · (Z − 894) + 76). Body box: `plyr_chkpcollide`, ±3/8 of the image width (1/4 for large art) and ±13 (or the image's ICBZ) in Z. Ball reach: `ball_chkpcollide`, ±half the image width and a Z distance from `PAT_DEFSKILL` (tbl1, tbl2 for a low, slow ball); a steal is that touch during STEAL_SEQ (43), a block during BLOCK_SEQ (17). Push reach: `seq_push`, an opponent within 50 and within 90 degrees of the facing (`plyr_dir`, 0 = −Z, 32 = +X). Rims at HOOPLX/HOOPRX, HOOPY, Z 1170. Checked by eye in screenshots: the boxes sit on the players, the push arc appears during a push, the rim marks sit on the rims. Not done: the hand box used for a block's swat (IANI2X with tbl4) and the other three games.

**Status:** `auto_initials.lua` is done for T.E. and SE (they ask for initials and a birthday, not a PIN). Options per player: three initials, the month and the day, and which players it enters for. It presses the player's own controls (`nba.press`). Where the cursor is comes from the record itself: while a choice is being made the game keeps the cursor's place in that field (SELECT.ASM `save_selection`: `player<n>_data` PR_INIT1 to PR_DAY, -1 until reached); the grids are from SELECT.ASM (letters 4 a row, then space and delete; months 2 a row; days 4 a row; no wrap). Check (`auto_initials.expect`, `initials_auto_probe.lua`, owner's ROMs): after YES the record fields hold CAT, March 5 (2 0 19 2 4) and the default BBB, January 1 (1 1 1 0 0) on both games; with only player 2 chosen nothing is entered for player 1. Not done: Hangtime's name and PIN entry, NBA JAM 1993; not checked with players 2 to 4, or by eye.

**Status:** `random_matchup.lua` is done for T.E. and SE. On the first team select of a game (not at halftime) it picks a random team for the players' side, the computer's or both (never the same twice, never an excluded one: a toggle per team) and a random pair of that team's players (the rows of SELECT2.ASM `player_heads` that are not empty, 0 to 5), and holds them in `team1`/`team2` and `tm1set`/`tm2set` while team select is on; a button press takes them. Picking the computer's team marks the game for "Protect records". Check (`random_matchup.expect`, `matchup_probe.lua`, owner's ROMs): at tip-off player 1 has Chicago with pair 0 when every other team is excluded; with Both and only Chicago and Boston left, the teams are those two; with Computer only team 2 is picked. Not done: the other three games; not checked: two- and four-player games, by eye.

**Status:** `sound_options.lua` is done for T.E. and SE (Hangtime and Maximum Hangtime have a no-music code already). It changes sound tables in the ROM when the game loads (SOUNDS.ASM `snd_play`: priority word with the channel in bits 8-10, time, code). Music off: the tables of the quarter and overtime tunes (`{ F3FF, 8, 002/006/007/008/00B, 0 }`, 13 on each game) send the game's own `musicoff_snd` code. Announcer off: every channel-1 table with a speech code 100-1FF sends 17F instead (369 on T.E., 389 on SE), except the referee's whistle (148). 17F was chosen with `sndlog play` (new `w<n>` wait): it plays nothing and leaves the music running, while a real speech code plays over it. `modtest` gained `SOUND=1`, which logs each sound code sent. Check (`sound_options.expect`, owner's ROMs, a game into play): with both on, the Q1 tune 002 and "Here's the tip" 18D are sent; music off: 002 is not; announcer off: 18D is not, 17F and the whistle 148 are. Not checked: listening to it in the program; whether a matched word outside a sound table was changed (the match requires a channel-1 priority word, a time under 400h and a code 81xx); NBA JAM 1993.

**Status:** 6.F1 is done (T.E., SE; note in the pull request). A player on court is one ROM entry: `player_names` (SCORE2.ASM), 27 teams x 20 pairs x 2 name pointers, picked by `team1`/`team2` and `tm1set`/`tm2set`. The name pointer's place in `name_sort` (SELECT.ASM) gives the attribute table `ATL_t` + place x 368 bits (PLYRAT2.ASM `plyr_getattributes`), and that table holds the ratings, the body scale, the flesh, uniform and trim palettes and the head (`PAT_HEADT_p`, also `getwindowhead`); the announcer's name and pass calls come from the same place (SPEECH.ASM: `name_speech`, `pass_speech` + place x 64). A hidden player overrides it per slot through `special_heads` (`spechds_t`). **Mixed freely:** any two players on a side, by writing the two name pointers of one pair (the same player on both sides too). **Not mixed:** the team name, logo, court and scoreboard come from `team1`/`team2`, so a drafted side needs a host team; uniforms come from each player's own attribute table, so a mixed side wears two uniforms; the ROM change applies to that pair everywhere (team select, attract mode) until it is put back; for the computer's side the game draws its own `tm2set` at the end of team select (and keeps fixed pairs for Dallas and Philadelphia), so the pair must be held. Check (`mixed_pair.expect`, `mixed_pair_probe.lua`, owner's ROMs): Chicago's first pair made Atlanta's first player and Utah's first; at tip-off and at the end of the first quarter both players' attribute tables and name calls are those players' (places 0 and 85 on T.E., 0 and 86 on SE), and the quarter ends normally (3-12 and 4-13, the team's points those of the two). Not checked by eye: heads, uniforms and name plates on screen.

**Status:** 6.F2 is done for T.E. and SE, offline: `fantasy_draft.lua`, with `lib/draft_pool.lua` (the 92 players in `name_sort` order, checked against the ROM at load) and two new calls: `nba.input(p)` gives a player's buttons in the frame just run, `nba.hold(p, frames)` keeps them (coin excepted) from the game; both act on the final inputs (`mod_manager::take_inputs`, after the online merge). On the first team select the joined players draft on the overlay (name and six ratings from the attribute table: shooting, dunks, blocks, steals, passing, power), in snake order, each for his own place and an empty teammate place; a side with nobody keeps its team's players; a pick timer (10 to 60 seconds) takes the player under the cursor. While drafting all players' buttons are held and the team select countdown is off. Then each side's chosen team plays with its first pair made the drafted players (`player_names` in the ROM, 6.F1), held through the game and put back in attract mode; the game is marked for "Protect records". Check (`fantasy_draft.expect`, `draft_probe.lua`, owner's ROMs): four players join and draft four different players in order 1 2 3 4, and at tip-off the four on court are the drafted ones (places 1 0 4 3); `luatest` (77 checks) reads held buttons and checks the game does not get them. Not done: hidden players in the pool, online (6.F4), the options of 6.F3. Not checked: with a real controller, the halftime team select.

**Status (2026-12-30, the draft after the team choice):** the owner found the draft came too late. Cause, from his own replay: 6.F2 started the draft 120 frames into team select and held only the buttons, not the game, so with a team already picked the matchup screen and the tip-off ran behind the draft, and the drafted players were not on court. Now each side picks its team first and the game waits on team select: `team_selection` (SELECT.ASM) goes on when `exit_status` is 0, one bit for each side still choosing, and the script keeps a bit of its own (0x100) set until the last pick. The address is found by the code of `team1_cursor` and `team2_cursor`, as `exit_status` has no public name. The page is a grid of faces (`player_heads`, `our_heads`) with a card of the eight ratings of `player_attribs`; a hidden player's, which the game shows as "?", are worked out from his attribute table by the steps the other 92 have. New call `nba.image` (`rom_art::read_picture`). The left side now uses its team's first pair and the right side the second, so two sides with the same team keep their own players, and `player_heads` is changed with `player_names`. Check: `fantasy_draft.expect` (seven runs on each game: the matchup screen always after the draft, the drafted four at tip-off), `luatest` (`nba.image`). Not checked: with a real controller.

**Status (2026-12-31, the draft waits for the players):** the owner found that the draft picked and went into the game too fast. Cause, from his log: the first pick came 0.07 s after the draft opened (a Shoot still being pressed from team select; only a button held at that moment was ignored), the second was made by the 10-second timer, and the last pick started the game. Now: a start page, 45 frames without Shoot at the start of each turn (longer while it is being pressed), Shoot twice to draft, a clock box and bar, and a review page without a time limit (Shoot plays, Pass drafts again); the picks are saved only when it is left. Found on the way: `lib/draft_pool.lua` had T.E.'s list for both games, but SE's `name_sort` has five other players and another order, so most names in the text were wrong on SE; each game has its own list now, checked at load against the names' symbols. Checks: `fantasy_draft.expect` setups 5 to 8 (nobody presses; nobody picks without a limit; the timer picks all four and the game still waits; Shoot over and over).

**Status:** 6.F3 is done for T.E. and SE; the port to the other three games is not done (their player tables are not mapped: NBA JAM 1993 has no source, Hangtime builds players from records). New `nba.load(name)`: reads back a file in `stats/` by the rules of `nba.save`, at most 1 MB; nil in an online game. Options of `fantasy_draft.lua`: order Fixed, Random, or Loser first (the script saves the losing side at each end of game, `stats/<game>_draft_loser.txt`); pool Team rosters (the players of the 27 teams' pairs 0-5), All players (the 92 of `name_sort`, with the players the expanded rosters add), Everyone (and the hidden players of `lib/hidden.lua`, put on court through `special_heads` from the matchup screen to a second after tip-off, as `unlock_players.lua` does); Same player on both sides; Draft: New, or Replay the last (`stats/<game>_draft_last.txt`, written after every draft, with every draft also added to `stats/<game>_drafts.jsonl`). Check (`fantasy_draft.expect`, six runs on each game, owner's ROMs): the 6.F2 draft unchanged; a saved draft of Karl Malone and John Stockton is replayed without drafting and they are on court at tip-off; with team 2 saved as the loser the order is 3 4 1 2; with nobody moving the cursor and both sides allowed the same player, player 3 takes the player player 1 took while player 2 (same side) cannot and his timer takes the next; Everyone and Team rosters finish a draft; `luatest` (78 checks) reads a saved file back. Not checked: a hidden player on court after a real draft (the mechanism is the one `unlock_players.expect` checks), with a real controller.

**Status:** 6.F4 (online draft) is put off to a later release, at the owner's decision. `fantasy_draft.lua` says so and does nothing in an online game. `nba.input` and `nba.hold` already act on the merged online inputs, so the draft can be made to run in lockstep later.

**Status:** 6.F5 is done for T.E. and SE: `fantasy_draft.lua` option Mode: Ladder. Trace: the run against the computer is `PR_TEAMSDEF` in each player's in-RAM record (RECORD.ASM; one bit a team beaten, loaded from NVRAM with the initials, saved with them); `select_teams` (SELECT2.ASM), run just after team select, gives the computer's side the first team of `team_orders` (the weakest first, read from the ROM) not in the human side's mask, only for players with initials, and with all 27 beaten a random team with a hidden "superstar"; a win ORs the opponent's bit in (RECORD.ASM, except the top five teams against a human); the difficulty climbs with that order, and `strongmen` marks a grand champion. The ladder: a drafted pair (one side against the computer) with its own mask in `stats/<game>_ladder.txt`, written into the side's records between team select and the matchup screen (with initials 0 for a player who has none), so the game itself picks the opponent; a win adds the bit; the next game replays the pair without drafting; the game is never saved to the records. Option Computer drafts too: the computer's side takes the two best players left (sum of the six ratings) each game. Found on the way: the draft's team select countdown patch also hit the halftime countdown (the same 30 s, SELECT.ASM `subs_in`), so halftime waited for a button forever; it is now set only until the draft ends. And `mods.cpp` gave two errors with `%08x`, which `luaL_error` cannot format, so a script saw "invalid option '%0'" instead of the message. Check (`fantasy_ladder.expect`, `ladder_probe.lua`, with `full_game.lua`, owner's ROMs): one player drafts Danny Manning and Stacey Augmon, wins (the probe puts the side ahead in the fourth quarter) against Dallas, the stock game's pick, then the next game replays the pair without drafting, plays Detroit, the stock game's next pick, with the same two on court, and wins: "2 of 27 teams beaten"; `luatest` (79 checks) reads both error messages. Not checked: all 27 teams and the superstar end; two players on the side; with a real controller.

**Status:** 6.F6 is done for T.E. and SE; the port to the other three games is not done (as 6.F3). Options Ladder slot (1 to 4, `stats/<game>_ladder_<slot>.txt`, each its own pair, side, teams beaten and games) and Ladder: Continue or Start over (drafts a new pair into the slot). Found on the way, fixed: 6.F5 wrote the ladder's teams beaten only after team select, but `select_teams` reads them while `in_team_select` is still on, so a resumed ladder's first game got the opponent of an empty ladder (Dallas); 6.F5's test passed only because the game itself had set the bit in RAM after the first game. The mask is now written every frame from the end of the draft to the matchup screen. Check (`fantasy_slots.expect`, `ladder_seed.lua` saves two ladders left in the middle, with `ladder_probe.lua` and `full_game.lua`, owner's ROMs): slot 2 (Augmon and Manning, Dallas beaten, one game played) resumes at its game 2 against Detroit, the stock game's next pick, with its pair on court, wins, and its game 3 is against Milwaukee with 2 of 27 beaten; slot 1 (Malone and Stockton, nothing beaten) plays Dallas with its own pair; Start over in slot 3 drafts a new pair. Not checked: in the program with a real controller; closing and reopening the program itself (the headless runs start from the saved files, which is what the program reads at the next start).

## Phase 7: release

| ID | Model | Task |
|---|---|---|
| 7.1 | Sonnet | Package `mods/`, `mods/lib/` and `mods/sym/` in the Windows and Linux builds and in `release.yml` |
| 7.2 | Haiku | `README.md`, `dist/NBAJamRecomp/README.txt`, `mods/README.txt`: script list, API reference, netplay behaviour |
| 7.3 | Opus | Final netplay soak: each script on, two and four peers, 30 000 frames, hashes equal |

**Status:** 7.1 and 7.2 are done. **7.1:** `tools/ci/package.sh` (used by `release.yml` for the Windows and Linux packages) already copied the whole of `dist/NBAJamRecomp/mods`; it now refuses to build a package whose `mods/` differs from it, or has no `lib/` or `sym/`. The latest Windows and Linux builds of main hold all 41 Lua files. **7.2:** `mods/README.txt` lists the 24 scripts that come with the program, the games each runs on and the four that stay off online (auto initials, CPU vs CPU, fantasy draft, random matchup); its API reference has every call (with `nba.input`, `nba.hold`, `nba.load`) and its Online play section the netplay behaviour. `dist/NBAJamRecomp/README.txt` has a LUA MODS section and the `mods` and `stats` folders. `README.md` already had the script table (kept up to date with each script).

**Status:** 7.3 is done. `tools/netsoak.sh` runs `nettest` as a host and 1 or 3 clients on one computer with every script that comes with the program on (the host's set, sent with the game start, with default options), 30 000 frames, and compares the state hash all peers print every 300 frames. `nettest` now passes inputs through the mods as the program does online (`apply_presses` for the local player, `take_inputs` on the merged inputs). Result on the owner's ROMs: all five games, two and four peers, 100 hashes equal on every peer, no desync, no script error (22 scripts on T.E. and SE, 10 on NBA JAM 1993, Hangtime and Maximum Hangtime); 10 of 10 runs. Not covered: options other than the defaults, real networks (the peers are on one computer), and the scripts that do nothing online (auto initials, CPU vs CPU, fantasy draft, random matchup).

**Gate:** advisor sign-off, then tag the release.

**Gate status:** signed off by the owner on 2026-11-21 (the full mod suite passed on main ad9aed8: 472 passed, 0 failed). The release is not tagged yet, at the owner's decision.

## Known risks

* **NBA JAM 1993 and the ROM-only Hangtime revisions** have no symbols. Every address
  there is reverse engineered, and those ROMs must be supplied by the user in the working
  session; they cannot be stored in the repository or downloaded by an agent. Uploads do
  not carry over between sessions, so each session that tests on them needs `nbajam.zip`,
  `nbahangt.zip` and `nbamht.zip` attached again. `nbajamte.zip` is only needed for the
  T.E. sound ROMs; the T.E., SE and Maximum Hangtime 1.3 programs build from the public
  sources.
* **Per-frame writes can fight the game.** Prefer one write at the right moment over a
  write every frame, and prefer a ROM patch in `on_load` when the value is a constant.
* **Desyncs.** Any script that reads real time, random numbers outside the game, or local
  settings will desync netplay. Scripts get no clock and no `math.random` seed of their own.
* **Hot `main.cpp`.** The app is one 1 000-line file that pull requests 1 and 2 both
  change. Keep new menu code in `mods.cpp` and its own files.

---

# Part 4: Online

Goal: rooms in the style of Ember for Street Fighter IV. Public and private rooms, tables
with seats, queues, spectating, chat in the room and during a game, all usable with a
controller, at no running cost to the project.

## Is it possible without servers?

Yes, with one honest qualification. Players cannot find each other on the internet
without *some* shared meeting point, so "no servers" becomes "no servers the project
pays for or maintains". Everything heavy stays between the players:

| Job | Where it runs | Cost |
|---|---|---|
| Game inputs, state checks | Player to player (UDP), as today | None |
| Room chat, game chat, seats, queues | Player to player, through the room's host | None |
| Spectator feed | From the table's host, or passed along by other spectators | None |
| **Room list and introductions** | A tiny service on a free hosting tier, with public relays as fallback | None, within daily limits |
| Finding your own public address | Free public STUN servers | None |
| Relay for the few connections that cannot go direct | Another member of the room | None |

What this buys and what it does not:

* Rooms keep working if the meeting point is down or over its limit: a private room code
  or a direct IP address still connects, and rooms already open are unaffected.
* Most home connections can connect directly once introduced. A minority (strict or
  carrier-grade NAT on both ends) cannot; they are relayed through a room member who
  can, or told plainly that they need a virtual LAN such as Tailscale.
* The free tier has daily request limits. The design spends requests only on listing
  and joining rooms, never on chat or play, which should cover hundreds of players a
  day. That figure is an estimate; N3.1 measures it against the limits in force then.
* Someone has to own the free account the room list runs in. That is the project owner;
  it needs no payment card and no upkeep beyond deploying it once.

## Decisions

* **Meeting point:** Cloudflare free tier first; public relay network as fallback.
* **Netcode:** lockstep now, improved. Save states are built as a foundation. Rollback is
  a later phase with its own feasibility check.
* **Identity:** a nickname only. No accounts, no sign-in.
* **Order:** after Part 3, so tables show and sync their Lua scripts from the start.

## What exists today

* Lockstep with input delay over UDP, star topology, up to four players, one game per
  host. Joining means typing the host's code or IP address. Since N2.1 and the first part
  of N2.2 (pulled forward, below), most homes need neither a port forward nor a virtual LAN.
* Every game starts from power-on on all machines with the same NVRAM and settings.
* The emulator has no save states: `save_item` in `src/emu/emu.h` is an empty stub. So
  nobody can join a game in progress, reconnect after a drop, or recover from a desync.
* No spectators, no chat, no room list.

## Phase N1: save states

Opus. The foundation for instant spectating, reconnect, desync recovery, replays and
rollback. Useful offline too.

| ID | Task | Check |
|---|---|---|
| N1.1 | Implement `save_item` registration in `src/emu` and serialise every device: TMS34010, the sound CPUs (M6809, ADSP-2105), YM2151, OKI and DCS state, video RAM, blitter state, palette, NVRAM, protection and security PIC state, on both boards. | Save at frame N, run 3 000 frames, record hashes; load, run 3 000 frames; hashes equal on every game |
| N1.2 | Audio continues cleanly across a load (no click, no drift), and the Lua engine's per-script state is saved with the machine. | Audio capture across a load; a script counter survives |
| N1.3 | Size and speed: a state small and fast enough to send to a joining player and, later, to take every frame. Report bytes (raw and compressed) and microseconds per save and load. | Numbers in the pull request; they feed N9.1 |
| N1.4 (Sonnet) | Offline save slots in the pause menu, off by default, and never available online. | Save and load from the menu in a scripted run |

**Status:** N1.1 is done. A save state is the whole machine as bytes: `state_io` (src/emu/emu.h) saves and loads with the same `io()` function per part, so the order and sizes cannot disagree, and a load that finds a section or size it does not expect fails. MAME's own `save_item` / `save_pointer` lists in the TMS34010, M6809 and ADSP-2105 cores now do what they do in MAME (with `device_pre_save` / `device_post_load`). The machine saves the time, every allocated timer, the screen and the scheduler's part of each CPU. The T-unit saves main, NVRAM and palette RAM, the video RAM and the blitter, the protection queue, and the sound board (6809, YM2151 through ymfm's own save, OKI6295, DAC); the Wolf-unit saves the same parts and the DCS board (ADSP-2105 memory, latches, timers, DAC queue) and the serial PIC. A one-shot timer's callback is not data, so the TMS34010's interrupt synchronize and the DCS latches and IRQ clear now use `timer_pool`, allocated timers with the same order; saving fails if a one-shot is still pending. The ROMs are not in a state (and neither are the Lua scripts' ROM patches, which is N1.2). `tools/headless/statetest` saves at frame N, plays 3 000 frames with scripted two-player inputs and hashes each frame (main RAM, picture and sound), loads in the same machine and in a new one, plays again, and checks that every hash is equal and that a state saved right after a load is the same bytes: all five games pass at frames 60, 1 000, 2 400 and 6 000. A state is about 2.5 MB raw; a save takes 0.5 to 2 ms and a load about 0.1 ms (N1.3 will measure this properly, with compression).

**Status:** N1.2 is done. A script's state goes into a save state without any change to the script (src/app/lua_state.ipp): Lua 5.4 cannot save an interpreter, so what is saved is every value reachable from the script's registry (its globals, the libraries it included and, through each function, the locals it uses), as long as it is data: booleans, numbers, strings, tables with their metatables, and the bytes of a full userdata such as `math.random`'s state. Functions are found again by the path they were first reached by, their upvalues set to the saved values with the same sharing, and tables filled in place where the running script has one. `mod_manager::load_state` checks everything first and changes nothing if a script cannot be matched (a function made during the game, a coroutine), then loads the machine, then writes the scripts. The manager's own frame count, queued presses and held players are saved too, and the machine saves the program ROM as the runs of bytes the scripts changed. modtest `STATE=<a>:<b>` saves after frame a, plays to b, loads and plays a+1..b again, and checks every frame (main RAM, picture, the scripts' draws) and every script message. `tools/modtests/state_keep` (a global, shared locals, a table with a metatable reached two ways, `math.random`, a changing ROM patch, queued presses) passes on all five games, and so does every script that comes with the program on at once, at frame 1 500 (menus) and 4 000 (in a game). A build that does not write the scripts back fails at frame 1 524. Sound: after a load it is exactly the sound after the save (the frame hashes include it), so it does not drift. `src/board/audio_join.h` fades from the last sample played into the new sound over 2 ms, for the program to use where it loads a state (N1.4). In statetest the step at the jump back was 0.005 to 0.09, never more than the largest step in normal play (0.04 to 0.30); joined it is at most 0.044. This is measured, not listened to.

**Status:** N1.3 is done. `tools/headless/statebench <base> [frames]` saves a state every frame for 600 frames at frame 1 500 (attract mode) and 4 000 (a game with scripted inputs) and reports the size raw and compressed (miniz), a frame-to-frame delta, the time of a save, a load, compression and decompression, and the sections of a state. Smaller: the pens (they follow from the palette RAM), the picture (the next frame draws it) and the screen bitmap (the next frame draws every line of it again; statetest passes at frames 60, 1 000, 2 400, 4 000 and 6 000 on all five games without it) are no longer in a state, so the raw size went from 2 445 KB to 1 635 KB on the T-unit and from 2 503 KB to 1 693 KB on the Wolf-unit. What is left is the video RAM (1 024 KB) and the main, NVRAM and palette RAM (592 KB). Faster: a save writes into a buffer the caller keeps (`save_state_to`), the ROM patch scan skips 4 KB blocks that are the same, and the trace switch is read once, so a save went from 0.69 ms to 0.08 to 0.12 ms (median; the slowest 0.4 to 1.1 ms) and a load takes 0.12 to 0.14 ms. Compressed at level 1: 100 to 143 KB, in 3.4 to 4.2 ms, decompressed in 2.7 to 2.9 ms; a delta from the frame before compresses to 82 to 190 KB on average, no smaller than a whole state, so a state every frame is for memory (rollback), not for the network. For N9.1: saving every frame and re-running 8 frames costs about 0.1 ms of saving and one load per rollback; the frames themselves are the cost. For a joining player a state is about 120 KB.

**Status:** N1.4 is done. Settings, Program: "Save states" (off by default; `save_states` in the ini). When it is on and the game is offline, the pause menu's Cabinet panel has Slot (1 to 3), Save and Load; online they are not there at all, and Save and Load check it again. A slot is `states/<game>/slot<n>.state` in the data folder (`src/app/state_file.h`): the machine's and the scripts' state compressed together (about 6 to 140 KB) with the program's version, the game and the game state's hash. It loads only into the same game and version; a load that fails puts the machine back as it was. After a load the sound fades in over 2 ms (`audio_join`) and the log says whether the game state is the one saved. Load is greyed on an empty slot and says when the state was saved. Checks: uitest (5 more: the items only when on and offline, off by default, Load greyed on an empty slot, every item reached by directions) and `tools/audit/f_states.pad`, a controller-only run that saves in slot 1, plays on, loads and finds the game state as saved.

**Gate passed (2026-11-23):** statetest passes on all five games at frames 2 400, 4 000 and 6 000 (1 500 frames equal after a load, in the same machine and a new one); statebench: a state is about 1.7 MB raw and 112 to 120 KB compressed, a save takes about 0.07 ms and a load about 0.1 ms (median).

**Gate:** advisor reviews the determinism results. Nothing else in Part 4 that touches a
running game starts before this passes on all five games.

## Phase N2: connecting without port forwarding

Opus.

| ID | Task | Check |
|---|---|---|
| N2.1 | **Automatic port mapping** (UPnP, NAT-PMP, PCP) when hosting, removed on exit. | Works against a test router implementation in CI |
| N2.2 | **Hole punching:** learn the public address from STUN, exchange candidates through the meeting point (N3), punch both ways, keep the mapping alive. IPv6 used directly when both sides have it. | Simulated NAT matrix (full cone, restricted, port restricted, symmetric): expected pairs connect |
| N2.3 | **Peer relay:** when two members cannot connect directly, a third member both can reach forwards their packets. Chosen automatically, shown in the room, bandwidth capped. | Symmetric-to-symmetric pair plays through a relay in the simulator |
| N2.4 | **Connection report:** each player sees their own connection type (open, moderate, strict) and, per opponent, ping, jitter and whether the path is direct or relayed, as the wired and wireless icons in the reference. | Screenshot; values match the simulator's settings |
| N2.5 | **Mesh for four players:** inputs go directly between all players instead of through the host where that is faster, falling back to the host as hub. | `nettest` with four peers at uneven latencies: delay follows the worst direct pair, not the sum through the host |

**Status (pulled forward at the owner's request on 2026-11-17, after a first try from two
places stopped at "Waiting for an answer"):** N2.1 is done for UPnP IGD: when hosting, the
program finds the router (SSDP), asks it to forward the UDP port (lease 3600 s renewed every
20 minutes, or permanent when the router only takes that), reads its public address, and
removes the forward when the session ends. When no router answers UPnP, or it will not forward, PCP (RFC 6887) and then NAT-PMP (RFC 6886) are tried at the default gateway's port 5351 (found in the route table): the same forward, its public address, renewed at half its lifetime and removed (lifetime 0) at the end; the Online screen says which one opened the port. `nattest` has a test router for both (5 more checks: PCP, NAT-PMP after "unsupported version", removal for each, UPnP still first). N2.2 is done in
part: STUN through the game's own socket gives each computer a **connection code** (public
address and port as ten letters and digits); the player joins with the host's code, and if no
answer comes the host lets them in by the player's code ("Let a player in"), which punches
both ways; a player also follows a host whose router answers from another port. The STUN
question is repeated every 20 s while waiting, which keeps the mapping open. Instead of the
meeting point (N3) the codes are exchanged by the players themselves (a chat). When the
player's public address equals the host's (both behind one router, which usually does not
loop packets for its own address back inside), the player asks on the home network by
broadcast for the host with that public address and joins it there (`nattest`: 3 more checks;
added after the owner's first try from home). IPv6 is done too: the game socket has an IPv6
twin on the same port, and a computer with a public IPv6 address (2000::/3, the source the
system picks for the internet) adds it and its port to its code, which then has 39 characters
(the IPv4 code first, so the first eleven still work alone). A player whose computer has IPv6
sends to the IPv6 address first and to the IPv4 one after 1.5 s without an answer, one at a
time so the host never counts them twice; "Let a player in" with a player's long code
punches both. An IPv6 address can be typed as the host's address (with or without
brackets). `nattest` has 7 more checks (codes, typed addresses, joining over ::1 by address,
by a code with both, and on to IPv4 when IPv6 does not answer), and `nettest` played 1200
frames of NBA Jam over ::1 with the same hashes as over IPv4. **Not checked:** two real
computers with IPv6, and a home router's IPv6 firewall (most drop packets nobody asked
for; the invite should open it the way it opens a NAT, but that is untested).

**Status:** N2.3 is done. Without the meeting point (N3) a player cannot find a relay alone, so
the host names one: once a player is in, the host's lobby shows a longer code, its own code then
that member's address as the host sees it (20 characters; the member with the lowest ping that
is not relayed itself). A player who joins with it and has no answer after 3 s sends through that
member: `X` packets to the member, who forwards them only to its own host as `Y` with the
player's address, and the host's replies back (`X` to the member, sent on as they are). A member
forwards at most 64 KB a second per player. When the host lets a player in by code, every member
sends to that player too (`I`), so a member behind a restricted router lets it in. The host's
player list says "through J2". `nattest` has 4 more checks: host and player behind symmetric
routers (which cannot connect directly) join through a member behind a full cone router, the list
shows it, the three play 300 frames of lockstep without a desync, and a 200 KB flood through the
member is cut to about 64 KB. **Not checked:** real routers; a relay found automatically with no
code (needs N3); the player's own screen does not yet say it is relayed (N2.4 shows the path).

**Status:** N2.4 is done, in the lobby. Each side sends the other, every second, the address it
sees it at (`o`); the host's also carries every player's ping, jitter and path. The connection
type: **open** when the port is forwarded (UPnP, PCP, NAT-PMP), the public address is one of the
computer's own, or the link is IPv6; **strict** when another player sees another port than the
STUN server did (a router that gives each destination its own port) or the player is relayed;
**moderate** otherwise. Full cone and restricted routers are not told apart (that needs a second
STUN address), so both are moderate. Jitter is the mean change between round trips (RFC 3550,
smoothed by 1/8). The host sees each player's ping, jitter and path ("direct", "direct IPv6", "via P2");
a player sees the host and every other player ("via host", with the two links added). The path is shown as words, not the reference's wired and wireless icons.
`nattest`: 4 more checks on the simulated routers, which now delay packets by a set amount plus a
random spread. Restricted and symmetric with 20 + 30 ms give moderate, strict, open when
forwarded, and a ping of 55 ms on both sides; cone routers with a 0..30 ms spread give a jitter of
about 7 ms, and 0 without the spread; the relayed player is strict and the host sees it relayed by
player 2. **Not checked:** real routers; the report during a game (only the lobby shows it).

**Status:** N2.5 is done. During the game the host tells every player, every 500 ms, where the
others are (`M`, as the host sees them; relayed players are left out), and every player sends
its last 16 inputs to every other player each tick (`D`); the host sends its own to everyone the
same way. A player that has every player's input for a frame merges it itself (the same merge
the host makes, so the result cannot differ); the host's merged frames still come as before, so
a pair that cannot reach each other (symmetric routers, a relay) falls back to the host as hub
with nothing to switch. `nattest` (2 more checks): four peers behind routers delaying 40, 5, 40
and 5 ms play 300 frames of lockstep without a desync; unpaced, 4 frames take 96 ms through the
host (40 + 40 ms, plus the frames themselves) and 48 ms with the mesh (the worst direct pair, 40
ms), in three runs out of three. `nettest` played 1200 frames of NBA Jam with the same hashes as
before, also with 10% loss. **Not checked:** four real computers; the punching between players
relies on both sides sending (cone routers), and a pair that cannot punch uses the host. UPnP and STUN can be switched off on the Online screen; the STUN server is a setting
(`stun.l.google.com:19302` by default) and the help says it sees the player's IP address.
`nattest` (39 checks, in CI): codes, STUN messages, UPnP against a test router run in the
test (mapping, removal, a router that only takes permanent forwards, a device without the
service, no router), and the router matrix of N2.2's check: 12 of 16 pairs of full cone,
restricted, port restricted and symmetric routers connect by codes, and the 4 that cannot
(symmetric with port restricted or symmetric) do not; a host with a forwarded port is joined
by its code alone from behind any router. Against the real internet: `nattest --stun` gave the
same public address as a web service. **Not checked:** a real router's UPnP (the owner's
router was not changed from here), and two real computers in different places; that is
the owner's test.

**Online test passed (2026-11-23):** the owner played an online game with a controller; it worked.

## Phase N3: meeting point

| ID | Model | Task | Check |
|---|---|---|---|
| N3.1 | Opus | **Protocol and budget.** Define the few messages: publish room, refresh, remove, list by game and region, introduce two players. Count requests per player per session and set limits so the free tier holds; write down the limits found at the time. | Budget table in the pull request |
| N3.2 | Opus | **Cloudflare service** under `server/`: room list with expiry, introduction exchange, rate limits per address, size limits on every field, no chat and no game data. One-command deploy, documented for the project owner. The service address is a setting, so anyone can run their own. | Local emulator tests; deploy guide followed from scratch by Sonnet |
| N3.3 | Opus | **Public relay fallback:** the same messages over a public relay network, signed with a per-session key so entries cannot be forged in transit. Used when the first service is unreachable or over its limit; results merged and de-duplicated. | Room listed through the fallback only is found and joined |
| N3.4 | Sonnet | **Private rooms:** not listed anywhere. Joined by a short room code or a pasted link; the code alone is enough to connect when the host is directly reachable, so private rooms work with no meeting point at all. | Join by code with the service switched off |
| N3.5 | Sonnet | **Regions and latency:** rooms carry a region; the list shows "near you" from measured ping, not from guessing. | List sorted correctly in the simulator |

## Phase N4: rooms, tables and queues

Opus designs the room protocol; Sonnet builds the screens on the Part 2 toolkit.

| ID | Model | Task | Check |
|---|---|---|---|
| N4.1 | Opus | **Room model**, run by the room host and replicated to members: up to 16 members, several tables, each table one game with four seats (two per team). Room host migration when the host leaves, so the room survives. | Kill the host in a 6-member simulated room; room continues with the same tables |
| N4.2 | Opus | **Table rules:** which game and revision, quarter length, CPU fills empty seats or not, winner stays or rotate, number of games, input delay automatic or fixed. Every member's ROM fingerprint is checked against the table's game before they can sit. | Mismatched ROM is refused with the reason |
| N4.3 | Sonnet | **Queues:** join a table's queue as a single or as a pair; when a game ends, losers leave and the next in line sit, per the table rule. "Wait in practice" lets a queued player play offline until called, with a clear call-up and a countdown. | Scripted three-pair rotation over four games |
| N4.4 | Opus | **Scripts per table:** the table lists its active Lua scripts and options (Part 3, task 1.7) before anyone sits; sitting accepts them. Fantasy Draft tables run the draft for the seated players. | Member with different local scripts sits and stays in sync |
| N4.5 | Sonnet | **Screens:** Online home, Public rooms (quick join, create room, enter code, filters), Room (tables, members, chat, actions), Table options. Laid out as in the reference, in the per-game theme, with the button prompts along the bottom. | Screenshots in both languages; controller-only walk |
| N4.6 | Opus | **Quick join:** the open room near you with a free seat for a game you own, else the shortest queue. | Simulator picks the expected room |
| N4.7 | Opus | **Reconnect:** a dropped player's seat is held for a short time; the game pauses or the CPU takes over per table rule; on return they receive a save state and resume. | Drop and return in `nettest`; hashes equal afterwards |

**Status:** half of N4.7 is done at the owner's request, for every online game and with no rule to
choose: the computer takes over from whoever left. An empty seat has a mark of its own in the
shared inputs (a tenth bit beside the nine buttons), from the frame after the leaver's last one,
which every computer already agreed on, to the first of whoever takes the seat. While the mark is
there and the game is in play, `mod_manager::hand_over` clears the seat's bit in the game's own
list of who is in (`PSTATUS`), and the game's own computer player runs it, as for any free seat;
Start joins again. The mark is an input, so rollback, late joiners and replays need nothing more.
The online protocol is version 5. `nettest` in all five games: a player leaves in play, in lockstep
and in rollback; the state hashes stay equal, the seat then runs as far as the computer's other
players do, a recording of it plays back to the same end, and a watcher takes the seat back; also
with the host leaving (T.E.). **Not checked:** real computers over the internet. Not done: holding the
seat for the one who dropped.

## Phase N5: spectating

| ID | Model | Task | Check |
|---|---|---|---|
| N5.1 | Opus | A spectator receives a save state and then the merged input stream, a few seconds behind live, and runs the game locally. Join at any moment. Spectators never send anything the game depends on, so they cannot cause lag or a desync. | Join at frame 20 000; spectator hashes match the players' |
| N5.2 | Opus | **Fan-out:** the table host serves a few spectators; further spectators are fed by earlier ones, so a popular game costs the players nothing extra. | 12 simulated spectators; host sends to at most the set number |
| N5.3 | Sonnet | Spectator screen: score bug, who is in which seat, "watching" count, cycle between tables, "next game" seat request, optional delay increase for streamers. | Screenshots; controller-only |
| N5.4 | Sonnet | **Replays:** a finished game is saved as its starting state plus inputs; watch later, with pause and fast forward. Tied to the exact ROM and script set. | Replay of a full game ends with the recorded final hash |

**Status:** N5.4 is done in a different way from the task: the owner asked for files that hold
only inputs, to export and import. A replay (`src/app/replay.cpp`) is the NVRAM and switches at
power-on, the mods and their options, a random seed, what mods read from outside the game, and
the inputs of every frame, with a state hash every 300 frames. It is played from power-on, so
it is not tied to a program version as a save state is. Seeking uses save states kept in memory
while watching. N5.1 to N5.3 are not started.

## Phase N6: chat

| ID | Model | Task | Check |
|---|---|---|---|
| N6.1 | Opus | **Transport:** room chat goes through the room host, game chat between the table's players and spectators, all on a channel separate from game inputs so chat can never stall or desync a game. Length and rate limits enforced by every receiver. | Flood from one peer: game unaffected, messages dropped |
| N6.2 | Sonnet | **Room chat panel** as in the reference, with the on-screen keyboard from U4 and a physical keyboard when present. | Send and receive with a controller only |
| N6.3 | Sonnet | **In-game chat:** an overlay that does not cover the play area in widescreen, opened with a button; a wheel of quick phrases (in both languages, translated on the receiving side) for controller players, plus free text. Separate switch to hide spectator chat while playing. | Screenshots at 4:3 and 16:9; quick phrase arrives in the receiver's language |
| N6.4 | Sonnet | **Controls for the reader:** mute a player, hide all chat, word filter on by default, links never clickable. | Settings honoured in a scripted room |

**Status:** N6.1, the lobby's part of N6.2, and most of N6.3 and N6.4 are done, on the lobby that
stays (`netplay`, packet `'T'`; `src/app/chat.h`, `chat_draw.h`). Everybody in the lobby, playing
or watching, is in one chat. Messages go to the host, which orders and passes them on; both ways
they are sent again until confirmed, apart from the inputs, and the host takes five at once from
one person, then one a second. In the lobby there is a chat panel; in a game T opens a line at
the bottom left and the chat shows there as in Fightcade, sharp, over the picture. With a
controller: **Say something** in the lobby and the pause menu, on the on-screen keyboard. In
Settings, Game: from everybody, only players, or off, and the word filter. When the host leaves,
the chat goes on through the new one. Not done: the wheel of quick phrases, muting one person (the
host can remove somebody), letters outside ASCII.

## Phase N7: names and moderation

Nickname only, as decided. This phase makes that workable and states its limits.

| ID | Model | Task | Check |
|---|---|---|---|
| N7.1 | Sonnet | Profile: nickname, region, favourite team, local win and loss record. Names are cleaned (length, characters, look-alike letters) and duplicates in a room get a suffix. | Two "JAM" in a room show as distinct |
| N7.2 | Opus | Room host tools: kick, ban for the life of the room (by network address, the only handle available without identities), lock room, hand over host. Members: mute and block, remembered locally by name and address. | Kicked peer cannot rejoin the room in the simulator |
| N7.3 | Opus | Public list protection: limits on rooms per address, name filter on room titles, and a report action that hides a room locally. | Abuse cases in the service tests |

Limits to state in the docs: without accounts, a name can be copied by anyone and a
banned player can return from a new address. If that becomes a real problem, a
device key (silent, no sign-up) can be added later without changing the room protocol;
N4.1 leaves a field for it.

## Phase N8: release

| ID | Model | Task |
|---|---|---|
| N8.1 | Opus | Soak: 16 simulated members, three tables, spectators, chat, two host migrations, a drop and reconnect, for an hour of game time; all hashes equal. |
| N8.2 | Opus | Security pass over everything received from the network: every length checked, save states from peers validated before loading, no file paths or script code ever accepted from a peer (scripts are matched by hash, never transferred). |
| N8.3 | Sonnet | Protocol version in every message, so old and new builds refuse each other politely. Direct IP play kept as a menu entry. |
| N8.4 | Haiku | Online guide in both languages: rooms, codes, connection types and what to do about a strict one, how to run your own room list. |

**Gate:** advisor sign-off, then a public test weekend before the release is tagged.

## Phase N9: rollback (later, after a feasibility check)

| ID | Model | Task |
|---|---|---|
| N9.1 | Opus | **Feasibility:** from the N1.3 numbers, can the emulator save every frame and re-run up to 8 frames inside one frame's time on a modest machine, with sound handled separately? Go or no-go, with figures. |
| N9.2 | Opus | If go: rollback for two-player tables first, input prediction, sound and Lua overlay made rollback-safe; lockstep stays as the fallback and for four players until proven. |
| N9.3 | Sonnet | Per-table choice of netcode, shown in the room; mixed tables refused. |

**Status (2026-12-17):** N9.1 is a go and N9.2 is built, with N9.3's choice in the lobby; see
`docs/ROLLBACK.md`. A frame takes 1.1 to 1.5 ms, a save 0.07 ms and a load 0.1 ms, so an
8-frame correction fits in one frame. `src/app/rollback.{h,cpp}` holds the bookkeeping
(GGPO-style guesses, a state ring, corrections, time sync), and `app::step_rollback` drives
it over the existing packets; the host picks **Rollback** in the lobby. Frames run again
drop their sound. The host's Lua mods run under rollback too (since 2026-12-28: a script's
memory is copied every frame, `src/app/lua_arena.h`), and final frames are recorded as a
replay. No protocol change is needed: an
older player plays lockstep with the same delay and still agrees (with Lua mods it is
refused). Checks:
`netstudy --rom` (real emulator, two machines over modelled links, 8 000 of 8 000 confirmed
frames equal to lockstep on NBA JAM, T.E. and Hangtime); `NETCODE=rollback nettest` over
UDP with lag, jitter and loss, two and four players, hashes equal to lockstep, no desync;
the ROM-free `netstudy` in CI (49 links, every player ends in the reference state). The
study of both netcodes on Ethernet and Wi-Fi of every strength, from the same home to the
other side of the world, is in `docs/ROLLBACK.md` and `docs/rollback-study/`. Still to do:
choosing the delay from the ping (the table in the doc), a real
test between two homes, and the "mixed tables refused" part of N9.3 (mixed tables turned
out to work, so nothing is refused).

## Part 4 risks

* **Free tiers and public relays can change or vanish.** That is why there are two, why
  the address is a setting, and why private codes and direct IP need neither.
* **Strict NAT on both sides** has no free guaranteed fix. Peer relay covers most cases.
* **Public chat with no accounts** invites abuse. The tools are local mute and block,
  host kick, and filters. There is no global ban and nobody to appeal to.
* **Save states are the critical path.** Spectator join, reconnect and rollback all wait
  on N1; a device whose state is missed shows up as a desync minutes later.
* **Four-player lockstep is only as good as the worst connection.** Rooms should be
  regional; the list makes distance visible before a seat is taken.
* **Not a copy of Ember.** The reference sets the feature list and feel; the protocol,
  layout details and code are this project's own.

---

# Part 5: Releases and platforms

Goal: anyone can install the game on Windows, Linux, macOS or Android in a couple of
clicks, see what changed in each version, and play online against any other platform.

## What exists today

* `.github/workflows/release.yml` is an empty file. Builds are made by hand.
* `releases/` holds a Linux archive committed to the repository. The README also links a
  Windows zip there, but `*.zip` is ignored by git, so that file is not in the repository.
* Windows is cross-compiled from Linux with llvm-mingw; Linux is x86-64 only. There is no
  macOS or Android build.
* Settings, saves, screenshots and `roms/` all live next to the executable. That breaks
  as soon as the program is installed somewhere it cannot write, and does not exist as a
  concept on Android.
* Versions are dates (2026.11.06). Nothing in the program knows its own version.

## Decisions made here (change any of them)

* **Free distribution only:** GitHub Releases for every platform. No store fees. The
  consequences for macOS and Windows warnings are under "Limits" below.
* **Windows:** an installer and a portable zip. **Linux:** an AppImage and a tar archive.
  **macOS:** one universal app (Apple Silicon and Intel) in a disk image. **Android:** an
  APK to sideload, 64-bit ARM, Android 8 or later.
* **Cross-play means bit-identical emulation** on every processor and compiler, because
  the netcode compares game state between players. This is tested, not assumed.

## Phase R1: automated builds

| ID | Model | Task | Check |
|---|---|---|---|
| R1.1 | Sonnet | Fill in `release.yml`: build Windows x64 and Linux x64 on every pull request, and on a version tag build, package and attach everything to a draft GitHub Release. Dependencies (SDL2, toolchains) are fetched and cached by the workflow, with pinned versions and checksums. | A test tag produces a draft release with both packages |
| R1.2 | Sonnet | The program knows its version, build date and commit; shown in About, in the status line and in logs. Online protocol version (N8.3) is separate from the program version. | Version string matches the tag |
| R1.3 | Sonnet | Remove built binaries from the repository (`releases/`), point the README at the Releases page, and add a check that fails a pull request containing ROM-like or archive files. | Repository holds no binaries; the check catches a test file |
| R1.4 | Opus | **User data folder.** Settings, saves, screenshots, mods, replays and `roms/` move to the per-user location each system expects, behind one path layer. A `portable.txt` next to the executable keeps today's behaviour. First run of a new version offers to move an existing setup. | Installed copy under a read-only folder runs and saves; portable copy unchanged |

**Status (R1):** R1.1 is done (see Part 3, Phase 0). R1.2 is done: the version comes from the nearest `v*` git tag (`src/app/version.cpp`, Makefile `APP_VERSION`), is shown in About, on the main menu and in the log, and `--version` prints it; CI fails a tagged build that does not report its tag (checked locally with a test tag; first real tag will confirm it on GitHub). The version is not yet in the window title or the in-game overlay; the status line of the new menus (U1.1) should carry it. R1.3 is done: `releases/` is gone from the repository and ignored, both READMEs point at the Releases page, and `tools/ci/check_repo.py` (a CI job on every pull request) refuses archives, ROM-like files and executables by extension, by content and by ROM-like size; it was shown to catch test files of each kind. The old archive is still in the git history; removing it there would mean rewriting history. R1.4 is done: `src/app/paths.{h,cpp}` decides the data folder (`portable.txt` next to the executable keeps everything there; otherwise the per-user folder; `NBAJAM_DATA_DIR` overrides), the archives ship with `portable.txt`, an installed copy seeds `mods/` and `roms/` and offers to move an older setup. Checked: 24 ROM-free tests (`tools/headless/pathtest`, in CI), and under Xvfb an installed copy in a read-only folder runs and writes its settings to the user folder while a portable copy writes nothing there. On Windows the move dialog was run with each answer (Move, Here, Later), a fresh copy filled the per-user folder under `%APPDATA%`, and a game saved its NVRAM there. Not checked: a move across two real drives, and what the user sees when the per-user folder cannot be created (the program falls back to its own folder silently).

## Phase R2: release pages and patch notes

| ID | Model | Task | Check |
|---|---|---|---|
| R2.1 | Sonnet | `CHANGELOG.md` kept by a rule: every pull request adds a line under "Unreleased" in one of Added, Changed, Fixed, Online, Known issues. CI fails without it unless the pull request is marked as needing none. | CI check |
| R2.2 | Haiku | At release time, turn "Unreleased" into the release page in English and Spanish: a short summary, the lists, which downloads are for which system, first-run steps, and whether this version can play online with the previous one. | Reviewed draft for the first automated release |
| R2.3 | Sonnet | **News in the app:** the home screen shows the latest release notes and a "new version available" notice, read from the public GitHub Releases feed. It only informs; it never downloads or installs by itself. Can be switched off. Works offline without errors. | Screenshot; no network: no notice and no delay |
| R2.4 | Haiku | README rewrite in both languages around what a player needs: download, where ROMs go, first run, controls, online, mods, troubleshooting. Build instructions move to `docs/BUILDING.md`. Kept current by R8.3. | Advisor read-through |

**Status (R2):** R2.1 is done (the check failed a test pull request with no entry and passed it once labelled): `CHANGELOG.md` with an Unreleased part (Added, Changed, Fixed, Online, Known issues), and the `changelog` workflow fails a pull request that adds no line there unless it has the `no-changelog` label (`tools/ci/check_changelog.py`). R2.2 is written: `tools/ci/release_notes.py` builds the release page from the changelog (lists, downloads per system, first-run steps, online compatibility from the protocol version) and the release job uses it; `cut` turns Unreleased into a version section before tagging. Open: the owner reviews the first draft, and the job has not yet run on a tag. R2.3 is done on the current menu (U3 carries it to the new one): `src/app/news.{h,cpp}` asks the Releases feed once, in the background, at start; the main menu shows "New version available", the News screen shows the notes, About shows the latest release; `news=0` or the menu switches it off. Checked on Windows with a stand-in feed answer, with the real feed (no release published yet: no notice), with an unreachable address (no notice, no delay) and switched off; 27 ROM-free tests in CI. On Linux the request (made by the system curl) was run from a test program. Not checked: a real published release of this project, and the screens on Linux. R2.4 is written: `README.md` is rewritten around what a player needs (download, ROMs, first run, controls, online, mods, troubleshooting) and the build, test and release instructions are in `docs/BUILDING.md`. English only, per rule 4. Open: the owner reads it through.

**R2.4 verified (2026-11-23):** the owner checked the README rewrite. R2.2 (the release page) is still to be reviewed when a release is tagged.

## Phase R3: Windows installer

| ID | Model | Task | Check |
|---|---|---|---|
| R3.1 | Sonnet | Installer built in CI with a free tool (Inno Setup): per-user install with no administrator prompt, Start menu and optional desktop shortcut, uninstaller that leaves the user's ROMs and saves unless asked. English and Spanish. | Silent install and uninstall on a CI Windows runner |
| R3.2 | Sonnet | First-run ROM step: a screen with "Open my ROM folder" and drag-and-drop of files or zips onto the window, then a rescan. | Scripted first run from empty to a playable game |
| R3.3 | Opus | Signing: apply to a free signing programme for open-source projects; if accepted, sign the executable and installer in CI. If not, document the Windows warning and publish checksums. | Decision recorded |

**Status (R3):** R3.1 is written, in English only (rule 4: no Spanish). `tools/installer/NBAJamRecomp.iss` (Inno Setup 6) installs the Windows package without `portable.txt`, per user (`PrivilegesRequired=lowest`, into the user's Programs folder), with a Start menu entry, a shortcut to `%APPDATA%\NBAJamRecomp\roms`, and an optional desktop shortcut. The program then keeps everything in `%APPDATA%\NBAJamRecomp` (R1.4). Uninstalling removes the program and asks whether to delete the data folder too (No is the default); a silent uninstall keeps it, unless `/PURGE` is given. The `windows-installer` CI job builds it on a Windows runner from the packaged zip and runs `tools/installer/test_installer.ps1`: silent install, the files and shortcut there and no `portable.txt`, `--version`, silent uninstall with the user's settings and ROMs folder kept, install again, uninstall with `/PURGE`. The setup goes into the draft release, and the release page lists it. Not checked: the installer's pages by hand, and on the owner's PC.

**R3.3 decision (2026-11-24):** the program and installer stay unsigned for now. A free signing programme for open-source projects (SignPath Foundation is the usual one) needs an application by the project's owner, with their identity, and acceptance of its terms; this cannot be done by an assistant. The project qualifies on its licence (BSD 3-Clause) and its CI build. Note for the owner: this repository is a fork of PocketLucho/NBA-JAM---Recompiled, so the application is best made by, or agreed with, the upstream maintainer, and the programme may weigh that the program runs commercial games from the user's own ROMs. Until a programme accepts it: every release publishes `SHA256SUMS.txt` (the release job), the release page says how to get past the SmartScreen warning, and the README says how to check a download with `Get-FileHash` or `sha256sum -c`. If accepted, signing goes into the `windows` and `windows-installer` jobs (the executable, then the setup).

**R3.2 is done:** "Open my ROM folder" in the main menu creates the data folder's `roms` and opens it (SDL_OpenURL; in a scripted run it only logs). Files, zips or folders dropped on the window while the game list is shown are copied into `roms` (sub-folders kept; a file of the same name and size is skipped, another gets a number; nothing is overwritten), then the games are looked for again and the program says how many are ready. A `.ini` dropped is still imported as a controller profile; during a game a drop is refused. The no-ROMs panel says so. `pad_script` has `drop <path>` (the same SDL events as a real drop, `${NAME}` from the environment) and `expect_ready <n>`. Check: `tools/audit/g_first_run.pad` from an empty data folder: menu, 0 ready, Open my ROM folder, `nbajam.zip` dropped, 1 ready, the game started: 5 of 5 PASS on the Linux build under Xvfb; audit A still passes. Not checked: a real drag from Explorer, and the folder opening on Windows (the owner declined control of the test copy).

**Crash reports (2026-11-24):** while the installer was tried on the owner's PC, the program's first start crashed in `d3d11.dll` (NVIDIA's OpenGL driver presents through Direct3D 11). The same crash happened twice the day before in an uninstalled test copy, so it is not the installer. 25 more starts did not crash, and Windows kept no dump. The program now writes its own on Windows: `crashes/NBAJamRecomp-<time>.txt` (version, exception, module and offset) and `.dmp` (minidump) in the data folder, checked with `NBAJAM_CRASH_TEST=1`. Open: the cause, from the next dump.

## Phase R4: Linux packages

| ID | Model | Task | Check |
|---|---|---|---|
| R4.1 | Sonnet | AppImage built on an old enough base to run on current distributions and on Steam Deck, with desktop entry and icon; the tar archive stays. | Runs in three distribution containers |
| R4.2 | Sonnet | Linux ARM64 build, as the first non-x86 target and the first test of R5. | Runs under emulation in CI |
| R4.3 | Sonnet | **Flatpak** (added at the owner's request, 2026-11-24): a manifest on the freedesktop runtime with SDL2 and OpenGL, the desktop entry, icon and AppStream metadata, built in CI with `flatpak-builder` and attached to each release as a `.flatpak` bundle. The sandbox sees only the app's own data folder, so the ROMs go in `~/.var/app/<id>/data/NBAJamRecomp/roms`: the README says so, and drag-and-drop and Open my ROM folder (R3.2) are the way in. Controllers, sound and the network (online play) are allowed by the manifest. Optional and the owner's: submitting to Flathub and looking after the listing. | Installs and starts in CI; the scripted first run (`g_first_run.pad`) passes inside the sandbox |

**Status (R4):** R4.1 is done. `tools/ci/appimage.sh` wraps the Linux package (built on Ubuntu 22.04, so glibc 2.35 or newer; SDL2 and the C++ runtime are linked in) into an AppDir with the desktop entry and an original SVG icon (`dist/linux/`), without `portable.txt`, so the program keeps its data in `~/.local/share/NBAJamRecomp` and copies the shipped mods there on first start. appimagetool 1.9.1 and the type2 runtime 20251108 are pinned and checked by SHA-256. The `linux-appimage` CI job builds it (3.4 MB) and runs `tools/ci/test_appimage.sh` in Ubuntu 24.04, Debian 12, Fedora 41 and Arch containers (Arch is what SteamOS is built on): `--version`, audit A under Xvfb with software OpenGL (4 of 4 PASS on each), and the 41 shipped scripts in the data folder. Not checked: a real Steam Deck, Wayland, and a desktop with FUSE (the containers run it with `APPIMAGE_EXTRACT_AND_RUN=1`). R4.2 is done: the `linux` and `linux-appimage` CI jobs run for x64 and arm64; arm64 runs natively on GitHub's ARM runner (`ubuntu-22.04-arm`), not under emulation, so it is the stronger check. On ARM the Makefile adds `-fsigned-char` (ARM's `char` is unsigned, x86's signed), so the emulation is built the same way on both. Every ROM-free test passes on arm64 with the same totals as x64 (luatest 79, pathtest 24, newstest 27, nattest 39, uitest 186, arttest 33, viewtest --rects 635, --all 179, --shaders 64, --fills 82, --gallery 24), and the aarch64 AppImage passes the R4.1 checks in Ubuntu, Debian and Fedora containers (there is no official Arch image for ARM). Not checked: a game played with ROMs on ARM, and whether an ARM machine and a PC give the same game state frame for frame (needed for online play between them; that is R5.3). R4.3 is done for x86_64: `flatpak/io.github.richvam.NBA_JAMs_Recomp.yml` builds SDL2 (pinned, SHA-256) and the program from source on the freedesktop 26.08 runtime; the program lives in `/app/lib/nbajamrecomp` with its mods, and keeps its data in `~/.var/app/io.github.richvam.NBA_JAMs_Recomp/data/NBAJamRecomp`. Sandbox: X11, PulseAudio, network, all devices (controllers, GPU), no host folders (dropped files come through the document portal). AppStream metadata (`dist/linux/io.github.richvam.NBA_JAMs_Recomp.metainfo.xml`) passes `appstreamcli validate`; the compose step is off in CI (it failed in flatpak-builder 1.4 without naming a file; Flathub runs its own). Found on the way: the Makefile dropped `-std=c++20` when the environment set `CXXFLAGS` (flatpak-builder does); it is now always added. The `flatpak` CI job builds, installs and runs `tools/ci/test_flatpak.sh`: `--version` in the sandbox, audit A under Xvfb in the sandbox (4 of 4), the 41 shipped scripts in its data folder; the 2.1 MB `.flatpak` bundle goes into the draft release. Not checked: drag and drop and Open my ROM folder through the portals on a real desktop, an aarch64 Flatpak, and Flathub (the owner's, later).

## Phase R5: identical emulation everywhere

Opus. The requirement that makes cross-play possible. Do this before the ports.

| ID | Task | Check |
|---|---|---|
| R5.1 | **Audit** everything that feeds game state for behaviour that differs by processor or compiler: `char` signedness (unsigned on ARM Linux and Android), shifts of negative numbers, integer overflow, uninitialised memory, struct layout in save states, byte order assumptions, and any floating point (found in the board and sound code) that can reach the main CPU through the sound board's status or timing. | Written findings; each fixed or proven harmless |
| R5.2 | **Golden hashes:** for each game with a buildable program ROM, a recorded input script and the state hash every 600 frames. CI runs it on x86-64 and ARM64, with GCC, Clang and MSVC-compatible builds, and compares. | Identical on every target |
| R5.3 | Save states (N1) are byte-identical across platforms, so a phone can receive one from a PC. | Save on one target, load on another, hashes equal |
| R5.4 | The Lua engine gives the same results everywhere: number formatting, integer and float behaviour, table iteration order never used for game writes. | Script test suite identical on every target |

**Status (R5):** R5.1 is done: `docs/DETERMINISM.md`. `tools/headless/goldentest` prints, every 600 frames of a scripted two-player game, a hash of the main RAM, the pictures and the sound, and at the end of a save state. With the owner's ROMs (3 000 frames, all five games) the game was already identical between GCC builds with uninitialised locals set to zero or to a pattern, with the heap filled with two different bytes, and in a MinGW build run on Windows, but the save states were not: they held padding that is never set (in `attotime`, the video DMA state, the OKI voices and ADPCM state). Fixed: those write their fields one by one, and `state_io` refuses at compile time any type with padding. Also fixed: `attotime / n` divided in `long double` (80, 128 or 64 bits by target; it sets the DCS timer; exact in integers now, harmless in practice), the OKI step table used `pow()` (written out), and every build now uses `-fwrapv` and `-ffp-contract=off`; `emu.h` refuses to build with an unsigned `char` or on a big-endian processor. Floating point is only in the sound sent to the speakers and the frame pacing, never read by an emulated CPU. After the fixes all those builds give the same lines, save states included, and the game hashes are the ones from before the fixes. R5.2, in part: `tools/golden/golden_cross.sh` builds `goldentest` with GCC (x86-64), Clang (x86-64, through zig) and Clang for ARM64 (static musl, run under qemu-user) and compares; with the owner's ROMs (3 000 frames, all five games) all three print the same lines, save states included. It also found that `make CXXFLAGS=...` dropped `-std=c++20` and the determinism flags; the Makefile now uses `override`. Not covered yet: MSVC (no build exists before R6/R7), a real ARM64 machine (qemu emulates the instructions exactly, but a Steam Deck or ARM board run is still to do), CI (it has no ROMs, so this stays a local check), and Lua (R5.4). R5.3 is done: `goldentest` can save at frame n (`GOLDEN_SAVE_AT`, `GOLDEN_STATE_DIR`) or start from a state another build saved (`GOLDEN_LOAD_DIR`), and `tools/golden/state_cross.sh` makes every build save at frame 1 800 and every build load every state and play to 3 000. With the owner's ROMs, all five games, on GCC x86-64, Clang x86-64, Clang ARM64 (qemu) and a MinGW build run on Windows: the 5 states are the same bytes on all four builds, and all 16 save-on-one, load-on-another pairs give the same hashes as the build that never loaded. Not covered: MSVC and a real ARM64 machine (as in R5.2). R5.4 is done: `tools/headless/luadet` runs a fixed script with the libraries a mod gets and prints exactly (floats as `%a`) integer and float arithmetic, conversions, number formatting, every math function, `math.random` after a seed, `string.format` and the order of `pairs()`. Found, on GCC and Clang x86-64, Clang ARM64 (qemu) and MinGW on Windows: `pairs()` order changed from one run to the next (Lua seeds its string hash from the clock and memory addresses); `math.exp` differed in the last bit between glibc and musl (and C libraries are free to differ in every such function); `%a` wrote the smallest numbers differently; and on Windows Lua took its C89 paths (`math.log(x, 2)` as a division). Fixed: a fixed hash seed; math.sin ... math.log and `^` use `src/third_party/detmath` (musl 1.2.5's code, MIT, no fused multiply-add) on every build; Lua's own `%a`; no C89 mode on Windows; and in an online game `math.random` starts from the same seed on every peer (it was the clock). Now all four builds print the same 38 lines; CI runs `luadet` on x64 and ARM64 and fails if the hash changes. Not covered: MSVC, a real ARM64 machine, and `pairs()` over tables or functions used as keys (ordered by memory address; a script must not let that order decide a write).

**Gate:** advisor reviews the audit. No port is called cross-play capable before R5.2 is
green on its processor.

## Phase R6: macOS

| ID | Model | Task | Check |
|---|---|---|---|
| R6.1 | Opus | Native build for Apple Silicon and Intel as one universal app, built on a macOS CI runner. Rendering through the existing OpenGL path first; move to Metal (through SDL's GPU layer or a translation layer) only if OpenGL proves unreliable. Retina sizes handled as in W1.4. | App launches and renders on both processor types in CI |
| R6.2 | Sonnet | Mac conventions: app bundle and icon, Command-key shortcuts, fullscreen and Spaces, data in Application Support, common controllers including PlayStation and Xbox pads over Bluetooth. | Checklist with screenshots |
| R6.3 | Sonnet | Disk image with drag-to-Applications, built in CI. Ad-hoc signed so it runs on Apple Silicon. First-launch instructions for the unidentified-developer warning in the notes and README. | Image mounts and the app runs on a clean runner |
| R6.4 | Opus | Online on macOS: local-network permission prompt handled, firewall prompt explained, R5.2 green, a Mac against Windows and Linux in `nettest`. | Cross-platform game, equal hashes |

**Status (R6):** R6.1 is done. `tools/ci/fetch_sdl.sh mac` builds the pinned SDL2 2.30.9 from its checked source as one static library for arm64 and x86_64 (macOS 11 and later); `tools/ci/build_all.sh mac` builds the program for each processor with Clang and joins them with `lipo` into one universal file. No source changes were needed: the program already sizes the picture from the drawable's pixels (W1.4), so Retina works the same way, and the OpenGL 2.1 path with GLSL 110 is what macOS offers. The `macos` CI job runs on an Apple Silicon runner (`macos-15`) and an Intel runner (`macos-15-intel`): the universal file holds both, `--version`, luatest 79, pathtest 24, luadet (the same hash as Linux and Windows), uitest 186, arttest 33, viewtest --rects 635, --all 179 and --shaders 64 in a real window, and audit A (no ROMs, every setting) in the universal program, 4 of 4 on each processor. Not checked: a real Mac with a Retina screen, a game with ROMs on a Mac (no ROMs in CI), and the app bundle, Mac conventions and disk image (R6.2, R6.3). NAT-PMP finds no gateway on macOS (it reads `/proc/net/route`); R6.4. R6.2 is done: `docs/MACOS.md`. `tools/ci/mac_bundle.sh` makes `NBA JAM Recomp.app` (Info.plist with the app ID, macOS 11, Retina, games category; an icon made from the SVG; the mods and read-me files in `Contents/Resources`; signed ad hoc). The CI job starts the bundled program as a user would: it makes `~/Library/Application Support/NBAJamRecomp`, copies the 41 shipped scripts there, passes audit A, and a screenshot shows the window, the app menu and the Dock icon. Command keys added (Ctrl+Cmd+F and Cmd+Return for fullscreen, Cmd+V to paste; Cmd+Q is SDL's menu), the keys screen names the Mac keys, and the fullscreen setting now follows the window (the green button). Not checked: controllers over Bluetooth, the keys pressed by hand and Retina, on a real Mac. R6.3 is done: `tools/ci/mac_dmg.sh` makes `NBAJamRecomp-<version>-macos-universal.dmg` (the app, a link to Applications, and a read-me for the first start, since the app is signed ad hoc and not by Apple). The `macos-dmg` CI job takes the image on runners that did not build it (Apple Silicon and Intel), mounts it, copies the app to /Applications, checks the signature and both processors, and starts it there: audit A passes and the shipped scripts reach Application Support. The draft release now carries the image, and takes only packages (test output is named `test-*` and left out). README, the shipped read-me and the release page explain the first-start warning. Not checked: a download from the release page on a real Mac (quarantine and the Open Anyway steps). R6.4 is partly done: NAT-PMP and PCP find the router on macOS (the default route from `sysctl`, not `/proc/net/route`); the app gives a reason for the Local Network question (`NSLocalNetworkUsageDescription`); `docs/MACOS.md` explains that question and the firewall one; the `macos` CI job runs nattest on both processors and checks the gateway is found. Not done: `nettest` between a Mac and Windows or Linux, which needs ROMs and two machines that can reach each other.

## Phase R7: Android

| ID | Model | Task | Check |
|---|---|---|---|
| R7.1 | Opus | Native build (NDK, SDL's Android project, OpenGL ES 2 path that already exists) for 64-bit ARM, as an APK built in CI and signed with the project's own key. The key is created by the project owner and stored as a CI secret, never in the repository. | APK installs and reaches the picker on an emulator in CI |
| R7.2 | Opus | **ROMs on Android:** files are chosen with the system file picker (single files, zips or a whole folder) and scanned by CRC as on desktop. No broad storage permission. | Import a zip on the emulator; game becomes available |
| R7.3 | Sonnet | **Touch controls:** on-screen stick and three buttons plus start and coin, movable and resizable, with opacity setting, hidden automatically when a controller connects. Menus already take touch from U1.3. | Screenshots; layout saved and restored |
| R7.4 | Sonnet | Controllers over Bluetooth and USB, including phone clip pads; several controllers for local multiplayer; TV boxes with a remote can at least navigate the menus. | Scripted input tests |
| R7.5 | Opus | **Lifecycle:** pause and silence on switching away; state kept when the system reclaims the app (uses N1); online, leaving the app drops the seat cleanly with the N4.7 reconnect window instead of freezing the table. | Background and foreground on the emulator, offline and in `nettest` |
| R7.6 | Opus | **Performance:** full speed on a mid-range phone with the simple shaders; CRT shaders stepped down automatically; battery saver frame pacing; audio latency measured. | Frame time log on two device classes |
| R7.7 | Opus | **Online on Android:** Wi-Fi and mobile data, network change mid-game handled, R5.2 green on ARM64, a phone against Windows, macOS and Linux. | Four-platform game in `nettest`, equal hashes |
| R7.8 | Sonnet | Phone layouts of the Part 2 and Part 4 screens: portrait refused or adapted, text sizes, safe areas around notches, on-screen keyboard instead of the system one where it fits. | Screenshots at three phone sizes |

**Status (R7):** R7.1 is partly done. `tools/ci/fetch_sdl.sh android` gets the checked SDL 2.30.9 source; `tools/ci/android_build.sh` puts SDL's own Android project around the program (`dist/android/main.cmake`, the same determinism flags as the Makefile) and builds a debug APK for arm64-v8a and x86_64. On Android the program asks for OpenGL ES 2.0 (the shaders already had a GLSL ES version) and keeps everything in the app's private storage. The `android` CI job installs the APK on an API 30 x86_64 emulator, starts it, and checks it is still running with no crash after 25 s and that the screen is drawn; the screenshot shows the game picker. The shipped scripts, overlays and read-me files are APK assets, unpacked on each start and copied into the data folder as on the desktop (24 scripts for NBA Jam on the emulator); the app is landscape. The menus speak touch (a Back button in the corner, the back gesture is Back, no F-key hints). The data folder is the app's folder on shared storage, `Android/data/io.github.richvam.NBA_JAMs_Recomp/files`, which a computer sees over USB. Not done: the project's own signing key (the owner creates it and stores it as a CI secret; the APK is signed with the debug key), the arm64 build has not run on a device, and the APK is not in the release. R7.2 is done on the emulator: "Add ROMs" (one or more files) and "Add a ROM folder" open the system file picker (`dist/android/NBAJamActivity.java`); what is chosen is copied into `roms/` without a storage permission, never overwriting (another size gets " (2)"), and the games are looked for again with a message ("Added 1 file: 0 of 5 games ready"). `tools/ci/android_import_test.sh` chooses a zip in Download in the real picker and checks the app's report. Not checked: a game becoming playable (no ROMs in CI), the folder picker, and a real device. R7.3 is done apart from a real device: `src/app/touch_pad.cpp` draws a stick, Shoot, Pass, Turbo, Start and Coin over the whole window (a layer the GL presenter puts on top, so the side areas of a wide phone are used and the CRT look does not touch them) and plays them as player 1, online too. The stick has eight ways measured in pixels with a dead zone; a finger may slide from one button to the next. Settings, Touch: Automatic (on a touch screen while no controller is connected), On or Off, size, opacity, Arrange (drag them; saved in the configuration) and back to the default places. `tools/headless/touchtest` checks the buttons, the stick, arranging, the saved layout and the picture (19 checks); the emulator drags Pass in Arrange and the new place is saved. Not checked: playing a game with them (no ROMs in CI), on a real phone. R7.4 is partly done: controllers use the same code as on the desktop (one per player, up to four, with the controller profiles), and the touch controls hide when one connects. A TV remote works the menus: its arrows move, the centre key chooses (it was ignored before) and Back goes back. Each screen change is logged; the emulator test opens Settings and Controls with remote keys and checks the log. A game played with the Android build against Windows, and the AYN Thor's built-in controls in menus and games, were reported working by the owner. Not checked: Bluetooth and USB controllers on a real device in CI. R7.5 is done apart from the reconnect window: when the app is put away a game pauses (the pause menu) and its sound stops, and the game is kept in `states/resume.state` (a save state, N1) before Android holds the app. Brought back, the file is dropped; if the system closed the app meanwhile, the next start goes on with that game, paused, from the same place. An online game is left when the app is put away, so the others end at once instead of freezing; holding the seat to come back waits for N4.7. `tools/audit/h_lifecycle.pad` and `h_resume.pad` (with ROMs) put the app away during a game, quit as the system would, and start again: the game state after the resume equals the kept one. The emulator test puts the app away with Home and brings it back (same process, both logged). Not checked: an online game left this way in `nettest`, and a real phone closing the app. R7.6 is partly done: the GPU timing that steps the CRT shaders down (W5.3) now also works on OpenGL ES (`GL_EXT_disjoint_timer_query`); before, it was off on phones. Settings, Video, "Log frame times" writes a line per 120 game frames to `frame_times.log` (and the Android log): emulation and drawing time, the time between frames against the game's own rate and how many were late, GPU time, and the audio latency (queued plus the device buffer). Android's battery saver keeps the picture at Smooth at most while it is on. On the Linux build at 800x600 with CRT: 4.4 ms a frame, 0 late of 120, audio 11 to 33 ms queued plus 21 ms. Not done: the log from two phones (the owner's S24+ and AYN Thor). R7.7 is partly done: a game survives a network change. The host gives each game a key with the welcome; a side that hears nothing for 0.6 s sends where it is now (its seat and the key), and the other side takes the new address when the key matches (the others in a mesh hear it with the next roster). `nattest` moves the player, then the host, to another router with another public address at frame 200 of a game: both reach frame 600 in step. The move is found only when the side that stays can be reached at its new address without a new invitation (an open or full cone router, or the relay); otherwise the game ends as before after 10 s. A phone against Windows was played by the owner over Wi-Fi. Not checked: mobile data on a real phone, macOS and Linux against a phone, the four-platform table. R7.8 is partly done: portrait is refused (the app turns to landscape, either way round); the menus keep clear of a camera cut-out in the window and of the rounded corners (a third of each radius, read from Android on every size change and logged); the project's own on-screen keyboard is the one used for names and codes, without the system keyboard opening over it (a plugged-in keyboard still types). Text keeps its size relative to the screen: the 400x300 menu is scaled to the screen height. The emulator test turns the screen into 720x1280, 1080x2340 and 1080x1920 and takes a screenshot of each (`android-shots/phone-*.png`) with the app still running. Not checked: a phone with its camera inside the picture, readability on a small phone.

## Phase R8: first full release

| ID | Model | Task |
|---|---|---|
| R8.1 | Opus | Cross-play matrix: every pair of Windows, Linux, macOS and Android plays a full game, and a four-player table with one of each, with equal hashes. Rooms list a mixed set of platforms; a platform icon shows next to each name. |
| R8.2 | Sonnet | One tag builds everything: Windows installer and zip, Linux AppImage and archive, macOS disk image, Android APK, checksums, and the release page from R2.2. |
| R8.3 | Haiku | README, in-app help and the online guide checked against the released build on each platform, in both languages. |
| R8.4 | Owner | **Pre-built ROMs (owner testing before V1):** with real files, check that NBA JAM T.E. Special Edition and NBA Maximum Hangtime 1.3 start and play from `roms/` without the source repositories: (a) the program ROM chips under other names, loose and zipped; (b) the `program.bin`, `gfx.bin` and `sound/` of a `tools/build_roms.sh` build, as a folder and as a zip; (c) MHT 1.3 with and without `nbahangt.zip` (music and speech, silent without it); (d) the menu art reads from them; (e) the missing-file messages in the game list are right when `gfx.bin` or `sound/` is left out. |

**Status (R8.1):** started. Each player now says what it plays on when joining (Windows, Linux, macOS or Android), the host sends every seat's platform with the lobby updates, and the lobby shows it after each name ("Player 2 (Android)"). `nattest` has four players say four platforms and checks that everyone sees all four. A player on a version without this shows no platform; nothing else changes. Seen by the owner: a Windows host and an Android phone, "Player 1 (Windows)" and "Player 2 (Android)", 42 ms, direct, and a full game of NBA Hangtime between them with no desync. The other pairs (macOS and Linux against a phone or Windows) are still to play. Not done: rooms (N4 does not exist yet), an icon instead of the name, and the matrix itself: a full game for every pair of platforms with equal hashes needs the four machines (macOS only in CI, Android only on a phone or the emulator, and the hashes need ROMs, which CI does not have).

**Status (R8.2):** a `v*` tag builds every package (Windows installer and zip, Linux AppImages, archives and Flatpak, the macOS disk image) and now the Android APK, and the draft release has them all with `SHA256SUMS.txt` and the page from the changelog (R2.2), which lists the APK and how to add ROMs on Android. The release APK is built in release mode, aligned and signed with the project's key from four CI secrets (`docs/ANDROID.md` has the commands for the owner); a tag without the key stops the release instead of shipping an APK signed with another key. Every branch build signs a `-testkey` APK with a throwaway key, so the signing steps are tested without the secret. Not done: the owner's key (so no tag has been built with it yet).

**Status (R8.3):** started against the current branches (not yet a released build). `README.md` now covers Android throughout: the platform list, the download table, installing the APK and where its files are (and that uninstalling deletes them), adding ROMs with the file picker, touch and the back gesture, touch controls and their settings, TV remotes, resuming after Android closes the app, cross-platform online play with the platform shown in the lobby, the longer code, a network change mid-game, and two Android troubleshooting lines. The shipped `README.txt` has an ANDROID section and the same online lines; the in-app help on Android names where the touch controls and ROM import are. Each claim was checked against the code. Not done: checking on each platform's released build, and the second language (the project is English only for now, so "both languages" does not apply yet).

**Status (R8.4):** not started. The loading code is in (`src/app/romload.cpp`, `src/app/games.cpp`); it was only tested with synthetic files, as no ROMs are available in CI.

**Gate:** advisor sign-off on the matrix, then publish.

## Limits to expect

* **macOS will warn that the developer is unidentified.** Removing that warning needs an
  Apple Developer membership, which is a yearly fee. Without it, users approve the app
  once in System Settings; recent macOS versions make this a few more clicks than before.
* **Windows may show a SmartScreen warning** on an unsigned installer until R3.3 lands
  a free signing route, if one is granted.
* **Android is sideload only.** A store listing costs a one-time fee and brings review
  policies that a ROM-dependent fan project may not pass. Users enable installs from
  the browser once.
* **iOS is not included.** It has no free route for distributing a native app.
* **Phones on mobile data are usually behind strict NAT,** so they will be relayed through
  a room member more often than PCs (N2.3), and Wi-Fi is the realistic way to play.
* **Cross-play rests on R5.** One platform-dependent calculation anywhere in the
  emulation shows up as desyncs between a phone and a PC and nowhere else.
* **Touch controls are a compromise** for a game built around a stick and turbo button; a
  controller is the intended way to play on Android.
