-- shootaround_probe.lua - loaded next to shootaround.lua by shootaround.expect. In play it logs
-- "sat-out player held the ball" when ballpnum names a player other than P1 for more than 2
-- frames in a row outside an inbound (inbound < 0), "sat-out player moved" when one of P2-P4 is more than 8 units from where he
-- stood the frame before, and every 2000 frames "clock <game_time hex> quarter <gmqrtr>".
mod = { name = "Shootaround probe" }
local gs, objs, pnum, gt, q, inb, last, run = nil, nil, nil, nil, nil, nil, {}, 0
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
function on_load()
  gs, objs, pnum = nba.sym("GAMSTATE"), nba.sym("plyrobj_t"), nba.sym("ballpnum")
  gt, q, inb = nba.sym("game_time"), nba.sym("gmqrtr"), nba.sym("inbound")
end
function on_frame(f)
  if nba.read16(gs) ~= 3 then last = {}; run = 0; return end
  local h = s16(nba.read16(pnum))
  local ib = inb and s16(nba.read16(inb)) >= 0
  run = (h >= 1 and h <= 3 and not ib) and run + 1 or 0
  if run == 3 then nba.log("sat-out player held the ball at " .. f) end
  for k = 1, 3 do
    local o = nba.read32(objs + 32 * k)
    if o ~= 0 then
      local x, z = s16(nba.read16(o + 0x90)), s16(nba.read16(o + 0xd0))
      local l = last[k]
      if l and f > 600 and (math.abs(x - l[1]) > 8 or math.abs(z - l[2]) > 8) and not l.told then
        nba.log("sat-out player moved at " .. f); l.told = true
      end
      last[k] = { x, z, told = l and l.told }
    end
  end
  if f % 2000 == 0 then nba.log(string.format("clock %08X quarter %d", nba.read32(gt), nba.read16(q))) end
end
