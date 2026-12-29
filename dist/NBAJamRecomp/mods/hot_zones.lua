-- hot_zones.lua - gives Maximum Hangtime 1.3 the hot spots of Maximum Hangtime 1.03.
--
-- 1.3 has no hot spots; 1.03 has them, hidden (hot_spots.lua shows those). This script follows
-- 1.03's rules (the repository's SRC/, PLYR.ASM and PLYR2.ASM):
--   The spot    each player has one of 21 (hotspot_xz_t), mirrored for team 2: the one his 1.03
--               record names (lib/hot_zones_mht13.lua). A created player's comes from his PIN and
--               his wins, as in 1.03 (PLYRAT2.ASM).
--   A shot      counts as from the spot when he leaves the floor with the ball, his X within 15
--               and his Z within 22 of it.
--   The bonus   +800 (of 1000) to that shot's percentage when he has made none from the spot yet
--               in this game, or two and more; after exactly one there is no bonus (1.03 does so).
--   A basket    from the spot adds 1 to his count. The counts start at 0 in each game.
-- The bonus is added by the game's own shot code: a few new words in the program ROM, in memory
-- only, made by tools/romhack/build_hot_zones.py. 1.03's sounds and disc under the player are
-- not in 1.3's ROMs, so the spot on the floor is drawn over the picture instead: bright and
-- filled when his next shot from it gets the bonus, dim when it does not, white while he
-- stands in it. Both players of an online game need the script on.
mod = {
  name = "Hot zones",
  description = "Maximum Hangtime 1.3: each player has a hot spot on the court that makes his shots go in, as in 1.03.",
  games = { "nbamht" },
  options = {
    { id = "show", label = "Show on the court", type = "toggle", default = true },
    { id = "players", label = "Show for", type = "players", default = 15 },
    { id = "holder", label = "Only the team with the ball", type = "toggle", default = false },
    { id = "count", label = "Show baskets from the spot", type = "toggle", default = true },
    nba.include("lib/records.lua").OPTION,
  },
}

-- hotspot_xz_t: X from mid-court (WRLDMID), Z from the middle of the court (CZMID: CZMIN + 54*8/3)
local SPOTS = {
  { 0x17c, -0x82 }, { 0x148, -0x82 }, { 0x0d8, -0x80 }, { 0x110, -0x7c }, { 0x084, -0x7a }, { 0x0ac, -0x60 }, { 0x088, -0x40 },
  { 0x0d4, -0x40 }, { 0x07c, -0x14 }, { 0x0a4, 0x00 }, { 0x082, 0x26 }, { 0x0d4, 0x48 }, { 0x098, 0x56 }, { 0x0b6, 0x7c },
  { 0x090, 0x90 }, { 0x0dc, 0x98 }, { 0x11c, 0xae }, { 0x0b0, 0xb8 }, { 0x148, 0xba }, { 0x0f6, 0xca }, { 0x17c, 0xbe },
}
local WRLDMID, CZMID = 0x2000, 1144
-- object fields (DISP.EQU) and player process fields (PLYR.EQU, 1.3), bit offsets
local OXPOS, OZPOS, OXANI = 0x90, 0xd0, 0x1e0
local ATTRIB, OWNBALL, JMPCNT = 0x150, 0x260, 0x400
local PR_WON, PR_PIN = 0x10, 0xa0            -- a created player's record (GAME.EQU)
local TEAM = { 0x40a0ff, 0xff5050 }

local court, data, guard
local gs, objs, procs, scores, shooter, wx, wy, ballpnum
local made = { [0] = 0, 0, 0, 0 }            -- baskets from the spot (1.03: hotspot_count)
local from = {}                              -- his last jump with the ball was from the spot (plyr_hotspotf)
local bonus = 0                              -- bit 0-3: that shot gets the bonus (plyr_hotspotp)
local air = {}                               -- he was in the air the frame before
local last = {}                              -- the score of each team
local told = {}                              -- his spot is in the log

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end

local function patch()
  for _, r in ipairs(data.runs) do
    for i, w in ipairs(r.old) do if nba.rom_read16(r.addr + (i - 1) * 16) ~= w then return false end end
  end
  for _, r in ipairs(data.runs) do
    for i, w in ipairs(r.new) do nba.rom_write16(r.addr + (i - 1) * 16, w) end
  end
  return true
end

function on_load()
  gs, objs, procs = nba.sym("GAMSTATE"), nba.sym("plyrobj_t"), nba.sym("plyrproc_t")
  scores, shooter, ballpnum = nba.sym("scores"), nba.sym("ballpnumshot"), nba.sym("ballpnum")
  wx, wy = nba.sym("WORLDTLX"), nba.sym("WORLDTLY")
  local cr, pd = {}, {}
  for k = 0, 3 do cr[k] = nba.sym("created_plyr" .. (k + 1) .. "_attrib_tables"); pd[k] = nba.sym("player" .. (k + 1) .. "_data") end
  guard = nba.include("lib/records.lua").guard()
  court = nba.include("lib/court_spot.lua")
  data = nba.include("lib/hot_zones_mht13.lua")
  data.created, data.player = cr, pd
  if not (gs and objs and procs and scores and shooter and wx and wy and ballpnum) or not patch() then
    gs = nil
    nba.log("hot_zones: for Maximum Hangtime 1.3 only (1.03 has its own hot spots: Settings > Game > Version)")
    return
  end
  nba.log("hot_zones: hot spots added")
end

-- the number of a player's spot (0-20), or nil
local function spot_of(attrib)
  for _, t in ipairs(data.tables) do
    local i = attrib - t.addr
    if i >= 0 and i % data.record_size == 0 and i // data.record_size < #t.spots then return t.spots[i // data.record_size + 1] end
  end
  for k = 0, 3 do
    local d = data.player[k]
    if attrib == data.created[k] and d then
      local n = nba.read16(d + PR_WON)
      for p = 0, 3 do n = n + nba.read16(d + PR_PIN + 16 * p) end
      return ((n & 0xFFFF) ~ 10) % 21
    end
  end
end

function on_frame()
  if not gs then return end
  guard.update()
  local a, b = nba.read16(scores), nba.read16(scores + 16)
  if nba.read16(gs) ~= 3 then
    if a == 0 and b == 0 then for k = 0, 3 do made[k] = 0 end; told = {} end      -- a new game
    if bonus ~= 0 then bonus = 0; nba.write16(data.flags, 0) end
    from, air, last = {}, {}, { a, b }
    return
  end
  guard.mark()

  -- a basket: the last shooter's, when his team's score went up
  local who = s16(nba.read16(shooter))
  if who >= 0 and who <= 3 and last[1] then
    local team = who // 2 + 1
    if (team == 1 and a or b) > last[team] and from[who] then
      made[who] = made[who] + 1; from[who] = false
      nba.log(string.format("hot_zones: P%d scored from his spot (%d)", who + 1, made[who]))
    end
  end
  last = { a, b }

  local show, mask = nba.option("show"), nba.option("players")
  local holder = s16(nba.read16(ballpnum))
  if show then court.camera(wx, wy) end
  for k = 0, 3 do
    local o, p = nba.read32(objs + 32 * k), nba.read32(procs + 32 * k)
    local n = o ~= 0 and p ~= 0 and spot_of(nba.read32(p + ATTRIB))
    if n then
      local side = k < 2 and 1 or -1
      local hx, hz = WRLDMID + side * SPOTS[n + 1][1], CZMID + SPOTS[n + 1][2]
      if not told[k] then told[k] = true; nba.log(string.format("hot_zones: P%d has spot %d at %d, %d", k + 1, n, hx, hz)) end
      local x = s16(nba.read16(o + OXPOS)) + s16(nba.read16(o + OXANI + 16))
      local z = s16(nba.read16(o + OZPOS))
      local inside = math.abs(x - hx) < court.RX and math.abs(z - hz) < court.RZ
      -- he leaves the floor with the ball
      local up = nba.read16(p + JMPCNT) ~= 0
      if up and not air[k] then
        from[k] = inside and s16(nba.read16(p + OWNBALL)) > 0
        local hot = from[k] and made[k] ~= 1
        bonus = hot and bonus | (1 << k) or bonus & ~(1 << k)
        if from[k] then nba.log(string.format("hot_zones: P%d shoots from his spot%s", k + 1, hot and ", hot" or "")) end
      end
      air[k] = up
      if show and (mask >> k) & 1 == 1 and (not nba.option("holder") or holder >= 0 and holder // 2 == k // 2) then
        local team = k // 2 + 1
        local hot = made[k] ~= 1
        local c = inside and 0xffffff or (hot and TEAM[team] or TEAM[team] | 0x80000000)
        court.spot(hx, hz, c, hot, "P" .. (k + 1) .. (nba.option("count") and " " .. made[k] or ""))
      end
    end
  end
  if nba.read16(data.flags) ~= bonus then nba.write16(data.flags, bonus) end
end
