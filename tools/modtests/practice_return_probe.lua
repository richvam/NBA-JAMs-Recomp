-- practice_return_probe.lua - loaded next to practice.lua by practice_play.expect. After each
-- basket, until the shooter (the first slot with a person in it) has the ball again: "camera left the basket" when the middle of the picture
-- (WORLDTLX + 200) comes nearer than 200 units to mid-court, "sat-out player kept the ball"
-- when the others have it for more than 10 frames in all (Hangtime's inbounder picks it up), and
-- "wrong basket" when the other team scores. On Hangtime the ball went to a hidden player at
-- mid-court for 46 frames after each basket; he could shoot it at the other basket.
mod = { name = "Practice return probe" }
local gs, pn, sc, tlx, last, on, n, me
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
function on_load()
  gs, pn, sc, tlx = nba.sym("GAMSTATE"), nba.sym("ballpnum"), nba.sym("scores"), nba.sym("WORLDTLX")
end
function on_frame(f)
  if nba.read16(gs) ~= 3 then return end
  if not me then
    local ps = nba.read16(nba.sym("PSTATUS"))
    for k = 3, 0, -1 do if ps & (1 << k) ~= 0 then me = k end end
    if not me then return end
  end
  local s, h = nba.read32(sc), s16(nba.read16(pn))
  if last and s ~= last then
    if s >> 16 ~= last >> 16 then nba.log("wrong basket at " .. f) end
    on, n = true, 0
  end
  last = s
  if not on then return end
  local cam = s16(nba.read16(tlx + 16)) + 200 - 0x2000
  if h >= 0 and h <= 3 and h ~= me then n = n + 1 end
  if cam < 200 then on = false; nba.log("camera left the basket (" .. cam .. " at " .. f .. ")")
  elseif n > 10 then on = false; nba.log("sat-out player kept the ball at " .. f)
  elseif h == me then on = false; nba.log("ball back at the basket") end
end
