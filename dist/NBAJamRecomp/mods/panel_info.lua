-- panel_info.lua - the second screen's Info page (docs/DUALSCREEN.md, D5). All five games.
-- On a single screen it shows nothing.
--
-- T.E., SE, Hangtime and Maximum Hangtime: the page looks like the game's own halftime stats
-- screen (nba.panel_box): the score and the quarter with its clock across the top, then for
-- each player field goals, 3-pointers, points, dunks, assists, steals, blocks and rebounds
-- (offensive / all), on Hangtime and Maximum Hangtime also injuries and turnovers (where more
-- is worse), and whether a person or the computer plays them.
--   Stats: player_stats (GAME.EQU PS_*). T.E. and SE: 14 words per player, points with free
--   throws (as stats_export.lua). Hangtime: 16 words per player (11 turnovers, 12 assists,
--   13 injuries) and points of field goals only, as its stats screen (ATTRACT.ASM
--   print_pstats) counts them; Maximum Hangtime is taken to keep Hangtime's layout.
--   Names: the pair on court is tm1set / tm2set (one word per team) of team1 / team2; its two
--   entries in player_names (20 pairs of 2 longs per team) point at the player's name image,
--   whose label in the symbol file is the name (nba.sym_name, e.g. PIPPEN); on T.E. and SE
--   the place in name_sort and lib/draft_pool.lua are tried as well. Otherwise P1..P4.
--   Who: PSTATUS has a bit for each player a person controls.
-- NBA JAM (1993) has no player_stats symbol: the score, quarter and clock as rows (nba.panel).
-- Clock: game_time, four packed bytes (minutes << 24 | tens of seconds << 16 | seconds << 8 |
-- tenths); quarter: gmqrtr (0 to 3, then overtime); GAMSTATE 3 while the game is in play.
-- The script changes nothing in the game.
mod = {
  name = "Panel info",
  description = "The score, clock and each player's stats on the Info page of a second screen (AYN Thor and other dual-screen handhelds).",
  games = { "nbajam", "nbajamte", "nbajamse", "nbahangt", "nbamht" },
}

local sc, q, gt, gs, ps, pst, names, sort, team, set, hangtime
local label_of = {}          -- player_names entry -> the player's label
local QUARTERS = { "1ST", "2ND", "3RD", "4TH" }

function on_load()
  sc, q, gt, gs = nba.sym("scores"), nba.sym("gmqrtr"), nba.sym("game_time"), nba.sym("GAMSTATE")
  ps, pst = nba.sym("player_stats"), nba.sym("PSTATUS")
  hangtime = nba.game == "nbahangt" or nba.game == "nbamht"
  if ps then
    names, sort = nba.sym("player_names"), nba.sym("name_sort")
    team, set = { nba.sym("team1"), nba.sym("team2") }, { nba.sym("tm1set"), nba.sym("tm2set") }
    if sort and not hangtime then
      for _, p in ipairs(nba.include("lib/draft_pool.lua")) do
        local e = nba.rom_read32(sort + 32 * p.place)
        if e ~= 0 then label_of[e] = (p.label:gsub("_", " ")) end
      end
    end
  end
end

local function period(n)
  return QUARTERS[n + 1] and (QUARTERS[n + 1] .. " QTR") or (n == 4 and "OVERTIME" or ("OVERTIME " .. (n - 3)))
end

local function clock()
  local t = nba.read32(gt)
  return string.format("%d:%d%d.%d", (t >> 24) & 0xff, (t >> 16) & 0xff, (t >> 8) & 0xff, t & 0xff), t < 0x0100 * 10
end

-- the label of player k (0-3), or nil
local function name(k)
  if not (names and team[2] and set[2]) then return nil end
  local s = k // 2 + 1
  local t = nba.read16(team[s])
  if t > 26 then return nil end
  local pair = nba.read16(set[s] + 16 * t)
  if pair > 19 then return nil end
  local e = nba.rom_read32(names + (t * 20 + pair) * 64 + (k % 2) * 32)
  if e == 0 then return nil end
  if label_of[e] then return label_of[e] end
  local n = nba.sym_name(e)
  return n and n:match("^[A-Z][A-Z_]*$") and (n:gsub("_", " ")) or nil
end

local function box(title)
  local size = hangtime and 16 or 14
  local function st(k, i) return nba.read16(ps + 16 * (size * k + i)) end
  local b = { title = title, score = { nba.read16(sc), nba.read16(sc + 16) }, names = {}, who = {}, rows = {} }
  local human = pst and nba.read16(pst) or 0
  local rows = { { "FG'S" }, { "3 PTS" }, { "POINTS" }, { "DUNKS" }, { "ASSISTS" }, { "STEALS" }, { "BLOCKS" }, { "REBNDS" } }
  if hangtime then
    rows[#rows + 1] = { "INJURED", low = true }
    rows[#rows + 1] = { "TRNOVR", low = true }
  end
  for k = 0, 3 do
    b.names[k + 1] = name(k) or ("P" .. (k + 1))
    b.who[k + 1] = (human >> k) & 1 == 1 and ("P" .. (k + 1)) or "CPU"
    local a2, m2, a3, m3 = st(k, 0), st(k, 1), st(k, 2), st(k, 3)
    local v = {
      (m2 + m3) .. "/" .. (a2 + a3), m3 .. "/" .. a3, 2 * m2 + 3 * m3 + (hangtime and 0 or st(k, 11)), st(k, 5),
      st(k, 12), st(k, 9), st(k, 6), st(k, 7) .. "/" .. (st(k, 7) + st(k, 8)),
    }
    if hangtime then v[9], v[10] = st(k, 13), st(k, 11) end
    for i, r in ipairs(rows) do r[k + 2] = v[i] end
  end
  b.rows = rows
  nba.panel_box(b)
end

function on_frame()
  if not (sc and q and gt and gs) then return end
  local g = nba.read16(gs)
  local c, under = clock()
  if ps then
    -- the stats stay on the page between plays too, as the game shows them at halftime
    box(period(nba.read16(q)) .. (g == 3 and ("  " .. c) or ""))
    return
  end
  if g ~= 3 then
    nba.panel("Between plays")
    return
  end
  nba.panel("Score", string.format("%d - %d", nba.read16(sc), nba.read16(sc + 16)))
  nba.panel("Quarter", period(nba.read16(q)))
  nba.panel("Clock", c, under and 0xff6060 or 0xffff40)
end
