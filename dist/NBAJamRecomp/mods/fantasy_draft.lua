-- fantasy_draft.lua - a draft of players in place of picking a team's pair (roadmap 6.F2, 6.F3).
-- T.E. 4.0 and SE 5.02. Offline only for now.
--
-- On the first team select of a game each side first picks the team it plays as, as always (its
-- name, court and logo). Then the players who have joined draft players, with their own controls,
-- on a page of the overlay: every player of the pool with his face, and beside them the one under
-- the cursor with his eight ratings. The stick moves, Turbo with up or down goes a page, Pass
-- sorts (by team, name, all ratings together, or one of them) and Shoot picks. The order is a
-- snake (1 2 3 4, then 4 3 2 1). Each player picks for himself and, if his teammate has not
-- joined, for the teammate's place too; a side with nobody on it keeps its team's own players.
-- Each pick has a timer (or none); when it runs out the player under the cursor is taken (or the
-- next one that can be). The game waits on team select until the draft is over: team_selection
-- goes on when exit_status is 0 (one bit for each side still choosing), so the script keeps a
-- bit of its own set there. While the draft is on the game does not see the players' buttons
-- (nba.hold), and the team select countdown is off (as no_select_timer.lua).
-- The ratings are the game's own (player_attribs, the numbers under the names on team select),
-- 0 to 10; the game has no picture of a 10 and shows it as 9. It shows none for the hidden
-- players: theirs are worked out from the attribute table they play with, by the same scale.
-- A drafted player takes the court through the game's name table player_names in the ROM: the
-- chosen team's first pair (its second for the right side) is made the drafted players (roadmap 6.F1: a player's ratings,
-- head, uniform and name calls all follow that entry); a hidden player through
-- special_heads, as unlock_players.lua does. The table is put back after the game. A drafted
-- game is kept out of the saved records ("Protect records").
-- Options (6.F3):
--   Order       Fixed (player 1 first), Random, or the side that lost the last game first
--               (saved in stats/<game>_draft_loser.txt at each end of game).
--   Pool        Team rosters: the players of the teams' six pairs. All players: every player
--               of the game's player list (lib/draft_pool.lua), with the ones the expanded
--               rosters add. Everyone: and the hidden players (lib/hidden.lua).
--   Same player on both sides: a player taken by one side can still be taken by the other.
--   Draft       New draft, or Replay the last: the picks saved after the last draft
--               (stats/<game>_draft_last.txt) are used again without drafting.
-- Every draft is added to stats/<game>_drafts.jsonl.
-- Ladder (6.F5): the drafted pair takes on the computer's teams one game after another, as a
-- player with initials does in the stock game. The game keeps that run in the player's record:
-- PR_TEAMSDEF, one bit for each team beaten (RECORD.ASM), and picks the computer's opponent as
-- the first team of team_orders (SELECT2.ASM, from the weakest) not beaten yet (select_teams,
-- get_opponent_team, run just after team select); with all 27 beaten it gives a random team
-- with a hidden "superstar". Here the run belongs to the drafted pair, not to initials: the
-- script keeps the pair and its teams beaten in stats/<game>_ladder_<slot>.txt, and from the end
-- of the draft to the matchup screen writes that mask into the side's records (and initials 0 for
-- a player who has none, which select_teams needs), so the game itself picks the opponent. A
-- win adds the opponent's bit. The record is never saved ("Protect records" is forced on: the
-- guard clears the initials before the game saves). "Computer drafts too": the computer's
-- side takes the two best players left (sum of the six ratings) for each game. A new ladder
-- starts with a draft when the slot has no saved one.
-- Ladder slots (6.F6): four slots, each its own pair and teams beaten; choose the slot in the
-- mods menu ("Ladder slot") and the ladder goes on where that slot left off, also after the
-- program was closed. "Ladder: Start over" drafts a new pair into the slot (its old ladder is
-- replaced when the draft is done).
local records = nba.include("lib/records.lua")
local hidden = nba.include("lib/hidden.lua")
local PLAYERS = nba.include("lib/draft_pool.lua")

mod = {
  name = "Fantasy draft",
  description = "Pick your team, then draft players from every team: faces, ratings, snake order, a pick timer.",
  games = { "nbajamte", "nbajamse" },
  options = {
    { id = "timer", label = "Time for a pick", values = { 10, 20, 30, 60, 0 }, labels = { "10 seconds", "20 seconds", "30 seconds", "60 seconds", "No limit" }, default = 20 },
    { id = "order", label = "Order", values = { 0, 1, 2 }, labels = { "Fixed", "Random", "Loser first" }, default = 0 },
    { id = "pool", label = "Pool", values = { 0, 1, 2 }, labels = { "Team rosters", "All players", "Everyone" }, default = 1 },
    { id = "twice", label = "Same player on both sides", type = "toggle", default = false },
    { id = "draft", label = "Draft", values = { 0, 1 }, labels = { "New draft", "Replay the last" }, default = 0 },
    { id = "mode", label = "Mode", values = { 0, 1 }, labels = { "One game", "Ladder" }, default = 0 },
    { id = "cpu_draft", label = "Computer drafts too", type = "toggle", default = false },
    { id = "slot", label = "Ladder slot", values = { 1, 2, 3, 4 }, labels = { "Slot 1", "Slot 2", "Slot 3", "Slot 4" }, default = 1 },
    { id = "restart", label = "Ladder", values = { 0, 1 }, labels = { "Continue", "Start over" }, default = 0 },
    records.OPTION,
  },
}

-- the eight ratings in the order of player_attribs (SELECT2.ASM); at: the attribute table's field
-- behind each (PLYR.EQU, bits from the start of a player's table)
local ATTR = {
  { "SPEED", at = 0x20, scale = { 4098, 4164, 4230, 4296, 4362, 4428, 4494, 4560, 4724, 4806, 4888 } },
  { "3 PTS", at = 0x30, scale = { 860, 890, 920, 970, 1040, 1070, 1080, 1100, 1130, 1150, 1200 } },
  { "DUNKS", at = 0x40 }, { "PASS", at = 0x140 }, { "POWER", at = 0x150 },
  { "STEALS", at = 0x60 }, { "BLOCKS", at = 0x50 }, { "CLUTCH", at = 0x160 },
}
local PAT_SIZE = 368
-- the page: a grid of faces and, right of it, the player under the cursor
local COLS, ROWS = 5, 4
local CELL_W, CELL_H, GRID_X, GRID_Y = 51, 47, 4, 27
local CARD_X, CARD_W = 264, 132
local HOLD_BIT = 0x100   -- the script's own bit of exit_status
local HOLD = 60     -- frames after tip-off that special_heads is still written

local gs, sel, q, pst, team, set, names, heads, sort, atl, shown, spec, sh, inm, sc, guard, exit
local POOL = {}      -- { kind = "r" (player list place) or "h" (hidden row), id, name, label, from, r = 8 ratings, all, face, tag }
local state = "idle" -- idle, wait, draft, done
local settle, chosen, drafters, owner, order, turn, picks, taken, cursor, timer, prev, rep, sorted
local VIEWS = {}             -- a way of sorting: { label, attr = which rating, [1..n] = POOL places from 0 }
local patched = { {}, {} }   -- per side: ROM address -> original value
local held_team = {}
local after_tip, played = 0, false
local TEAMS = { "Atlanta", "Boston", "Charlotte", "Chicago", "Cleveland", "Dallas", "Denver",
  "Detroit", "Golden State", "Houston", "Indiana", "L.A. Clippers", "L.A. Lakers", "Miami",
  "Milwaukee", "Minnesota", "New Jersey", "New York", "Orlando", "Philadelphia", "Phoenix",
  "Portland", "Sacramento", "San Antonio", "Seattle", "Utah", "Washington" }
local pdata, orders           -- player<n>_data; team_orders (27 words) in the ROM
local ladder                  -- { side = 1 or 2, mask = teams beaten, games = n } in ladder mode
local opp_logged = false
local ALL = 0x7FFFFFF
local PR_INIT1, PR_TEAMSDEF = 0x40, 0x160

-- the team select countdown (no_select_timer.lua): its CREATE call is pointed at SUCIDE, so
-- the countdown ends as it starts. Halftime starts the same 30-second countdown (SELECT.ASM
-- subs_in), so the change is made only until the draft is over: set in attract mode and up to
-- the draft's end, put back after it (the team select already on stays without a clock).
local countdowns          -- { { addr, original, sucide } } of the longest select countdowns
local function find_countdowns()
  local W = 16
  local found, ticks = {}, 0
  for _, a in ipairs(nba.rom_find({ 0x09CA, -1, 0x09C1, -1, 0x09E7, -1, -1, 0x0D5F })) do
    local t = nba.rom_read16(a + W)
    local entry = nba.rom_read32(a + 5 * W)
    if t >= 20 * 53 and nba.rom_read16(entry) == 0x5600 then
      local fs = nba.rom_read32(entry + 2 * W)
      local tail = nba.rom_find({ 0x1820, 0x0580, fs & 0xffff, fs >> 16, 0x0D5F, -1, -1, 0xC080 }, entry, 1)
      if #tail > 0 then
        if t > ticks then found, ticks = {}, t end
        if t == ticks then found[#found + 1] = { a + 5 * W, entry, nba.rom_read32(tail[1] + 8 * W) } end
      end
    end
  end
  if #found > 0 then countdowns = found end
end
local countdown_is_off = false
local function countdown(off)
  if not countdowns or countdown_is_off == off then return end
  for _, c in ipairs(countdowns) do nba.rom_write32(c[1], off and c[3] or c[2]) end
  countdown_is_off = off
end

-- side s uses its team's pair s (from 0: the first or the second), so that two sides that play as
-- the same team do not get each other's players
local function entry(t, s, slot) return names + (t * 20 + s - 1) * 64 + slot * 32 end
local function head_entry(t, s, slot) return heads + (t * 20 + s - 1) * 64 + slot * 32 end

-- exit_status has no public name in the source: team1_cursor sets bit 0 of it when a player
-- comes to choose (move @exit_status,a0 / ori 1,a0 / move a0,@exit_status / clr a0), and
-- team2_cursor bit 1
local function find_exit()
  local function of(bit)
    for _, a in ipairs(nba.rom_find({ 0x05A0, -1, -1, 0x0BA0, bit, 0, 0x0580, -1, -1, 0x5600 })) do
      local v = nba.rom_read32(a + 16)
      if v == nba.rom_read32(a + 7 * 16) and v >> 24 == 1 then return v end
    end
  end
  local a = of(1)
  return a and a == of(2) and a or nil
end

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end

-- a hidden player's rating from his attribute table: the nearest step of the game's own scale
local function hidden_rating(row, a)
  local v = s16(nba.rom_read16(spec + row * PAT_SIZE + a.at))
  if not a.scale then return math.max(0, math.min(10, v)) end
  local best = 1
  for i, x in ipairs(a.scale) do if math.abs(x - v) < math.abs(a.scale[best] - v) then best = i end end
  return best - 1
end

-- the pool for the Pool option
local function make_pool()
  local pool = nba.option("pool")
  -- where the teams' pairs have each player: his face, and the first team that has him
  local in_pairs, face, from = {}, {}, {}
  for p = 0, 19 do
    for t = 0, 26 do
      for s = 0, 1 do
        local off = (t * 20 + p) * 64 + s * 32
        local n = nba.rom_read32(names + off)
        if n ~= 0 and not face[n] then face[n], from[n] = nba.rom_read32(heads + off), TEAMS[t + 1] end
        if p <= 5 then in_pairs[n] = true end
      end
    end
  end
  for _, p in ipairs(PLAYERS) do
    local n = nba.rom_read32(sort + 32 * p.place)
    if pool ~= 0 or in_pairs[n] then
      local e = { kind = "r", id = p.place, name = p.name, label = p.label:gsub("_", " "), from = from[n] or "", face = face[n], tag = n, r = {} }
      for k = 1, #ATTR do e.r[k] = nba.rom_read16(shown + p.place * 128 + (k - 1) * 16) end
      POOL[#POOL + 1] = e
    end
  end
  if pool == 2 and spec and sh then
    local hf, hn = nba.sym("our_heads"), nba.sym("our_names")
    for n, name in ipairs(hidden.rows(nba.game)) do
      local e = { kind = "h", id = n - 1, name = name, label = name:upper(), from = "HIDDEN PLAYER", r = {},
        face = hf and nba.rom_read32(hf + 32 * (n - 1)), tag = hn and nba.rom_read32(hn + 32 * (n - 1)) }
      for k, a in ipairs(ATTR) do e.r[k] = hidden_rating(n - 1, a) end
      POOL[#POOL + 1] = e
    end
  end
  for _, e in ipairs(POOL) do
    e.all = 0
    for _, v in ipairs(e.r) do e.all = e.all + v end
  end
end

-- the ways of sorting: by team (the game's own list), by name, all ratings together, each rating
local function make_views()
  local function add(label, attr, before)
    local v = { label = label, attr = attr }
    for i = 1, #POOL do v[i] = i - 1 end
    if before then
      table.sort(v, function(a, b)
        local x, y = before(POOL[a + 1]), before(POOL[b + 1])
        if x ~= y then return x < y end
        return a < b
      end)
    end
    VIEWS[#VIEWS + 1] = v
  end
  add("TEAM")
  add("NAME", nil, function(e) return e.name:match("(%S+)$"):upper() .. " " .. e.name:upper() end)
  add("ALL RATINGS", 0, function(e) return -e.all end)
  for k, a in ipairs(ATTR) do add(a[1], k, function(e) return -e.r[k] * 1000 - e.all end) end
end

function on_load()
  gs, sel, q, pst = nba.sym("GAMSTATE"), nba.sym("in_team_select"), nba.sym("gmqrtr"), nba.sym("PSTATUS")
  team = { nba.sym("team1"), nba.sym("team2") }
  set = { nba.sym("tm1set"), nba.sym("tm2set") }
  names, heads, sort, atl = nba.sym("player_names"), nba.sym("player_heads"), nba.sym("name_sort"), nba.sym("ATL_t")
  shown, exit = nba.sym("player_attribs"), find_exit()
  spec, sh, inm, sc = nba.sym("spechds_t"), nba.sym("special_heads"), nba.sym("inmatchup"), nba.sym("scores")
  guard = records.guard()
  if nba.netplay then gs = nil; nba.log("fantasy draft: not in an online game yet"); return end
  if not (gs and sel and q and pst and team[2] and set[2] and names and heads and sort and atl and shown and exit and inm) then
    gs = nil; nba.log("fantasy draft: not available on this game"); return
  end
  -- the player list must be the game's own name_sort, in order
  for _, p in ipairs(PLAYERS) do
    local ptr = nba.rom_read32(sort + 32 * p.place)
    for i = 0, p.place - 1 do
      if nba.rom_read32(sort + 32 * i) == ptr then gs = nil end
    end
    if ptr < nba.ROM_BASE then gs = nil end
  end
  if not gs then nba.log("fantasy draft: the player list does not match this game"); return end
  make_pool()
  make_views()
  pdata = {}
  for k = 1, 4 do pdata[k] = nba.sym("player" .. k .. "_data") end
  local o = nba.rom_find({ 5, 7, 14, 26, 22, 15 })
  if #o > 0 then
    orders = {}
    for i = 0, 26 do orders[i + 1] = nba.rom_read16(o[1] + 16 * i) end
  end
  nba.log(string.format("fantasy draft: %d players in the pool", #POOL))
  find_countdowns()
  if not countdowns then nba.log("fantasy draft: team select countdown not found; it is kept") end
  countdown(true)
end

local function side(k) return k <= 2 and 1 or 2 end

local function patch(s, a, v)
  if patched[s][a] == nil then patched[s][a] = nba.rom_read32(a) end
  nba.rom_write32(a, v)
end

local function restore(s)
  for a, v in pairs(patched[s]) do nba.rom_write32(a, v) end
  patched[s] = {}
end

-- can drafter d take pool entry i?
local function can_take(d, i)
  local t = taken[i]
  if not t then return true end
  if not nba.option("twice") then return false end
  for _, who in ipairs(t) do if side(who) == side(d) then return false end end
  return true
end

-- the picks as a line of text: "1:r85 2:h12 3:- 4:-" (r: player list place, h: hidden row)
local function picks_text()
  local s = {}
  for k = 1, 4 do
    local e = picks[k] and POOL[picks[k] + 1]
    s[#s + 1] = k .. ":" .. (e and (e.kind .. e.id) or "-")
  end
  return table.concat(s, " ")
end

local function picks_names()
  local s = {}
  for k = 1, 4 do s[#s + 1] = picks[k] and string.format("P%d %s", k, POOL[picks[k] + 1].name) or string.format("P%d team", k) end
  return table.concat(s, ", ")
end

local function ladder_file() return string.format("%s_ladder_%d.txt", nba.game, nba.option("slot")) end

local function cpu_draft()
  if not nba.option("cpu_draft") then return end
  local has = { false, false }
  for k = 1, 4 do if picks[k] then has[side(k)] = true end end
  local used = {}
  for k = 1, 4 do if picks[k] then used[picks[k]] = true end end
  for s = 1, 2 do
    if not has[s] then
      for _, k in ipairs({ 2 * s - 1, 2 * s }) do
        local best, bv
        for i, e in ipairs(POOL) do
          if not used[i - 1] then
            local v = e.all
            if not bv or v > bv then best, bv = i - 1, v end
          end
        end
        picks[k], used[best] = best, true
        nba.log(string.format("fantasy draft: the computer takes %s for P%d", POOL[best + 1].name, k))
      end
    end
  end
end

local function finish()
  state = "done"
  nba.log("fantasy draft: done, " .. picks_names())
  local text = picks_text()
  nba.save(nba.game .. "_draft_last.txt", text .. "\n")
  nba.save(nba.game .. "_drafts.jsonl", string.format('{"date":"%s","picks":"%s","players":"%s"}\n',
    nba.date() or "", text, picks_names()), { append = true })
  if nba.option("mode") == 1 then
    local sides = {}
    for k = 1, 4 do if picks[k] then sides[side(k)] = true end end
    if sides[1] and sides[2] then
      nba.log("fantasy draft: a ladder is for one side against the computer; this is one game")
    else
      ladder = { side = sides[1] and 1 or 2, mask = 0, games = 0, picks = text }
      nba.save(ladder_file(), string.format("picks %s\nside %d\nmask %d\ngames 0\n", text, ladder.side, 0))
      nba.log(string.format("fantasy draft: a new ladder in slot %d for team %d", nba.option("slot"), ladder.side))
    end
  end
  cpu_draft()
end

-- Replay the last: the saved picks, if every one is in this pool
local function replay(text)
  text = text or nba.load(nba.game .. "_draft_last.txt")
  if not text then nba.log("fantasy draft: no saved draft to replay; drafting"); return false end
  local find = {}
  for i, e in ipairs(POOL) do find[e.kind .. e.id] = i - 1 end
  picks = {}
  for k, v in text:gmatch("(%d):([%w%-]+)") do
    k = tonumber(k)
    if v ~= "-" then
      if not find[v] then nba.log("fantasy draft: the saved draft has a player not in this pool; drafting"); return false end
      picks[k] = find[v]
    end
  end
  nba.log("fantasy draft: replaying the last draft, " .. picks_names())
  state = "done"
  return true
end

-- Ladder: the saved pair and its teams beaten
local function ladder_load()
  if nba.option("restart") == 1 then
    nba.log(string.format("fantasy draft: ladder slot %d starts over", nba.option("slot")))
    return false
  end
  local t = nba.load(ladder_file())
  if not t then return false end
  local p, sd = t:match("picks ([^\n]+)"), tonumber(t:match("side (%d)"))
  local m, g = tonumber(t:match("mask (%d+)")), tonumber(t:match("games (%d+)"))
  if not (p and sd and m) then nba.log("fantasy draft: the saved ladder cannot be read; drafting a new one"); return false end
  if not replay(p) then return false end
  ladder = { side = sd, mask = m, games = g or 0, picks = p }
  local n = 0
  for i = 0, 26 do if (m >> i) & 1 == 1 then n = n + 1 end end
  nba.log(string.format("fantasy draft: ladder slot %d, game %d for team %d, %d of 27 teams beaten", nba.option("slot"), ladder.games + 1, sd, n))
  cpu_draft()
  return true
end

local function ladder_save()
  nba.save(ladder_file(), string.format("picks %s\nside %d\nmask %d\ngames %d\n", ladder.picks, ladder.side, ladder.mask, ladder.games))
end

-- the players in the game make the draft order and own the places on court
local function begin()
  if nba.option("mode") == 1 and ladder_load() then return end
  if nba.option("draft") == 1 and nba.option("mode") == 0 and replay() then
    cpu_draft()
    return
  end
  local p = nba.read16(pst)
  drafters, owner = {}, {}
  for k = 0, 3 do if (p >> k) & 1 == 1 then drafters[#drafters + 1] = k + 1 end end
  for k = 1, 4 do
    local mate = k % 2 == 1 and k + 1 or k - 1
    if (p >> (k - 1)) & 1 == 1 then owner[k] = k elseif (p >> (mate - 1)) & 1 == 1 then owner[k] = mate end
  end
  local o = nba.option("order")
  if o == 1 then
    for i = #drafters, 2, -1 do local j = math.random(i); drafters[i], drafters[j] = drafters[j], drafters[i] end
  elseif o == 2 then
    local l = tonumber((nba.load(nba.game .. "_draft_loser.txt") or ""):match("%d") or "0")
    if l == 1 or l == 2 then
      local first, rest = {}, {}
      for _, d in ipairs(drafters) do if side(d) == l then first[#first + 1] = d else rest[#rest + 1] = d end end
      for _, d in ipairs(rest) do first[#first + 1] = d end
      drafters = first
      nba.log("fantasy draft: team " .. l .. " lost the last game and picks first")
    end
  end
  order = {}
  local need = {}
  for k = 1, 4 do if owner[k] then need[owner[k]] = (need[owner[k]] or 0) + 1 end end
  for r = 1, 2 do
    local list = {}
    for _, d in ipairs(drafters) do list[#list + 1] = d end
    if r == 2 then for i = 1, #list // 2 do list[i], list[#list + 1 - i] = list[#list + 1 - i], list[i] end end
    for _, d in ipairs(list) do if need[d] >= r then order[#order + 1] = d end end
  end
  picks, taken, cursor, prev, rep, sorted = {}, {}, {}, {}, {}, {}
  -- the buttons already down (the Shoot that picked the team) do not count until let go
  for _, d in ipairs(drafters) do cursor[d], prev[d], rep[d], sorted[d] = 0, nba.input(d), 0, 1 end
  turn, timer = 1, math.floor(nba.option("timer")) * 60
  local s = {}
  for _, d in ipairs(order) do s[#s + 1] = tostring(d) end
  nba.log(string.format("fantasy draft: %d drafters, %d picks, order %s", #drafters, #order, table.concat(s, " ")))
  if #order == 0 then state = "done" else state = "draft" end
end

-- the pool place (from 0) under drafter d's cursor
local function under(d) return VIEWS[sorted[d]][cursor[d] + 1] end

-- the first player who can be taken from the cursor on
local function free_from(d)
  local v = VIEWS[sorted[d]]
  for i = 0, #v - 1 do
    local k = v[(cursor[d] + i) % #v + 1]
    if can_take(d, k) then return k end
  end
end

-- the place on court drafter d picks for now: the first of his own still open
local function open_place(d)
  for _, k in ipairs({ d, d % 2 == 1 and d + 1 or d - 1 }) do
    if owner[k] == d and not picks[k] then return k end
  end
end

local function pick(d, i)
  taken[i] = taken[i] or {}
  taken[i][#taken[i] + 1] = d
  local slot = open_place(d)
  picks[slot] = i
  nba.log(string.format("fantasy draft: pick %d, player %d takes %s for P%d", turn, d, POOL[i + 1].name, slot))
  turn, timer = turn + 1, math.floor(nba.option("timer")) * 60
  if turn > #order then finish(); return end
  -- the next drafter: his buttons that are down already do not count either, and his cursor
  -- goes on from a player who is taken now
  local nx = order[turn]
  prev[nx] = nba.input(nx)
  local v = VIEWS[sorted[nx]]
  for _ = 1, #v do
    if can_take(nx, under(nx)) then break end
    cursor[nx] = (cursor[nx] + 1) % #v
  end
end

local function step(d)
  local i = nba.input(d)
  local p = prev[d]
  local function down(b) return i[b] and not p[b] end
  local n = #POOL
  local held = (i.up or i.down or i.left or i.right) and rep[d] + 1 or 0
  rep[d] = held
  local auto = held > 20 and held % 5 == 0
  local c = cursor[d]
  if down("left") or (auto and i.left) then c = (c - 1) % n end
  if down("right") or (auto and i.right) then c = (c + 1) % n end
  -- up and down: a row, or a page with Turbo; past an end the last (first) row, then round
  local by = i.turbo and COLS * ROWS or COLS
  if down("up") or (auto and i.up) then
    if c - by >= 0 then c = c - by elseif c >= COLS then c = c % COLS else c = n - 1 end
  end
  if down("down") or (auto and i.down) then
    if c + by < n then c = c + by elseif c // COLS < (n - 1) // COLS then c = n - 1 else c = c % COLS end
  end
  cursor[d] = c
  if down("pass") then sorted[d] = sorted[d] % #VIEWS + 1; cursor[d] = 0 end
  prev[d] = i
  if down("shoot") and can_take(d, under(d)) then pick(d, under(d)) end
end

-- a picture of the game at most w x h, in the middle of that box, standing on its lower edge
local function picture(x, y, w, h, at)
  if not at then return end
  local pw, ph = nba.rom_read16(at), nba.rom_read16(at + 16)
  if pw == 0 or ph == 0 then return end
  local dw, dh = pw, ph
  if dw > w then dw, dh = w, math.max(1, ph * w // pw) end
  if dh > h then dw, dh = math.max(1, pw * h // ph), h end
  nba.image(x + (w - dw) // 2, y + h - dh, at, dw, dh)
end

local COLOR = { 0x4080ff, 0x4080ff, 0xff5040, 0xff5040 }   -- the sides' colours on team select

local function draw_cell(x, y, k, v, here)
  local e = POOL[k + 1]
  nba.rect(x, y, CELL_W - 2, CELL_H - 2, here and 0xff705810 or 0xff202848, true)
  picture(x + 1, y + 1, CELL_W - 4, CELL_H - 12, e.face)
  picture(x + 1, y + CELL_H - 10, CELL_W - 4, 7, e.tag)
  if v.attr then nba.text(x + 1, y + 1, v.attr == 0 and e.all or e.r[v.attr], 0xffff80) end
  if not can_take(order[turn], k) then nba.rect(x, y, CELL_W - 2, CELL_H - 2, 0xb0000000, true) end
  for n, who in ipairs(taken[k] or {}) do nba.text(x + CELL_W - 19, y + 1 + 9 * (n - 1), "P" .. who, COLOR[who]) end
  if here then nba.rect(x - 1, y - 1, CELL_W, CELL_H, 0xffff40) end
end

local function draw_card(e)
  nba.rect(CARD_X, GRID_Y, CARD_W, 188, 0xff182040, true)
  picture(CARD_X + 2, GRID_Y + 2, CARD_W - 4, 62, e.face)
  local function mid(y, t, c) nba.text(CARD_X + (CARD_W - 8 * #t) // 2, y, t, c) end
  local first, last = e.name:match("^(.-)%s*(%S+)$")
  mid(GRID_Y + 67, first:upper():sub(1, 16), 0xffffff)
  mid(GRID_Y + 76, last:upper():sub(1, 16), 0xffffff)
  mid(GRID_Y + 86, e.from:upper():sub(1, 16), e.kind == "h" and 0xffc080 or 0x80c0ff)
  for k, a in ipairs(ATTR) do
    local y = GRID_Y + 98 + (k - 1) * 11
    local v = e.r[k]
    nba.text(CARD_X + 3, y, a[1], 0xc0c0c0)
    nba.rect(CARD_X + 53, y + 1, 59, 6, 0xff000000, true)
    local c = v >= 8 and 0xff40d040 or v >= 5 and 0xffe0c020 or 0xffe06030
    for n = 1, v do nba.rect(CARD_X + 53 + (n - 1) * 6, y + 1, 5, 6, c, true) end
    nba.text(CARD_X + (v >= 10 and 114 or 118), y, v, 0xffffff)
  end
end

-- the four places on court, along the foot of the page
local function draw_picks(y)
  for k = 1, 4 do
    local x = 4 + (k - 1) * 98
    local now = order[turn] and open_place(order[turn]) == k
    nba.rect(x, y, 96, 23, now and 0xff504010 or 0xff181818, true)
    nba.text(x + 2, y + 8, "P" .. k, COLOR[k])
    local e = picks[k] and POOL[picks[k] + 1]
    if e then
      picture(x + 19, y + 1, 26, 21, e.face)
      picture(x + 46, y + 8, 48, 8, e.tag)
    else
      nba.text(x + 24, y + 8, now and "PICKING" or owner[k] and "..." or "CPU", now and 0xffff80 or 0x808080)
    end
  end
end

local function team_name(s)
  local t = nba.read16(team[s])
  return (TEAMS[t + 1] or ""):upper()
end

local function draw()
  local d = order[turn]
  local v, c = VIEWS[sorted[d]], cursor[d]
  nba.rect(0, 0, 400, 254, 0xff080c1c, true)
  nba.text(4, 4, string.format("FANTASY DRAFT  PICK %d OF %d", turn, #order), 0xffff80)
  if nba.option("timer") > 0 then
    local left = (timer + 59) // 60
    nba.text(396 - 8 * #("TIME " .. left), 4, "TIME " .. left, left <= 5 and 0xff4040 or 0xffffff)
  end
  local slot = open_place(d)
  nba.text(4, 15, string.format("P%d %s: %s", d, team_name(side(d)), slot == d and "PICK YOUR PLAYER" or "PICK YOUR TEAMMATE"), COLOR[d])
  local by = "BY " .. v.label
  nba.text(396 - 8 * #by, 15, by, 0x80c0ff)
  local row = c // COLS
  local rows = (#v + COLS - 1) // COLS
  local top = math.max(0, math.min(row - 1, rows - ROWS))
  for r = 0, ROWS - 1 do
    for col = 0, COLS - 1 do
      local n = (top + r) * COLS + col
      if v[n + 1] and n ~= c then draw_cell(GRID_X + col * CELL_W, GRID_Y + r * CELL_H, v[n + 1], v, false) end
    end
  end
  draw_cell(GRID_X + c % COLS * CELL_W, GRID_Y + (row - top) * CELL_H, v[c + 1], v, true)
  -- where the page is in the whole list
  local len = 188 * math.min(ROWS, rows) // rows
  nba.rect(260, GRID_Y, 2, 188, 0xff202848, true)
  nba.rect(260, GRID_Y + (188 - len) * top // math.max(1, rows - ROWS), 2, len, 0xffffff80, true)
  draw_card(POOL[v[c + 1] + 1])
  draw_picks(218)
  nba.text(4, 244, "SHOOT PICK  PASS SORT  TURBO+STICK PAGE", 0x909090)
  local at = string.format("%d/%d", c + 1, #v)
  nba.text(396 - 8 * #at, 244, at, 0x909090)
end

-- the draft is done and the game goes on from team select: who plays, until the matchup screen
local function draw_teams()
  nba.rect(0, 0, 400, 254, 0xff080c1c, true)
  nba.text(148, 40, "DRAFT COMPLETE", 0xffff80)
  for s = 1, 2 do
    local x = 4 + (s - 1) * 198
    nba.rect(x, 60, 194, 112, s == 1 and 0xff182860 or 0xff581818, true)
    local t = team_name(s)
    if t == "" then t = "COMPUTER" end
    nba.text(x + (194 - 8 * #t) // 2, 66, t, 0xffffff)
    for j = 0, 1 do
      local e = picks[2 * s - 1 + j] and POOL[picks[2 * s - 1 + j] + 1]
      if e then
        picture(x + 4 + j * 94, 80, 92, 64, e.face)
        picture(x + 4 + j * 94, 152, 92, 10, e.tag)
      else
        nba.text(x + 22 + j * 94, 110, "TEAM'S", 0xa0a0a0)
        nba.text(x + 34 + j * 94, 120, "OWN", 0xa0a0a0)
      end
    end
  end
end

-- after the draft: the team each side plays as gets one of its pairs made the drafted players
local function hold_pairs()
  for s = 1, 2 do
    local t = nba.read16(team[s])
    local a, b = 2 * s - 1, 2 * s
    -- (-1, read as 65535, while the side has no team yet)
    if t <= 26 and (picks[a] or picks[b]) then
      if held_team[s] ~= t then restore(s) end
      held_team[s] = t
      nba.write16(set[s] + 16 * t, s - 1)
      for j, k in ipairs({ a, b }) do
        local e = picks[k] and POOL[picks[k] + 1]
        if e and e.kind == "r" then
          patch(s, entry(t, s, j - 1), nba.rom_read32(sort + 32 * e.id))
          if e.face then patch(s, head_entry(t, s, j - 1), e.face) end   -- the matchup screen's faces
        end
      end
      guard.mark()
    end
  end
end

-- hidden players: special_heads from the matchup screen to a second after tip-off
local function hold_hidden(g)
  if not sh then return end
  if nba.read16(inm) ~= 0 then after_tip = 0 end
  if g == 3 then after_tip = after_tip + 1 end
  if after_tip > HOLD then return end
  for k = 1, 4 do
    local e = picks[k] and POOL[picks[k] + 1]
    if e and e.kind == "h" then nba.write16(sh + 16 * (k - 1), e.id) end
  end
end

function on_frame()
  guard.update()
  if not gs then return end
  local g = nba.read16(gs)
  if g == 0 or g == 1 then
    countdown(true)
    if state ~= "idle" then restore(2); restore(1); held_team = {}; state = "idle"; after_tip = 0; ladder = nil; opp_logged = false end
    played = false
    return
  end
  -- the loser of each game, for "Loser first"
  if g == 3 then played = true
  elseif g == 8 and played and sc then
    played = false
    local a, b = nba.read16(sc), nba.read16(sc + 16)
    nba.save(nba.game .. "_draft_loser.txt", (a < b and "1" or a > b and "2" or "0") .. "\n")
    if ladder then
      local mine, theirs = ladder.side == 1 and a or b, ladder.side == 1 and b or a
      local opp = nba.read16(team[3 - ladder.side])
      ladder.games = ladder.games + 1
      if mine > theirs and opp <= 26 then
        ladder.mask = ladder.mask | (1 << opp)
        local n = 0
        for i = 0, 26 do if (ladder.mask >> i) & 1 == 1 then n = n + 1 end end
        nba.log(string.format("fantasy draft: ladder: beat %s %d-%d, %d of 27 teams beaten%s", TEAMS[opp + 1], mine, theirs, n,
          ladder.mask == ALL and ", the ladder is won" or ""))
      else
        nba.log(string.format("fantasy draft: ladder: lost to %s %d-%d", TEAMS[opp + 1] or "?", mine, theirs))
      end
      ladder_save()
    end
  end
  local selecting = nba.read16(sel) ~= 0 and nba.read16(q) == 0
  if state == "idle" and selecting then state, settle, chosen = "wait", 0, false end
  if state == "wait" then
    -- each side picks its team first: exit_status has a bit for a side still choosing
    local e = nba.read16(exit)
    nba.write16(exit, e | HOLD_BIT)
    if e & 3 ~= 0 then chosen, settle = true, 0 elseif chosen then settle = settle + 1 end
    if settle >= 20 then begin() end
  end
  if state == "draft" then
    for k = 1, 4 do nba.hold(k, 2) end
    nba.write16(exit, nba.read16(exit) | HOLD_BIT)
    local d = order[turn]
    step(d)
    if state == "draft" and nba.option("timer") > 0 and order[turn] == d then
      timer = timer - 1
      if timer <= 0 then pick(d, free_from(d)) end
    end
    if state == "draft" then draw() end
  end
  if state == "done" and nba.read16(exit) & HOLD_BIT ~= 0 then
    nba.write16(exit, nba.read16(exit) & ~HOLD_BIT)     -- the game goes on
    nba.log(string.format("fantasy draft: the game goes on as %s and %s", TEAMS[nba.read16(team[1]) + 1] or "-", TEAMS[nba.read16(team[2]) + 1] or "-"))
  end
  if state == "done" then
    if selecting and nba.read16(inm) == 0 and next(picks) then draw_teams() end
    countdown(false)
    if selecting or g == 2 or g == 3 then hold_pairs() end
    hold_hidden(g)
    if ladder then
      guard.mark()
      if nba.read16(q) == 0 and g ~= 3 and nba.read16(inm) == 0 then
        -- from the end of the draft to the matchup screen, every frame: the ladder's teams
        -- beaten in the records. select_teams reads them while in_team_select is still on, and
        -- loading a player's record (after his initials) replaces them, so they are written
        -- again in the next frame.
        local p = nba.read16(pst)
        for _, k in ipairs({ 2 * ladder.side - 1, 2 * ladder.side }) do
          if (p >> (k - 1)) & 1 == 1 and pdata[k] then
            if s16(nba.read16(pdata[k] + PR_INIT1)) < 0 then nba.write16(pdata[k] + PR_INIT1, 0) end
            nba.write32(pdata[k] + PR_TEAMSDEF, ladder.mask)
          end
        end
      end
      if nba.read16(inm) ~= 0 and not opp_logged then
        opp_logged = true
        local opp = nba.read16(team[3 - ladder.side])
        local stock
        if orders then for _, t in ipairs(orders) do if (ladder.mask >> t) & 1 == 0 then stock = t; break end end end
        nba.log(string.format("fantasy draft: ladder opponent %s, the stock game's next: %s", TEAMS[opp + 1] or "?",
          stock and TEAMS[stock + 1] or "(all beaten)"))
      end
    end
  end
end
