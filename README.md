# NBA JAM Recomp

Midway's NBA JAM arcade games, rebuilt from their original source code, in one program for
Windows, Linux, macOS and Android.

This is a fork of [NBA JAM Recompiled](https://github.com/PocketLucho/NBA-JAM---Recompiled)
by Pocket_lucho, made with Claude (Anthropic).

**No game data is included.** You need your own ROMs (see [Getting the ROMs](#getting-the-roms)).

## Features

* Five games in one program, with a game picker
* True widescreen during play, up to 32:9, plus CRT shaders and overlay borders
* Online play for up to four players, across Windows, Linux, macOS and Android, with no
  port forwarding in most homes
* Remappable controllers and keyboard, touch controls, full controller-only menus
* Lua mods: house rules, every cabinet code as a switch, hidden players, handicaps, a fantasy
  draft, box-score export and more
* Replays: every game is recorded; rewind, slow motion, play on from any moment, and export or
  import the small files
* Save states, a pause menu, screenshots, a photo mode that sees the whole court

## Games

| Game | Board | How it runs |
|---|---|---|
| NBA JAM (1993), rev 3.01 | T-Unit | from the MAME romset |
| NBA JAM Tournament Edition, rev 4.0 | T-Unit | built from source, byte-identical to the original ROM |
| NBA JAM T.E. Special Edition, rev 5.02 | T-Unit | built from source (Asure, 2025) |
| NBA Hangtime, L1.3 / L1.1 | Wolf Unit | from the MAME romset |
| NBA Maximum Hangtime, 1.3 | Wolf Unit | built from source (1.03 from MAME also runs) |

## Download

Get the latest version from the **[Releases page](https://github.com/richvam/NBA-JAMs-Recomp/releases)**.

| System | File |
|---|---|
| Windows 10/11 | `...-windows-x64-setup.exe` (installer) or `...-windows-x64.zip` (portable) |
| Linux, Steam Deck | `...-linux-x86_64.AppImage`, `.flatpak` or `.tar.gz` |
| Linux on ARM (Raspberry Pi 4/5) | `...-linux-aarch64.AppImage` or `...-linux-arm64.tar.gz` |
| macOS 11+ (Apple Silicon and Intel) | `...-macos-universal.dmg` |
| Android 5+ (64-bit ARM) | `...-android.apk` |

The builds are not signed yet. On Windows choose "More info", then "Run anyway"; on a Mac see
[Installing](docs/GUIDE.md#installing).

## Getting the ROMs

Drag your ROM files or zips onto the program's window, or copy them into its `roms` folder
(**Open my ROM folder** in the menu). On Android use **Add ROMs**. Files are recognised by
their contents, whatever their names, so there is nothing to unpack or rename.

| Game | What to add |
|---|---|
| NBA JAM (1993) | `nbajam.zip` (MAME) |
| NBA JAM Tournament Edition | `nbajamte.zip` (MAME), or the ZIP of [historicalsource/nba-jam-tournament-edition](https://github.com/historicalsource/nba-jam-tournament-edition) |
| NBA JAM T.E. Special Edition | the ZIP of [Asure/nba-jam-tournament-edition-SE](https://github.com/Asure/nba-jam-tournament-edition-SE) |
| NBA Hangtime | `nbahangt.zip` (MAME) |
| NBA Maximum Hangtime | the ZIP of [historicalsource/nba-hangtime](https://github.com/historicalsource/nba-hangtime) plus `nbahangt.zip`, or `nbamht.zip` (MAME, 1.03) |

A game shown in grey is missing files; select it to see which. Pre-built ROMs work too: see
[ROMs](docs/GUIDE.md#roms).

## Playing

Insert a coin and press Start: `5` then `1` on the keyboard, Back then Start on a controller.
`Esc`, the Guide button, or holding Start opens the pause menu.

| | Move | Shoot | Pass | Turbo | Start | Coin |
|---|---|---|---|---|---|---|
| Controller | stick or d-pad | A | B | X | Start | Back |
| Keyboard | arrow keys | Z | X | C | 1 | 5 |

Useful keys: F4 look, F5 scaling, F7 shape (Original 4:3, Widescreen, Full court, Stretch), [ and ] court view
closer or wider, F8 sides,
F11 fullscreen, F12 screenshot. Players 2 to 4, rebinding and every shortcut are in
[Controls](docs/GUIDE.md#controls).

## Online

1. Choose **Online game**.
2. One player chooses **Create a lobby** and sends the code shown there.
3. The others choose **Join a lobby** and type the code, before or during a game.
4. Everybody picks a place in the lobby (P1 to P4, or watching). The host picks a game, or
   lets everybody vote, and starts it; afterwards everybody is back in the lobby.

Everyone needs the same ROMs, mods and program version. If players can't connect, see
[Online](docs/GUIDE.md#online).

## Lua mods

Scripts in the `mods` folder show up under **Lua mods** in the main menu, where you switch
them on and set their options. The included mods are listed in [Lua mods](docs/GUIDE.md#lua-mods);
to write your own, see [`mods/README.txt`](dist/NBAJamRecomp/mods/README.txt).

## More

* [Full guide](docs/GUIDE.md): installing, controls, picture, cabinet codes, troubleshooting
* [Building from source](docs/BUILDING.md)
* [Changelog](CHANGELOG.md)

Found a bug? Open an issue with the game and the version (shown in **About**).

## Credits

* [Pocket_lucho](https://github.com/PocketLucho): the original
  [NBA JAM Recompiled](https://github.com/PocketLucho/NBA-JAM---Recompiled), which this fork builds on
* Midway Games: the original games, and the source code published by
  [historicalsource](https://github.com/historicalsource)
* [Asure](https://github.com/Asure): NBA JAM T.E. Special Edition and its sources
* The MAME team, Aaron Giles (ymfm), dmsc (emu2)

Code under the BSD 3-Clause licence (see `LICENSE`). Third-party code: MAME CPU cores and
ymfm (BSD 3-Clause), miniz (MIT / Unlicense), font8x8 (public domain), SDL2 (zlib),
Lua 5.4 (MIT).

NBA JAM, NBA Hangtime and Midway are trademarks of their owners. This is a non-profit fan
project, not affiliated with them.
