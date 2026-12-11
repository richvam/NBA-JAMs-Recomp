-- lib/aoop.lua - the alley-oop service module for NBA JAM, T.E. 4.0 and SE 5.02 (tools/romhack/).
--
--   local aoop = nba.include("lib/aoop.lua")
--   aoop.install()          -- in on_load, AFTER any nba.sym calls (the symbol file is chosen by the ROM's
--                           -- checksum, so a patched ROM finds none): puts the module into the ROM; false when this ROM is
--                           -- not the one the patch was made for (nothing is changed then)
--   aoop.jump(p)            -- player p (0-3) starts a jump, as if he pressed shoot
--   aoop.seq(p, n)          -- player p plays animation sequence n
-- The command is done by that player's own process on his next turn (the same frame).
-- Several mods may use it (alley_oop.lua, spin_move.lua): the first install puts it in, the
-- others find it there. They share one mailbox: a command waits until the last one is done.
local aoop = { installed = false }

local patches = { nba.include("lib/aoop_patch_te.lua"), nba.include("lib/aoop_patch_se.lua"), nba.include("lib/aoop_patch_jam.lua") }
local patch

local function matches(pt, which)
  for _, r in ipairs(pt.runs) do
    for i, w in ipairs(r[which]) do
      if nba.rom_read16(r.addr + (i - 1) * 16) ~= w then return false end
    end
  end
  return true
end

function aoop.install()
  if aoop.installed then return true end
  for _, pt in ipairs(patches) do
    if matches(pt, "new") then patch = pt; aoop.installed = true; return true end   -- another mod put it in already
    if matches(pt, "old") then patch = pt break end
  end
  if not patch then
    nba.log("alley-oop: this ROM is not NBA JAM, T.E. 4.0 or SE 5.02; not changed")
    return false
  end
  for _, r in ipairs(patch.runs) do
    for i, w in ipairs(r.new) do nba.rom_write16(r.addr + (i - 1) * 16, w) end
  end
  aoop.installed = true
  return true
end

local function send(cmd, p, arg)
  if nba.read16(patch.syms.aoop_cmd) ~= 0 then return false end   -- another command is still waiting
  nba.write16(patch.syms.aoop_pnum, p)
  nba.write16(patch.syms.aoop_arg, arg or 0)
  nba.write16(patch.syms.aoop_cmd, cmd)
  return true
end
function aoop.jump(p) return send(1, p) end       -- false: another command is still waiting; try next frame
function aoop.seq(p, n) return send(2, p, n) end
function aoop.pending() return nba.read16(patch.syms.aoop_cmd) ~= 0 end

return aoop
