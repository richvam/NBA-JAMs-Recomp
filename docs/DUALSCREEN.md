# Dual-screen Android (AYN Thor and similar)

Plan for a second-screen mode in the Android build. The second screen becomes a touch panel for
menus and game information. Game controls stay on the device's buttons and sticks, and the
game screen stays clear. The mode works in all five games, offline and online. On a phone with one screen,
nothing changes.

Status: D1 to D6 are built, not yet tested on a device. The rest is planned.

## 1. What other projects do (research, November 2026)

| Project | How the second screen is driven | What goes on it |
|---|---|---|
| [rosbean/balatro-dualscreen](https://github.com/rosbean/balatro-dualscreen) | Android app plus a Lua overlay on the game. Finds the display through Android's display API, not by model name. Its code comes from a BanjoRecomp Android dual-screen build (GPL-3.0) | Hand, Play/Discard buttons, shop, menus. Top screen: table, jokers, score. Falls back to one screen |
| [samyost1/tmc-android](https://github.com/samyost1/tmc-android) (Minish Cap, SDL3 native port) | A plain Android `Presentation` that shows up by itself on the second display | Map, dungeon automap, quest status, touch inventory, a setting to hide the top HUD |
| [exojosh/AynThorSecondScreen](https://github.com/exojosh/AynThorSecondScreen) (Minecraft) | A separate companion app looks for a `DISPLAY_CATEGORY_PRESENTATION` display. The game streams JSON over a loopback socket (127.0.0.1:48291) and the app sends taps back | HUD, hotbar, minimap, inventory, chat with its own keyboard, key buttons |
| [JoeCorrell/AYN-Thor-Dualscreen-Mods](https://github.com/JoeCorrell/AYN-Thor-Dualscreen-Mods) (Stardew) | Companion APK. The game mod serves a WebSocket on 127.0.0.1:7786 | Map, calendar, journal, touch inventory |
| Emulators: Azahar (2123+), melonDS and Cemu forks | Built-in second-screen output, with per-device presets ("Internal: Top, External: Bottom" for the Thor) | The DS/3DS lower screen, Wii U GamePad |

What they show:

* **Two patterns.** Either the panel lives in the same app as a `Presentation`/second view
  (Balatro, Minish Cap, emulators), or it is a companion app fed over a loopback socket
  (Minecraft, Stardew). We own the whole program, so the in-process pattern is simpler: one
  APK, no ports to collide on (the Minecraft mod's `adb reverse` port clash is a known
  problem), no IPC lag, and one signing key.
* **Detect, don't guess.** Every project finds the display through `DisplayManager` and
  falls back to one screen. None checks the model name.
* **Display order differs by device.** On the Thor the *top* screen is reported as the
  external/presentation display. The AYANEO Pocket DS and the Retroid dual-screen add-on
  report the *bottom* one. Emulators handle this with a swap preset, so we need one too.
* **Known problems.** Reports on Azahar and Cemu mention taps on the bottom screen not
  registering, input dead until a restart, and crashes when the display comes and goes. Touch
  on the second display and hot-plugging need tests of their own.
* **Licence note.** BanjoRecomp-derived code is GPL-3.0, and BanjoRecomp turns down AI-written
  contributions. Write our own code against the Android SDK; don't copy theirs.

## 2. Constraints in this codebase

* SDL **2.30.9** (`tools/ci/fetch_sdl.sh`). On Android, SDL2 has one `SDLActivity` with one
  surface, so it cannot open a second window on another display. The panel needs its own
  Android surface, made in `dist/android/NBAJamActivity.java`.
* Everything is drawn with GL (`gl_present.cpp`), and the menu toolkit (`ui/`, `canvas.h`)
  draws into a canvas. The panel can reuse the canvas code and render to its own buffer.
* Online play is deterministic lockstep (`netplay.h`). **The panel must never touch emulation
  state directly.** Everything it does goes through the same paths as a controller or the
  pause menu, and never game input.
  That keeps online play and replays in sync with no further work.

## 3. Architecture

```
 top display  ── SDLActivity surface ── game (GL), as today
 bottom display ─ PanelPresentation ── SurfaceView ── ANativeWindow
                                             ▲            │ touches (JNI queue)
                          panel frames (RGBA)│            ▼
        native: panel.cpp ── ui canvas ──────┘   panel_input → menu actions (never game input)
```

1. **Finding the display (Java, `NBAJamActivity`).** `DisplayManager.getDisplays(DISPLAY_CATEGORY_PRESENTATION)`
   plus a `DisplayListener` for hot-plugging. A setting (Settings, Screens, "Game on";
   `dual_screen=` in the ini) chooses the game's screen: *Larger screen* (default; physical
   size, so the Thor's 6" top screen), *This screen*, *Other screen* or *One screen only*.
   SDL's activity can't be moved once it has started: closing it shuts down the native side.
   So the launcher icon opens a small `Launcher` activity that shows nothing. It reads the
   setting from the ini, opens the game's activity on the chosen display with
   `ActivityOptions.setLaunchDisplayId`, and closes. If the system refuses that display, the
   game opens where Android puts it. A changed choice applies at the next start. The panel
   is a `Presentation` on whichever screen the game is not on.
2. **Panel surface.** The `Presentation` holds a `SurfaceView`. Its `Surface` goes to native
   code through JNI (`ANativeWindow_fromSurface`).
3. **Panel rendering (native, new `src/app/panel.cpp`).** First version: draw with the
   existing `ui` canvas into an RGBA buffer, and copy it in with `ANativeWindow_lock`/`unlockAndPost`
   at 30 fps, and only when something changed. That needs no second GL context, so the
   GL-context bugs that come with Azahar-style approaches don't apply. Later, if needed: an
   EGL surface that shares the game's context.
4. **Panel touch.** `onTouchEvent` on the panel view puts touches, as fractions of the panel,
   into a lock-free queue. The main loop reads the queue once per frame, at the same point as
   SDL events, so input timing matches a controller exactly.
5. **Desktop testing.** `--panel-window` opens the panel as a second SDL window on
   Linux/Windows/macOS, so it can be built and tested without a Thor. The headless test tool
   (`tools/headless`, as `touchtest` does) drives the panel layout in CI.

## 4. What the panel shows (all games)

Pages run along a tab strip on the panel, and **Game** is the default page. The panel is for
quick taps between plays, not for playing the game itself. They use only features that already
exist for all five games.

| Page | Contents | Offline | Online |
|---|---|---|---|
| **Game** | Pause, resume, save/load state (slots with thumbnails), reset, quit to picker, swap screens | Everything | Pause asks every peer; save states are host-only, as today |
| **Info** | Score, clock, quarter, on-fire status and team picks, read from Lua mod hooks (`mods.h`) per game. Where a game has no hook yet, hide the item | Yes | Yes (read-only) |
| **Online** | Host/join, room code, players and their pings, input delay, desync warning, nicknames, chat with the built-in `ui/keyboard`, so Android's keyboard never covers the game | n/a | Yes |
| **Video** | Shader, widescreen, integer scale, panel brightness, "panel off" (black, still takes touches) | Yes | Yes |

Extras that cost little:

* **Spectating:** when spectating (roadmap N5), the Info page fills the panel.
* **Lua:** add `panel.*` to the mod API (draw text and boxes, add a button) so mods can put
  their own page on the panel.

## 5. Offline and online rules

* The panel sends no game input. Everything it does is a menu action, the same one the
  pause menu runs, so it cannot desync a lockstep game.
* Panel-only things (pages, brightness, layout) are never sent over the network and never
  saved in a state.
* Menu actions that change the shared session (pause, quit, settings that affect emulation)
  go through the existing netplay control messages. The panel calls the functions the
  pause menu already calls.
* Chat and the lobby use the existing netplay socket. The panel adds no new ports.

## 6. Phases

| Phase | Work | Done when |
|---|---|---|
| **D1** (built) | Find the display, the setting, `Launcher`, `Presentation` with a test pattern (colour bars, size, a dot and a count for each touch), hot-plug handling, safe on one screen | The Thor shows the game on top and the pattern on the bottom. Taps there are counted on the first try. Turning the second screen off and on does not crash. Phones behave as before |
| **D2** (built) | `src/app/panel.cpp` draws the panel (status line, page, tab strip) with the menu lettering, 240 lines high in the screen's shape. Android: a `SurfaceView` in the Presentation; native code copies the picture in with `ANativeWindow_lock` at most 30 times a second, only when it changed. Touches go through a lock-free queue read once a frame. Computers: `--panel-window` opens it as a second window (mouse = finger). `paneltest` checks it in CI | Desktop and Thor show the same panel. Tabs switch on the first tap |
| **D3** (built) | Game page: Pause menu/Resume, Screenshot, Save, Load, Slot, Reset, Quit (a second tap confirms). Video page: Look, Shape, Scaling, Scanlines, Volume. Each runs the code of the pause menu or the F key with the same checks (Save, Load, Reset offline only). The status line shows what a button just did | Pause, states and settings from the panel work in all five games |
| **D4** (built) | Online page: role and nickname, the room code while hosting, each player's ping, jitter and relay, player count, input delay, a red desync warning (refreshed twice a second). Online menu button from the game list; Leave (two taps) works in the room and in a game. Chat is left for later: the netplay protocol has no chat message, so it needs a new packet that every player must have | Thor vs PC online for a whole game with the panel used throughout: no desync over 30-frame hashes |
| **D5** (built) | `nba.panel(label, value, color)` in the Lua API: rows for the Info page, cleared each frame like the drawings. `panel_info.lua` (all five games): score, quarter and clock; on T.E. and SE the page is drawn like the game's halftime stats screen (`nba.panel_box`: score, quarter and clock, names, eight stat rows, who plays, the better teammate in green). `show_info.lua` (T.E., SE) adds a row per player. A game with no mod on shows how to turn one on | Rows from a mod show during play in every game |
| **D6** (built) | No per-model presets: "Larger screen" uses physical size, which covers the Thor, the Pocket DS and the Retroid add-on whichever screen each calls built-in. The device table in `ANDROID.md` marks each "not tested". The second screen's size goes to the log file. README §4 and §7 describe the panel. The release itself is the project owner's step | Each device checked on hardware, or marked "not tested" |

## 7. Risks

* **Activity on the external display.** Some Android builds limit `setLaunchDisplayId` to
  trusted displays. `Launcher` then opens the game where Android puts it, and the panel goes
  on the other screen. Set "Game on" to *This screen* to skip the move entirely.
* **Touch focus on the second display.** Android routes touches to the focused display, which
  is what breaks taps in emulator ports. Make the `Presentation` focusable and test touches on
  both screens at once early.
* **Battery/performance.** A redraw on change at 30 fps through `ANativeWindow_lock` costs
  little. Measure it with the existing frame-time log.
* **Upgrading SDL to 3** would add native multi-window on Android. That is a separate project
  and not needed for this plan.
