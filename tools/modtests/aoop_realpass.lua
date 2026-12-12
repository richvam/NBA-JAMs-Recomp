-- aoop_realpass.lua - for alley_oop_realpass.expect: an alley-oop from a real press of the pass
-- button by player 1 (a human player), not a pass the script makes up. Every 600 frames of play,
-- when player 1 has the ball: his teammate is put 100 units from the rival basket, player 1 300
-- units out, the other team far away; 6 frames later the script presses pass for player 1, on
-- even scenes with turbo held too (the "Pass with turbo held" option needs it).
mod = { name = "Alley-oop real pass", games = { "nbajam", "nbajamte", "nbajamse" } }
local gs, procs, objs
local OWN, OHX = 0x260, 0x2d0
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
function on_load()
  gs, procs, objs = nba.sym("GAMSTATE"), nba.sym("plyrproc_t"), nba.sym("plyrobj_t")
end
local last, count, stage = 0, 0, nil
local function put(p, x, z)
  local o = nba.read32(objs + 32 * p)
  nba.write16(o + 0x90, x & 0xffff); nba.write16(o + 0xd0, z & 0xffff)
end
function on_frame(f)
  if nba.read16(gs) ~= 3 then return end
  if stage then
    if f - stage.f == 6 then
      local turbo = count % 2 == 0
      nba.press(1, turbo and { "pass", "turbo" } or "pass", 6)
      nba.log(string.format("scene: player 1 presses pass%s at frame %d", turbo and " with turbo" or "", f))
      stage = nil
    end
    return
  end
  if f - last < 600 or count >= 6 or f % 60 >= 14 then return end   -- clear of modtest's shoot presses (20-23)
  local r = nba.read32(procs)
  if s16(nba.read16(r + OWN)) == 1 and nba.read16(r + 0x400) == 0 then
    local hx = s16(nba.read16(r + OHX))
    local side = hx > 8200 and -1 or 1
    put(1, hx + side * 100, 1170)
    put(0, hx + side * 300, 1100)
    for t = 2, 3 do put(t, hx + side * 500 + 30 * t, 1250 - 60 * (t % 2)) end
    last, count = f, count + 1
    stage = { f = f }
  end
end
