# Alley-oop and dribble move for NBA JAM, T.E. and SE: research notes

Status: **research, nothing playable yet.** Written 2026-12-10 while starting the T.E. alley-oop
(the model is NBA Hangtime's; see `SRC/PLYR.ASM` in the Hangtime source). Experiments are in
`tools/experiments/`; run them with the CPU-vs-CPU mod on a program ROM built by
`tools/build_program_roms.sh`, for example
`modtest prog.lo prog.hi <mods folder with cpu_vs_cpu.lua and the experiment> nbajamte 3000`.

## What Hangtime does (DOC/BASKET.BAL, PLYR.ASM)

Pass while a teammate races at the hoop: the computer takes over the offence, the passer lobs
(`ALLEYOOP_PAS_SEQ`), the receiver jumps with one of 14 `ALLEYOOP*_SEQ` sequences chosen by
direction and dunk rating, catches in the air and dunks. Conditions (PLYR.ASM about 4817 to 5150):
not too close, enough turbo (`TURBO_CNT/7`), a good enough dunker or a layup version, at most 3
CPU alley-oops per period for a human's drone teammate. Always 2 points; 3-pointers by a teammate
while an alley-oop is in the air do not count.

## What T.E. has

* No alley-oop and no dribble-move code (symbol files of nbajam, nbajamte, nbajamse have none).
* `plyr_startpass` (PLYR.ASM 5346) refuses a pass to a teammate who is in the air.
* A player who has the ball in the air with the shoot flag set can dunk or lay up
  (`plyr_shoot`, and `LAYUPREB_SEQ` after a rebound with the shoot button).
* A drone can only be told to pass or shoot (`plyr_d_cflgs`, `DRN_PASS`, `DRN_SHOOT`); it cannot
  be told to jump.

## Found by experiment (T.E. 4.0, CPU vs CPU)

* **The lob works from Lua.** At the frame a pass leaves the passer (ball owner goes from a
  player to -1 with `ballprcv_p` set) the ball's velocities (object +0x20 X, +0x40 Y, +0x60 Z,
  16:16) can be replaced: with a flight of N frames, `vx = (tx-bx)/N`, `vz = (tz-bz)/N`,
  `vy = (ty-by)/N - 0.5*g*N`, g = 0x2600/65536. The ball then follows the arc to a point above the
  rim (rim X is `plyr_ohoopx`, Y about -120, Z 1170). Normal passes are flat (Y about -55,
  10 px a frame).
* **A pass receiver is locked.** `plyr_rcvpass` (+0x230) counts ticks until he receives the pass
  and he ignores the stick meanwhile. Writing 0 there and 0 to `ballprcv_p` frees him.
* **A drone can be driven by injected input.** Setting his bit in `PSTATUS` makes the game read
  his controls, so `nba.press(player, keys)` steers him (this is what `cpu_vs_cpu.lua` relies
  on). Restore the bit afterwards.
* The ball is a loose ball once launched: an opponent next to the passer took the lob at once.
  A trigger must check that no opponent is near the passer or the flight line.

## Still open

1. Stick direction in Z: "down" raised Z for one player and lowered it for another in the same
   run; the steering must be calibrated per team/side (or use the game's own seek-direction).
2. Jump timing: how many frames from the jump press to the height of the rim, with and without
   the ball arriving; whether a catch in the air by `ball_chkpcollide` happens for a jumping
   player without the ball (it does for a rebound).
3. What the receiver does with the ball in the air: shoot press for `LAYUPREB_SEQ`, or a real
   dunk (`plyr_shoot` with `DUNK_B`); how points and assists are credited.
4. The trigger: Hangtime decides by itself when the pass button is pressed; for T.E. an option
   "Automatic" or "Turbo + Pass" is proposed, since passes near the hoop are common.
5. A proper version needs a small machine-code hook (assembled with `tools/gspasm`) so the
   receiver can be put into a jump or dunk sequence with `plyr_setseq` directly; the
   PSTATUS trick may leave human-only side effects (arrow, stats flags).
6. The dribble move has not been started.
