-- hitboxes_hangtime.lua - fighting-game style boxes on the overlay, for NBA Hangtime (1.1, 1.3)
-- and Maximum Hangtime (1.3, 1.03). hitboxes.lua is the same for T.E. and Special Edition.
--
-- Everything is drawn from what the game itself tests, in its world units (X across the court,
-- Y up, negative, Z into the court). The source is the Hangtime repository: BACKUP/CODE113L is
-- NBA Hangtime 1.3, CODE111L is 1.1, CODE113M is Maximum Hangtime 1.3, SRC is what 1.03 has.
-- The code used here is the same in all of them, and the numbers were found in all four ROMs.
-- A world point is put on the screen as NDSP1.ASM (dma_objlst, PRJX2Z in WORLD.EQU) does it:
--   screen x = (X - (WORLDTLX + 200)) * (Z - 391) * 65 / 32768 + 200
--   screen y = Y - WORLDTLY + (Z - 894) * 3/8 + 70
-- Shown for each player (blue team 1, red team 2):
--   body box   plyr_chkpcollide (PLYR.ASM): two players bump when their boxes overlap, X within
--              1/4 of the image width of the center (5/16 for the small art), Z less than 26
--              apart (13 each). Half of all that with the babies power-up. Drawn from the top
--              of the player to his feet, with the Z depth as a box on the floor.
--   ball reach ball_chkpcollide (PLYR2.ASM): the ball touches a player when its center is within
--              3/8 of the image width in X and within a Z distance from his defense skill: tbl1,
--              or the larger tbl2 for a low, slow ball. The game checks the players in order and
--              takes tbl2 for everyone after the first whose tbl1 value is not 18, so in
--              practice only player 1 has the smaller reach; this is drawn as the game does it.
--              A steal is that touch during the steal move (and a roll on the steal skill).
--              Drawn on the floor, yellow, and filled while the steal move is on.
--   block      while a block or rebound is on, the ball must also be near the player's hand: X
--              within tbl4 of the image's second point, Z 6 closer. Filled in that smaller zone.
--   push reach seq_push (PLYR2.ASM): a push hits an opponent within 42 (the game's quick
--              distance, longer side + 3/8 of the shorter), up to 90 degrees to either side of
--              where the pusher faces. Drawn while the push move is on.
-- And the ball (green, its picture's box, with a line down to the floor) and both rims (cyan: the
-- ring of points ball_bbcollision tests the ball's center against, hoopl_t / hoopr_t, and a cross
-- in the middle; HOOPLX/HOOPRX, HOOPY, CZMID). The game is never changed.
mod = {
  name = "Hitboxes (Hangtime)",
  description = "Draws each player's body box, ball reach and push reach, the ball and the rims.",
  games = { "nbahangt", "nbamht" },
  options = {
    { id = "body", label = "Body boxes", type = "toggle", default = true },
    { id = "reach", label = "Ball and push reach", type = "toggle", default = true },
    { id = "ball", label = "Ball and rims", type = "toggle", default = true },
  },
}

-- object (DISP.EQU), image header (SYS.EQU) and player process (PLYR.EQU) fields, bit offsets
local OXVAL, OYVEL, OXPOS, OYPOS, OZPOS, OFLAGS, OCTRL = 0x80, 0x40, 0x90, 0xb0, 0xd0, 0xe0, 0xf0
local OSIZEX, OSIZEY, OIMG, ODATA, OXANI, OMISC = 0x130, 0x140, 0x170, 0x1c0, 0x1e0, 0x210
local IANI2X, IFLAGS = 0x90, 0xc0
local P_ATTRIB, P_SEQ, P_SEQFLGS = 0x150, 0x170, 0x180
local P_DIR                          -- 3D0h, but 430h in Maximum Hangtime 1.03 (see on_load)
local PAT_DEFSKILL = 0x50
local STEAL_SEQ, PUSH_SEQ = 46, 47
local BLOCKREB, FLIPH, NOSCALE = 1 << 6, 1 << 4, 1 << 12
local tbl1 = { [0] = 18, 19, 20, 20, 20, 20, 20, 21, 22, 23, 24, 25 }
local tbl2 = { [0] = 32, 33, 34, 35, 35, 35, 35, 36, 37, 38, 39, 40 }
local tbl4 = { [0] = 14, 15, 15, 15, 15, 15, 15, 16, 17, 18, 19, 20 }
local GZBASE, GND_Y = 894, 70
local HOOP_X, HOOP_Y, HOOP_Z = 367, -128, 1144
local RIM = { { 8, 0 }, { 6, 6 }, { 3, 8 }, { 0, 9 }, { -3, 8 }, { -6, 6 },
              { -8, 0 }, { -6, -6 }, { -3, -8 }, { 0, -9 }, { 3, -8 }, { 6, -6 } }
local TEAM = { 0x40a0ff, 0xff5050 }

local gs, objs, procs, wx, wy, ballp, baby

function on_load()
  gs, objs, procs = nba.sym("GAMSTATE"), nba.sym("plyrobj_t"), nba.sym("plyrproc_t")
  wx, wy, ballp, baby = nba.sym("WORLDTLX"), nba.sym("WORLDTLY"), nba.sym("ballobj_p"), nba.sym("pup_baby")
  -- seq_push starts with: move *a13(plyr_dir),a3 / move *a13(plyr_o1dist),a14 / subi 42,a14
  local at = nba.rom_find({ 0xB5A3, -1, 0xB5AE, -1, 0x0BEE, 0xFFD5 }, nil, 1)[1]
  P_DIR = at and nba.rom_read16(at + 16)
  if not (gs and objs and procs and wx and wy and ballp and P_DIR) then
    gs = nil
    nba.log("hitboxes_hangtime: not available on this game")
  end
end

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
local function s32(v) return v >= 0x80000000 and v - 0x100000000 or v end
local function round(v) return math.floor(v + 0.5) end

-- The picture on the screen is older than the memory read here: the game builds its display list
-- from the objects, draws it into a hidden page and shows that page later. The 4:3 picture is 2
-- frames behind, the widescreen one 1, or 2 when the game skipped drawing (measured: the rims and
-- the ball then stay within about a pixel in pans and passes). So the last two frames' boxes are
-- kept, and nba.picture says which picture each is for. The last numbers of a line or rect are its depths (see scr).
local lists, now = {}, {}
local function line(x1, y1, x2, y2, color, k1, k2) now[#now + 1] = { nba.line, x1, y1, x2, y2, color, k1, k2 } end
local function rect(x, y, w, h, color, filled, k) now[#now + 1] = { nba.rect, x, y, w, h, color, filled, k } end

local function show()
  for age = 1, 2 do
    nba.picture(age)
    for _, d in ipairs(lists[age] or {}) do d[1](table.unpack(d, 2, 8)) end
  end
  nba.picture()
  lists, now = { now, lists[1] }, {}
end

local camx, camy
-- third: the depth, the pixels the point moves when the camera moves one. In widescreen the camera
-- stops earlier at the ends of the court, and the program moves the drawings by it.
local function scr(x, y, z)
  local zz = math.max(z - GZBASE, 0)
  local k = (z - 391) * 65 / 32768
  return round((x - camx) * k + 200), round(y - camy + zz * 3 / 8 + GND_Y), k
end

-- a box on the floor (Y = 0) from X x1..x2, Z z1..z2, as four lines (it is a trapezoid)
local function floor_box(x1, x2, z1, z2, color)
  local ax, ay, k1 = scr(x1, 0, z1); local bx, by = scr(x2, 0, z1)
  local cx, cy, k2 = scr(x2, 0, z2); local dx, dy = scr(x1, 0, z2)
  line(ax, ay, bx, by, color, k1, k1); line(bx, by, cx, cy, color, k1, k2)
  line(cx, cy, dx, dy, color, k2, k2); line(dx, dy, ax, ay, color, k2, k1)
end

local function floor_fill(x1, x2, z1, z2, color)
  local ax, ay = scr(x1, 0, z1); local bx, by = scr(x2, 0, z2)
  local _, _, k = scr(x1, 0, (z1 + z2) / 2)
  rect(ax, ay, math.max(bx - ax, 1), math.max(by - ay, 1), color, true, k)
end

-- how large the display draws an object at its depth, across and down (its scale table has one
-- entry of 64 bits for 16 units of Z; 100h = full size, larger = smaller)
local function scale(o)
  local t = nba.read32(o + ODATA)
  if t == 0 or nba.read16(o + OFLAGS) & NOSCALE ~= 0 then return 1, 1 end
  local z = math.max(s16(nba.read16(o + OZPOS)) + s16(nba.read16(o + OMISC)) - GZBASE, 0)
  local v = nba.read32(t + ((z >> 4) << 6))
  local x, y = v & 0xffff, v >> 16
  return x > 0 and 256 / x or 1, y > 0 and 256 / y or 1
end

local function draw_body(o, x, y, z, w, color)
  local img = nba.read32(o + OIMG)
  if img ~= 0 and nba.read16(img + IFLAGS) >= 0x8000 then w = w + w // 4 end   -- small art
  local rz = 13
  if baby and nba.read16(baby) ~= 0 then w = w // 2; rz = 6.5 end
  local hw = w // 4
  local _, sy = scale(o)
  local lx, ty, k = scr(x - hw, y, z)
  local rx = scr(x + hw, y, z)
  rect(lx, ty, math.max(rx - lx, 1), math.max(round(nba.read16(o + OSIZEY) * sy), 1), color, false, k)
  floor_box(x - hw, x + hw, z - rz, z + rz, color)
end

local function draw_reach(o, p, x, z, w, r, def)
  local hw = w // 2 - w // 8
  floor_box(x - hw, x + hw, z - r, z + r, 0x80ffff00)
  local seq, img = nba.read16(p + P_SEQ), nba.read32(o + OIMG)
  if seq == STEAL_SEQ then
    floor_box(x - hw, x + hw, z - r, z + r, 0xffff00)
    floor_fill(x - hw, x + hw, z - r, z + r, 0x50ffff00)
  elseif nba.read16(p + P_SEQFLGS) & BLOCKREB ~= 0 and img ~= 0 then
    local hand = s16(nba.read16(img + IANI2X))
    if nba.read16(o + OCTRL) & FLIPH ~= 0 then hand = nba.read16(img) - 1 - hand end
    hand = s16(nba.read16(o + OXPOS)) + hand
    local x1, x2 = math.max(hand - tbl4[def], x - hw), math.min(hand + tbl4[def], x + hw)
    if x1 < x2 then
      floor_box(x1, x2, z - r + 6, z + r - 6, 0xffff00)
      floor_fill(x1, x2, z - r + 6, z + r - 6, 0x50ffff00)
    end
  end
  if seq == PUSH_SEQ then
    local a0 = nba.read16(p + P_DIR) * math.pi / 64
    local px, py, pk = scr(x, 0, z)
    local lastx, lasty, lastk = px, py, pk
    for i = -6, 6 do
      local a = a0 + i * math.pi / 12
      local dx, dz = math.sin(a), -math.cos(a)
      local ax, az = math.abs(dx), math.abs(dz)
      local d = 42 / (math.max(ax, az) + math.min(ax, az) * 3 / 8)
      local qx, qy, qk = scr(x + d * dx, 0, z + d * dz)
      line(lastx, lasty, qx, qy, 0xff80ff, lastk, qk)
      lastx, lasty, lastk = qx, qy, qk
    end
    line(lastx, lasty, px, py, 0xff80ff, lastk, pk)
  end
end

local function draw_ball(b)
  local ani = s32(nba.read32(b + OXANI)) / 65536
  local x = s32(nba.read32(b + OXVAL)) / 65536 + ani
  local y, z = s16(nba.read16(b + OYPOS)), s16(nba.read16(b + OZPOS))
  local kx, ky = scale(b)
  local w, h = round(nba.read16(b + OSIZEX) * kx), round(nba.read16(b + OSIZEY) * ky)
  local bx, by, k = scr(x, y, z)
  bx = bx - math.floor(ani)                    -- the display takes the image's own offset off again
  local _, floor = scr(x, 0, z)
  rect(bx, by, math.max(w, 1), math.max(h, 1), 0x40ff40, false, k)
  if floor > by + h then line(bx + w // 2, by + h, bx + w // 2, floor, 0x8040ff40, k, k) end
end

local function draw_rim(hx)
  local px, py, pk = scr(hx + RIM[12][1], HOOP_Y, HOOP_Z + RIM[12][2])
  for _, c in ipairs(RIM) do
    local qx, qy, qk = scr(hx + c[1], HOOP_Y, HOOP_Z + c[2])
    line(px, py, qx, qy, 0x00ffff, pk, qk)
    px, py, pk = qx, qy, qk
  end
  local cx, cy, k = scr(hx, HOOP_Y, HOOP_Z)
  line(cx - 2, cy, cx + 2, cy, 0x00ffff, k, k); line(cx, cy - 2, cx, cy + 2, 0x00ffff, k, k)
end

local function work_out()
  camx = s16(nba.read16(wx + 16)) + 200
  camy = s16(nba.read16(wy + 16))
  local b = nba.read32(ballp)
  local r = 18
  if b ~= 0 and s16(nba.read16(b + OYPOS)) >= -28 and math.abs(s32(nba.read32(b + OYVEL))) <= 0xC000 then r = 35 end
  for k = 0, 3 do
    local o, p = nba.read32(objs + 32 * k), nba.read32(procs + 32 * k)
    if o ~= 0 and p ~= 0 then
      local x = s16(nba.read16(o + OXPOS)) + s16(nba.read16(o + OXANI + 16))
      local y, z, w = s16(nba.read16(o + OYPOS)), s16(nba.read16(o + OZPOS)), nba.read16(o + OSIZEX)
      local at = nba.read32(p + P_ATTRIB)
      local def = at ~= 0 and math.min(nba.read16(at + PAT_DEFSKILL), 11) or 5
      r = (r == 18 and tbl1 or tbl2)[def]
      if nba.option("body") then draw_body(o, x, y, z, w, TEAM[k < 2 and 1 or 2]) end
      if nba.option("reach") then draw_reach(o, p, x, z, w, r, def) end
    end
  end
  if nba.option("ball") then
    if b ~= 0 then draw_ball(b) end
    draw_rim(0x2000 - HOOP_X); draw_rim(0x2000 + HOOP_X)
  end
end

function on_frame()
  if not gs then return end
  if nba.read16(gs) == 3 then work_out() end
  show()
end
