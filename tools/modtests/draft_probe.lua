-- draft_probe.lua - loaded next to fantasy_draft.lua by fantasy_draft.expect (roadmap 6.F2, 6.F3).
-- Four players join (Start for players 1 to 4 from frame 1200, then again 200 frames later).
-- From frame 2000 every player presses Shoot twice, 20 frames apart, every 70 frames: the first
-- picks each side's team, then one starts the draft, and each pair marks and drafts a player.
-- Every 20 frames, but not between the two, each presses Right; only the player whose pick it is counts, so each pick lands
-- a few places on from the last cursor.
-- Logs "matchup screen" when it comes, so that the expectations can tell it comes after the draft.
-- At tip-off logs the four players' places in the player list ("tipoff places a b c d", from
-- each player's attribute table) and special_heads ("tipoff heads a b c d").
-- Option "setup" (modtest gives every script the same options):
--   0 nothing more; 1 saves a last draft "1:r85 2:r86 3:- 4:-" at frame 1 (for Replay);
--   2 saves "team 2 lost" at frame 1 (for Loser first); 3 never presses Right, so every
--   drafter's cursor stays on the first player; 4 makes both sides play as the same team.
--   5 presses nothing after the teams are picked; 6 nothing after the draft has started;
--   7 as 6, and Pass at frame 6000 (the review page, once the timer has made every pick);
--   8 presses Shoot every 8 frames without end, as somebody in a hurry.
mod = { name = "Draft probe", options = { { id = "setup", values = { 0, 1, 2, 3, 4, 5, 6, 7, 8 }, default = 0 } } }
local gs, procs, atl, sh, tip, sel, inm, t1, t2, matchup
function on_load()
  gs, procs, atl, sh = nba.sym("GAMSTATE"), nba.sym("plyrproc_t"), nba.sym("ATL_t"), nba.sym("special_heads")
  sel, inm, t1, t2 = nba.sym("in_team_select"), nba.sym("inmatchup"), nba.sym("team1"), nba.sym("team2")
end
function on_frame(f)
  local setup = nba.option("setup")
  if f == 1 and setup == 1 then nba.save(nba.game .. "_draft_last.txt", "1:r85 2:r86 3:- 4:-\n") end
  if f == 1 and setup == 2 then nba.save(nba.game .. "_draft_loser.txt", "2\n") end
  for k = 1, 4 do
    if f == 1200 + 10 * k or f == 1400 + 10 * k then nba.press(k, "start", 4) end
    if f >= 2000 then
      local last = setup == 5 and 2480 or (setup == 6 or setup == 7) and 2560 or math.huge
      if setup == 8 then
        if f % 8 == 0 then nba.press(k, "shoot", 3) end
      elseif f < last then
        local at = f % 70
        if f % 20 == 0 and setup ~= 3 and (at < 35 or at > 58) then nba.press(k, "right", 3) end
        if at == 35 or at == 55 then nba.press(k, "shoot", 3) end
      elseif setup == 7 and f == 6000 and k == 1 then nba.press(k, "pass", 3) end
    end
  end
  if setup == 4 and f >= 2000 and not tip and nba.read16(sel) ~= 0 then nba.write16(t2, nba.read16(t1)) end
  if not matchup and nba.read16(inm) ~= 0 then matchup = true; nba.log("matchup screen") end
  if not tip and nba.read16(gs) == 3 then
    tip = true
    local s, h = {}, {}
    for k = 0, 3 do
      s[#s + 1] = tostring((nba.read32(nba.read32(procs + 32 * k) + 0x150) - atl) // 368)
      local v = nba.read16(sh + 16 * k)
      h[#h + 1] = tostring(v >= 0x8000 and v - 0x10000 or v)
    end
    nba.log("tipoff places " .. table.concat(s, " "))
    nba.log("tipoff heads " .. table.concat(h, " "))
  end
end
