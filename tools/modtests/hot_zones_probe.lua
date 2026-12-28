-- hot_zones_probe.lua - loaded next to hot_zones.lua by hot_zones.expect. Whenever P1 stands
-- with the ball it puts him on his spot and holds shoot for a jump shot. For each shot that leaves his hands it logs what the game's shot code
-- decided: "shot n: good" or "shot n: miss" (shot_percentage, set to 1 before the draw and to 0
-- for a miss), and after 15 shots "bonus holds" when 13 or more were good (measured: 32 of 33
-- with the bonus, 10 of 22 with the added 800 patched to 0). Practice, one player alone,
-- brings the ball back to P1 each time.
mod = { name = "Hot zone shots", games = { "nbamht" } }
local gs, procs, objs, pnum, pct, shooter
local X, Z = 8328, 1080                      -- P1's spot with the players that PLAY=1 picks
local stage, t, shots, good = "wait", 0, 0, 0
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
function on_load()
  gs, procs, objs = nba.sym("GAMSTATE"), nba.sym("plyrproc_t"), nba.sym("plyrobj_t")
  pnum, pct, shooter = nba.sym("ballpnum"), nba.sym("shot_percentage"), nba.sym("ballpnumshot")
end
function on_frame(f)
  if nba.read16(gs) ~= 3 then stage = "wait"; return end
  local p, o = nba.read32(procs), nba.read32(objs)
  if p == 0 or o == 0 then return end
  local has, up = s16(nba.read16(p + 0x260)) > 0, nba.read16(p + 0x400) ~= 0
  if stage == "wait" and has and not up then stage, t = "place", 0 end
  if stage == "place" then
    t = t + 1
    if not has then stage = "wait"; return end
    if not up then
      nba.write16(o + 0x90, X - s16(nba.read16(o + 0x1f0))); nba.write16(o + 0xd0, Z)
      for k = 2, 3 do
        local r = nba.read32(objs + 32 * k)
        if r ~= 0 then nba.write16(r + 0x90, 0x2000 - 300); nba.write16(r + 0xd0, 1000 + 100 * (k - 1)) end
      end
    end
    if t == 20 then nba.press(1, "shoot", 24); nba.write16(pct, 7) end
    if t > 20 and up then stage, t = "air", 0 elseif t > 90 then stage = "wait" end
  elseif stage == "air" then
    t = t + 1
    if not has then
      local v = nba.read16(pct)
      if s16(nba.read16(shooter)) == 0 and v <= 1 then
        shots = shots + 1; good = good + v
        nba.log(string.format("shot %d: %s (%d good) at %d", shots, v == 1 and "good" or "miss", good, f))
        if shots == 15 then nba.log(good >= 13 and "bonus holds" or "bonus missing") end
        stage = "wait"
      elseif t > 60 then stage = "wait" end
    elseif t > 90 then stage = "wait" end
  end
end
