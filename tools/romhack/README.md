# romhack: new game code for the alley-oop (and later the dribble move)

Mods that need the game to do something it has no code for (the T.E. alley-oop: make a computer
teammate jump and play a sequence) cannot do it with memory writes alone, so they add a small
module of TMS34010 code to the ROM, **in memory only** (the user's ROM file is never changed), when
the mod is switched on in the Lua mods menu, before a game starts. Switched off, nothing is patched.

## How the patch is made

`tools/romhack/build_patch.sh <T.E. build folder> <out.lua>` (a folder made by
`WORK=<dir> tools/build_roms.sh ...`, its `te` subfolder) copies the T.E. source, adds
`te/AOOP.ASM`, makes the three small edits in `te/edit.py` and links with `tools/gspasm`:

* `PLYR.ASM`: each player's per-frame loop begins with `MOVE @HALT,A0`; that instruction (3
  words) is replaced by `CALLA aoop_tick`, which does the same move itself.
* `BB.CMD`: `AOOP.OBJ` is linked last; its code goes after the image tables (section `aoopcode`)
  and its three variables after `SYSWORK` (`aoopvars`), so **no other address moves**.

`diff_patch.py` then compares the result with the original ROM and writes only what changed:
`dist/NBAJamRecomp/mods/lib/aoop_patch_te.lua` has 42 words (the 3 replaced ones, kept so they
can be checked, and the 39 of the new module) and the variables' addresses. Nothing else of the
game is in it.

## What the module does

`aoop_tick` runs in the player's own process every frame. If the Lua mailbox (`aoop_cmd`,
`aoop_pnum`, `aoop_arg`) names this player, it does the command once: 1 = `plyr_startjmp` (as if
shoot was pressed; with no ball that is the block jump, sequence 17), 2 = `plyr_setseq` with
`aoop_arg`. `lib/aoop.lua` is the Lua side (`install`, `jump`, `seq`).

## Checks

`tools/modtests/aoop_service.expect`: the patch installs on T.E. 4.0 (every replaced word is
checked first), commands are taken, and players enter the game's jump sequences. The patched
game is deterministic (the same hashes in repeated runs) but not identical to the stock game:
the extra instructions each frame shift its timing. Both players of an online game must have
the mod on, like any other script that changes the game.

## Not yet

Special Edition (5.02) needs the same three edits on its own source and its own patch file; the
alley-oop logic itself (the lob, the receiver's jump and dunk) is built on this and comes next.
