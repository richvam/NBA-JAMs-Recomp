-- lib/court_spot.lua - draws a hot spot on the floor of Hangtime's court (hot_spots.lua, hot_zones.lua).
--
--   local court = nba.include("lib/court_spot.lua")
--   court.camera(wx, wy)                          -- each frame: the addresses of WORLDTLX and WORLDTLY
--   court.spot(x, z, color, filled, label)        -- a spot at X, Z with its label
-- The spot is drawn as an ellipse of the size the game tests: X within RX and Z within RZ.
local court = { RX = 15, RZ = 22 }               -- HOTSPOTX_RNG, HOTSPOTZ_RNG (PLYR.ASM, 1.03)
local RX, RZ = court.RX, court.RZ
local camx, camy = 0, 0

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end

function court.camera(wx, wy)
  camx = s16(nba.read16(wx + 16)) + 200
  camy = s16(nba.read16(wy + 16))
end

-- world to screen, as NDSP1.ASM does for 3D objects (PRJX2Z, GZBASE 894, GND_Y 70)
local function scr(x, y, z)
  local sx = (x - camx) * (z - 391) * 65 / 32768 + 200
  local zz = math.max(z - 894, 0)
  return math.floor(sx + 0.5), y - camy + zz // 2 - zz // 8 + 70
end

function court.spot(x, z, color, filled, label)
  local px, py
  for i = 0, 24 do
    local a = i * math.pi / 12
    local qx, qy = scr(x + RX * math.cos(a), 0, z + RZ * math.sin(a))
    if px then nba.line(px, py, qx, qy, color) end
    px, py = qx, qy
  end
  if filled then
    local ax, ay = scr(x - RX * 0.7, 0, z - RZ * 0.7)
    local bx, by = scr(x + RX * 0.7, 0, z + RZ * 0.7)
    nba.rect(ax, ay, math.max(bx - ax, 1), math.max(by - ay, 1), (color & 0xffffff) | 0x50000000, true)
  end
  local tx, ty = scr(x, 0, z)
  nba.text(tx - 8, ty - 4, label, color)
end

return court
