-- league_seed.lua - loaded with fantasy_draft.lua by fantasy_league.expect.
-- At frame 1 saves a ladder left in the middle with a whole league's pairs, as fantasy_draft.lua
-- writes it: slot 1, Stacey Augmon and Danny Manning (places 1, 0), Dallas (team 5) beaten;
-- Detroit (team 7) drafted Scottie Pippen and John Stockton (places 9, 86), every other team
-- Karl Malone and Charles Barkley (85, 66).
mod = { name = "League seed" }
function on_frame(f)
  if f == 1 then
    local s = { "league" }
    for t = 0, 26 do if t ~= 20 then s[#s + 1] = t .. (t == 7 and "=r9,r86" or "=r85,r66") end end
    nba.save(nba.game .. "_ladder_1.txt", "picks 1:r1 2:r0 3:- 4:-\nside 1\nmask 32\ngames 1\n" .. table.concat(s, " ") .. "\n")
  end
end
