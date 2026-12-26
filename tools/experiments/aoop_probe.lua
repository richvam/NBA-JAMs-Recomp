-- aoop_probe.lua - logs the flight of every pass to a player near his hoop (T.E., SE).
mod = { name = "Alley-oop probe" }
local gs, ballp, rcv, pnum, procs, objs
local PN, SEQ, JMP, OHD, OWN, TMD = 0x100, 0x170, 0x400, 0x390, 0x260, 0x2f0
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
local function s32(v) return v >= 0x80000000 and v - 0x100000000 or v end
function on_load() gs, ballp, rcv, pnum = nba.sym("GAMSTATE"), nba.sym("ballobj_p"), nba.sym("ballprcv_p"), nba.sym("ballpnum") end
local function obj(o)
  return s16(nba.read16(o + 0x90)), s16(nba.read16(o + 0xb0)), s16(nba.read16(o + 0xd0)),
         s32(nba.read32(o + 0x20)) / 65536, s32(nba.read32(o + 0x40)) / 65536, s32(nba.read32(o + 0x60)) / 65536
end
function on_frame(f)
  if nba.read16(gs) ~= 3 then return end
  local r = nba.read32(rcv)
  if r == 0 then return end
  local d = s16(nba.read16(r + OHD))
  if d > 400 then return end
  local b = nba.read32(ballp)
  local bx, by, bz, vx, vy, vz = obj(b)
  nba.log(string.format("f%d recv p%d ohpdist %d seq %d jmp %d tmdist %d | ball %d %d %d v %.2f %.2f %.2f owner %d",
    f, nba.read16(r + PN), d, nba.read16(r + SEQ), nba.read16(r + JMP), s16(nba.read16(r + TMD)), bx, by, bz, vx, vy, vz, s16(nba.read16(pnum))))
end
