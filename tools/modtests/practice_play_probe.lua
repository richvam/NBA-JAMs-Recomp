-- practice_play_probe.lua - loaded next to practice.lua by practice_play.expect. It plays
-- the slot with a person in it (PSTATUS: P1, but P2 on Hangtime, where one player who presses
-- start gets that slot; controller 1 drives him), called P1 below, with nba.press: runs to a loose ball, and with the ball pushes the stick for 39 frames
-- (towards mid-court), then holds shoot for 40 frames (a short tap is a head fake) and
-- lets go. After every basket (scores change) each push with the ball is measured:
-- "moved after a basket" when P1 went 50 units or more (X and Z), or is in the air at that
-- point (plyr_jmpcnt, +0x400 on every game: running in under the hoop can turn into a dunk;
-- shoot is not pressed yet), checked at each push of the possession; "stuck after a
-- basket" when none of the first three pushes (6 seconds) does it, or the possession ends
-- first without a basket (a later possession, after a rebound, does not count). Not only the first: on
-- Hangtime the ball can come while P1 staggers after his own dunk (STAGGER_SEQ), and the
-- game keeps him there about 3 seconds, as after any collision
-- (before the fix the handed-over ball came with plyr_dribmode -1 and P1 could not run).
-- "slow return after a basket" when P1 gets the ball more than 15 seconds after it (Hangtime
-- used to wait 20 seconds: the inbound's end was read from the wrong plyr_autoctrl offset).
mod = { name = "Practice play probe" }
local gs, pnum, objs, procs, sc, bobj, last, hold, hx, hz, after, bf, lost
local ht, fire, lit
local me   -- 0-3: the person's slot
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
local function xz(o) return s16(nba.read16(o + 0x90)), s16(nba.read16(o + 0xd0)) end
function on_load()
  gs, pnum, objs, procs = nba.sym("GAMSTATE"), nba.sym("ballpnum"), nba.sym("plyrobj_t"), nba.sym("plyrproc_t")
  sc, bobj = nba.sym("scores"), nba.sym("ballobj_p")
  hold, after = 0, false
  -- who is on fire: a player number or -1 (T.E., SE; 1993 has it at the same distance before the
  -- count of baskets in a row, without a name), or a bit for each player (Hangtime)
  ht = nba.sym("plyr_onfire")
  fire = ht or nba.sym("plyrnumonfire") or nba.sym("ballnumscored") - 0x80
end
function on_frame(f)
  if nba.read16(gs) ~= 3 then return end
  if not me then
    local ps = nba.read16(nba.sym("PSTATUS"))
    for k = 3, 0, -1 do if ps & (1 << k) ~= 0 then me = k end end
    if not me then return end
    nba.log("person in slot " .. (me + 1))
  end
  local v = nba.read16(fire)
  local on = ht and v ~= 0 or not ht and v <= 3
  if on and not lit then nba.log("caught fire (" .. v .. ") at " .. f) end
  lit = on
  local s = nba.read32(sc)
  if last and s ~= last then
    if lost then nba.log("moved after a basket (scored again at " .. f .. ")"); lost = nil end
    after = true; bf = f; nba.log("basket at " .. f)
  end
  last = s
  local o = nba.read32(objs + 32 * me); if o == 0 then return end
  local x, z = xz(o)
  local bp = s16(nba.read16(pnum))
  if bp == me then
    if bf then
      if f - bf > 900 then nba.log("slow return after a basket (" .. (f - bf) .. " frames)") end
      bf = nil
    end
    hold = hold + 1
    local c = hold % 120
    if c == 1 then hx, hz = x, z end
    if c >= 1 and c < 40 then nba.press(1, x < 0x2000 and "right" or "left", 1) end
    if c == 45 and after then
      local d = math.floor(math.sqrt((x - hx) ^ 2 + (z - hz) ^ 2))
      local up = nba.read16(nba.read32(procs + 32 * me) + 0x400) ~= 0
      if d >= 50 or up then
        after = false
        nba.log("moved after a basket (" .. d .. (up and ", in the air" or "") .. " at " .. f .. ")")
      elseif hold > 360 then
        after = false
        nba.log("stuck after a basket (" .. d .. " at " .. f .. ")")
      end
    end
    if c == 60 then nba.press(1, "shoot", 40) end
  else
    -- the handed-over possession ended without a move: stuck, unless it was a shot that
    -- went in (with the quick inbound the ball can come under the hoop, and the probe's
    -- shoot press scores from there)
    if after and hold >= 45 then after = false; lost = f end
    if lost and f - lost > 40 then nba.log("stuck after a basket (lost the ball at " .. lost .. ")"); lost = nil end
    hold = 0
    local b = nba.read32(bobj)
    if b ~= 0 and bp < 0 then
      local bx, bz = xz(b)
      local d = {}
      if bx > x + 6 then d[#d + 1] = "right" elseif bx < x - 6 then d[#d + 1] = "left" end
      if bz > z + 6 then d[#d + 1] = "down" elseif bz < z - 6 then d[#d + 1] = "up" end
      if #d > 0 then nba.press(1, d, 1) end
    end
  end
end
