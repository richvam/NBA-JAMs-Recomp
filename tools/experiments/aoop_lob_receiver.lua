mod = { name = "Alley-oop experiment 2" }
local gs, ballp, rcv, pnum, pst
local PN, SEQ, JMP, OHD, OHX = 0x100, 0x170, 0x400, 0x390, 0x2d0
local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
local function w32(a, v) nba.write32(a, math.floor(v * 65536) & 0xffffffff) end
function on_load() gs, ballp, rcv, pnum, pst = nba.sym("GAMSTATE"), nba.sym("ballobj_p"), nba.sym("ballprcv_p"), nba.sym("ballpnum"), nba.sym("PSTATUS") end
local prev_owner, lob, n_lob = -1, nil, 0
local GRAV = 0x2600 / 65536
local N, J = tonumber(os and 0 or 0) or 0, 0
N, J = 46, 20
function on_frame(f)
  if nba.read16(gs) ~= 3 then lob = nil return end
  local r, b = nba.read32(rcv), nba.read32(ballp)
  local owner = s16(nba.read16(pnum))
  if not lob and r ~= 0 and owner < 0 and prev_owner >= 0 and n_lob < 8 then
    local d = s16(nba.read16(r + OHD))
    if d < 260 and nba.read16(r + JMP) == 0 then
      local hx = s16(nba.read16(r + OHX))
      local bx, by, bz = s16(nba.read16(b + 0x90)), s16(nba.read16(b + 0xb0)), s16(nba.read16(b + 0xd0))
      local dirx = bx < hx and -1 or 1
      local tx, ty, tz = hx + dirx * 22, -140, 1170
      w32(b + 0x20, (tx - bx) / N); w32(b + 0x60, (tz - bz) / N)
      w32(b + 0x40, (ty - by) / N - 0.5 * GRAV * N)
      lob = { start = f, p = nba.read16(r + PN), dirx = dirx, hx = hx, tx = tx, pressed = false, saved = nba.read16(pst), r = r }
      n_lob = n_lob + 1
      nba.write16(pst, lob.saved | (1 << lob.p))
      nba.write16(r + 0x230, 0); nba.write32(rcv, 0)
      nba.log(string.format("LOB f%d to p%d hoopx %d tx %d from %d,%d,%d (pstatus %x)", f, lob.p, hx, tx, bx, by, bz, lob.saved))
    end
  end
  if lob then
    local k, p = f - lob.start, lob.p
    local po = nba.read32(nba.sym("plyrobj_t") + 32 * p)
    local px, py, pz = s16(nba.read16(po + 0x90)), s16(nba.read16(po + 0xb0)), s16(nba.read16(po + 0xd0))
    local keys = {}
    if owner ~= p then
      if px < lob.tx - 8 then keys[#keys + 1] = "right" elseif px > lob.tx + 8 then keys[#keys + 1] = "left" end
      if pz < 1165 then keys[#keys + 1] = "down" elseif pz > 1175 then keys[#keys + 1] = "up" end
      keys[#keys + 1] = "turbo"
      if k == N - J then keys = { "shoot" } end
      if k == N - J + 1 then keys = { "shoot" } end
    else
      keys = { "shoot" }
    end
    if #keys > 0 then nba.press(p + 1, keys, 1) end
    if k % 2 == 0 or owner == p then nba.log(string.format("  +%d ball %d %d %d owner %d | p%d x %d y %d z %d seq %d jmp %d %s", k, s16(nba.read16(b + 0x90)), s16(nba.read16(b + 0xb0)), s16(nba.read16(b + 0xd0)),
      owner, p, px, py, pz, nba.read16(lob.r + SEQ), nba.read16(lob.r + JMP), table.concat(keys, "+"))) end
    if k > 110 then nba.write16(pst, lob.saved); lob = nil end
  end
  prev_owner = owner
end
