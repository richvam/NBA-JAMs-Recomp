# Rollback netcode (roadmap N9)

NBA JAM Recomp has two netcodes. The host picks one for the table in the lobby
(**Rollback** switch; `netcode=` in the `[network]` section of the config).

* **Lockstep** (the netcode so far, `netplay.h`): frame *f* runs only once every
  player's input for *f* has arrived. Each player's input is used *delay* frames after
  it was pressed, so the delay has to cover the trip across the network. Any input that
  arrives late stops the game for everyone until it comes.
* **Rollback** (new, `rollback.h`, GGPO-style): the frame runs at once. For any input
  that has not arrived yet, the game guesses that the player still holds what they held
  last. The machine is saved every frame. When a real input turns out different from
  the guess, the state from before that frame is loaded and the frames up to now run
  again with the right inputs, all within one displayed frame. The delay is only the
  input lag the players feel. The network shows up as occasional corrections, and the
  game stops only when another player is more than 8 frames (146 ms) behind.

Both netcodes use the same packets. The host merges every player's inputs, as before,
and under rollback that merged stream confirms what each player ran. Hashes of confirmed
frames are compared every 30 frames, so a desync is caught the same way in both.

## How it is built

| Part | Where |
|---|---|
| Bookkeeping: inputs per player and frame, guesses, a state ring of 10, corrections, the confirmed frontier, frame advantage | `src/app/rollback.h`, `rollback.cpp` (no sockets, no machine) |
| Table choice, carried in the game start (an older player reads up to the byte before and plays lockstep with the same delay, which still agrees with the host) | `netplay::host_start(..., netcode)`, `netplay::code()` |
| Inputs for the rollback: `set_local_input`, `slot_input` (merged by the host, or sent straight to us by another player), `merged_input`, `flush` (send now, not at the next poll) | `src/app/netplay.h` |
| The frame loop: feed inputs, time sync, run or correct, send, confirm with the hash of the frame's last run | `app::step_rollback` in `src/app/main.cpp` |
| Sound: frames run again drop their sound (it was already played when the frame first ran); after a correction the new sound fades in from the last sample played (2 ms), so there is no step | `rollback_machine::advance`, `audio_join` |
| A save or load that fails: the online game stops with the reason, it never goes on from a wrong state | `rollback_sync::failed` |
| Replays: only final frames are recorded, with their final inputs and state hashes | `rollback_machine::confirm` |
| Time sync (GGPO): a computer ahead of the slowest player, by its own and the others' newest inputs plus half the round trip, lets every other frame pass until it is no longer ahead | `rollback_sync::frame_advantage`, `netplay::rtt_ms` |
| Lua mods | The host's scripts run on every computer, as under lockstep (each player needs the same files). See below. |

### A player leaves

The others go on with that seat played by the computer, in both netcodes
(`netplay::lose`, `settle`, `become_host`). The host first asks every player which of the
leaver's inputs it has, since with the mesh each may have heard a different last one, then
names the first frame without inputs. When the host leaves, the lowest seat left takes over
and does the same.

### Lua mods

* **State.** Under rollback each script's interpreter gets all its memory from a
  `lua_arena` (`src/app/lua_arena.h`). Saving a script copies those blocks and loading
  copies them back to the same addresses, so everything a script holds is kept, including
  functions made during the game, which save states (`lua_state.ipp`) cannot keep. Scripts
  without `on_frame` cannot change after `on_load` and are not copied. ROM changes made
  during play are part of the machine's state already.
* **What leaves the game.** `nba.save` and messages wait until their frame is final, so
  nothing is written twice or for a frame that was only guessed. Online, `nba.save`
  therefore always answers true; a file that could not be written is reported in the log.
* **Errors.** A script that stops with an error in a wrongly guessed frame runs on once the
  frame is corrected.
* **Buttons.** `nba.press` is applied on every computer when the frame runs, as offline,
  since all run the same scripts on the same state. (Under lockstep each computer sends its
  own player's presses, which arrive `delay` frames later.)
* **Older versions.** They would play lockstep without those presses, so a rollback table
  with mods sends one line that they take for a script they do not have, and are refused.

## Is it feasible? (N9.1: go)

`netstudy --bench` on the development PC (WSL, x86-64), with a frame in a game with
inputs (frame 1 500 onwards):

| Game | Frame (median / p99) | Save | Load | Frames that can run again inside one 18.28 ms frame |
|---|---|---|---|---|
| NBA JAM | 1.12 / 1.66 ms | 0.063 ms | 0.094 ms | 14 |
| NBA JAM T.E. | 1.14 / 1.62 ms | 0.063 ms | 0.094 ms | 14 |
| NBA Hangtime | 1.53 / 2.18 ms | 0.070 ms | 0.116 ms | 10 |

The deepest correction is 8 frames run again plus the new one: 9 × (1.5 + 0.07) + 0.12 ≈
14.3 ms for Hangtime, inside one frame. The study below uses a cost of **2.2 ms per
frame**, about twice the measured figure, to stand for a modest machine. At that cost an
8-frame correction takes 20.6 ms, one frame too long. That happens on fewer than 0.3 % of
frames except on the farthest links (see "CPU" below). A phone or a slow laptop that is
three times slower than this PC should use a higher delay, so corrections stay shallow.

## Does it stay in sync?

* **Real emulator, simulated network** (`netstudy --rom <base> <game> 4000 <profile>`):
  two machines play under rollback over the modelled link, and every confirmed frame of
  both is checked against a lockstep run on a third machine. NBA JAM, T.E. and Hangtime,
  over weak 2.4 GHz Wi-Fi across the Pacific and over Ethernet to the other side of the
  world: **8 000 of 8 000 confirmed frames equal** in every run, with 450 to 560
  corrections of up to 8 frames each.
* **Real sockets** (`NETCODE=rollback LAG= JITTER= nettest`): two and four processes over
  UDP on this computer, each paced at the game's 54.7 Hz, with sends held for LAG ms plus
  up to JITTER ms and random loss:

| Run (3 000 frames, delay 2) | Wall time | Corrections (host / player) | Desync | Hashes |
|---|---|---|---|---|
| T.E., lockstep, 40 ms ± 20, 5 % loss | 85.2 s (55 s of game: 30 s of stalls) | none | no | |
| T.E., rollback, same link | 56.9 s | 253 / 215 (max 8 / 3 deep) | no | equal to lockstep |
| Hangtime, lockstep, 70 ms ± 30, 2 % loss | 136.2 s (81 s of stalls) | none | no | |
| Hangtime, rollback, same link | 57.4 s | 253 / 254 (max 8 / 6 deep) | no | equal to lockstep |
| T.E., rollback, 4 players, 30 ms ± 15, 3 % loss | 56.9 s | 220 to 389 per player | no | all four equal |

  "Frames merged differently" (a frame confirmed with other inputs than the rollback ran
  it with) was 0 in every run.

## The study: lockstep against rollback on every kind of connection

`tools/headless/netstudy` simulates whole games over modelled links. Both netcodes run
over exactly the same packets, losses and players' inputs. It is deterministic: the same
command gives the same table on any computer. The full tables are in
[`rollback-study/`](rollback-study/) (`study-2p.csv`/`.md`: 49 links × 4 games of 5
minutes each; `study-4p.*`: four players, 2 games each). To reproduce them:

```
make build/linux/netstudy
build/linux/netstudy --seconds 300 --seeds 4 --csv study-2p.csv --md study-2p.md
build/linux/netstudy --seconds 300 --seeds 2 --players 4 --csv study-4p.csv --md study-4p.md
```

### The model

Each player's end of the link (one-way share):

| End | Latency | Jitter (mean, exp.) | Loss | Loss bursts | Radio hold-ups |
|---|---|---|---|---|---|
| Ethernet | 0.3 ms | 0.1 ms | 0 | none | none |
| Wi-Fi 5 GHz, strong (near the router) | 1.5 ms | 1.5 ms | 0.2 % | 0.05 %/packet, ~3 long | every ~10 s, ~25 ms |
| Wi-Fi 5 GHz, weak (through walls) | 3 ms | 5 ms | 1.5 % | 0.3 %, ~5 long | every ~5 s, ~60 ms |
| Wi-Fi 2.4 GHz, strong | 2.5 ms | 3 ms | 0.5 % | 0.1 %, ~4 long | every ~8 s, ~45 ms |
| Wi-Fi 2.4 GHz, weak or busy (flats, neighbours' networks) | 6 ms | 12 ms | 4 % | 0.6 %, ~8 long | every ~3 s, ~120 ms |

The distance between the homes (one-way propagation and routing, then the internet's own
jitter and loss): same home network 0 ms; same city 4 ms; region (~500 km) 9 ms; across
a country (~2 000 km) 20 ms; coast to coast (~4 500 km) 36 ms; across the Atlantic 42 ms;
across the Pacific 58 ms; other side of the world (~17 000 km) 140 ms.

A *radio hold-up* is what a Wi-Fi adapter does during a background scan, a power-save
doze or a run of retries: nothing goes out or comes in for a moment, then everything held
arrives together. These hold-ups, more than average ping, are what make Wi-Fi hard for
lockstep. The figures are typical home measurements, not taken from any one router; the
point is the comparison, which uses identical conditions for both netcodes.

The players are modelled as people: a direction held for about 250 ms on average, turbo
toggled now and then, shots held 6 to 20 frames, passes tapped. Under this model about
14 % of guesses are wrong (20 % on the lossiest links). That is about the rate at which
the opponent changes what they press, so corrections come at up to **about 7 a second**
whatever the link.

Each player runs its own clock (±50 ppm), polls the network at the start of each frame
and, as `netplay.cpp` does today, sends lockstep inputs at the next poll. Rollback sends
them at once (`netplay::flush`).

### Results, two players

RTT = the mean round trip. Lockstep is shown at the app's default delay of 4 frames
(73 ms of input lag) and at its *best* delay (the smallest with stalls on under 1 % of
frames). Rollback is shown at delay 2 (37 ms). "Deep" corrections are 5 frames or more
(90 ms or more): the kind a player may notice as a jump.

| Link (both ends; distance) | RTT | Lockstep d=4: frames stalled | freezes/min | Lockstep best: delay → input lag | Rollback d=2: input lag | corrections/s | mean depth | deep/min | stalled |
|---|---:|---:|---:|---|---:|---:|---:|---:|---:|
| Ethernet, same home | 2 ms | 0 % | 0 | 2 → 37 ms | 37 ms | 0 | – | 0 | 0 % |
| Ethernet, same city | 11 ms | 0 % | 0 | 2 → 37 ms | 37 ms | 0 | – | 0 | 0 % |
| Ethernet, across a country | 44 ms | 0 % | 0 | 3 → 55 ms | 37 ms | 0.08 | 0.9 | 0 | 0 % |
| Ethernet, coast to coast | 77 ms | 0.2 % | 5.6 | 4 → 73 ms | 37 ms | 4.6 | 1.0 | 0 | 0 % |
| Ethernet, across the Atlantic | 89 ms | 1.9 % | 61 | 5 → 91 ms | 37 ms | 6.8 | 1.0 | 0 | 0 % |
| Ethernet, across the Pacific | 123 ms | 19.9 % | 596 | 6 → 110 ms | 37 ms | 7.3 | 1.9 | 0 | 0 % |
| Ethernet, other side of the world | 290 ms | 57.8 % | 841 | 10 → 185 ms | 37 ms | 7.2 | 6.4 | 434 | 0 % |
| Wi-Fi 5 GHz strong, same city | 21 ms | 0.3 % | 4.6 | 3 → 55 ms | 37 ms | 0.2 | 1.2 | 0.02 | 0 % |
| Wi-Fi 5 GHz strong, coast to coast | 87 ms | 3.5 % | 95 | 5 → 92 ms | 37 ms | 5.9 | 1.2 | 0.17 | 0 % |
| Wi-Fi 5 GHz strong, Pacific | 133 ms | 24.4 % | 642 | 6 → 111 ms | 37 ms | 7.2 | 2.1 | 0.7 | 0 % |
| Wi-Fi 5 GHz weak, same home | 32 ms | 5.3 % | 50 | 11 → 203 ms | 38 ms | 0.7 | 1.4 | 1.3 | 0.08 % |
| Wi-Fi 5 GHz weak, coast to coast | 107 ms | 22.5 % | 483 | 14 → 258 ms | 38 ms | 6.2 | 1.7 | 3.7 | 0.23 % |
| Wi-Fi 2.4 GHz strong, region | 42 ms | 1.6 % | 18 | 6 → 111 ms | 37 ms | 0.7 | 1.1 | 0.32 | 0.01 % |
| Wi-Fi 2.4 GHz strong, Atlantic | 110 ms | 17.8 % | 479 | 8 → 147 ms | 37 ms | 6.8 | 1.6 | 0.9 | 0.03 % |
| Wi-Fi 2.4 GHz weak, same home | 72 ms | 29.2 % | 336 | no delay under 1 % (15: 4.5 %) | 42 ms | 3.2 | 1.9 | 11.1 | 1.4 % |
| Wi-Fi 2.4 GHz weak, same city | 81 ms | 32.2 % | 369 | none (15: 4.8 %) | 43 ms | 3.5 | 1.9 | 11.6 | 1.5 % |
| Wi-Fi 2.4 GHz weak, Pacific | 193 ms | 53.9 % | 528 | none (15: 6.8 %) | 44 ms | 5.3 | 3.9 | 95 | 3.4 % |
| Wi-Fi 2.4 GHz weak, other side of the world | 360 ms | 69.5 % | 440 | none (15: 12.6 %) | 56 ms | 4.6 | 6.4 | 248 | 26.4 % |
| Ethernet + weak 2.4 GHz, same city | 46 ms | 13.6 % | 161 | none (15: 1.9 %) | 40 ms | 1.6 | 1.5 | 3.8 | 0.5 % |
| Ethernet + strong 5 GHz, Pacific | 128 ms | 22.3 % | 612 | 6 → 110 ms | 37 ms | 7.3 | 2.0 | 0.17 | 0 % |

(– : no corrections. Every link is in `rollback-study/study-2p.md`.)

### What the study shows

1. **On Ethernet within a region, both netcodes work.** Lockstep at delay 2 to 3 never
   stalls, and rollback at delay 2 has the same 37 ms of lag with no corrections at all.
   Lockstep's default of 4 frames is 36 ms more lag than these links need.
2. **Distance costs lockstep input lag, and costs rollback corrections.** Lockstep needs
   about one frame of delay for every 18 ms of one-way trip: 5 frames (91 ms) across the
   Atlantic, 6 (110 ms) across the Pacific, 10 (185 ms) to the other side of the world.
   Rollback stays at 37 ms. Its corrections get deeper instead (mean depth 1 frame at
   80 ms RTT, 2 at 125 ms, 6.4 at 290 ms). Up to about 150 ms RTT they are 1 to 3 frames
   (18 to 55 ms), small enough to be hard to see in a game this fast.
3. **Wi-Fi hurts lockstep far more than distance does.** The radio hold-ups (60 to 120 ms
   at a time) freeze lockstep even on the same home network: a weak 5 GHz link stalls 5 %
   of frames at delay 4 and needs delay 11 (203 ms) to get under 1 %. A weak or busy
   2.4 GHz link has **no** delay up to 15 frames that gets lockstep under 1 %: 29 % of
   frames stall at the default delay, about 6 freezes a second. Rollback rides through
   hold-ups shorter than its 146 ms window: on the weak 2.4 GHz home link it stalls 1.4 %
   of frames, with 37 to 42 ms of lag.
4. **One weak Wi-Fi end spoils the link for both players under lockstep** (Ethernet +
   weak 2.4 GHz in one city: 13.6 % stalls for both). Under rollback, the player on
   Ethernet sees corrections, not freezes.
5. **Where rollback reaches its limit.** Beyond about 250 ms RTT, every correction is 6 to
   8 frames deep (over 400 deep corrections a minute on Ethernet to the other side of the
   world). That is playable but visibly jumpy. Weak 2.4 GHz at that distance stalls 26 %
   of frames even under rollback, because the hold-ups plus the distance exceed the
   window. There, a higher rollback delay (3 to 4) trades lag for smoothness: at delay 3,
   stalls on that link fall from 26 % to 14 %.
6. **Four players** (`study-4p.md`) behave the same way, with more corrections, since
   three opponents can surprise you (up to about 18 a second across an ocean). The
   slowest player sets the pace for everyone, in both netcodes.

### Which delay to use with rollback

From the delay sweep in `study-2p.csv` (rollback at delays 0 to 3 on every link):

| Round trip | Rollback delay | Why |
|---|---|---|
| under 30 ms (same city, wired or good Wi-Fi) | 1 (18 ms) | 0 to 2 corrections a second, 1 frame deep |
| 30 to 90 ms | 2 (37 ms) | delay 1 doubles the corrections and makes them deeper |
| 90 to 150 ms | 3 (55 ms) | delay 2 gives 1.5 to 2 frame corrections 7 times a second; delay 3 halves the depth |
| over 150 ms, or weak 2.4 GHz Wi-Fi | 4 or more | keeps corrections inside the window; still far less lag than lockstep |

Delay 0 is never worth it: every remote input is then a guess, and corrections never go
below about 4 a second, even on a LAN.

### CPU

Worst case in the study, at the 2.2 ms "modest machine" cost: a tick with an 8-frame
correction needs 20.6 ms against an 18.3 ms frame. That happened on 0 % of frames on
Ethernet up to the Pacific, under 0.3 % on weak Wi-Fi, and on 5 % on Ethernet to the
other side of the world at delay 2 (0.1 % at delay 3). At this PC's measured 1.1 to 1.5 ms
per frame, it never happens.

## Not done yet, and not verified

* Lua mods under rollback were run on the development PC only: nearly all shipped scripts
  together on all five games (100 ms round trip, 5 % loss, 2 700 frames), equal to lockstep
  with the same scripts, plus one four-player game. A tick took 2.1 to 3.3 ms on average and
  17.6 ms at worst (Hangtime). Phones and slow laptops were not measured.
* The fade after a correction was not judged by ear.
* The study is a model: the access and distance figures are typical, not measurements
  from players' homes. The real-socket runs use this computer's loopback with added lag,
  not two homes. A real online test between two homes is still owed.
* Time sync uses the measured ping. On a link whose two directions differ a lot, a
  per-side frame advantage exchanged in the packets (as GGPO does) would converge faster.
  The packets do not carry it yet, to stay compatible with older players.
* Delay is still chosen by hand. Choosing it from the measured ping in the lobby is
  the next step (the table above is the rule to use).
* Spectators and save states during an online game are unchanged.
