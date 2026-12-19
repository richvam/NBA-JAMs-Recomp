-- hot_spots.lua - shows each player's hot spot on the court. Maximum Hangtime 1.03.
--
-- Maximum Hangtime 1.03 (the MAME set nbamht) has hidden hot spots; 1.3 and NBA Hangtime do
-- not. This script only reads what the game keeps and draws it on the overlay: the game is
-- never changed. How 1.03 does it (the repository's SRC/, which is the 1.03 code):
--   PLYR.ASM   each player gets one of 21 spots (hotspot_xz_t) from his attribute table
--              (PAT_HOTSPOT), mirrored for team 2, kept in plyr_hotspotx / plyr_hotspotz.
--              A jump shot counts as from the spot when the shooter's X is within 15 and his
--              Z within 22 of it when he leaves the floor (HOTSPOTX_RNG, HOTSPOTZ_RNG).
--   PLYR2.ASM  a basket from the spot adds 1 to hotspot_count for that player. A shot from
--              the spot gets +800 to the shot percentage (HOTSPOT_SHTPER, of 1000) when the
--              count is 0 (his first try) or 2 and more; with a count of 1 it gets the disc
--              and sound but no bonus. The counts start at 0 in each game.
-- Drawn for each player: the zone the game tests (an ellipse on the floor, team colour,
-- with his number), bright and filled when his next shot from it gets the bonus, dim when it
-- does not, and white while he stands in it.
mod = {
  name = "Hot spots",
  description = "Shows each player's hidden hot spot on the court (Maximum Hangtime 1.03).",
  games = { "nbamht" },
  options = {
    { id = "players", label = "Show for", type = "players", default = 15 },
    { id = "holder", label = "Only the team with the ball", type = "toggle", default = false },
    { id = "count", label = "Show baskets from the spot", type = "toggle", default = true },
  },
}

-- object fields (DISP.EQU) and player process fields (PLYR.EQU, 1.03), bit offsets
local OXVAL, OYPOS, OZPOS, OXANI = 0x80, 0xb0, 0xd0, 0x1e0
local P_HSX, P_HSZ = 0x300, 0x310
local RX, RZ = 15, 22                -- HOTSPOTX_RNG, HOTSPOTZ_RNG
local HOTSPOT_COUNT = 0x01136FF0     -- 1.03: cleared at FF8ADB00 / FF8ADB30 (BB.ASM)
local TEAM = { 0x40a0ff, 0xff5050 }

local gs, objs, procs, wx, wy, ballpnum, hc

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end

function on_load()
  gs, objs, procs = nba.sym("GAMSTATE"), nba.sym("plyrobj_t"), nba.sym("plyrproc_t")
  wx, wy, ballpnum = nba.sym("WORLDTLX"), nba.sym("WORLDTLY"), nba.sym("ballpnum")
  -- the hot spot code is only in 1.03: its shot code adds plyr_hotspotp (move *a13(2E0h),a14;
  -- add a14,a9), and the game start clears hotspot_count with two long moves
  local has = #nba.rom_find({ 0xB5AE, 0x02E0, 0x41C9 }, nil, 1) > 0
  local clr = nba.rom_read16(0xFF8ADB10) == (HOTSPOT_COUNT & 0xffff)
    and nba.rom_read16(0xFF8ADB20) == (HOTSPOT_COUNT >> 16)
  hc = clr and HOTSPOT_COUNT or nil
  if not (has and gs and objs and procs and wx and wy) then
    gs = nil
    nba.log("hot_spots: this revision has no hot spots (Maximum Hangtime 1.03 only: Settings > Game > Version)")
  end
end

-- world to screen, as NDSP1.ASM does for 3D objects (PRJX2Z, GZBASE 894, GND_Y 70)
local camx, camy
local function scr(x, y, z)
  local sx = (x - camx) * (z - 391) * 65 / 32768 + 200
  local zz = math.max(z - 894, 0)
  return math.floor(sx + 0.5), y - camy + zz // 2 - zz // 8 + 70
end

local function ellipse(x, z, color, filled)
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
end

function on_frame()
  if not gs or nba.read16(gs) ~= 3 then return end
  camx = s16(nba.read16(wx + 16)) + 200
  camy = s16(nba.read16(wy + 16))
  local mask = nba.option("players")
  local holder = ballpnum and s16(nba.read16(ballpnum)) or -1
  for k = 0, 3 do
    local o, p = nba.read32(objs + 32 * k), nba.read32(procs + 32 * k)
    local team = k < 2 and 1 or 2
    local show = (mask >> k) & 1 == 1
    if show and nba.option("holder") then
      show = holder >= 0 and (holder < 2 and 1 or 2) == team
    end
    if show and o ~= 0 and p ~= 0 then
      local hx, hz = s16(nba.read16(p + P_HSX)), s16(nba.read16(p + P_HSZ))
      if hx ~= 0 and hz ~= 0 then
        local n = hc and nba.read16(hc + 16 * k) or 0
        local bonus = n ~= 1
        local x = s16(nba.read16(o + OXVAL + 16)) + s16(nba.read16(o + OXANI + 16))
        local z = s16(nba.read16(o + OZPOS))
        local inside = math.abs(x - hx) < RX and math.abs(z - hz) < RZ
        local c = inside and 0xffffff or (bonus and TEAM[team] or (TEAM[team] & 0xffffff) | 0x80000000)
        ellipse(hx, hz, c, bonus)
        local tx, ty = scr(hx, 0, hz)
        local label = "P" .. (k + 1)
        if nba.option("count") and hc then label = label .. " " .. n end
        nba.text(tx - 8, ty - 4, label, c)
      end
    end
  end
end
