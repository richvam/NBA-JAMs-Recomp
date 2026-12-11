-- aoop_force.lua - for alley_oop.expect: sets the scene of an alley-oop so that it does not
-- depend on what the computer players happen to do. Every 900 frames of play, when somebody has
-- the ball: his teammate is put 100 units from the rival basket, the other team far away, and the
-- ball is let go with the teammate as the receiver, as the game does when a pass is thrown.
mod = { name = "Alley-oop scene", games = { "nbajam", "nbajamte", "nbajamse" } }
local gs, procs, objs, rcv, pnum, ballp
local OWN, OHX, PN = 0x260, 0x2d0, 0x100
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
function on_load()
  gs, procs, objs, rcv, pnum, ballp = nba.sym("GAMSTATE"), nba.sym("plyrproc_t"), nba.sym("plyrobj_t"), nba.sym("ballprcv_p"), nba.sym("ballpnum"), nba.sym("ballobj_p")
end
local last, count, stage = 0, 0, nil
local function put(p, x, z)
  local o = nba.read32(objs + 32 * p)
  nba.write16(o + 0x90, x & 0xffff); nba.write16(o + 0xd0, z & 0xffff)
end
function on_frame(f)
  if nba.read16(gs) ~= 3 then return end
  if stage then
    if f - stage.f == 10 then
      local r, rq = nba.read32(procs + 32 * stage.p), nba.read32(procs + 32 * stage.q)
      local b = nba.read32(ballp)
      nba.write16(b + 0x90, (stage.hx + stage.side * 170) & 0xffff); nba.write16(b + 0xd0, 1100)
      nba.write16(r + OWN, 0); nba.write32(rcv, rq); nba.write16(pnum, 0xffff)
      nba.log(string.format("scene: player %d passes to %d at frame %d", stage.p, stage.q, f))
      stage = nil
    end
    return
  end
  if f - last < 900 or count >= 3 then return end
  for p = 0, 3 do
    local r = nba.read32(procs + 32 * p)
    if s16(nba.read16(r + OWN)) == 1 and nba.read16(r + 0x400) == 0 then
      local q = p ~ 1
      local hx = s16(nba.read16(r + OHX))
      local side = hx > 8200 and -1 or 1                    -- the court is on this side of the basket
      put(q, hx + side * 55, 1170)
      put(p, hx + side * 300, 1100)
      for t = 0, 3 do if t // 2 ~= p // 2 then put(t, hx + side * 500 + 30 * t, 1250 - 60 * (t % 2)) end end
      stage = { f = f, p = p, q = q, hx = hx, side = side }
      last, count = f, count + 1
      return
    end
  end
end
