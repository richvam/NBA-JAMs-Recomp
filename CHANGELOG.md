# Changelog

What changed in each version of NBA JAM Recomp, written for players.

**Rule:** every pull request adds at least one line under "Unreleased", in the section it
belongs to. CI checks this (`tools/ci/check_changelog.py`). A pull request that changes
nothing a player or modder would notice (CI, refactoring, the roadmap) is marked with the
`no-changelog` label instead. At release time "Unreleased" becomes the release page.

Sections, in this order: **Added**, **Changed**, **Fixed**, **Online**, **Known issues**.

## Unreleased

### Added
- Photo mode goes back: up to 10 seconds before you paused, frame by frame, a second at a time (Shift with , and .) or anywhere on a new timeline at the bottom. LB and RB can be held down. Replays have the timeline too.
- Court view: a slider for each game for how much of the court you see, from closer than Widescreen to the whole court. In Settings, in the pause menu, and on [ and ] while you play. Only your own picture changes, also online.
- Controls, "Dribble move": one button or key for turbo pressed twice quickly, which throws elbows and in the Hangtime games spins past your man on the run.
- Keyboard keys can be changed in Controls, like the buttons of a controller.
- Photo mode, in the pause menu of an offline game and in a replay's menu: the moment stands still while you slide and zoom to any point of the court, also outside the game's camera. Hide the score and names, step frame by frame, choose a look, and save the picture as large as your window. The game goes on from exactly where it was.
- Full court: a fourth picture shape (F7, or Settings, Video, Shape) that shows the whole court at once during play, both baskets included, with a camera that stands still. All five games. It keeps its true shape, so a 16:9 screen has bars above and below; Settings, Video, "Full court height" stretches it to the full height instead. Online, each player can use it without the others.
- Fantasy draft (T.E. and SE), "Whole league drafts": the other teams draft too, two players each, and the computer's team you meet plays with the pair it drafted, also through a ladder. Off by default.
- For Lua mods: nba.image draws a picture from the running game's own ROMs (a player's face, a team logo, a name) on the overlay, at its own size or another.
- New Lua mod hot_zones.lua (Maximum Hangtime 1.3): each player has a hot spot on the court, as in 1.03, with the same spot for each player and the same rules. A jump shot from it is almost sure to go in until he has made one, and again after two. The spots are drawn on the court (an option hides them), bright while the bonus is ready. Off until you switch it on in the Lua mods menu. Created players get the spot 1.03 gives them. 1.03's disc and sounds are not in 1.3's ROMs.
- Settings, Game, "Show mod messages": what Lua mods report at the bottom of the game (an alley-oop scored, a mod started). They are now hidden unless you switch this on. Script errors always show, and the log file has everything.
- Lua mod practice.lua (every game) is now also a shootaround, in one script: 1 player (the default), 2 players of one team or all 4, with no game clock or shot clock. Players who sit out are hidden and wait by the basket you shoot at, the ball comes straight back to your player after a basket and the camera stays there, and you choose which players the computer runs. New option "On fire", off by default: whether a player catches fire after three baskets in a row. The announcer is off by default. In an online game all four players are in.
- New Lua mod hitboxes_hangtime.lua (NBA Hangtime and Maximum Hangtime, every version): the boxes Hitboxes draws for Tournament Edition and Special Edition, from Hangtime's own collision tests. Each player's body box, the ball reach used for steals and blocks, the push reach, the ball and the rims. They stay on the players in 4:3 and in widescreen. Like Hitboxes it can be switched on over a replay recorded without it.
- For Lua mods: nba.text, nba.rect and nba.line take a depth, so a drawing on a player or a rim stays on it in widescreen, also at the ends of the court, and nba.picture says which picture a drawing belongs to. Mods that do not use them draw as before.
- Replays show what each player pressed, down the side of the screen his team is on: the stick, Shoot, Pass and Turbo, the newest at the top, with how many frames each was held. Only for people; computer players show nothing. All five games, every replay you already have. I, X on a controller, the bar or the menu switches it off, and the choice is kept.
- The inputs of a replay can be shown as letters (S, P, T) or as the buttons of an Xbox or PlayStation controller: B, on the keyboard or the controller, the bar or the menu switches between them. The buttons are the ones in each player's own control profile.
- The Replays screen lists the Lua mods a replay was recorded with and their options, which it always plays with in place of yours, and says which one is missing or is another version when it cannot be watched.
- Lua mods that only show something, such as Hitboxes (Tournament Edition and Special Edition) and Hitboxes (Hangtime), can be switched on over a replay that was recorded without them, under Also show in the Replays screen or in the menu while watching. They cannot change the replay.
- Replays: every game longer than ten seconds is recorded, from its start to when you quit it, and listed under Replays in the main menu. A replay holds the button presses and how the cabinet was set up, not video, so it is a very small file (.njr). Export saves one to send to somebody (on Android through the share sheet) and Import, or dropping the file on the window, opens one. While watching: pause, 5 or 30 seconds back and on, one frame at a time, a quarter speed to x8, and Take over, which lets you play on from that moment. A bar along the bottom has the timeline and every control with its button, drawn for the keyboard or the controller you use (Xbox, PlayStation, Nintendo); all of it can be clicked or tapped, and it can be hidden. Works for all five games, online games and Lua mods. The one watching needs the same ROMs and the same mods; if a replay stops matching the recording, the program says so. A game continued from an older save state is not recorded.
- New Lua mod hot_spots.lua (Maximum Hangtime 1.03): shows each player's hidden hot spot on the court, the zone the game tests, in his team's colour and with his number. It is bright when his next jump shot from it gets the game's +80% bonus and dim when it does not, turns white while he stands in it, and can show how many baskets he has made from it. The game is not changed. Maximum Hangtime 1.3 (built from the source) and NBA Hangtime have no hot spots; there the mod does nothing and says so in the log.
- Settings > Game > Version: choose which Maximum Hangtime to play when both are in roms/: 1.3 (built from the source zip, the default as before) or 1.03 (the MAME nbamht.zip, which has the hidden hot spots). Also `mht_version=1.3` or `1.03` in nbajam_recomp.ini. When the chosen one is missing, the other is used.
- Settings, Video, "Frame rate": Original (54.7, the default, as before), Match display (one game frame each screen refresh with vsync, so on a 60 Hz screen the game and its sound run about 10% faster, with no tearing) and Smooth (the screen's rate with vsync, each picture a blend of the last two game frames; same game speed, a faint ghost on fast moves). Online games always use Original. The frame-times log now says how many pictures a second were shown.
- Quick save and load on a controller: hold Back and click the left stick (L3) to save, the right stick (R3) to load. It uses buttons the games do not, and Back's coin is held back while you do it. Settings, Program, "Quick save on a controller" turns it off or switches to Back + right stick left / right.
- Save states are on by default, with keyboard shortcuts: F9 saves, Shift+F9 loads, Ctrl+F9 changes the slot (three slots per game). Offline games only; the pause menu still has Save and Load.
- A new app icon: a basketball with JAM across it, on Windows (the program, the installer and its uninstaller entry), Linux, macOS and Android. On Android the app is now marked as a game, so the launcher and Settings list it under Games, and the icon is adaptive (it follows the round or squircle mask of your launcher).
- New Lua mod spin_move.lua (NBA JAM, T.E., SE): Hangtime's spin move. Double-tap turbo while running with the ball (the old games' elbow move) and he spins past his man with Hangtime's own spin frames, in his team's colours, then runs on with the ball; standing still, or within 2 seconds of a spin, it is still elbows. Needs nbahangt.zip in the roms folder (the frames are read from it at start). Changes the program and graphics in memory only; both players of an online game need it on. Checked in forced scenes in all three games; not played by hand yet. Lua: nba.other_game, nba.other_read16/32, nba.other_sym and nba.other_image read another game's ROMs; nba.gfx_add, nba.gfx_end and nba.gfx_capacity add pictures to the graphics in memory.
- New Lua mod alley_oop.lua (NBA JAM, T.E., SE): a pass to a teammate under the basket, with no opponent on the passer, becomes a lob that he catches in the air and dunks, as in Hangtime. Switch it on in the Lua mods menu before the game starts; it puts a small piece of game code into the program ROM in memory only, and switched off it changes nothing. Both players of an online game need it on. Checked in computer-vs-computer games (about 4 lobs in 5 end in a basket; the rest are stolen, blocked or missed); not played by hand yet.
- The halftime-stats look of the second screen's Info page now covers NBA Hangtime and Maximum Hangtime too, with their INJURED and TRNOVR rows, and players' names there. Lua: nba.sym_name(address) gives the symbol at an address.
- The second screen's Info page looks like the game's halftime stats screen on T.E. and SE (Panel info mod): the score, quarter and clock, then each player's stats in blue and red team panels with the better teammate's number in green. Mods can fill it with nba.panel_box.
- The README and Android notes describe the two-screen panel. The log file records the second screen the app found, for bug reports from other dual-screen handhelds.
- The second screen's Info page, filled by Lua mods: the new Panel info mod shows the score, quarter and clock in all five games, and Show info adds each player's shooting and fire. Mods can add their own rows with nba.panel(label, value, color).
- The second screen's Online page: your role, the room code while hosting, every player's ping, the input delay and a desync warning, with Online menu and Leave (tap twice) buttons.
- The second screen's panel has buttons: on the Game page, Pause menu, Screenshot, Save, Load, slot, Reset and Quit (tap twice); on the Video page, Look, Shape, Scaling, Scanlines and Volume. Online, Save, Load and Reset are off, as in the pause menu.
- Android with two screens: the second screen now shows the panel (a status line and Game, Online, Info and Video pages, filled in by later updates) instead of a test pattern. On a computer, start the program with --panel-window to see the panel in a second window.
- Android handhelds with two screens, such as the AYN Thor: the game opens on the larger screen, and the other screen shows a test pattern for now (the first step towards a menu panel there). Settings, Screens, "Game on" picks the screen or turns this off; a change applies the next time the app starts. Phones with one screen are unchanged.
- A log file for bug reports: logs/nbajam_recomp.log in the data folder (the session before is kept as nbajam_recomp.old.log). It holds the version, the system, controllers, games started, Lua script messages and online events (joins, nicknames, address changes, disconnects, desyncs); each file stays under about 512 KB.
- Frame time display, like MangoHUD, in the menus' lettering and colours: frame rate against the game's own rate, frame time with the longest, emulation time, GPU time and a graph of the last 120 frames. F10 or Settings, Video, "Show frame times".
- CPU vs CPU: "Label players: CPU" (on by default) shows "CPU VS CPU" during play, and on Hangtime and Maximum Hangtime keeps player 1 from being tagged as a person over the court.
- NBA JAM T.E. Special Edition and NBA Maximum Hangtime 1.3 load from pre-built ROMs in the roms folder: the program ROM chips, or the program.bin, gfx.bin and sound/ of a build from tools/build_roms.sh (a folder or a zip of it), with no source repository needed.
- Releases include the Android APK (64-bit ARM, Android 5 or later), listed on the release page with how to add ROMs on Android.
- Settings, Video: "Log frame times" writes how long frames take, late frames and the audio delay to frame_times.log. On Android the CRT looks now step down by themselves on a slow phone, and the battery saver keeps the picture at Smooth.
- Android: putting the app away pauses the game and stops its sound; if Android closes the app meanwhile, the game goes on from the same place on the next start. An online game is left instead of freezing the others.
- On-screen touch controls in a game: stick, Shoot, Pass, Turbo, Start and Coin, shown on a touch screen while no controller is connected; size, opacity and places in Settings, Touch (R7.3).
- Android: Add ROMs and Add a ROM folder open the system file picker and copy the choice into the ROM folder (R7.2); the data folder is visible over USB (Android/data/io.github.richvam.NBA_JAMs_Recomp/files).
- Menus: a Back button in the corner when they are used by touch or mouse; on Android the back gesture is Back.
- An Android build in CI: a debug APK for 64-bit ARM (and x86_64), started on an emulator, where it reaches the game picker (R7.1, not released yet).
- macOS: the reason shown in the Local Network question, and online help for it and the firewall (R6.4).
- macOS download: a disk image with the universal app for Apple Silicon and Intel; drag it onto Applications (R6.3). The first start needs Open Anyway, as the read-me in the image says.
- macOS app bundle with its icon, data in Application Support, Command-key shortcuts (Ctrl+Cmd+F, Cmd+Return, Cmd+V), built and started in CI (R6.2). Still no Mac download (R6.3).
- A macOS build in CI: one universal program for Apple Silicon and Intel, tested on both (R6.1). There is no Mac download yet; the app bundle and disk image are R6.2 and R6.3.
- A save state made on one computer loads on another (Windows, Linux x64 or ARM64) and plays on identically, checked by `tools/golden/state_cross.sh` (R5.3).
- Linux: a Flatpak (`...-linux-x86_64.flatpak`), built from source and tested in its sandbox in CI; ROMs go in its own folder (drag them onto the window).
- Linux on ARM 64-bit: an AppImage and a portable archive, built and tested on an ARM machine in CI.
- Linux: an AppImage (`...-linux-x86_64.AppImage`), one file that runs on current distributions and the Steam Deck; data in `~/.local/share/NBAJamRecomp`. Tested in CI on Ubuntu 24.04, Debian 12, Fedora 41 and Arch.
- README: how to check a download against the release's `SHA256SUMS.txt`, while the program is not signed.
- ROMs can be dragged onto the window (files, zips or a folder): they are copied into the ROM folder and the games are looked for again. "Open my ROM folder" in the main menu opens it.
- Windows: a crash writes a report (`crashes/*.txt` and a minidump `*.dmp`) in the data folder, to attach to an issue.
- A Windows installer (`...-windows-x64-setup.exe`, Inno Setup): per user, no administrator prompt, Start menu and optional desktop shortcut, data in `%APPDATA%\NBAJamRecomp`; uninstalling keeps your ROMs and saves unless you say yes. Built and tested (silent install and uninstall) in CI.
- Menus fill a wide window: on a 16:9 or 21:9 screen the menus are laid out that wide (up to 21:9; wider windows get black sides), instead of a 4:3 box.
- Controls: "Plays as" puts a controller on any cabinet player (1 to 4), kept for that controller, so two controllers can play on the same team.
- If the graphics card cannot draw the chosen look (F4) fast enough, the program switches to the next
  cheaper one on its own and says so. `frame_time_log=1` in `nbajam_recomp.ini` writes how long
  the picture takes to `frame_times.log`.
- Settings, Video: "Widest view" limits Widescreen to 16:9 or 21:9 if the full width of a very wide
  screen feels too zoomed out; the rest of the window gets sides. Shape there now also offers
  Widescreen.
- True widescreen on NBA Hangtime, Maximum Hangtime and NBA JAM (1993) too (F7, "Widescreen").
- True widescreen on NBA JAM T.E. 4.0 and T.E. Special Edition: press F7 until it says
  "Widescreen" and, during play, the court, stands and crowd fill a wide window instead of
  sides being added. Nothing is stretched and the game itself is not changed. Menus, team
  select, halftime and other fixed screens stay 4:3.
- Widescreen: the players' names, turbo bars and the shot clock spread out to the sides of
  the wide picture, each player's at their own side; centred signs stay in the middle.
- Save states (off by default): turn on Settings, Program, "Save states" and an offline game's pause menu gets Save and Load with three slots per game. They are never available online.
- Lua mods: a "Lua mods" menu, per-game settings in `mods.ini`, and two scripts: quarter
  length and no team-select timer.
- Controller remapping: profiles per player and per game, button shortcuts, import and export.
- The program shows its version, build and data folder in About, and its version on the
  main menu. `NBAJamRecomp --version` prints it.
- Your files can live in your user folder (`%APPDATA%\NBAJamRecomp` on Windows,
  `~/.local/share/NBAJamRecomp` on Linux), so the program can be installed where it cannot
  write. The zip and tar packages stay portable: they ship with `portable.txt` and keep
  everything in their own folder, as before.
- A copy without `portable.txt` that finds an older setup next to the program offers to
  move it.
- This changelog.
- Release pages are written from this changelog: what changed, which download is for which
  system, first-run steps, and whether the version plays online with the previous one.
- News: the main menu tells you when a newer version has been published and the News screen
  shows its release notes. It only informs you; nothing is downloaded or installed. Turn it
  off with Left/Right on "News and updates" or `news=0` in `nbajam_recomp.ini`.
- About shows the latest release and where to get it.
- Side fill (F8): around a 4:3 picture on a wider screen you can have black, the picture
  itself blurred and dimmed, or an overlay.
- Overlays and borders, as in RetroArch: PNGs in the `overlays` folder are shown around
  the game, drawn over it where they have a transparent opening. RetroArch border overlays
  (`.cfg` with its `.png`) can be copied in as they are. Two original borders are included.
- A Settings screen (from the main menu): picture shape, scaling, look, scanline strength, what fills the sides of a 4:3 picture, fullscreen, volume, the cabinet switches (free play, four players, country, video clips) and the check for new versions. The keys F4 to F8, F11, - and + still work.
- An on-screen keyboard, so a controller is enough to type the host's address, the UDP port and a new profile's name. A physical keyboard still types, and Ctrl+V pastes.
- The Online screen remembers the last five hosts you joined, under "Join again".
- A pause menu in the game: Esc, the Guide button, or holding Start and Back on a controller. Resume, volume, screenshot, settings, controls, Lua mods, help, coins, service credit, TEST switch, reset, and quit to the game list. Online the game goes on while it is open, and what would change the game is greyed. The held buttons can be changed to L3 and R3 in Settings.
- Menu music and sounds: the menus play the highlighted game's own tune and its cursor, confirm and back sounds, from its ROMs. Switches and a volume for them in Settings, Sound tab; "Music on" shows in the status line. Without the game's ROMs the menus are silent.
- Settings, Video: "Menus inside a TV's safe area" keeps the menus away from the edges a TV cuts off.
- Lua mods can share code: `nba.include("lib/name.lua")` runs a file from `mods/lib/`. And `nba.sym("name")` gives the address of a name from the game's source, on T.E. 4.0, T.E. Special Edition 5.02 and Maximum Hangtime 1.3.
- Lua mod options can be switches, number ranges or a tick per player, can be put under headings, and can grey each other out.
- Online games over the internet usually need no router settings any more: the host's router is asked to open the port, and players join with a short code; if that is not enough, the host lets a player in by the player's own code.
- Lua mods can be set from the pause menu during an offline game. Options a mod marks as live change the game at once; the others apply next game.
- A player on the host's own home network can join with the host's code too: the game finds the host on that network by itself.
- Lua mods can react to the game: `lib/jam.lua` calls `on_matchup`, `on_game_start`, `on_quarter(n)` and `on_game_end` on NBA Jam T.E. 4.0, T.E. Special Edition 5.02 and Maximum Hangtime 1.3.
- Lua mods can press buttons (`nba.press`) and draw text, boxes and lines over the game picture (`nba.text`, `nba.rect`, `nba.line`).
- Online games run the host's Lua mods on every computer, with the host's options; any mod can be used online now. A player whose mod files differ is told which one.
- Lua mods can use game addresses and game events on NBA Hangtime (L1.3 and L1.1), Maximum Hangtime 1.03 and NBA JAM 1993 too.
- The README lists the cabinet codes of every game, and docs/CODES.md the secret players of T.E. and SE.
- New Lua mod codes_te.lua: tournament mode, big head and maximum power for T.E. and T.E. Special Edition as switches, without entering the cabinet codes.
- codes_te.lua now has every T.E. and Special Edition cabinet code: huge head, quick hands,
  goaltending, shot percentage, computer assistance off, baby-size players, expanded roster,
  switch teams at halftime, and the secret players (chosen by name for each player).
- New Lua mod codes_mht.lua: the number and stick codes of NBA Hangtime (L1.3, L1.1) and
  Maximum Hangtime (1.3, 1.03) as switches.
- New Lua mod codes_jam.lua: the NBA JAM (1993) cabinet codes as switches.
- The cabinet code mods show "CODES ACTIVE:" and the forced codes at tip-off.
- New Lua mod unlock_players.lua: pick any hidden player for each player slot, on every game,
  without entering initials or a PIN.
- unlock_players.lua: expanded rosters on T.E. (turbo on team select steps through all of a
  team's players).
- Lua mods can no longer write NVRAM (saved player records, audits, operator settings):
  nba.write8/16/32 stop the script with an error there.
- New Lua mod handicap.lua (every game): a head start of up to 50 points for either team, with
  "Only against the CPU" on by default.
- "Protect records" (on by default) in the scripts that change a game: such a game is not
  counted in the players' saved records.
- New Lua mod operator_settings.lua (T.E., SE): the service menu's game settings as options,
  without changing the saved settings; on SE also expanded rosters.
- New Lua mod cpu_difficulty.lua (T.E., SE): the computer players' skill, and the catch-up help
  off.
- New Lua mod fire_rules.lua (T.E., SE): baskets needed to catch fire, always or never on fire
  for each team.
- New Lua mod turbo_rules.lua (T.E., SE): infinite turbo per player, turbo drain and refill.
- New Lua mod rules.lua (T.E., SE): shot clock off or another length, injuries off, goaltending
  not called.
- New Lua mod full_game.lua (every game): a started game is paid through all four quarters.
- New Lua mod target_score.lua (every game): first to N points wins, and a mercy rule.
- New Lua mod fast_boot.lua (every game): no wait on the power-on screen, and optionally no
  "any button to continue" prompt after a blank NVRAM.
- modtest: NVPREP=<frames> boots the game once first, so a test starts from a valid NVRAM.
- New Lua mod practice.lua (every game): the game clock stands still and there is no shot clock.
- New Lua mod show_info.lua (T.E., SE): shooting, turbo and on-fire counters for each player on the overlay during play.
- New Lua mod stats_export.lua (T.E., SE): saves the box score of each finished game to stats/ as CSV and JSON Lines.
- fantasy_draft.lua ladder slots: four ladders, each with its own pair and teams beaten, chosen in the mods menu and resumed where they were left, also after closing the program; "Start over" drafts a new pair into a slot.
- fantasy_draft.lua ladder mode: a drafted pair takes on the computer's teams one game after another, in the game's own order, with its teams beaten kept in stats/ (not in the players' records). Option: the computer drafts too, from the players left.
- fantasy_draft.lua options: draft order (fixed, random, loser of the last game first), the pool (team rosters, all players, everyone with the hidden players), the same player on both sides, and replaying the last saved draft. Every draft is saved to stats/.
- Lua scripts can read back the files they saved in stats/ (`nba.load`); not in an online game.
- New Lua mod fantasy_draft.lua (T.E., SE, offline): the players who joined draft players from every team on team select, in snake order with a pick timer, and play with them on the team they then choose.
- Lua scripts can read a player's buttons (`nba.input`) and keep them from the game for a while (`nba.hold`).
- New Lua mod sound_options.lua (T.E., SE): turns the music during play, or the announcer, off. The referee's whistle and the team select, halftime and end-of-game tunes stay.
- New Lua mod random_matchup.lua (T.E., SE): random teams and player pairs on team select, for the players, the computer or both, with any teams left out.
- New Lua mod auto_initials.lua (T.E., SE): enters each chosen player's initials and birthday on the record screen with that player's own controls, so the saved record loads without typing.
- New Lua mod hitboxes.lua (T.E., SE): body boxes, ball reach, push reach, the ball and the rims on the overlay during play.
- Lua mods can write files into stats/ with nba.save (plain names, size and rate limits, no reading back) and read the local date with nba.date.
- New Lua mod cpu_vs_cpu.lua (every game): whole games between two computer teams, one after another, for watching.

### Changed
- Fantasy draft (T.E. and SE): the draft waits for you. It opens on a page that starts with Shoot, a player is drafted with a second press of Shoot (Pass takes the first one back), and after the last pick the teams are shown until you press Shoot to play, or Pass to draft again. Each pick has its own clock, now in a box with a bar that runs out under the heading; the last page says which picks the clock made. "Time for a pick" is 30 seconds unless you change it, and can be 90.
- Fantasy draft (T.E. and SE): a new draft page with every player's face in a grid, and beside it the player under the cursor with his team and the game's eight ratings from 0 to 10, also for the hidden players. Pass sorts by team, name, all ratings or any one of them; Turbo with up or down goes a page. You pick your team first, then draft. "Time for a pick" can be "No limit", and the drafted players' faces are on the matchup screen.
- Replays: Take over is now for practice. Pick a player, 15, 30 or 60 seconds (or no limit) and a count down of 0, 3, 5 or 10 seconds; the other players repeat what they pressed. When the time is up: Retry from the same moment, Back to the replay, or Keep playing.
- Test builds between releases are named after the date of their newest change, for example 2026.12.29-375-ge4e3f80, not after the last release (2026.11.06). This is the version in About, on the main menu, in the log and in the Android file name.
- No countdown on the team select screen in all five games: the Lua mod no_select_timer.lua is now on by default, once also for existing installs. Switch it off in the Lua mods menu to bring the countdown back.
- The README is shorter and laid out like other recomp projects; the full detail moved to docs/GUIDE.md. The project is now named as a fork of Pocket_lucho's NBA JAM Recompiled, and the support link was removed from the README, README.txt and the About screen.
- The README files and the in-app help describe Android: installing, adding ROMs, touch controls, and playing online against computers.
- Android: the menus keep clear of rounded screen corners and camera cut-outs, and typing a name or code uses the game's own keyboard without the phone's keyboard opening over it.
- Online codes: with both IPv4 and IPv6 (most phones) the code to type is the short 10-character one again; the longer code with the IPv6 address is shown under it, for when the short one does not connect.
- Save states are now the same bytes on every build (R5.1). States saved by earlier versions do not load.
- The pause menu opens by holding Start for one second on a controller (a quick press still joins
  the game). Start + Back opened a Windows menu; it and L3 + R3 can still be chosen in Settings,
  Program.
- The pause menu no longer has Lua mods: changing them in the middle of a game could leave it
  in a state the scripts do not expect. They are set in the main menu.
- "Quarter length" says in its description that over 9:00 the game clock does not show the time
  correctly (the quarter still lasts the time chosen).
- The emulator can now save and load the whole state of a running game (every CPU, sound board, video and timer), checked on all five games, together with the state of the Lua scripts that are running and the changes they made to the program ROM. There is no save menu yet; this is groundwork for later online features. A state is about 1.6 MB (110 to 140 KB compressed) and takes about 0.1 ms to save and 0.13 ms to load.
- The read-me has a Lua mods section, and mods/README.txt lists every script that comes with the program, the games it runs on and which ones stay off online.
- The CRT mask is as coarse at 4K as at 1080p (it was twice as fine at 4K), and it lines up
  with the picture wherever the picture sits on the screen.
- Windows: the program draws at the monitor's real resolution when display scaling is set to
  150% or 200%, instead of being enlarged by the system. A new window is sized from the
  screen (about three quarters of its height) instead of always 1200x900; `scale=` in the
  settings file still sets a fixed size.
- Scaling (F5) is now Fit, Smooth or Integer, and **Fit is the default**: the picture fills
  the height of the screen with crisp pixels, so there is no border above and below at
  1080p or 4K. Integer is still there and says so when it leaves a large part of the screen
  unused. An `integer_scale=` line in an older settings file is not carried over.
- Shape (F7) is now Original 4:3 or Stretch. Stretch is the old 16:9, 16:10 and fill modes
  under an honest name, and works on any monitor shape, ultrawide included. There is no true
  widescreen view yet (see Known issues).
- The interface and the documentation are English only for now. The language option is gone
  from the main menu.
- Downloads are on the Releases page; builds are no longer kept in the repository.
- The README is rewritten for players: download, where the ROMs go, first run, controls,
  online, mods and troubleshooting. Build instructions moved to `docs/BUILDING.md`.
- The version is taken from the release tag instead of the build date.
- Menus, messages and the in-game notices are drawn in the project's own chunky lettering instead of the plain 8x8 font. The screens are laid out as before; file names and web addresses keep the plain font so their lower case stays readable. Rebuilt screens follow.
- The main menu is rebuilt: the games in a list with the highlighted game's name in its own lettering beside it, and the reason when a game cannot be played. Colours, background and lettering follow the highlighted game when its ROMs are there. Everything on it works with a controller, keyboard or mouse. Quitting asks first. "Look for ROMs again" rescans the roms folder without a restart. The news on/off switch moved to Settings.
- The Lua mods and Controls screens are rebuilt in the new style. Lua mods shows the list and the highlighted script's page side by side, with the whole description. Controls groups who (game, player, profile), the buttons and the profile; a button is still bound by pressing it.
- The Online, lobby, About and News screens are rebuilt like the rest of the menus and work with a controller, keyboard or mouse. The lobby lists the players with their ping, and the host can change the input delay there. About is now "About and help": it lists the controls of each player as they are set now, and the program's keys. The UDP port is typed instead of stepped.
- In a game, Esc opens the pause menu instead of leaving the game at once; "Quit to the game list" is in the menu.
- The README files describe the menus and the pause menu first; the F-keys are shortcuts.

### Fixed
- Changing the picture shape (F7) or the court view ([ and ]) while a game or a replay is paused shows the new picture at once. Before, Widescreen and Full court appeared only when play went on.
- Fantasy draft (T.E. and SE): the button presses of team select could take the first player before the draft was even seen.
- Fantasy draft and Panel info on Special Edition: many players had another player's name in the text (the face, the ratings and the player on court were right), because SE has its own list, with Jordan, O'Neal, Lewis, Laimbeer and Petrovic.
- Menus: the mouse wheel scrolls the box under the pointer (it scrolled the one last used), the small arrows of a box can be clicked, a click on < or > of a setting goes the way it points, sliders follow the mouse and a finger, and long texts can be read to the end with the keys or a controller.
- Maximum Hangtime 1.3 from a pre-built program.bin and gfx.bin, without the sound ROMs (no nbahangt.zip in roms/), did not start the same way every time: the sound board ran leftover memory as its program. An online game could go out of sync and a replay could stop matching. Now every start is the same. With the sound ROMs nothing changes.
- Windows (installed copies): an update now really replaces the included Lua mods you did not edit, and the game symbol tables. Until now the old files stayed, without a message. What was updated, or could not be, is in the log file. Also when the Windows user name has letters such as é or ñ.
- Fantasy draft (T.E. and SE): when you picked your team quickly the match started behind the draft, and the drafted players did not play. The game now waits on team select until the draft is over. When both sides play as the same team, each has its own drafted players.
- Alley-oop mod (NBA JAM, T.E., SE): after a lob the player who jumped for it could no longer be steered, so he ran off into the stands or stood still until the next pass to him. He is steered again as soon as he lands, and no lob starts during an inbound or for a player who is falling or being shoved.
- What Lua mods draw (Hitboxes, on-screen numbers) was too far left in the widescreen view.
- With "Quarter length" or "No select timer" on, other Lua mods could say "not available on this game", and widescreen could be missing: the game was no longer recognised once its program was patched.
- Sound options (T.E., SE): with the announcer off, the game no longer says "To Maxwell" in place of every announcer line. The mod now uses the games' own silence code.
- Uneven frame pacing on Windows: about one game frame in six came 33 ms after the one before instead of 18, because Windows 11 rounds a short sleep up to 15.6 ms for a window that is not in front. The program now waits with a high-resolution timer; measured on a 360 Hz screen, no late frames out of thousands, where the previous build had 20 in every 120.
- Alley-oop mod: a real pass from a guarded player now becomes an alley-oop. The mod called the lob off when a defender was near the passer, which in a real game is nearly always, so most passes by a human player gave none; Hangtime has no such rule. With "Pass with turbo held", turbo pressed together with pass now counts even when it is let go before the ball leaves his hands (about 10 frames later). Checked with real presses of the pass button in all three games.
- An update now replaces the included Lua mods in your mods folder with their new versions, unless you edited them. Before, a mod already there was kept as it was: Panel info, for example, stayed at its old version and showed Hangtime without the stats screen.
- With an overlay border as the sides of a 4:3 picture, menus, the pause menu and the messages at the bottom were cut off at both edges. The border is now drawn only around a 4:3 game picture.
- Android: the app no longer closes when the screen size or density changes (a fault in the new log file when Android starts the program again in the same process).
- "Music on" in the menus' bottom corner is no longer drawn over the Back button.
- Android: a TV remote's centre key now chooses in the menus.
- Android: online play could not make a socket (the app did not ask for network access); the home-network search keeps Wi-Fi from dropping broadcasts, and NAT-PMP and PCP find the router.
- nattest: on the Apple Silicon CI runner the jitter is printed but not compared and the ping bound is wider (the runner adds delay and jitter of its own); Linux and Intel Macs still check both.
- macOS CI: the network test (nattest) has the loopback addresses its simulated routers need.
- macOS: NAT-PMP and PCP now find the router (the gateway was read from a file macOS does not have).
- The fullscreen setting follows the window when fullscreen is changed with the window's own control.
- Lua mods give the same results on every computer (R5.4): `pairs()` visits keys in the same order in every run, `math` functions and `^` give the same bits on Windows, Linux and ARM64, and in an online game `math.random` draws the same numbers on every peer.
- `make CXXFLAGS=...` no longer drops C++20 and the determinism flags (R5.2).
- Builds now give the same game on every compiler and processor: no padding in save states, an exact timer division (it used `long double`), a written-out sound table (it used `pow`), and the same rules for integer overflow and floating point everywhere (`docs/DETERMINISM.md`).
- The build now always uses C++20, also when the environment sets its own compiler flags (as Flatpak builds do).
- The build after the pause and online picker changes: a comment had swallowed the rest of a line in the game list.
- With a controller, "Online game" in the main menu could only be used for the last game in the
  list. Left and right on that row now choose the game.
- Widescreen: a strip of the stands at the right edge (16:9) could stay empty, where the original
  screen ended.
- Widescreen: popup boxes (the controls help at the tip-off) moved to the side while their text
  stayed in the middle. Only names and turbo bars along the top spread out now.
- Widescreen: players, the ball, hoops, poles and padding near the sides are drawn whole instead
  of missing or cut off where the original 4:3 screen ended.
- Saving the Settings screen no longer switched the shape from Widescreen back to Original 4:3.
- Widescreen: the end-of-quarter banner and other messages low on the screen stay whole in the
  middle; only the players' names and turbo bars spread to the sides.
- `--pad-script` files saved with Windows line endings work (every `expect` line failed before).
- A Lua script that read a ROM address out of range, or wrote to NVRAM, got a confusing error ("invalid option '%0'") instead of the message with the address.
- With a controller in use, moving or resizing the window under a still mouse pointer no longer takes the focus away from the controller.

### Online
- Chat, in the lobby and during a game, for everybody there, players and watchers. In a game press T (or /), type, and Enter sends it; the lines show at the bottom left of the picture for a few seconds, each name in its own colour, with who joined or left among them. The controller keeps playing while you type. With a controller, choose "Say something" in the lobby or the pause menu. Settings, Game: from everybody, only players, or off, and a word filter (on). Messages go only through the host of the game, to no server. Everybody needs this version to read them.
- A lobby that stays: create it first, send the code, then pick games one after the other; after each game everybody is back in the lobby. Everybody chooses which player to be (P1 to P4, or watching), the host can move people, and places can change between games. The host picks the game or lets everybody vote. Everybody needs this version.
- Join at any time with the code, also while a game is running: you watch, and Start takes any seat nobody plays, as at a cabinet. Up to 8 people in a lobby: four play, the others watch.
- The host can remove somebody, in the lobby or in the pause menu.
- The players' names over online games, in each game's own style: under each player's plate, where names too long for it scroll, at the top centre ("A & B VS C & D"), or off (Player names, in Settings, the pause menu and the replay menu). Replays of online games show them too; such a replay needs this version to be watched.
- Codes are 7 letters, like ABC-DEFG, when the host's port is the usual one (7845), and 10 at most. The very long codes with IPv6 are no longer shown; "Copy a backup code" has them for when the short one does not connect. A host who opened port 7845 in the router by hand is now also found when the code names another port.
- When a player leaves or loses the connection, the others play on. The computer plays for whoever left (the game's own computer player, in all five games), at once when they quit and after 10 seconds when the connection is lost, until somebody takes the seat with Start. If the host leaves, the next player becomes the host. A game used to end for everybody. Everybody needs this version or a newer one to play together.
- NBA Hangtime and Maximum Hangtime take three and four players, online and on one computer: they always ran as the two-player cabinet. As in NBA JAM, players 1 and 2 are now one team and players 3 and 4 the other. For two players against each other, turn off "Four players" (Settings, Game) on the host.
- Rollback netcode: the host can turn on **Rollback** in the lobby. The game then runs at once with a guess for the others' buttons and corrects itself when the real ones arrive, so a long or unsteady connection (Wi-Fi, other countries) shows up as small corrections instead of freezes, with only the input delay you choose as lag. The host's Lua mods run for everyone, as under lockstep, and the game is kept as a replay. To join a rollback game with Lua mods, players need this version or a newer one. How it compares on every kind of connection: docs/ROLLBACK.md.
- The first time you host or join an online game you choose a nickname, and then the game is hosted or joined. It is kept, so you are asked once; change it with "Nickname" on the Online screen.
- Nicknames: Online, "Nickname" (up to 16 characters). Everyone in the lobby sees each player's nickname, and the in-game tag shows yours.
- The lobby shows what each player plays on: Windows, Linux, macOS or Android.
- An online game goes on when a player's network changes mid-game (a phone moving from Wi-Fi to mobile data), when the other side's router lets the new address in.
- Widescreen and 4:3 players can play each other online: each player's choice only changes
  their own picture, never the game.
- Hosting opens the router's port by PCP or NAT-PMP too, when the router has no UPnP.
- IPv6: a computer with a public IPv6 address adds it to its code (the code gets longer), and a
  player who has IPv6 too connects over it, with no router in the way. An IPv6 address can be
  typed as the host's address too.
- A player who cannot reach the host at all (both behind strict routers) can join through a
  player already in: the host's lobby shows a longer code for that, and the host's player
  list says who comes through whom.
- The lobby shows your connection type (open, moderate or strict) and, for every other player,
  the ping, the jitter and whether the path is direct, relayed or through the host.
- Games with three or four players react faster when the players are far from the host but
  near each other: every player sends their inputs straight to the others too, and the host
  is only the way round when two players cannot reach each other.
- For developers: how the games draw, and the plan for true widescreen, are written down in
  `docs/WIDESCREEN.md`; the program does not show more of the court yet.
- For developers: the emulator can draw the game's blitter commands into a wider picture and
  watch the game's display routine, without changing the game (`widetest` checks it). Nothing
  uses it yet.
- For developers: a wide picture of Tournament Edition 4.0 gameplay can be drawn off-screen at
  any width from 400 to 1000 columns: the court floor, the stands and the courtside crowd
  continue to the sides, and players, the ball and the hoops keep their place. The game is not
  changed. The program does not show it yet; `widetest` checks it and can save pictures.
- An online game does not start while a Lua mod that writes memory or runs every frame is
  switched on, because the players could not be kept in sync. Mods that only patch the game
  at load still work if every player has the same ones on. "Quarter length" is affected and
  has to be off online.

### Known issues
- "No team select timer" removes the countdown on one of the two screens it looks for on
  T.E. and T.E. Special Edition.
- Long mod descriptions are cut off in the Lua mods list.
