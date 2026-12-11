-- spin_force.lua - for spin_move.expect: makes a player who is running with the ball throw
-- elbows (the game's ELBO2 sequence, what a double tap of turbo starts), through the alley-oop
-- service module, so that the test does not wait for the computer players to do it. A
-- computer player may pass or shoot in the same turn; then it is tried again later. After a
-- spin, the same player is made to do it again within 2 seconds if he runs with the ball
-- again: that one must be elbows (Hangtime's rule, which spin_move.lua copies).
mod = { name = "Spin scene", games = { "nbajam", "nbajamte", "nbajamse" } }
local ELBO = { nbajam = 49, nbajamte = 57, nbajamse = 57 }
local ELBO2 = { nbajam = 50, nbajamte = 58, nbajamse = 58 }
local RUNDRIB, SEQ, OWN = 15, 0x170, 0x260
local gs, procs, aoop
local last, count, run, sent, again, elbo = 0, 0, { 0, 0, 0, 0 }, nil, nil, nil
function on_load()
  gs, procs = nba.sym("GAMSTATE"), nba.sym("plyrproc_t")
  aoop = nba.include("lib/aoop.lua")
  if not aoop.install() then aoop = nil end
end
function on_frame(f)
  if not aoop or nba.read16(gs) ~= 3 then return end
  for p = 0, 3 do
    local r = nba.read32(procs + 32 * p)
    run[p + 1] = (nba.read16(r + OWN) == 1 and nba.read16(r + SEQ) == RUNDRIB) and run[p + 1] + 1 or 0
  end
  if elbo then                                         -- the mod's elbows, a frame or two after the double tap
    if nba.read16(nba.read32(procs + 32 * elbo.p) + SEQ) == ELBO[nba.game] then
      nba.log(string.format("scene: player %d is in the elbow sequence, frame %d", elbo.p, f)); elbo = nil
    elseif f - elbo.f > 4 then elbo = nil end
  end
  if sent then
    local s = nba.read16(nba.read32(procs + 32 * sent.p) + SEQ)
    if s ~= RUNDRIB or f - sent.f > 2 then
      if s == ELBO2[nba.game] then
        nba.log(string.format("scene: player %d throws elbows while running%s, frame %d", sent.p, sent.again and " again" or "", sent.f))
        if not sent.again then count = count + 1; again = { p = sent.p, f = sent.f } else elbo = { p = sent.p, f = f } end
      end
      sent = nil
    end
    return
  end
  if again and f - again.f < 110 then
    if f - again.f > 45 and run[again.p + 1] >= 2 and aoop.seq(again.p, ELBO2[nba.game]) then sent = { p = again.p, f = f, again = true }; again = nil end
    return
  end
  again = nil
  if f - last < 500 or count >= 4 then return end
  for p = 0, 3 do
    if run[p + 1] >= 4 and aoop.seq(p, ELBO2[nba.game]) then
      sent, last = { p = p, f = f }, f
      return
    end
  end
end
