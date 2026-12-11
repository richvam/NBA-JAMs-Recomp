-- aoop_service.lua - for aoop_service.expect: applies the alley-oop service patch (T.E. 4.0 and SE 5.02)
-- and, in a CPU game, sends jump commands to a player who is on the floor.
mod = { name = "Alley-oop service test", games = { "nbajam", "nbajamte", "nbajamse" } }
local aoop, gs, procs
local JMP, SEQ = 0x400, 0x170
local tried, jumped = 0, 0
function on_load()
  gs, procs = nba.sym("GAMSTATE"), nba.sym("plyrproc_t")   -- before the patch: the symbol file is chosen by the ROM's checksum
  aoop = nba.include("lib/aoop.lua")
  nba.log(aoop.install() and "patch installed" or "patch refused")
end
function on_frame(f)
  if nba.read16(gs) ~= 3 then return end
  local p = (f // 400) % 4
  local pr = nba.read32(procs + 32 * p)
  if f % 400 == 0 and nba.read16(pr + JMP) == 0 then aoop.jump(p); tried = tried + 1 end
  if f % 400 == 5 and tried > jumped then
    if nba.read16(pr + JMP) > 0 or aoop.pending() == false then jumped = jumped + 1; nba.log(string.format("player %d jump started: jmpcnt %d seq %d", p, nba.read16(pr + JMP), nba.read16(pr + SEQ))) end
  end
  if f % 400 == 6 and aoop.pending() then nba.log("command still pending: the hook did not run") end
end
