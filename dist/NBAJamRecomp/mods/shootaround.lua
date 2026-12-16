-- shootaround.lua - a shootaround: one player, two players of one team, or a 2-on-2, with the
-- game clock and the shot clock stopped (roadmap Phase 6, next to practice.lua). Every game.
--
-- Players: "1 player" keeps only the chosen player on the court, "2 players" only the chosen
-- team, "4 players" all four (a 2-on-2 with no clocks). The others sit out: they stand in a
-- row behind the far sideline. Each frame their object (plyrobj_t; OXPOS/OZPOS at +0x90/+0xd0)
-- is put at Z = CZMIN - PARK_BACK (CZMIN = 1000, the far edge of the court on every game:
-- PLYR.EQU / WORLD.EQU) and X around WRLDMID (0x2000, mid-court), velocities cleared.
-- They are left alone until someone first has the ball in each quarter (the tip-off needs
-- a player of each team) and during an inbound (inbound >= 0, the team inbounding): the
-- game's inbound process walks the players into place and waits for them, with timeouts
-- (PLYR.ASM, the TOB code), so held players would stall it.
-- The ball: after a basket the game has the other team inbound it. When the inbound pass
-- starts (inbound back to -1) to a player who sits out, or a player who sits out holds the
-- ball, the pass is cancelled (ballprcv_p and the receiver's plyr_rcvpass cleared) and
-- ballpnum is set to the shooter: the game's own code (PLYR.ASM, "Set flag if we have ball")
-- then gives him the ball, a pickup on the floor or a catch in the air.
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

local OXVEL, OZVEL, OXPOS, OZPOS = 0x20, 0x60, 0x90, 0xd0
local PNUM, RCVPASS = 0x100, 0x230   -- plyr_num, plyr_rcvpass in the player process
local WRLDMID, CZMIN = 0x2000, 1000
local PARK_BACK, SPACING = 70, 60

local gs, pst, objs, procs, pnum, rcv, inb, gt, q, st, sp, guard
local active = {}            -- [0..3] true: on the court
local all = false            -- 4 players: nobody sits out
local cpu = 0                -- PSTATUS bits the computer takes over
local saved                  -- PSTATUS when play began, put back between quarters
local held, heldq, tipped, tipq

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end

function on_load()
  gs, pst = nba.sym("GAMSTATE"), nba.sym("PSTATUS")
  objs, procs = nba.sym("plyrobj_t"), nba.sym("plyrproc_t")
  pnum, rcv, inb = nba.sym("ballpnum"), nba.sym("ballprcv_p"), nba.sym("inbound")
  gt, q, st, sp = nba.sym("game_time"), nba.sym("gmqrtr"), nba.sym("shotimer"), nba.sym("sc_proc")
  guard = nba.include("lib/records.lua").guard()
  if nba.netplay then gs = nil; nba.log("shootaround: not in an online game"); return end
  if not (gs and pst and objs and procs and pnum) then gs = nil; nba.log("shootaround: not available on this game"); return end
  local mode = math.tointeger(nba.option("mode"))
  all = mode == 4
  for k = 0, 3 do
    if all then active[k] = true
    elseif mode == 2 then active[k] = k // 2 == math.tointeger(nba.option("team"))
    else active[k] = k == math.tointeger(nba.option("shooter")) end
  end
  cpu = math.tointeger(nba.option("cpu")) & 0xF
  local on = {}
  for k = 0, 3 do if active[k] then on[#on + 1] = "P" .. (k + 1) end end
  nba.log("shootaround: " .. table.concat(on, " ") .. " on the court")
end

local function obj(k) local o = nba.read32(objs + 32 * k); return o ~= 0 and o or nil end

-- who gets the ball: the first player on the court
local function shooter()
  for k = 0, 3 do if active[k] then return k end end
end

local function clocks()
  local qq = nba.read16(q)
  if heldq ~= qq then held, heldq = nba.read32(gt), qq end
  if nba.read32(gt) ~= held then nba.write32(gt, held) end
  if st and sp and nba.read32(sp) ~= 0 then nba.write16(st, 0); nba.write16(st + 16, 1) end
end

local function give_ball(why)
  local sh = shooter()
  local r = rcv and nba.read32(rcv) or 0
  if r ~= 0 then nba.write16(r + RCVPASS, 0); nba.write32(rcv, 0) end
  nba.write16(pnum, sh)
  nba.log("shootaround: ball to P" .. (sh + 1) .. " (" .. why .. ")")
end

function on_frame()
  if guard then guard.update() end
  if not gs then return end
  local g = nba.read16(gs)
  if g == 0 or g == 1 then heldq, tipped, tipq, saved = nil, false, nil, nil; return end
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
  if all then return end

  -- the tip-off: nothing is held until someone has had the ball this quarter
  local qq = q and nba.read16(q) or 0
  if tipq ~= qq then tipq, tipped = qq, false end
  local h = s16(nba.read16(pnum))
  if not tipped then
    if h < 0 then return end
    tipped = true
  end
  -- an inbound: the game moves everybody and waits for them
  if inb and s16(nba.read16(inb)) >= 0 then return end

  -- the ball never stays with a player who sits out, nor goes to one in a pass
  if h >= 0 and h <= 3 and not active[h] then
    give_ball("P" .. (h + 1) .. " sits out")
  elseif h < 0 and rcv then
    local r = nba.read32(rcv)
    if r ~= 0 then
      local k = nba.read16(r + PNUM)
      if k <= 3 and not active[k] then give_ball("pass to P" .. (k + 1)) end
    end
  end

  -- the players who sit out stand behind the far sideline
  local n = 0
  for k = 0, 3 do
    local o = obj(k)
    if o and not active[k] then
      n = n + 1
      nba.write16(o + OXPOS, (WRLDMID + (n - 2) * SPACING) & 0xFFFF)
      nba.write16(o + OZPOS, (CZMIN - PARK_BACK) & 0xFFFF)
      nba.write32(o + OXVEL, 0); nba.write32(o + OZVEL, 0)
    end
  end
end
