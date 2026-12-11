# romhack: new game code for the alley-oop (and later the dribble move)

Mods that need the game to do something it has no code for (the alley-oop: make a computer
teammate jump and dunk) cannot do it with memory writes alone, so they add a small module of
TMS34010 code to the ROM, **in memory only** (the user's ROM file is never changed), when the mod
is switched on in the Lua mods menu, before a game starts. Switched off, nothing is patched.
T.E. 4.0 and SE 5.02 have a patch each; a ROM that matches neither is left alone.

## How a patch is made

```
tools/romhack/build_patch.sh te <T.E. build folder> dist/NBAJamRecomp/mods/lib/aoop_patch_te.lua
tools/romhack/build_patch.sh se <SE checkout>       dist/NBAJamRecomp/mods/lib/aoop_patch_se.lua
```

(the T.E. folder is the `te` subfolder of what `WORK=<dir> tools/build_roms.sh ...` leaves; SE is
built from the nba-jam-tournament-edition-SE checkout). The script copies the source, adds
`AOOP.ASM`, makes the small edits in `edit.py` and links with `tools/gspasm`:

* `PLYR.ASM` (SE: `PLYR.axx`): each player's per-frame loop begins with `MOVE @HALT,A0`; that
  instruction (3 words) is replaced by `CALLA aoop_tick`, which does the same move itself.
* `BB.CMD`: `AOOP.OBJ` is linked last; its code goes after the image tables (section `aoopcode`)
  and its three variables after `SYSWORK` (`aoopvars`), so **no other address moves**.

`diff_patch.py` then compares the result with the original ROM and writes only what changed: 42
words (the 3 replaced ones, kept so they can be checked, and the 39 of the new module) and the
variables' addresses. Nothing else of the game is in the patch.

## What the module does

`aoop_tick` runs in the player's own process every frame. If the Lua mailbox (`aoop_cmd`,
`aoop_pnum`, `aoop_arg`) names this player, it does the command once: 1 = `plyr_startjmp` (as if
shoot was pressed: with the ball, near the rim and facing it, the game's own dunk), 2 =
`plyr_setseq` with `aoop_arg`. `lib/aoop.lua` is the Lua side (`install`, `jump`, `seq`).

## The alley-oop (`mods/alley_oop.lua`)

When a pass is thrown to a teammate who is 50 to 150 units from the basket, with no opponent
near the passer: the ball gets lob velocities (a parabola to a point just in front of the rim),
the receiver is moved under the rim a few pixels a frame, and just before he would jump the
script gives him the ball for one frame so that `plyr_startjmp` picks a dunk (with the
opponents' distances raised so that the game does not turn it into a layup). The ball goes back
onto its lob, and 8 frames after the jump command it is put into his hand: the dunk goes on
as if he had it all the time, the game's code releases it and the basket counts 2.

## Checks

* `tools/modtests/aoop_service.expect`: the patch installs on both games, commands are taken and
  players enter the game's jump sequences.
* `tools/modtests/alley_oop.expect`: alley-oops happen in a game played with the mod on, without errors.
* Computer-vs-computer games (12 in parallel, 80000 frames each): T.E. 15 of 18 lobs ended in a
  basket, SE 5 of 6 completed (one stolen); the rest were stolen, blocked or the dunk was missed.
* `tools/headless/modtest.cpp` can take pictures (`SHOTS=<frames>`, or `SHOTLOG=<text>` from the frame
  a mod logs it, with `APP=<game folder>` for the real graphics) to look at a lob by eye.

The patched game is deterministic (the same hashes in repeated runs) but not identical to the
stock game: the extra instructions each frame shift its timing. Both players of an online game
must have the mod on, like any other script that changes the game.

## NBA JAM (1993): not working yet

NBA JAM has no source, so `build_patch_jam.py <program.lo> <program.hi> <out.lua>` assembles
`AOOP.ASM` against addresses found by comparing the ROM with T.E. (hook at 0xFF85A8A0, free ROM
at 0xFFFB3670, mailbox RAM at 0x01060000, `plyr_startjmp` 0xFF863D70, `plyr_setseq` 0xFF861580).
The patch installs, the struct offsets are the same, and the lob, run and catch work in a forced
scene. But the jump command (`plyr_startjmp`) leaves the whole game frozen from the next frame
(every player and the ball stop), so the generated patch is **not shipped** and `alley_oop.lua`
does not list `nbajam`. NBA JAM's `plyr_startjmp` also asks for the player to be 64 or more units
from the rim (`ohpdist`) before it picks a dunk, unlike T.E. The cause of the freeze is not found.
