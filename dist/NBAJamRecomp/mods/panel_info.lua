-- panel_info.lua - the score, the quarter and the clock on the second screen's Info page
-- (docs/DUALSCREEN.md, D5). All five games. On a single screen it shows nothing.
--
-- Reads the same symbols as target_score.lua and quarter_length.lua: scores (a word per
-- team, 16 bits apart), gmqrtr (0 to 3 the quarters, 4 and on overtime), game_time (four
-- packed bytes: minutes << 24 | tens of seconds << 16 | seconds << 8 | tenths) and GAMSTATE
-- (3 while the game is in play). The script changes nothing in the game.
mod = {
  name = "Panel info",
  description = "Score, quarter and clock on the Info page of a second screen (AYN Thor and other dual-screen handhelds).",
  games = { "nbajam", "nbajamte", "nbajamse", "nbahangt", "nbamht" },
}

local sc, q, gt, gs
local NAMES = { "1st", "2nd", "3rd", "4th" }

function on_load()
  sc, q, gt, gs = nba.sym("scores"), nba.sym("gmqrtr"), nba.sym("game_time"), nba.sym("GAMSTATE")
end

function on_frame()
  if not (sc and q and gt and gs) then return end
  if nba.read16(gs) ~= 3 then
    nba.panel("Between plays")
    return
  end
  nba.panel("Score", string.format("%d - %d", nba.read16(sc), nba.read16(sc + 16)))
  local n = nba.read16(q)
  nba.panel("Quarter", NAMES[n + 1] or (n == 4 and "Overtime" or ("Overtime " .. (n - 3))))
  local t = nba.read32(gt)
  local m, ts, s, tenths = (t >> 24) & 0xff, (t >> 16) & 0xff, (t >> 8) & 0xff, t & 0xff
  local under = m == 0 and ts == 0 and s < 10
  nba.panel("Clock", string.format("%d:%d%d.%d", m, ts, s, tenths), under and 0xff6060 or 0xffff40)
end
