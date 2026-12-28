-- practice.lua - a practice game with 1, 2 or 4 players and no clocks (roadmap Phase 6).
-- Every game. It holds what used to be two scripts, Practice and Shootaround.
--
-- Players: "1 player" keeps only the chosen player on the court, "2 players" only the chosen
-- team, "4 players" all four (a 2-on-2). "Whoever joined" (the default) is the first slot with
-- a person in it, or that player's team. The others sit out: they are not drawn (see "Hidden"
-- below) and stand still out of the way. Each frame their object (plyrobj_t; OXPOS/OZPOS at
-- +0x90/+0xd0) is put at Z = CZMIN - PARK_BACK (CZMIN = 1000, the far edge of the court on
-- every game: PLYR.EQU / WORLD.EQU) and X just past the end line at the basket the shooter
-- plays to (P1 and P2: right, P3 and P4: left, on every game), velocities cleared. (They could once be shown there; the game kept running them on the spot.)
-- They are left alone until someone first has the ball in each quarter (the tip-off needs
-- a player of each team) and while the game clock is stopped for an inbound (clock_active
-- != 0: set by score_add, cleared at the end of the inbound, plyr_tobend; also inbound >= 0).
-- The game's inbound process walks the players into place and waits for them, and after the
-- pass walks the inbounder back in before it gives the players their control back
-- (plyr_setac), so a held player would leave everybody without control.
-- clock_active stays set for most of a second after the players have their control back. That
-- is not the inbound any more: a player who sits out would have the ball in that time, with
-- the camera on him, and could shoot it at the other basket.
-- The ball: after a basket the game has the other team inbound it, cut short (see
-- quick_inbound below), and the score plate is sent away (no_plate). Once the inbound is over,
-- when a player who sits out holds the ball or a pass goes to one, the pass is cancelled
-- (ballprcv_p and the receiver's plyr_rcvpass cleared) and ballpnum is set to the shooter: the
-- game's own code (PLYR.ASM, "Set flag if we have ball") then gives him the ball, a pickup on
-- the floor or a catch in the air.
-- The inbound counts as over only when no player is under the game's control any more
-- (plyr_autoctrl, +0x3c0 on every game, Hangtime too, measured; cleared by plyr_tobend);
-- after 20 seconds it is taken as stuck and the flags are cleared. Each step is logged.
-- Control: "Computer plays" ticks the players the game's own computer runs; a ticked player's
-- PSTATUS bit is cleared during play, as cpu_vs_cpu.lua does, and put back between quarters.
-- An unticked player is a person only if one joined in that slot.
-- Clocks: unless "Game clock runs" is on, game_time (tenths, seconds, tens of seconds, minutes,
-- a byte each) is kept from the first frame of each quarter, so the quarter never ends. Unless
-- "Shot clock on" is on, the shot clock is never started: shot_clock (SCORE.ASM; it makes the
-- clock24 process that shows the last 10 seconds) begins with RETS in the program ROM in
-- memory, as the games' own HEADCK builds do, and shotimer is held at 2,4 so the computer
-- players see time left.
-- On fire: off by default. The games light a player from the count of his baskets in a row
-- (ballnumscored; Hangtime also a team from balltmshotcnt, two words on). With fire off the
-- counts are held at 0 each frame, so nobody gets there, and whoever is on fire is put out
-- (plyrnumonfire = -1 on T.E. and SE, plyr_onfire = 0 on Hangtime; the 1993 symbol table does
-- not name it, and with the count at 0 it is never set). On: the game's own rules.
-- Announcer: off by default. As sound_options.lua does, every sound on channel 1 with a
-- speech code (80xx, the player names the 1993 game calls after a basket, and 81xx; not the
-- whistle) plays 81FE, the games' own silence (SPEECH.ASM ";silence"; 817F, used before, is
-- "To Maxwell" on T.E.). T.E., SE and NBA JAM 1993 (measured: names 80B7 and up, tip call
-- 818D). Hangtime: its speech channel is kept busy, see hush() below.
-- A practice game is not a real game: "Protect records" keeps it out of the saved records.
-- In an online game all four players are on the court and nobody is made a computer player.
mod = {
  name = "Practice",
  description = "Practice or shoot around with 1, 2 or all 4 players: no game clock, no shot clock, fire on or off.",
  games = { "nbajamte", "nbajamse", "nbajam", "nbahangt", "nbamht" },
  options = {
    { id = "mode", label = "Players", values = { 1, 2, 4 }, labels = { "1 player", "2 players (one team)", "4 players (2-on-2)" }, default = 1 },
    { id = "shooter", label = "1 player: who", values = { -1, 0, 1, 2, 3 }, labels = { "Whoever joined", "Player 1", "Player 2", "Player 3", "Player 4" }, default = -1 },
    { id = "team", label = "2 players: team", values = { -1, 0, 1 }, labels = { "Whoever joined", "Team 1 (P1, P2)", "Team 2 (P3, P4)" }, default = -1 },
    { id = "cpu", label = "Computer plays", type = "players", default = 0 },
    { id = "fire", label = "Players can catch fire", type = "toggle", default = false },
    { id = "clock", label = "Game clock runs", type = "toggle", default = false },
    { id = "shot_clock", label = "Shot clock on", type = "toggle", default = false },
    { id = "announcer", label = "Announcer", type = "toggle", default = false },
    nba.include("lib/records.lua").OPTION,
  },
}

local OXVEL, OZVEL, OXPOS, OZPOS = 0x20, 0x60, 0x90, 0xd0
local PNUM, RCVPASS = 0x100, 0x230   -- plyr_num, plyr_rcvpass in the player process
-- plyr_autoctrl: !0 = the game moves the player (set by the inbound, plyr_setac)
local AUTO = 0x3c0
local WRLDMID, CZMIN = 0x2000, 1000
local PARK_BACK, PARK_X, SPACING = 70, 420, 60   -- the baskets are about 360 from mid-court
-- "Hidden": they stand there, but are not drawn: OFLAGS (+0xe0) bits 0-1 (M_WRZERO,
-- M_WRNONZ: write the zero / non-zero pixels) are cleared each frame on the body, the head
-- (plyr_headobj_p, +0x4b0) and the shadow (plyr_shadobj_p, +0x4d0); measured on all five
-- games. The game moves players back inside the court, so off-court is not out of the picture.
local OFLAGS, OCTRL, HEAD, SHAD = 0xe0, 0xf0, 0x4b0, 0x4d0
local function unseen(o)
  if o == 0 then return end
  for _, a in ipairs({ o + OFLAGS, o + OCTRL }) do
    local f = nba.read16(a); if f & 3 ~= 0 then nba.write16(a, f & 0xFFFC) end
  end
end

local gs, pst, objs, procs, pnum, rcv, inb, ca, gt, q, st, guard
local freeze, noshot          -- the game clock stands still; there is no shot clock
local nofire, cnt, tmcnt, onfire, unlit   -- fire off: what to hold at 0, who is on fire, its value for nobody
local active = {}            -- [0..3] true: on the court
local all = false            -- 4 players: nobody sits out
local cpu = 0                -- PSTATUS bits the computer takes over
local saved                  -- PSTATUS when play began, put back between quarters
local held, heldq, tipped, tipq, waiting, stuck = nil, nil, nil, nil, false, 0
local moved, ended = false, false   -- this inbound: the game has moved the players; it is over
local mode, chosen            -- chosen: who is on the court has been settled for this game
local STUCK_MAX = 20 * 60     -- an inbound longer than this: control is given back
-- plyr_dribmode (+0x210 on every game): - = can't dribble, 0 = can, + = dribbling. A ball
-- handed over through ballpnum arrives as a caught ball with dribmode -1: the player could
-- not run, only stand, shoot (a short tap is a head fake) or pass to a teammate who sits out.
local DRIB = 0x210
local fresh = 0               -- frames left in which the handed-over ball may still be dribbled

local tvp, act, find_tob_end, quick_inbound, stickers   -- set below; on_load uses them
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end

function on_load()
  gs, pst = nba.sym("GAMSTATE"), nba.sym("PSTATUS")
  objs, procs = nba.sym("plyrobj_t"), nba.sym("plyrproc_t")
  pnum, rcv, inb = nba.sym("ballpnum"), nba.sym("ballprcv_p"), nba.sym("inbound")
  ca = nba.sym("clock_active")
  tvp = nba.sym("tvpanelon")
  -- ACTIVE (the head of the list of running processes; measured 0x01008000 on NBA JAM 1993,
  -- as on SE): the 1993 symbol table does not name it
  act = nba.sym("ACTIVE") or (nba.game == "nbajam" and 0x01008000)
  find_tob_end()
  gt, q, st = nba.sym("game_time"), nba.sym("gmqrtr"), nba.sym("shotimer")
  guard = nba.include("lib/records.lua").guard()
  if not (gs and pst and objs and procs and pnum) then gs = nil; nba.log("practice: not available on this game"); return end
  mode = nba.netplay and 4 or math.tointeger(nba.option("mode"))
  all = mode == 4
  cpu = nba.netplay and 0 or math.tointeger(nba.option("cpu")) & 0xF
  freeze, noshot, nofire = not nba.option("clock"), not nba.option("shot_clock"), not nba.option("fire")
  if freeze then nba.log("practice: game clock frozen") end
  local sc = nba.sym("shot_clock")
  if noshot and sc then nba.rom_write16(sc, 0x0960); nba.log("practice: no shot clock") end
  if nofire then
    cnt = nba.sym("ballnumscored")
    if nba.game == "nbahangt" or nba.game == "nbamht" then
      tmcnt = nba.sym("balltmshotcnt") or (cnt and cnt + 32)
      onfire, unlit = nba.sym("plyr_onfire"), 0
    else onfire, unlit = nba.sym("plyrnumonfire"), 0xFFFF end
    if not cnt then nofire = false end
    nba.log(nofire and "practice: nobody catches fire" or "practice: fire cannot be turned off on this game")
  end
  if not nba.option("announcer") then quiet() end
end

-- Hangtime: every speech call (SPEECH.ASM, priority:channel xx0D) goes to sound channel 6
-- (channel bits 5), names too, which are built in RAM. snd_play1 and script_play1 (SOUNDS.ASM)
-- drop a sound when its channel is busy with a higher priority, or an equal one marked not
-- interruptible (bit 3). Channel 6 is kept busy that way each frame: priority FF, bit 3, a
-- long duration. Its RAM (chan6pri, chan6dur just after) is chan1pri + 5 * 48 bits.
local spch                    -- chan6pri on Hangtime when the announcer is off
local function hush() if spch then nba.write16(spch, 0xFF0D); nba.write16(spch + 16, 799) end end

-- the announcer off: sound_options.lua's way on the T-unit games
function quiet()
  if nba.game == "nbahangt" or nba.game == "nbamht" then
    local c1 = nba.sym("chan1pri")
    spch = nba.sym("chan6pri") or (c1 and c1 + 5 * 48)
    nba.log(spch and "practice: announcer off (speech channel kept busy)" or "practice: the announcer cannot be turned off on this game")
    hush(); return
  end
  -- each speech code is searched for natively (nba.rom_find), then its table checked:
  -- priority word 2 words before (Fxxx, channel 1), time word just before (< 0x400)
  local SILENT, WHISTLE, n = 0x81FE, 0x8148, 0
  for c = 0x8000, 0x81FF do
    if c ~= WHISTLE and c ~= SILENT then
      for _, a in ipairs(nba.rom_find({ c }) or {}) do
        local p = nba.rom_read16(a - 32)
        if p >> 12 == 0xF and (p >> 8) & 7 == 1 and nba.rom_read16(a - 16) < 0x400 then
          nba.rom_write16(a, SILENT); n = n + 1
        end
      end
    end
  end
  nba.log(string.format("practice: announcer off, %d sounds", n))
end

-- who is on the court, settled at the first frame of play: "Whoever joined" is the first
-- player slot with a person in it (PSTATUS; on Hangtime a lone player is often P2)
local function choose()
  local ps = nba.read16(pst)
  local first = 0
  for k = 0, 3 do if ps & (1 << k) ~= 0 then first = k; break end end
  for k = 0, 3 do
    if all then active[k] = true
    elseif mode == 2 then
      local t = math.tointeger(nba.option("team")); if t < 0 then t = first // 2 end
      active[k] = k // 2 == t
    else
      local w = math.tointeger(nba.option("shooter")); if w < 0 then w = first end
      active[k] = k == w
    end
  end
  local on = {}
  for k = 0, 3 do if active[k] then on[#on + 1] = "P" .. (k + 1) end end
  nba.log("practice: " .. table.concat(on, " ") .. " on the court")
end

local function obj(k) local o = nba.read32(objs + 32 * k); return o ~= 0 and o or nil end

-- who gets the ball: the first player on the court
local function shooter()
  for k = 0, 3 do if active[k] then return k end end
end

local function clocks()
  if freeze then
    local qq = nba.read16(q)
    if heldq ~= qq then held, heldq = nba.read32(gt), qq end
    if nba.read32(gt) ~= held then nba.write32(gt, held) end
  end
  if noshot and st then nba.write16(st, 4); nba.write16(st + 16, 2) end
end

local function no_fire()
  if nba.read16(cnt) ~= 0 then nba.write16(cnt, 0) end
  if tmcnt and nba.read16(tmcnt) ~= 0 then nba.write16(tmcnt, 0) end
  if onfire and nba.read16(onfire) ~= unlit then nba.write16(onfire, unlit) end
end

local function give_ball(why)
  local sh = shooter()
  local r = rcv and nba.read32(rcv) or 0
  if r ~= 0 then nba.write16(r + RCVPASS, 0); nba.write32(rcv, 0) end
  nba.write16(pnum, sh)
  fresh = 300
  nba.log("practice: ball to P" .. (sh + 1) .. " (" .. why .. ")")
end

-- The score plate after a basket (score_showtvpanel, SCORE.ASM): a process that draws the
-- TV-look plate, sleeps 4 seconds (PRCSLP), then deletes it. tvpanelon holds that process
-- while the plate is up; the inbound after a basket waits for it to be 0. Its sleep time
-- (PTIME, +0x30 in every process) is cut to 1 tick, so the plate goes at once.
local PTIME = 0x30
-- What the game sticks on a player: the number arrow over his head, the arrow at the edge
-- of the screen when he is off it, the "CPU" tag (stick_numbers, plyr_lost, stick_cpu in
-- SCORE.ASM; PROCID ARWPID 146 on T.E. and Hangtime). Each is a process that keeps the
-- player's body object and its own object in A8 and A9 (saved at +0xc0 and +0xa0 while it
-- sleeps; Hangtime's plyr_lost has them the other way round). Every running process
-- (the list from ACTIVE) whose A8 or A9 is the body of a player who is hidden has the other
-- one hidden too, when that is a sticker: M_NOCOLL (0x800) in OFLAGS, not the ball, not a
-- player's own object. The players' processes are left alone.
local PA9, PA8 = 0xa0, 0xc0
local ball
stickers = function(gone, mine)
  if not act then return end
  ball = ball or nba.sym("ballobj_p")
  local b = ball and nba.read32(ball) or 0
  local p, n = nba.read32(act), 0
  while p ~= 0 and n < 300 do
    if not mine[p] then
      local a8, a9 = nba.read32(p + PA8), nba.read32(p + PA9)
      local o = gone[a8] and a9 or gone[a9] and a8 or 0
      if o ~= 0 and o ~= b and not mine[o] and o >> 24 == 0x01 and nba.read16(o + OFLAGS) & 0x800 ~= 0 then unseen(o) end
    end
    p, n = nba.read32(p), n + 1
  end
end

local function no_plate()
  local p = tvp and nba.read32(tvp) or 0
  if p ~= 0 and nba.read16(p + PTIME) > 1 then nba.write16(p + PTIME, 1) end
end

-- A quick inbound after a basket: the game's inbound process (plyr_takeoutball, PROCID
-- TOB_PID 2400, PLYR.ASM) walks the inbounder to the ball and out of bounds, waits for the
-- others, passes, and walks him back in: 2 to 3 seconds. Its end (plyr_tobend, from
-- "calla shot_clock": clock on again, players' control back, DIE) is found in the ROM
-- between plyr_takeoutball and plyr_takeoutball2, and the process is woken there at once
-- (PWAKE +0xe0, PTIME +0x30). inbound is set to -1 (the pass would have) and the ball goes
-- to the player who was to get it (ptob_pball, the first word of the process data, +0x100),
-- or to the shooter when that player sits out.
-- It waits until the process has chosen that player (inbound >= 0, set with ptob_pball)
-- and the players on the court have landed (plyr_jmpcnt +0x400 is 0). On Hangtime also
-- TOB_WAIT frames: there the shooter has the ball at once, and a shoot button still down from
-- the last shot would shoot it.
local TOB_PID, PWAKE, PDATA, JMPCNT = 0x2400, 0xe0, 0x100, 0x400
local TOB_WAIT = (nba.game == "nbahangt" or nba.game == "nbamht") and 45 or 0
local tob_for = 0             -- frames this inbound's process has run
local tob_end, tob_lo, tob_hi
find_tob_end = function()
  local sc, lo, hi = nba.sym("shot_clock"), nba.sym("plyr_takeoutball"), nba.sym("plyr_takeoutball2")
  if not (sc and lo and hi and act) then return end
  for _, a in ipairs(nba.rom_find({ 0x0D5F, sc & 0xFFFF, sc >> 16 }) or {}) do
    if a > lo and a < hi then tob_end, tob_lo, tob_hi = a, lo, hi end
  end
end
quick_inbound = function()
  local p, n = nba.read32(act), 0
  while p ~= 0 and n < 200 do
    if nba.read16(p + 0x20) == TOB_PID then
      -- only before its end (Hangtime's end sleeps too), and once everyone on the court
      -- has landed: a dunker given the ball in the air would only stand there
      local w = nba.read32(p + PWAKE)
      local up = false
      for k = 0, 3 do
        local q = nba.read32(procs + 32 * k)
        if active[k] and q ~= 0 and nba.read16(q + JMPCNT) ~= 0 then up = true end
      end
      tob_for = tob_for + 1
      if w > tob_lo and w < tob_end and tob_for > TOB_WAIT and not up and s16(nba.read16(inb)) >= 0 then
        nba.write32(p + PWAKE, tob_end); nba.write16(p + PTIME, 1)
        nba.write16(inb, 0xFFFF)
        local k = nba.read16(p + PDATA)
        nba.log("practice: quick inbound")
        if k <= 3 and active[k] then nba.write16(pnum, k) else give_ball("inbound") end
      end
      return
    end
    p, n = nba.read32(p), n + 1
  end
  tob_for = 0
end

function on_frame()
  if guard then guard.update() end
  if not gs then return end
  hush()
  local g = nba.read16(gs)
  if g == 0 or g == 1 then heldq, tipped, tipq, saved, chosen = nil, false, nil, nil, false; return end
  if g ~= 3 then
    -- between quarters: a person is in the game, so it goes on
    if saved and g ~= 8 and nba.read16(pst) ~= saved then nba.write16(pst, saved) end
    return
  end
  guard.mark()
  no_plate()
  if tob_end then quick_inbound() end
  if gt and q then clocks() end
  if nofire then no_fire() end
  if not chosen then chosen = true; choose() end   -- before the computer takes any slot

  -- control: the ticked players are the computer's
  if cpu ~= 0 then
    local p = nba.read16(pst)
    if p & cpu ~= 0 then saved = saved or p; nba.write16(pst, p & ~cpu & 0xFFFF) end
  end
  if all then return end
  -- hidden: from the first frame of play, the tip-off and inbounds too (only the picture)
  local gone, mine = {}, {}
  for k = 0, 3 do
    local o, p = obj(k), nba.read32(procs + 32 * k)
    if o then mine[o] = true end
    if p ~= 0 then mine[p] = true; mine[nba.read32(p + HEAD)] = true; mine[nba.read32(p + SHAD)] = true end
    if o and not active[k] then
      gone[o] = true
      unseen(o)
      if p ~= 0 then unseen(nba.read32(p + HEAD)); unseen(nba.read32(p + SHAD)) end
    end
  end
  if next(gone) then stickers(gone, mine) end

  -- the tip-off: nothing is held until someone has had the ball this quarter
  local qq = q and nba.read16(q) or 0
  if tipq ~= qq then tipq, tipped = qq, false end
  local h = s16(nba.read16(pnum))
  if not tipped then
    if h < 0 then return end
    tipped = true
  end
  -- an inbound, to its very end: the game moves everybody and waits for them, and only its
  -- last step (plyr_tobend) gives the players control back (plyr_autoctrl to 0)
  local auto = false
  for k = 0, 3 do
    local p = nba.read32(procs + 32 * k)
    if p ~= 0 and nba.read16(p + AUTO) ~= 0 then auto = true end
  end
  local busy = auto or (inb and s16(nba.read16(inb)) >= 0)
  if busy then moved, ended = moved or auto, false
  elseif ca and nba.read16(ca) ~= 0 then
    if moved then moved, ended = false, true end
    busy = not ended
  else moved, ended = false, false end
  if busy then
    if not waiting then waiting, stuck = true, 0; nba.log("practice: inbound") end
    stuck = stuck + 1
    if stuck < STUCK_MAX then return end
    -- far too long: the inbound is stuck, give everybody control back
    for k = 0, 3 do
      local p = nba.read32(procs + 32 * k)
      if p ~= 0 then nba.write16(p + AUTO, 0) end
    end
    nba.log("practice: inbound stuck, control given back")
  end
  if waiting then waiting = false; nba.log("practice: inbound over") end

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

  -- the handed-over ball can be dribbled, as after a rebound: until the shooter first
  -- dribbles (or loses the ball, or 5 seconds pass) his dribmode is kept at 0
  if fresh > 0 then
    fresh = fresh - 1
    local sh = shooter()
    local p = nba.read32(procs + 32 * sh)
    if p == 0 or s16(nba.read16(pnum)) ~= sh then fresh = 0
    else
      local d = s16(nba.read16(p + DRIB))
      if d > 0 then fresh = 0 elseif d < 0 then nba.write16(p + DRIB, 0) end
    end
  end

  -- the players who sit out stand behind the far corner at the shooter's basket
  local n, side = 0, shooter() < 2 and 1 or -1
  for k = 0, 3 do
    local o = obj(k)
    if o and not active[k] then
      n = n + 1
      nba.write16(o + OXPOS, (WRLDMID + side * (PARK_X + (n - 1) * SPACING)) & 0xFFFF)
      nba.write16(o + OZPOS, (CZMIN - PARK_BACK) & 0xFFFF)
      nba.write32(o + OXVEL, 0); nba.write32(o + OZVEL, 0)
    end
  end
end
