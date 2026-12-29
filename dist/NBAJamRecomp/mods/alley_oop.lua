-- alley_oop.lua - alley-oop passes in NBA JAM (1993), Tournament Edition 4.0 and Special Edition 5.02 (Hangtime model).
--
-- Like Hangtime, a pass to a teammate who is close to the basket (50 to 150 units, not right under
-- it) becomes a lob: the receiver runs under the rim, jumps, catches the ball in the air and dunks
-- it (always 2 points). Defenders do not stop it from starting; they may still steal or block it.
--
-- The game has no such code, so the mod adds a little: on load it puts a small module of game
-- code into the program ROM IN MEMORY (lib/aoop.lua, built by tools/romhack/; a ROM that is not
-- T.E. 4.0 or SE 5.02 is left alone), which lets this script make a player jump with the game's own jump
-- and dunk code. The script times the lob and the catch; the dunk, its sequence and the scoring
-- are the game's.
--
-- A player who waits for a pass has his joystick locked by the game (plyr_nojoy, +0x3b0: a stick
-- position used instead of his own) until plyr_rcvpass has counted down to 0. The script stops
-- that count, so it must lift the lock itself, however the lob ends (finish() below): left
-- locked, the receiver ran on by himself, out of the court during the next inbound, or stood
-- there and ignored the stick. No lob is thrown in an inbound, and one is called off when an
-- inbound begins or the receiver has been knocked down before his jump. Both players of an online game need the mod on. Switched off in the Lua mods
-- menu before the game starts, nothing is patched.
mod = {
  name = "Alley-oop",
  description = "A pass to a teammate under the basket becomes a lob that he catches in the air and dunks (NBA JAM 1993, T.E. 4.0 and SE 5.02).",
  games = { "nbajam", "nbajamte", "nbajamse" },
  options = {
    { id = "trigger", label = "Alley-oop when", values = { 0, 1 }, labels = { "Pass near the basket", "Pass with turbo held" }, default = 0 },
    nba.include("lib/records.lua").OPTION,
  },
}

local PN, SEQ, JMP, OHD, OHX, RCVP, OWN, TURBO, DIR, OHDIR = 0x100, 0x170, 0x400, 0x390, 0x2d0, 0x230, 0x260, 0x250, 0x3d0, 0x380
local NOJOY, AUTO = 0x3b0, 0x3c0
local LAST_RUN = 16                 -- animation sequences 1 to 16: standing, walking and running
local GRAV = 0x2600 / 65536
local MIN_D, MAX_D = 50, 150        -- receiver's distance to the basket for an alley-oop
local RUN_X, RUN_Z = 10, 8          -- how fast he is moved under the rim (pixels a frame)
local AIR = 8                       -- frames from the jump command to the catch
local HAND = 14                     -- the held ball is this far below his position (y grows downwards)

local aoop, scores, gs, ballp, rcv, pnum, procs, objs, guard, trig, inb
local st, prev_owner = nil, -1
local turbo_at = {}                  -- the last frame each player had turbo on
local TURBO_WINDOW = 20             -- the ball leaves his hands about 10 frames after the press

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
local function w32(a, v) nba.write32(a, math.floor(v * 65536) & 0xffffffff) end
local function pos(o) return s16(nba.read16(o + 0x90)), s16(nba.read16(o + 0xb0)), s16(nba.read16(o + 0xd0)) end
local function setpos(o, x, y, z)
  if x then nba.write16(o + 0x90, x & 0xffff) end
  if y then nba.write16(o + 0xb0, y & 0xffff) end
  if z then nba.write16(o + 0xd0, z & 0xffff) end
end

function on_load()
  scores = nba.sym("scores")
  gs, ballp, rcv, pnum = nba.sym("GAMSTATE"), nba.sym("ballobj_p"), nba.sym("ballprcv_p"), nba.sym("ballpnum")
  procs, objs = nba.sym("plyrproc_t"), nba.sym("plyrobj_t")      -- before the patch: the symbol file is chosen by the ROM's checksum
  inb = nba.sym("inbound")
  guard = nba.include("lib/records.lua").guard()
  trig = math.tointeger(nba.option("trigger"))
  aoop = nba.include("lib/aoop.lua")
  if not aoop.install() then aoop = nil end
end

local function lob_to(b, bx, by, bz, tx, ty, tz, n)
  w32(b + 0x20, (tx - bx) / n); w32(b + 0x60, (tz - bz) / n)
  w32(b + 0x40, (ty - by) / n - 0.5 * GRAV * n)
end

-- the lob is over, whatever became of it: the receiver has his own joystick back
local function finish(why)
  if st and nba.read32(procs + 32 * st.p) == st.r then nba.write16(st.r + NOJOY, 0) end
  if why then nba.log("alley-oop: " .. why) end
  st = nil
end
local function inbounding() return inb and s16(nba.read16(inb)) >= 0 end

local function start(f, r, b)
  local p = nba.read16(r + PN)
  local pr_of = function(q) return nba.read32(procs + 32 * q) end
  local d = s16(nba.read16(r + OHD))
  if d < MIN_D or d > MAX_D or nba.read16(r + JMP) ~= 0 then return end
  if inbounding() or nba.read16(r + AUTO) ~= 0 or nba.read16(r + SEQ) > LAST_RUN then return end
  local bx, by, bz = pos(b)
  local o = nba.read32(objs + 32 * p)
  local px, py, pz = pos(o)
  local hx = s16(nba.read16(r + OHX))
  local dirx = px < hx and -1 or 1
  local tx, tz = hx + dirx * 14, 1170
  local run = math.max(math.ceil(math.abs(tx - px) / RUN_X), math.ceil(math.abs(tz - pz) / RUN_Z))
  local k0 = math.max(8, run + 3)
  st = { s0 = nba.read16(scores + 16 * (p // 2)), p = p, r = r, o = o, t0 = f, tx = tx, tz = tz, k0 = k0, n = k0 + AIR, bx = bx, by = by, bz = bz, ty = py - 24 }
  lob_to(b, bx, by, bz, tx, st.ty, tz, st.n)
  nba.write16(r + RCVP, 0); nba.write32(rcv, 0)       -- he is free to move, the ball is nobody's
  guard.mark()
  nba.log(string.format("alley-oop: player %d, %d frames of flight (frame %d)", p, st.n, f))
end

local function step(v, t, s) if v < t - s then return v + s elseif v > t + s then return v - s else return t end end

function on_frame(f)
  if not aoop then return end
  guard.update()
  if nba.read16(gs) ~= 3 then finish(); prev_owner = -1; return end
  local r, b = nba.read32(rcv), nba.read32(ballp)
  local owner = s16(nba.read16(pnum))
  for q = 0, 3 do if nba.read16(nba.read32(procs + 32 * q) + TURBO) ~= 0 then turbo_at[q] = f end end
  if not st then
    if r ~= 0 and owner < 0 and prev_owner >= 0 then
      if trig == 0 or f - (turbo_at[prev_owner] or -1000) <= TURBO_WINDOW then start(f, r, b) end
    end
  else
    local k, p, r = f - st.t0, st.p, st.r
    local n, k0 = st.n, st.k0
    if owner >= 0 and owner ~= p and not st.caught and k > 0 and not (k == k0 or k == k0 - 1 or k == k0 + 1) then
      finish(string.format("ball taken by %d at +%d (k0 %d), stopped", owner, k, k0)); prev_owner = owner; return
    end
    if not st.caught and inbounding() then finish("inbound, stopped"); prev_owner = owner; return end
    if k < k0 and nba.read16(r + SEQ) > LAST_RUN then finish("receiver not free, stopped"); prev_owner = owner; return end
    local px, py, pz = pos(st.o)
    if k < k0 then                                         -- run under the rim
      setpos(st.o, step(px, st.tx, RUN_X), nil, step(pz, st.tz, RUN_Z))
    end
    if k == k0 - 1 then                                    -- the game starts a dunk when he has the ball, near the rim, facing it
      nba.write16(r + DIR, nba.read16(r + OHDIR)); nba.write16(r + OWN, 1); nba.write16(pnum, p)
      nba.write16(r + 0x310, 0x7000); nba.write16(r + 0x330, 0x7000)     -- no defender in front: the game would make it a layup
    elseif k == k0 then
      nba.write16(r + 0x310, 0x7000); nba.write16(r + 0x330, 0x7000)
      aoop.jump(p)
    elseif k > k0 and k < n then                           -- he has jumped: the ball is nobody's again, back on its lob
      nba.write16(pnum, 0xffff); nba.write16(r + OWN, 0)
      if k == k0 + 1 then
        setpos(b, math.floor(st.bx + (st.tx - st.bx) / n * k), math.floor(st.by + (st.ty - st.by) / n * k + 0.5 * GRAV * k * (k - n)), math.floor(st.bz + (st.tz - st.bz) / n * k))
        lob_to(b, st.bx, st.by, st.bz, st.tx, st.ty, st.tz, n)
        w32(b + 0x40, (st.ty - st.by) / n - 0.5 * GRAV * n + GRAV * k)
      end
    elseif k == n then                                     -- the catch
      setpos(b, px, py + HAND, pz - 3)
      nba.write16(pnum, p); st.caught = true
      nba.log(string.format("alley-oop: caught, sequence %d, jump %d", nba.read16(r + SEQ), nba.read16(r + JMP)))
    elseif k > n and k < n + 90 and nba.read16(r + SEQ) <= LAST_RUN then nba.write16(r + NOJOY, 0)   -- landed: his joystick is his again
    elseif k == n + 90 then finish(nba.read16(scores + 16 * (p // 2)) - st.s0 == 2 and "scored" or "no basket") end
  end
  prev_owner = owner
end
