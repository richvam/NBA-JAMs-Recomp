-- shootaround.lua - a shootaround: one player, two players of one team, or a 2-on-2, with the
-- game clock and the shot clock stopped (roadmap Phase 6, next to practice.lua). Every game.
--
-- Players: "1 player" keeps only the chosen player on the court, "2 players" only the chosen
-- team, "4 players" all four (a 2-on-2 with no clocks). The others sit out: on every frame of
-- play their object (plyrobj_t, OXPOS/OZPOS at +0x90/+0xd0, the layout every game shares) is
-- put on the far sideline and its velocities cleared, so they stand there and never reach the
-- ball; they line up around the shooter's X at the first frame of play. The far sideline is the smallest Z any player has had in play, less MARGIN.
-- The ball: when a player who sits out has it (ballpnum; after a basket the game gives it to
-- the other team), it is dropped in front of the basket area where the shooter is: ballpnum
-- -1, the ball left with no velocity at the shooter's X near the far side, so it is a loose
-- ball and the shooter has to chase it, as after a rebound. On NBA JAM, T.E. and SE the
-- holder's own "has the ball" flag (+0x260 in his process) is cleared too, as alley_oop.lua
-- does; Hangtime and Maximum Hangtime keep it elsewhere, so there only ballpnum is cleared.
-- Control: "Computer plays" ticks the players the game's own computer runs; a ticked player's
-- PSTATUS bit is cleared during play, as cpu_vs_cpu.lua does, and put back between quarters.
-- An unticked player is a person only if one joined in that slot.
-- Clocks: the same holds as practice.lua (game_time kept from the first frame of each
-- quarter, shotimer held at 1,0); with both scripts on they write the same values.
-- A shootaround is not a real game: "Protect records" keeps it out of the saved records.
-- Not in an online game.
mod = {
  name = "Shootaround",
  description = "Shootaround with 1 player, 2 players of one team, or all 4; no game or shot clock.",
  games = { "nbajamte", "nbajamse", "nbajam", "nbahangt", "nbamht" },
  options = {
    { id = "mode", label = "Players", values = { 1, 2, 4 }, labels = { "1 player", "2 players (one team)", "4 players (2-on-2)" }, default = 1 },
    { id = "shooter", label = "1 player: who", values = { 0, 1, 2, 3 }, labels = { "Player 1", "Player 2", "Player 3", "Player 4" }, default = 0 },
    { id = "team", label = "2 players: team", values = { 0, 1 }, labels = { "Team 1 (P1, P2)", "Team 2 (P3, P4)" }, default = 0 },
    { id = "cpu", label = "Computer plays", type = "players", default = 0 },
    nba.include("lib/records.lua").OPTION,
  },
}

local OXVEL, OYVEL, OZVEL, OXPOS, OZPOS = 0x20, 0x40, 0x60, 0x90, 0xd0
local OWN = 0x260            -- "has the ball" in the player process (NBA JAM, T.E., SE)
local MARGIN, SPACING = 40, 48

local gs, pst, objs, procs, pnum, ballp, gt, q, st, sp, guard
local active = {}            -- [0..3] true: on the court
local cpu = 0                -- PSTATUS bits the computer takes over
local saved                  -- PSTATUS when play began, put back between quarters
local zmin, parkx, held, heldq
local tunit = nba.game == "nbajam" or nba.game == "nbajamte" or nba.game == "nbajamse"

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end

function on_load()
  gs, pst = nba.sym("GAMSTATE"), nba.sym("PSTATUS")
  objs, procs = nba.sym("plyrobj_t"), nba.sym("plyrproc_t")
  pnum, ballp = nba.sym("ballpnum"), nba.sym("ballobj_p")
  gt, q, st, sp = nba.sym("game_time"), nba.sym("gmqrtr"), nba.sym("shotimer"), nba.sym("sc_proc")
  guard = nba.include("lib/records.lua").guard()
  if nba.netplay then gs = nil; nba.log("shootaround: not in an online game"); return end
  if not (gs and pst and objs and pnum) then gs = nil; nba.log("shootaround: not available on this game"); return end
  local mode = math.tointeger(nba.option("mode"))
  for k = 0, 3 do
    if mode == 4 then active[k] = true
    elseif mode == 2 then active[k] = k // 2 == math.tointeger(nba.option("team"))
    else active[k] = k == math.tointeger(nba.option("shooter")) end
  end
  cpu = math.tointeger(nba.option("cpu")) & 0xF
  local on = {}
  for k = 0, 3 do if active[k] then on[#on + 1] = "P" .. (k + 1) end end
  nba.log("shootaround: " .. table.concat(on, " ") .. " on the court")
end

local function obj(k) local o = nba.read32(objs + 32 * k); return o ~= 0 and o or nil end

-- the first player on the court, for the ball's drop
local function shooter()
  for k = 0, 3 do if active[k] then return k end end
end

local function clocks()
  local qq = nba.read16(q)
  if heldq ~= qq then held, heldq = nba.read32(gt), qq end
  if nba.read32(gt) ~= held then nba.write32(gt, held) end
  if st and sp and nba.read32(sp) ~= 0 then nba.write16(st, 0); nba.write16(st + 16, 1) end
end

function on_frame()
  if guard then guard.update() end
  if not gs then return end
  local g = nba.read16(gs)
  if g == 0 or g == 1 then heldq, zmin, parkx, saved = nil, nil, nil, nil; return end
  if g ~= 3 then
    -- between quarters: a person is in the game, so it goes on
    if saved and g ~= 8 and nba.read16(pst) ~= saved then nba.write16(pst, saved) end
    return
  end
  guard.mark()
  if gt and q then clocks() end

  -- control: the ticked players are the computer's
  if cpu ~= 0 then
    local p = nba.read16(pst)
    if p & cpu ~= 0 then saved = saved or p; nba.write16(pst, p & ~cpu & 0xFFFF) end
  end

  -- the far sideline: the smallest Z seen in play
  for k = 0, 3 do
    local o = obj(k)
    if o and active[k] then
      local z = s16(nba.read16(o + OZPOS))
      if not zmin or z < zmin then zmin = z end
    end
  end
  if not zmin then return end
  local park = zmin - MARGIN

  -- the players who sit out stand on the far sideline
  local sh = shooter()
  local so = sh and obj(sh)
  local cx = so and s16(nba.read16(so + OXPOS)) or 0
  parkx = parkx or cx         -- where they line up, fixed for the game
  local n = 0
  for k = 0, 3 do
    local o = obj(k)
    if o and not active[k] then
      n = n + 1
      nba.write16(o + OXPOS, (parkx + (n - 2) * SPACING) & 0xFFFF)
      nba.write16(o + OZPOS, park & 0xFFFF)
      nba.write32(o + OXVEL, 0); nba.write32(o + OZVEL, 0)
    end
  end

  -- the ball never stays with a player who sits out: it is dropped, loose, for the shooter
  local h = s16(nba.read16(pnum))
  if h >= 0 and h <= 3 and not active[h] and so then
    if tunit and procs then
      local pr = nba.read32(procs + 32 * h)
      if pr ~= 0 then nba.write16(pr + OWN, 0) end
    end
    nba.write16(pnum, 0xFFFF)
    local b = ballp and nba.read32(ballp)
    if b and b ~= 0 then
      nba.write16(b + OXPOS, cx & 0xFFFF)
      nba.write16(b + OZPOS, (s16(nba.read16(so + OZPOS)) - MARGIN) & 0xFFFF)
      nba.write32(b + OXVEL, 0); nba.write32(b + OYVEL, 0); nba.write32(b + OZVEL, 0)
    end
    nba.log("shootaround: ball dropped for P" .. (sh + 1))
  end
end
