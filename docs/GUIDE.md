# NBA JAM Recomp: the full guide

The [README](../README.md) covers the basics. This page has everything else.

Contents: [Installing](#installing) · [ROMs](#roms) · [Files and updates](#files-and-updates) ·
[Controls](#controls) · [Touch and two screens](#touch-and-two-screens) ·
[Picture](#picture) · [Cabinet codes](#cabinet-codes) · [Online](#online) ·
[Lua mods](#lua-mods) · [Troubleshooting](#troubleshooting)

## Installing

The Windows installer needs no administrator rights: it installs for your user, adds a Start
menu entry (and a desktop one if you tick it), and keeps your ROMs, settings and saves in
`%APPDATA%\NBAJamRecomp`; the Start menu has a shortcut to its `roms` folder. Uninstalling
asks whether to delete that folder too, and keeps it unless you say yes. The archives need no
installing: unpack them anywhere. The AppImage is one file: make it executable
(`chmod +x`, or Properties, Allow executing) and run it; on a Steam Deck, in desktop mode. It
keeps your ROMs, settings and saves in `~/.local/share/NBAJamRecomp` (drag ROMs onto its
window, or use Open my ROM folder). The Flatpak installs with
`flatpak install --user NBAJamRecomp-<version>-linux-x86_64.flatpak` (or by opening it in
your software centre) and runs in a sandbox that sees only its own folder:
`~/.var/app/io.github.richvam.NBA_JAMs_Recomp/data/NBAJamRecomp`, with the ROMs in its `roms`.
Drag ROMs onto its window, or use Open my ROM folder. Windows may show a SmartScreen warning
because the program is not signed: choose "More info", then "Run anyway".

On a Mac, open the disk image and drag NBA JAM Recomp onto Applications. It keeps your ROMs,
settings and saves in `~/Library/Application Support/NBAJamRecomp` (drag ROMs onto its window,
or use Open my ROM folder). The app is not signed with an Apple developer certificate, so the
first time macOS says it cannot check it. On macOS 15 and later: open it once, click Done,
then in System Settings, Privacy & Security, click **Open Anyway** next to "NBA JAM Recomp was
blocked". On macOS 11 to 14: Control-click the app in Applications, choose Open, then Open.
After that it opens normally. The disk image has these steps in a read-me too.

On Android, open the APK on the phone and allow installing from the app you opened it with
when Android asks (it is not in the Play Store). The app turns to landscape. It keeps your
ROMs, settings and saves in `Android/data/io.github.richvam.NBA_JAMs_Recomp/files`, a folder a
computer also sees over USB. Uninstalling the app deletes that folder, ROMs and saves
included: copy it first if you want to keep them.

**Checking a download.** The program and installer are not signed yet, so Windows cannot
say who made them. Each release lists the SHA-256 checksum of every file in
`SHA256SUMS.txt`. In PowerShell, `Get-FileHash .\NBAJamRecomp-<version>-windows-x64-setup.exe`
prints the checksum of your copy; it must be the same as the one in that file. On Linux,
`sha256sum -c SHA256SUMS.txt --ignore-missing` checks every file you downloaded; on a Mac,
`shasum -a 256 -c SHA256SUMS.txt --ignore-missing`.

## ROMs

Copy your own files into the `roms` folder: next to the program for the archives, or
`%APPDATA%\NBAJamRecomp\roms` for the Windows installer. The program recognises
every file by its contents (CRC32), whatever its name, inside zips and sub-folders too,
so there is nothing to unpack or rename.

The easiest way: **drag your ROM files, zips or a folder of them onto the program's window**
while the game list is shown. They are copied into the `roms` folder and the games are
looked for again at once. **Open my ROM folder** in the main menu opens the folder itself;
after copying files there by hand, choose **Look for ROMs again**.

On Android, choose **Add ROMs** in the main menu and pick one or more files (zips too) in
the phone's file picker, or **Add a ROM folder** to pick a whole folder. They are copied into
the app's `roms` folder (a file that is already there is not copied twice) and the games are
looked for again; the message says how many games are ready. No storage permission is asked
for. Files copied into `Android/data/io.github.richvam.NBA_JAMs_Recomp/files/roms` from a
computer over USB work too.

**Pre-built ROMs.** Special Edition and Maximum Hangtime 1.3 also load from ROM files that
were already built, without the source repositories:

* the program ROM chips themselves (SE: `uj12`/`ug12`; MHT 1.3: `U54`/`U63`), under any name,
  loose or in a zip, together with the graphics and sound ROMs as above;
* or what [`tools/build_roms.sh`](../tools/build_roms.sh) writes for the game: a folder (or a zip
  of it) holding `program.bin` and `gfx.bin`, plus `sound/u3.bin`, `u12.bin` and `u13.bin` for
  SE. `program.bin` is recognised by its contents; `gfx.bin` and `sound/` are read from the
  same folder. Maximum Hangtime takes its music and speech from `nbahangt.zip` when it is there
  (they are not part of the source release), and is silent without it.

## Files and updates

The downloads are **portable**: settings, saves, screenshots, controller profiles, mods and
ROMs all stay in the unpacked folder, because it contains a file called `portable.txt`.
Without that file the program keeps them in your user folder instead
(`%APPDATA%\NBAJamRecomp` on Windows, `~/.local/share/NBAJamRecomp` on Linux,
`~/Library/Application Support/NBAJamRecomp` on a Mac). The About
screen shows which folder is in use.

Updating: unpack the new version over the old folder, or into a new one and copy `roms`,
`saves` and `nbajam_recomp.ini` across. The main menu tells you when a newer version has
been published (**News and updates**; it only tells you, nothing is downloaded, and it can
be switched off there).

## Controls

In the menus: the directions move, A (Enter) chooses, B (Esc) goes back, the shoulder
buttons (Q and E) change tab, X (Delete) is the extra action a screen names at the bottom.
The mouse and touch work too. The bottom line always says which button does what, in the
names of the device you used last. A TV remote works the menus: its arrows move, the centre
key chooses and Back goes back.

Each controller is one player: the first connected is player 1, and so on. To play as
another player (for example players 1 and 3, on the same team), open **Controls**, choose
the controller and set **Plays as**; this is kept for that controller (offline games; online
the host gives each computer its seat). To change its buttons, open **Controls** in the main menu:
choose the controller, choose or create a profile, choose an action and press the button, or
the key on the keyboard, for it. Any game can have its own profile. One button can hold several arcade buttons at once
(shove, turbo shot and two shortcuts of your choice). Profiles can be exported and imported
as `.ini` files. **About and help**, tab Controls, lists what every action is on right now.
Keys belong to the player with the number chosen under Controller. A key that one of his other
actions has changes places with it; keys of another player and the program's own keys are
refused. They are kept in `nbajam_recomp.ini`.

**Dribble move** puts turbo pressed twice quickly on one button or key. It is on nothing until
you choose one (`dribble=` in a controller profile, `p1_dribble=` in the ini). What happens is
the game's own double tap: with the ball and some turbo left the player throws elbows, and in
NBA Hangtime and Maximum Hangtime he spins past his man when he is on the run. The NBA JAM games
have no spin of their own; the Lua mod `spin_move.lua` adds it. None of the games takes it in the
first seconds after the tip-off, and it does not work without the ball. Online it is sent like
the two presses it stands for.

Where a box holds more than fits, small arrows at its right edge say so: scroll it with the
wheel, a finger or a click on the arrows, or go into it with the directions.

**Settings** (main menu, or "Video and sound" in the pause menu) has the picture (shape,
scaling, look, scanlines, what fills the sides of a 4:3 picture, fullscreen, the TV safe
area, a log of frame times), the sound (volume, the menus' music and sounds), the touch
controls, the cabinet switches and the program's own options. The menus play the highlighted game's own music and sounds, from its
ROMs; without them they are silent.

The keyboard also has shortcuts for what is in those menus:

| Key | Does |
|---|---|
| Esc | pause menu |
| F1 | help over the game |
| F2 | test switch (the game's service menu) |
| F3 | reset the game |
| F4 | picture: sharp, smooth, scanlines, CRT, curved CRT |
| F5 | scaling: Fit (fills the height, crisp pixels), Smooth (the same, filtered), Integer (whole-number size, may leave borders) |
| F6 | scanline strength |
| F7 | shape: Original 4:3, Widescreen, Full court (the whole court at once), or Stretch (fills the window, distorts the picture). Widescreen is true widescreen on all five games: during play you see more of the court, as wide as the window, nothing stretched; fixed screens stay 4:3, and the players' names and turbo bars spread out to the sides. It needs the game's symbol file in `mods/sym` (included); without it F7 skips Widescreen. |
| F8 | around the 4:3 picture on a wider screen: black, the picture blurred and dimmed, then each overlay in the `overlays` folder (see [Overlays](#overlays-and-borders)) |
| F9 | quick save in the current slot while playing offline; Shift+F9 loads it, Ctrl+F9 changes the slot (1 to 3) |
| Controller: hold Back, click the left stick (L3) to save, the right stick (R3) to load | the same quick save and load; Settings, Program, "Quick save on a controller" turns it off or switches it to Back + right stick left / right (`quick_save_pad` in the ini) |
| F10 | frame times (frame rate, frame time, graph), like MangoHUD |
| F11 or Alt+Enter (Mac: also Ctrl+Cmd+F or Cmd+Return) | fullscreen |
| F12 or Print Screen | screenshot, saved in `screenshots` (on a Mac laptop the F keys may need fn) |
| P | pause without the menu |
| - and + | volume |
| 9 | service credit |

## Replays

Every game longer than ten seconds is recorded, from its start until you quit to the game
list, and kept in `replays/<game>` (the newest 20 of each game; imported ones are never
removed). That is not much space: one busy player takes about 35 KB for 15 minutes and four take
about 80 KB, so 20 of all five games come to 3 to 8 MB. **Replays** in the main menu lists them: **Watch**, **Export**, **Delete**, and
**Import a replay**.

A replay is not a video. It holds every button press and how the cabinet was set up, and the
game is played again from them, so ten minutes is a few kilobytes.

**Sharing.** Export asks where to save the `.njr` file; on Android it opens the share sheet.
To open one from somebody else, use Import a replay or drop the file on the window. To watch
it you need:

* the same ROMs (for Maximum Hangtime the right version, 1.3 or 1.03, is chosen for you if you
  have it)
* the same Lua mods it was recorded with. They are not in the file, only their names and
  options; you don't have to switch them on, and yours are left as they were

A replay made by another version of the program usually plays. The recording is checked as it
goes, and if it stops matching you are told from which moment.

**What the file contains.** The game's saved memory from when the game started, which includes
its high scores and the initials entered on it, and what the mods read from their own saved
files. Keep that in mind before you post one.

**While watching,** a bar along the bottom has the timeline and every control with the button
that does it, drawn for the keyboard or the controller you used last. Click or tap any of it:
a control, or a place on the timeline. On the picture itself, the middle pauses and the sides
go back or on.

| | Keyboard | Controller | Touch or mouse |
|---|---|---|---|
| Pause | Space | A | bar, or the middle |
| 5 seconds back or on | Left, Right (30 with Shift) | left, right | bar, or left / right side |
| Speed, x1/4 to x8 | Up, Down | up, down | bar |
| One frame back or on | `,` and `.` | LB, RB | bar |
| Take over | T | Y | bar |
| Menu | Esc | Start or Guide | bar, or Back on Android |
| Players' inputs on or off | I | X | bar |
| Inputs as letters, Xbox or PlayStation buttons | B | B | bar |
| Hide or show the controls | H | Back | |

**The players' inputs** run down the sides of the picture: the left team's on the left, the right
team's on the right. The newest is at the top. Each row is the number of frames it was held (99
at most), the stick (a ring is the middle) and the buttons: **S** shoot, **P** pass, **T** turbo.
**Buttons** on the bar shows them as Xbox or PlayStation buttons instead. A replay does not know
what kind of controller was used, so these are the buttons in that player's control profile on
your computer (A, B and X unless you changed them).
Only people are shown, never a computer player, so there is nothing in attract mode. Two people on
one team share their side.

**Lua mods.** The Replays screen lists the mods a replay was recorded with. It always plays with
exactly those and their options. If one is missing or is another version, it says so and the
replay cannot be watched, because the game would go another way. Under **Also show** are mods
that only draw, such as Hitboxes (Tournament Edition and Special Edition) or Hitboxes
(Hangtime) (NBA Hangtime and Maximum Hangtime): switch them on there, or in the menu while
watching, even if they were off in the game. They cannot change the replay. They start afresh
when you go back.

**Take over** puts you in the game at that moment, to try something else and then go back. It asks
which player you play, for how long (15, 30 or 60 seconds, or no limit) and how long it counts
down first (at once, 3, 5 or 10 seconds); your choices are kept. Any controller plays the player
you picked, and the others repeat what they pressed in the replay. Nobody plays a computer's
player until you press Start for him. When the time is up: **Retry** from the very same moment,
**Back to the replay**, or **Keep playing** with no limit. The menu (Esc, Start) has the same while you
play. A game with no limit is saved as a new replay, with everything that led up to it; short
tries are not kept.

Loading a save state made in the same game keeps the recording going from that point. Loading
one from another day ends it, because there is no way back to how that game started. Sound is
only on at normal speed.

## Touch and two screens

**Touch controls** (Android, or any touch screen): a stick and Shoot, Pass, Turbo, Start and
Coin buttons are drawn over the game for player 1. A finger can slide from one button to the
next. On Android they show by default while no controller is connected and hide when one
is; on a computer they are off until switched on. **Settings**, tab **Touch**: Automatic, On or Off, their size and opacity, **Arrange**
(drag each one where you want it; kept for next time) and back to the default places.

**Two screens** (Android handhelds such as the AYN Thor): the game opens on the larger screen
and the other one becomes a touch panel with four pages, picked with the tabs at its bottom:

* **Game**: Pause menu or Resume, Screenshot, Save and Load (save states are on by default; **Settings**, **Program** turns them off), the slot, Reset, and Quit (tap twice).
* **Online**: your role, the room code while hosting, each player's ping, the input delay and
  a desync warning; **Online menu** from the game list, and **Leave** (tap twice).
* **Info**: what Lua mods show there. Turn on **Panel info** (Lua mods): on T.E., SE, Hangtime
  and Maximum Hangtime the page looks like the game's halftime stats screen (score, quarter
  and clock, then each player's field goals, 3-pointers, points, dunks, assists, steals,
  blocks and rebounds, on the Hangtimes injuries and turnovers too; the better teammate's
  number in green, the worse in red for injuries and turnovers). NBA JAM (1993) shows the
  score, quarter and clock: its stats are not known.
* **Video**: Look, Shape, Scaling, Scanlines and Volume.

The panel never presses game buttons: the game is played with the device's controls, and
online, Save, Load and Reset are off as in the pause menu. **Settings**, tab **Screens**,
"Game on": Larger screen, This screen, Other screen, or One screen only (used the next time
the app starts). On a computer, `NBAJamRecomp --panel-window` shows the panel in a second
window.

On Android everything works by touch as well: tap to choose, tap a tab to switch, and the
back gesture (or the **< Back** button in the corner) goes back; in a game the back gesture
opens the pause menu. Switching to another app pauses the game; if Android closes the app
while it is away, the next start goes on with that game, paused, from the same moment.

## Picture

### Widescreen

Press F7 until it says "Widescreen" (or choose it in Settings, Video, Shape). During play every game shows more of the court, as wide as your window, with nothing stretched. The game itself is not changed, so a widescreen player and a 4:3 player can play each other online.

| Window shape | Example | What you get |
|---|---|---|
| 16:9 | 1920x1080, 2560x1440, 3840x2160 | 534 game columns instead of 400 |
| 21:9 | 2560x1080, 3440x1440, 3840x1600 | about 712 to 720 columns |
| 32:9 | 5120x1440 | 1000 columns (the widest), thin sides |

Menus, team select, halftime, the final stats and other fixed screens stay 4:3. The players' names and turbo bars move out towards the sides; popups and messages stay in the middle. At the ends of the court the wide view stops short of the game's own camera, because the arena art ends there. "Widest view" in Settings, Video (Window, 16:9 or 21:9; `max_view_width` in the ini) limits how wide it gets. If your graphics card cannot draw the chosen look (F4) fast enough, the program switches to a cheaper one by itself and says so; `frame_time_log=1` in the ini writes the timings to `frame_times.log`.

### Full court

Press F7 until it says "Full court" (or choose it in Settings, Video, Shape). During play you see the whole court, both baskets included, from a camera that stands still at mid-court. It works in all five games, and online it changes nothing for the others. Fixed screens stay 4:3, as in Widescreen.

The whole court is 1020 game columns wide in NBA JAM, T.E. and SE and 1148 in the two Hangtime games, against 400 on the arcade screen. In its true shape it fills the width of a 16:9 screen and a little over half its height, so the players are small. "Full court height" in Settings, Video (`full_court_height` in the ini) chooses between **True shape** and **Stretched**, which uses the whole height of the window but makes everybody look tall and thin. With F8 on "blurred picture" the bars are filled. The arrows that point to a player off the screen are left out, since nobody is.

### Court view: closer or wider

**Court view** in Settings has a slider for each game, and the pause menu has one for the game you
are in. On the keyboard, [ goes closer and ] wider while you play. It is a part of the Widescreen
shape: moving it in another shape switches to that. It changes only your own picture, so everybody
online can have his own.

| Setting | What you see |
|---|---|
| 100 | the whole court, as in Full court |
| 60 to 90 | more of the court to both sides, with bars above and below |
| 50 (as before) | as much as fills your window |
| 10 to 40 | closer: larger players, less at the sides and at the top |
| 0 | the closest: the arcade's own width on a 16:9 screen, a third larger |

A closer view keeps the floor in sight and goes up with the ball when it is shot, so in the closest
ones the basket is out of the picture until then. It never shows less to the sides than the arcade
screen did, so in a 4:3 window there is nothing closer than 50. Names and turbo bars stay at the
top, the score at the bottom. Saved as `court_view_<game>` in the ini, 0 to 100.

### Photo mode

**Photo mode** in the pause menu of an offline game, and in the menu of a replay (Esc, Start), stops the moment and lets you look at any point of the court, also where the game's camera is not. The picture stays flat, as the game draws it: you slide it and go nearer or further. For a moment from an online game, open its replay.

| | Keyboard and mouse | Controller | Touch |
|---|---|---|---|
| Move | arrows, W A S D, drag | left stick, d-pad | drag |
| Nearer, further | + and -, wheel | right and left trigger | two fingers, bar |
| A frame on, or back; held, on and on | . and , | RB, LB | bar |
| A second on, or back | Shift with . and , | hold RB, LB | |
| Any moment on the timeline | click, drag | | drag |
| Hide the score and names | N | Y | bar |
| Look (the F4 looks, for the photo only) | L | X | bar |
| Save | Space, F12 | A | bar |
| Back to the game's own camera | R | press the right stick | bar |
| Hide the bar | H | Back | bar |
| Leave | Esc | B | bar |

The photo is saved in `screenshots`, as large as the window, without the bar. Hiding the score takes out the names, turbo bars, messages and the numbers over the players; the scoreboard on the table is part of the arena and stays.

In a game you can go back through the last 10 seconds, which show what really happened: step back, or use the timeline at the bottom, where the yellow mark is the moment you paused. The picture follows the game's own camera until you move it. The program keeps those seconds while you play offline, in up to 200 MB of memory (half of that on Android); after a reset or a loaded state they start again. Stepping on from the moment you paused looks ahead at what would happen with nothing new pressed, up to 600 frames. When you leave, the game goes on from exactly that moment. In a replay, stepping moves the replay, both ways. Lua mods' drawings are not in the picture, and their effects do not act while a game looks ahead; between two of the moments kept while going back (15 frames apart, 30 on Android) they are left out too. On fixed screens (team select, halftime) there is only the game's own screen.

### Frame rate

The arcade boards run at about 54.7 frames a second, a little slower than most screens. Settings, Video, "Frame rate" (`frame_rate=` in the ini) chooses how that is shown:

| Choice | What you get |
|---|---|
| Original (54.7) | The game's own rate, as on the cabinet (the default). |
| Match display | One game frame each screen refresh, with vsync: smooth scrolling and no tearing. On a 60 Hz screen the game runs about 10% faster and its sound is about 10% higher; on a 50 Hz screen about 9% slower. On a screen far from 60 Hz (75, 120, 144 Hz and up) the game keeps its own speed and each frame is shown until the next. |
| Smooth | The game at its own speed, shown at the screen's rate with vsync: each picture is a blend of the last two game frames, so motion looks smoother on 120 Hz screens and up. Fast-moving players get a faint ghost, and the picture is up to one game frame (18 ms) later. |

Online games always use Original, so that every player's game runs at the same speed. Where the graphics driver does not wait for vsync (some windowed OpenGL programs), the refresh is timed instead, at up to 144 pictures a second. `frame_time_log=1` in the ini writes how many pictures a second were shown to `frame_times.log`.

### Overlays and borders

On a screen wider than 4:3, Settings (Video, "Sides of a 4:3 picture") or F8 puts a picture around the game, as RetroArch's overlays do.
Two come with the program (`cabinet_purple`, `tube_shadow`). To use your own, put a PNG in
the `overlays` folder (next to the program in the portable download; About shows the data
folder otherwise) and choose it in Settings, or press F8 until its name appears.

* The usual border is a 16:9 image, for example 1920x1080, with a transparent 4:3 opening
  in the middle (1440x1080). The game shows through the opening and the border is drawn
  over it, so it can overlap the edge of the picture: a rounded tube, a shadow, a frame.
* The image is scaled to the height of the screen and centred, so the same border fits
  16:9, 16:10 and ultrawide screens.
* **RetroArch border overlays work:** copy the `.cfg` and its `.png` into `overlays`. The
  image named by `overlay0_overlay` is used; button layouts are ignored.
* A PNG with no transparency is drawn behind the game instead.
* Use scaling Fit or Smooth, so the picture fills the opening. `overlay_opacity=` in
  `nbajam_recomp.ini` makes a border see-through (0.1 to 1).
* PNGs must be 8 bits per channel and not interlaced.

<!-- codes:start (written by tools/codes_from_source.py) -->
## Cabinet codes

The games accept their original cabinet codes; this is what each one does, read from the
games' source (and, for NBA JAM 1993, its program). The tables for Lua mods are in
`mods/lib/codes_<game>.lua`; the secret players are listed in [CODES.md](CODES.md).

**NBA JAM Tournament Edition and T.E. Special Edition** (the same codes): tap any button on the
matchup screen to count taps; hold the others at tip-off.

| Code | How |
| --- | --- |
| Tournament mode | Hold turbo, pass, shoot and right on the matchup screen |
| Maximum power | Hold turbo, pass, shoot and down on the matchup screen (player 1 without start; players 2-4 with start held) |
| Show shot percentage | Tap any button 15 times or more, then turn the stick a full circle, on the matchup screen |
| Computer assistance off | Tap any button exactly 10 times on the matchup screen (about 1.5 s in, when the game checks) |
| Powerup goaltending | Tap any button exactly 24 times on the matchup screen |
| Quick hands | Tap any button 5 times or more on the matchup screen, then hold shoot and down at tip-off |
| Big head | Hold up, turbo and pass at tip-off |
| Huge head | Tap any button exactly 6 times on the matchup screen, then hold up, turbo and pass at tip-off |
| Baby-size players | Hold down and right, and press turbo, shoot, pass three times (one at a time) on the matchup screen |
| Expanded roster | On team select, tap pass 4 times or more while the stick has been turned all the way round |
| Switch teams at halftime | On the halftime team screen, hold pass and right for 2 seconds (120 frames); then pass changes the team |

Tournament mode (turbo, pass, shoot and right) also turns the tap codes off. The secret players
are entered as initials and a birth date: 61 in T.E., 68 in SE.

**NBA JAM (1993)**:

| Code | How |
| --- | --- |
| Show shot percentage | Tap any button 15 times or more, then turn the stick a full circle, on the matchup screen |
| Computer assistance off | Tap any button exactly 10 times on the matchup screen |
| Powerup goaltending | Tap any button exactly 8 times on the matchup screen |
| Quick hands | Tap any button 5 times or more on the matchup screen, then hold turbo, pass, shoot and down at tip-off |
| Big head | Hold up, turbo and pass at tip-off |

**NBA Hangtime and NBA Maximum Hangtime** (the same codes): on the versus screen, the three
icons count turbo, shoot and pass presses (stick up counts down). With a human on each team,
both teams must enter a number code; tournament mode needs two humans.

| Number | Code |
| --- | --- |
| 111 | Tournament mode |
| 025 | Baby-sized players |
| 048 | No music during play |
| 937 | Goaltending allowed |
| 616 | Shot blocking |
| 709 | Maximum steals |
| 802 | Maximum power |
| 284 | Maximum speed |
| 552 | Hyper speed |
| 273 | Stealth turbo |
| 461 | Infinite turbo |
| 390 | No pushing |
| 120 | Fast turbo passes |

| Stick and buttons | Code |
| --- | --- |
| Press down on the versus screen: the player's three icons stop changing | Lock the number code |
| Hold up, turbo and pass together | Big head |
| Up, up, pass, turbo (within 1 s) | Huge head |
| Turn the stick a full circle clockwise from up (within 1 s); only the first player to do it | Show shot percentage |
| Left, left, pass, turbo (within 1 s) | No tag arrows |
| Down, down, shoot, turbo (within 1 s) | No drift on block jumps |
| Hold right and press pass twice (within 1 s) | Computer assistance off |
| Hold right and press shoot, turbo, pass (within 1 s) | ABA ball |
| Hold left and press turbo twice (within 1 s) | Outdoor court |
| Shoot, shoot, then hold shoot and turn the stick a full circle clockwise from up (within 1.3 s) | Special combo (ABA ball, outdoor court, shot percentage, big head) |

Maximum Hangtime 1.03 is older: ABA ball also gives the outdoor court, and the outdoor-court
and special combos do nothing there.
<!-- codes:end -->

## Online

Good to know:

* **The lobby** comes first and stays from one game to the next. Up to 8 people can be in it:
  four play, the others wait and watch.
  * Choose an open place to be that player: P1 and P2 are the left team, P3 and P4 the right.
    First come, first served; the host can choose a person and then their new place. Places
    can change between games.
  * The host picks the next game, or **Let everybody vote** (30 seconds, among the games
    everybody has the ROMs for). Whoever has no ROMs for a game waits in the lobby.
  * **Back to the lobby** in the host's pause menu ends the game for everybody and keeps the lobby.
* **Come in at any time with the code**, also while a game runs: the game stops for a moment
  for everybody, you watch, and **Start** takes an open seat (one nobody plays, even when the
  computer has it), as at a cabinet. When all four are taken you watch.
* The players' names are shown over the game: each under that player's plate (one
  too long for it scrolls), or in one line at the top centre. **Player names** in Settings, Game (and in the pause menu, and while watching a
  replay of an online game) switches between the two and off.
* A code is 7 letters, like `ABC-DEFG`, when the host's port is the usual one (7845), and 10
  when the router uses another. If it does not connect, the host sends the one from **Copy a
  backup code** (long, to be pasted).
* Whoever has the code gets in without being asked for. The host removes somebody in the
  lobby (choose the person) or in the pause menu; they cannot come back to that lobby.
* The first time you host or join, you choose a nickname (up to 16 characters): it is what the
  others see. It is kept; change it with **Nickname** on the Online screen.
* **Chat:** everybody in the lobby, playing or watching, reads what the others say.
  * During a game press **T** (or **/**), type, and **Enter** sends it; **Esc** drops it. While you
    type, the keyboard does not play; a controller does. The lines show at the bottom left for a
    few seconds, and the last ones come back while you type.
  * In the lobby **T** opens the line under the chat; it stays open until **Esc**.
  * With a controller or a touch screen choose **Say something**, in the lobby or the pause menu.
  * If you play with the T key, use **/**.
  * **Settings, Game**: chat from everybody, only from players, or off, and a word filter.
  * Messages go through the host's computer, not through a server, and are not kept: not in
    replays, and not in the log file.
* Everybody plays with their own player 1 keys or first controller.
* Everybody needs the same ROMs and the same version of the program; you are told if they differ.
* Over the internet no router settings are needed in most homes. When hosting, the program
  asks the router to open UDP port 7845 (UPnP). If the router does not allow that, the
  codes let the two computers reach each other directly ("hole punching").
  * Codes are found by asking a public STUN server (`stun.l.google.com` by default, the
    `stun_server=` setting), which sees your IP address. Both can be switched off on the
    Online screen.
  * It cannot work when both routers are of the strictest kind (common on mobile networks
    and at some workplaces). Then the host forwards UDP port 7845 by hand, or everybody
    joins a virtual network (Tailscale, ZeroTier, Radmin VPN).
* Input delay: 3 to 4 on a home network, 5 to 7 over the internet. If the game keeps
  stopping with "Waiting for the network...", raise it (on the Online screen or in the lobby).
* The pause menu opens online too, but the game goes on for everybody while it is open.
* If a player's network changes during a game (a phone moving from Wi-Fi to mobile data), the
  game goes on at the new address, as long as the other side's router lets it in; otherwise
  the game goes on without that player after 10 seconds. On Android, switching to another app leaves the online game,
  so the others are not left waiting.
* When a player leaves, the others play on and the computer plays for the one who left, with the
  game's own computer player, until somebody takes the seat with **Start**. Whoever quits is replaced at
  once; for a lost connection it is after 10 seconds without a word (nobody moves that player until
  then). Before the tip-off (team select) it starts at the tip-off. When the host leaves, the next
  player becomes the host.
  * It is the same as a free seat on the cabinet: when nobody who is left has a player in the
    game, the game ends as it does there. On Hangtime the number over the player can stay until
    the next tip-off.
* Players 1 and 2 are one team, players 3 and 4 the other. For two players against each other on
  Hangtime, the host turns off "Four players" (Settings, Game) before starting.
* If "DESYNC" appears, the host chooses **Back to the lobby** in the pause menu and starts the game again.
* Lua mods: the host's mods run on every computer, with the host's options, whatever each
  player has switched on (their own settings come back afterwards). The lobby lists them.
  Every player needs the same mod files; if one differs or is missing, that player is told
  which.

## Lua mods

Included:

| Script | What it does |
|---|---|
| `quarter_length.lua` | Quarter and overtime length from 0:30 to 12:00 (the original is 3:00). Over 9:00 the game clock does not show the time correctly (it reads 9 minutes until nine minutes are left), but the quarter lasts the time chosen. |
| `no_select_timer.lua` | On by default. Every game: removes the countdown on the team select screen, and optionally on initials entry. |
| `codes_te.lua` | T.E. and T.E. Special Edition: every cabinet code as a switch, without entering it: tournament mode, big head, huge head, maximum power, quick hands, goaltending, shot percentage, computer assistance off, baby-size players, expanded roster, switch teams at halftime, and a secret player for each player. Per-player codes apply to each player you tick. While tournament mode is on, the codes it blocks in the game are greyed. |
| `codes_mht.lua` | NBA Hangtime (L1.3, L1.1) and Maximum Hangtime (1.3, 1.03): every number code and stick code as a switch, without entering it (per-player codes for each player you tick). Not included: the number code lock and the special combo, whose parts each have their own switch. While tournament mode is on, the codes it clears are greyed. |
| `codes_jam.lua` | NBA JAM (1993, rev 3.01): its five cabinet codes as switches, without entering them: big head, quick hands, goaltending, shot percentage, computer assistance off (per-player codes for each player you tick). |
| `unlock_players.lua` | Every game: play as any hidden player without entering initials or a PIN. One choice per player slot: Normal, or a hidden player by name (119 names across the games; a name the running game does not have is skipped). On T.E., also expanded rosters: turbo on team select steps through all of a team's players. (SE 5.02 opens its rosters only through the operator adjustment "expanded roster".) |
| `handicap.lua` | Every game: a head start of 0 to 50 points for either team, given at tip-off. "Only against the CPU" (on by default) gives a team its head start only when nobody plays on the other team, so games between people stay even. The points are real: the scoreboard shows them, they count in the first quarter, and no player is credited with them. |
| `operator_settings.lua` | T.E. and T.E. Special Edition: the service menu's game settings as options (difficulty, game timer speed, head size, computer assistance, tournament mode, credits for a full game, 4 player win bonus, attract mode sound, free play) and, on SE, expanded rosters. The saved settings are not changed: the test menu still shows and edits them. |
| `cpu_difficulty.lua` | T.E. and T.E. Special Edition: the computer players' skill held at a level from -15 to +15 (the game otherwise changes it in play with the score), and the catch-up help off for everyone, people and computer. |
| `alley_oop.lua` | NBA JAM (1993), T.E. and T.E. Special Edition: Hangtime-style alley-oops. A pass to a teammate close to the basket becomes a lob: he runs under the rim, jumps, catches it in the air and dunks it. "Alley-oop when" chooses a pass near the basket (automatic) or a pass with turbo held. Adds a small piece of game code to the program ROM in memory (the file is never changed); both players of an online game need it on. |
| `spin_move.lua` | NBA JAM (1993), T.E. and T.E. Special Edition: Hangtime's spin move. Double-tap turbo while running with the ball and he spins past his man, with Hangtime's own 20 spin frames, made smaller and put into his team's colours; then he runs on with the ball. As in Hangtime, a double tap while standing still, or within 2 seconds of a spin, throws elbows. Needs the NBA Hangtime ROMs (`nbahangt.zip`) in the roms folder too: the frames are read from them at start, nothing is copied anywhere. Changes the program and graphics in memory only; both players of an online game need it on. |
| `fire_rules.lua` | T.E. and T.E. Special Edition: the baskets in a row needed to catch fire (1 to 8; the game uses 3), and for each team "always on fire" or "never on fire". |
| `turbo_rules.lua` | T.E. and T.E. Special Edition: infinite turbo for the players you tick, how fast turbo drains while held (from very fast to very slow; the game uses one unit every 8 frames), and a faster or instant refill. |
| `rules.lua` | T.E. and T.E. Special Edition: shot clock off or 20, 30 or 35 seconds, injuries off, and goaltending not called. |
| `full_game.lua` | Every game: a started game is paid through all four quarters, so no buy-in screen comes between quarters. Credits are not touched. |
| `target_score.lua` | Every game: first to 11, 15, 21, 30, 50, 75 or 100 points wins, and a mercy rule that ends the game when a team leads by 10 to 30 points. The game ends through its own end-of-game screens. |
| `fast_boot.lua` | Every game: no wait on the power-on screen, so attract mode starts after about a tenth of a second instead of 1 second (T.E., SE, NBA JAM 1993), or about 0.9 seconds instead of 3.6 (Maximum Hangtime, Hangtime). Optionally the game also goes on by itself after a blank NVRAM instead of waiting for a button. It acts at power-on: after turning it on, reset the game. |
| `practice.lua` | Every game: practice and shootaround. The game clock stands still, so the quarter never ends, and there is no shot clock; each can be switched back on. "Players": 1 player (the default), 2 players of one team, or all 4 as a 2-on-2; by default it is whoever joined, or you choose. The players who sit out are hidden, with their number arrows and "CPU" tags; they still take part in the tip-off and the inbound after a basket, which the game needs, out of sight. Between inbounds they wait just past the corner at the basket you shoot at. The inbound is cut short and the ball goes straight to your player, so the camera stays at that basket (the ball comes back at once on NBA JAM, T.E. and SE, in about a second on Hangtime) and the score plate does not come up. "Computer plays" picks which players the computer runs. "On fire" is off by default: nobody catches fire. The announcer (player names included) is off unless you switch it on. A short tap of shoot is a head fake, as in the normal game: hold it to jump. In "2 players" on Hangtime the computer teammate holds the ball until you call for it with pass. In an online game all four players are in. Turn the script off to end the game. |
| `show_info.lua` | T.E. and SE: during play, one line per player at the bottom (or top) of the screen with field goals and percentage, threes, a turbo bar, and the player's baskets in a row or ON FIRE. |
| `stats_export.lua` | T.E. and SE: when a game ends, adds its box score to `stats/<game>_box.csv` (one row per player: teams, score, points, shots, threes, dunks, free throws, rebounds, assists, steals, blocks, human or CPU) and `stats/<game>_games.jsonl` (one JSON line per game). |
| `cpu_vs_cpu.lua` | Every game: starts whole games between two computer teams, for watching. From attract mode it starts a game, picks a random team (not on NBA JAM 1993), and lets the computer play all four players through four quarters; then the next game starts, or attract mode comes back. "Label players: CPU" shows CPU VS CPU in play, and on Hangtime and Maximum Hangtime keeps the drones' tags from showing player 1. Turn it off to play yourself. |
| `hitboxes.lua` | T.E. and SE, during play: draws what the game tests on the overlay. Each player's body box (blue team 1, red team 2) with its depth on the floor, the ball reach used for steals and blocks (filled while a steal or block is on), the push reach while a push is on, the ball and the rims. Each layer can be turned off. |
| `hitboxes_hangtime.lua` | NBA Hangtime and Maximum Hangtime, during play: the same boxes as `hitboxes.lua`, from Hangtime's own collision tests: body boxes, ball reach (filled while a steal or block is on), push reach, the ball and the rims. Each layer can be turned off. |
| `hot_spots.lua` | Maximum Hangtime 1.03: shows each player's hidden hot spot on the court. The game is not changed. |
| `hot_zones.lua` | Maximum Hangtime 1.3, which has no hot spots: adds those of 1.03. Each player has one spot, the one 1.03 gives him; a jump shot from it gets the game's +80% until he has made one from it, and again after two. The spots are drawn on the court ("Show on the court" hides them): bright while the next shot gets the bonus, dim when it does not, white while he stands in it. Changes the program in memory only; both players of an online game need it on. |
| `auto_initials.lua` | T.E. and SE: when a player joins, enters the initials and birthday set in the options with that player's controls, so the saved record loads without typing. Choose the players it enters for. |
| `random_matchup.lua` | T.E. and SE: on team select, picks a random team and pair of players for the players, the computer or both. Teams can be left out one by one. |
| `sound_options.lua` | T.E. and SE: turns the music during play, or the announcer, off, from the next game. The referee's whistle and the tunes between quarters stay. |
| `fantasy_draft.lua` | T.E. and SE, offline: each side picks the team it plays as on team select, then the game waits there while the players who joined draft players from every team, in snake order with a pick timer. The draft page shows every player's face and, for the one under the cursor, his team and the game's eight ratings from 0 to 10 (speed, 3 points, dunks, passing, power, steals, blocks, clutch). The stick moves, Turbo with up or down goes a page, Pass sorts by team, name, all ratings or one of them, and Shoot picks: once marks the player, again drafts him, and Pass takes the mark back. The draft starts when somebody presses Shoot, each pick has its own clock (when it runs out, the player you are on is taken), and after the last pick the game waits until you press Shoot to play, or Pass to draft again. Options: time for a pick (10 to 90 seconds, 30 at first, or no limit), order (fixed, random, loser first), pool (team rosters, all players, everyone with the hidden players), the same player on both sides, and replay the last draft. "Whole league drafts": all the other teams draft two players each in the same snake order (Shoot skips ahead to your next pick, and you can look around meanwhile), the whole league is shown at the end, and the computer's team you meet has the pair it drafted, in a ladder too. Ladder mode: the drafted pair takes on the computer's teams one after another, in the game's own order, saved between games, in four slots that can be resumed from the mods menu; the computer can draft too. |

The scripts that change a game (`handicap.lua`, `unlock_players.lua`, the cabinet code mods) have "Protect records", on by default: such a game is not counted in the players' saved records (games, wins, losses, win streaks) on T.E., SE, Hangtime and Maximum Hangtime.

The cabinet code mods show "CODES ACTIVE:" and the codes that are switched on at the top of the picture for four seconds from tip-off, so everyone playing can see what is forced.

The first two were checked on T.E. rev 4.0, T.E. Special Edition rev 5.02, Hangtime and
Maximum Hangtime; `codes_te.lua` on T.E. rev 4.0 and Special Edition rev 5.02. If a mod cannot find what it needs in a game, it says so on screen and changes
nothing. To write your own, see [`mods/README.txt`](../dist/NBAJamRecomp/mods/README.txt).

## Troubleshooting

| Problem | What to do |
|---|---|
| A game is grey | Select it: the program says which files are missing. Check the table in [Where the ROMs go](#roms). |
| "CMOS invalid, factory settings restored" the first time | Normal on a game's first start. Press any button. |
| No picture, or a black window | Your graphics driver may lack OpenGL 2.1. Set `opengl=0` in `nbajam_recomp.ini` for the basic mode (no shaders). |
| The picture is too wide | Press F7 until it says "Original 4:3". "Stretch" distorts the picture. |
| Borders on every side | That is Integer scaling, which only grows in whole steps. Press F5 until it says "Fit". |
| The program closes by itself (Windows) | It writes a report in the `crashes` folder of its data folder (About shows which folder): a `.txt` and a `.dmp`. Attach both to an issue on GitHub. |
| A controller does nothing | Open **Controls**: the top line shows the pad the program sees. Select an action and press the button you want. |
| Android: the new APK does not install over the old one | A test build may be signed with another key than the one you have. Copy `Android/data/io.github.richvam.NBA_JAMs_Recomp/files` to a computer, uninstall, install the new one, and copy the folder back. Releases are all signed with one key and install over each other. |
| Android, two screens: the game opens on the small screen, or the panel is missing | **Settings**, **Screens**: choose "Other screen" (or "This screen"), then close the app and start it again. The log file (`logs/`) has a "second screen" line that says what the app found; attach it to an issue. |
| Android: the touch controls are missing | They hide while a controller is connected. **Settings**, **Touch**: set them to On. |
| I cannot find my saves or settings | Open **About**: the "Data" line shows the folder. |
| Online: "your ROMs (or Lua mods) are not the same as the host's" | Use the same ROM files. |
| Online: "your Lua mod ... is not the same as the host's" | Copy the host's file (and the `mods/lib/` files it uses) into your `mods` folder. |
| Online: the others cannot join | A player on the host's own home network finds the host by the code by itself; if that fails, they type the host's local address (shown under "Same network"). From elsewhere, join with the host's code, not a `10.`, `192.168.` or `172.16`-`31` address: those only work on the same network. If there is still no answer, the player sends their own code and the host chooses **Let a player in**. If that fails too, forward UDP port 7845 on the host's router or use a virtual network. |
| The menu never mentions new versions | News needs an internet connection and "News and updates: on". With no connection it stays quiet. |

Something else? Open an issue on this repository and say which game and which version
(About shows it).
