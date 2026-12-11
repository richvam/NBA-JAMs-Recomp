-- spin_move.lua - Hangtime's spin move in NBA JAM (1993), Tournament Edition 4.0 and SE 5.02.
--
-- In Hangtime a player with the ball who throws elbows while running spins past his man
-- instead. This mod does the same in the older games: tap turbo twice quickly while running
-- with the ball (the game's elbow move) and he spins, with Hangtime's own animation frames.
--
-- The frames are read from the NBA Hangtime ROMs, which must be in the roms folder too
-- (nbahangt.zip): 40 pictures, made 17% smaller to fit the older games' players and put into
-- their colours. The mod adds them to the graphics in memory and puts a spin sequence into
-- the program ROM in memory, in the place of the elbow sequence a double tap of turbo starts
-- (ELBO2), with a 7-word end routine that goes back to running with the ball, as Hangtime's.
-- As in Hangtime, a double tap while standing still, or within 2 seconds of a spin, throws
-- elbows: the mod starts the game's other elbow sequence then, through the alley-oop service
-- module (lib/aoop.lua). Both players of an online game need the mod on. Switched off in the
-- Lua mods menu before the game starts, nothing is changed.
mod = {
  name = "Spin move",
  description = "Double-tap turbo while running with the ball to spin past your man, with Hangtime's frames (needs the NBA Hangtime ROMs; NBA JAM 1993, T.E. 4.0 and SE 5.02).",
  games = { "nbajam", "nbajamte", "nbajamse" },
  options = { nba.include("lib/records.lua").OPTION },
}

-- each game's sequence table, plyr_setseq, the elbow and run-dribble sequences, and free program ROM
local GAMES = {
  nbajamte = { pseq = 0xFF8E4590, setseq = 0xFF87F7C0, elbo = 57, elbo2 = 58, rundrib = 15, free = 0xFFD074E0 },
  nbajamse = { pseq = 0xFF8F9D80, setseq = 0xFF895A60, elbo = 57, elbo2 = 58, rundrib = 15, free = 0xFFDEE190 },
  nbajam   = { pseq = 0xFF8A9C90, setseq = 0xFF861580, elbo = 49, elbo2 = 50, rundrib = 15, free = 0xFFFBB8E0 },
}
local ELBO_FLAGS = 0x280C                   -- the elbow sequences' flags (NOJUMP | NOMV | NOSTEAL | NOJOY): checked before the change
local SCALE = 0.83                          -- Hangtime's players are about 17% taller
local TICKS = 2                             -- each frame shows for 2 ticks, as in Hangtime
local COOLDOWN = 120                        -- no second spin within 2 seconds (Hangtime's rule)
local FLAGS = (1 << 2) | (1 << 11) | (1 << 12) | (1 << 13)   -- NOJUMP | NOSTEAL | NOCOLLP | NOJOY, as Hangtime's spinmove_t

-- Hangtime pixel value (7 bits) -> palette entry of the player's own palette, colour role by
-- colour role: skin to his skin, uniform to his uniform, trim to his trim (so a player keeps
-- his own skin tone and team colours), fixed whites to the fixed whites. Within each role the
-- shades are spread as the game's own dribble frames use them, so the spin is neither lighter
-- nor darker than his other frames (Hangtime's dark brown outline counts as skin). Made by
-- comparing the games' frames and palettes; NBA JAM (1993) has its own table, because its
-- entries 244-247 are fixed colours, not team trim.
local MAPS = {
  te = { [0] = 0,
    148,154,160,160,171,171,171,171,171,171,172,177,177,177,181,181,181,188,188,188,193,193,193,193,193,193,193,193,203,196,203,209,
    209,209,209,209,209,209,220,220,220,220,220,220,220,220,220,229,229,229,234,238,239,239,239,239,239,239,240,240,240,240,241,241,
    242,242,243,244,23,39,44,45,46,48,48,50,53,54,54,58,61,62,64,70,75,80,88,96,101,109,110,116,248,250,251,251,
    252,252,253,253,253,254,254,254,254,239,239,239,240,240,241,241,242,242,243,246,239,239,240,240,241,241,241,242,242,243,224 },
  jam = { [0] = 0,
    148,154,160,160,171,171,171,171,171,171,172,177,177,177,181,181,181,188,188,188,193,193,193,193,193,193,193,193,203,196,203,209,
    209,209,209,209,209,209,220,220,220,220,220,220,220,220,220,229,229,229,234,238,239,239,239,239,239,239,239,240,240,240,240,241,
    241,242,242,243,23,39,44,45,46,48,48,50,53,54,54,58,61,62,64,70,75,80,87,96,100,108,110,114,248,250,251,251,
    252,252,253,253,253,254,254,254,254,239,239,239,240,240,240,241,241,242,242,243,239,239,239,240,240,240,241,241,242,242,224 },
}
local MAP

local SEQ = 0x170
local OXVEL, OZVEL, OXPOS, OZPOS, OXANI = 0x20, 0x60, 0x90, 0xd0, 0x1f0
local MINX, MAXX, MINZ, MAXZ = 0x2000 - 337, 0x2000 + 337 - 9, 1000 + 8, 1379 + 10 - 6   -- the court, as the game's joystick code keeps it
local HT = "nbahangt"

local g, aoop, gs, procs, objs, guard
local state = {}

local function s16(v) return v >= 0x8000 and v - 0x10000 or v end
local function hw(a) return s16(nba.other_read16(HT, a)) end

-- one Hangtime picture -> a smaller T.E. picture in T.E. colours (8 bits a pixel, uncompressed)
local function convert(img)
  local w, h, px = nba.other_image(HT, img)
  if not w then return nil, h end
  local nw, nh = math.max(1, math.floor(w * SCALE + 0.5)), math.max(1, math.floor(h * SCALE + 0.5))
  local rows = {}
  for y = 0, nh - 1 do
    local sy = math.min(h - 1, math.floor((y + 0.5) / SCALE))
    local row = {}
    for x = 0, nw - 1 do
      local sx = math.min(w - 1, math.floor((x + 0.5) / SCALE))
      row[x + 1] = MAP[px:byte(sy * w + sx + 1) & 0x7f] or 0
    end
    rows[y + 1] = string.char(table.unpack(row))
  end
  return { w = nw, h = nh, data = table.concat(rows) }
end

local function sc(v) return v == -200 and v or math.floor(v * SCALE + 0.5) end

-- program ROM writer, in free space only
local at, limit
local function put(v) nba.rom_write16(at, v & 0xffff); at = at + 16 end
local function put32(v) put(v & 0xffff); put((v >> 16) & 0xffff) end
local function free(a, words)
  for i = 0, words - 1 do if nba.rom_read16(a + i * 16) ~= 0xffff then return false end end
  return true
end

local function build()
  local spin = nba.other_sym(HT, "spinmove_t")
  if not spin then return nil, "no symbols for this NBA Hangtime ROM (mods/sym)" end
  -- the 8 direction scripts: frames (WLW count,image,flags) between code calls (WL -1,func)
  local dirs, uniq, order = {}, {}, {}
  for d = 0, 7 do
    local a, fr = nba.other_read32(HT, spin + 48 + 32 * d), {}
    for _ = 1, 200 do
      local c = nba.other_read16(HT, a)
      if c == 0 then break end
      if c == 0xffff then a = a + 48
      else
        local img = nba.other_read32(HT, a + 16)
        fr[#fr + 1] = { img = img, flags = nba.other_read16(HT, a + 48) }
        if not uniq[img] then uniq[img] = true; order[#order + 1] = img end
        a = a + 64
      end
    end
    dirs[d] = fr
  end
  -- a T.E. body picture's header is the model for the fields we do not set (its palette)
  local run = nba.rom_read32(g.pseq + 32 * g.rundrib)
  local model = nba.rom_read32(nba.rom_read32(run + 48) + 16)
  local hdr_words = 17                                    -- up to IANI3ID (0x100)
  local need = #order * hdr_words + 8 * (40 * 4 + 1) + 19 + 7
  at, limit = g.free, g.free + need * 16
  if not free(g.free, need) then return nil, "the program ROM space for the spin is not free" end
  -- the pictures and their headers
  local hdr = {}
  local goff = (nba.gfx_end() + 15) & ~15
  for _, img in ipairs(order) do
    local p, why = convert(img)
    if not p then return nil, "Hangtime picture " .. string.format("%08X", img) .. ": " .. why end
    if goff + #p.data > nba.gfx_capacity() then return nil, "no room for more graphics" end
    local isag = nba.gfx_add(goff, p.data)
    goff = (goff + #p.data + 15) & ~15
    hdr[img] = at
    local m = {}
    for i = 0, hdr_words - 1 do m[i] = nba.rom_read16(model + i * 16) end
    m[0], m[1] = p.w, p.h
    m[2], m[3] = sc(hw(img + 0x20)) & 0xffff, sc(hw(img + 0x30)) & 0xffff
    m[4], m[5] = isag & 0xffff, (isag >> 16) & 0xffff
    m[6] = m[6] & ~0x7080                                 -- ICTRL: 8 bits a pixel, not compressed
    m[9], m[10], m[11] = sc(hw(img + 0x90)) & 0xffff, sc(hw(img + 0xa0)) & 0xffff, hw(img + 0xb0) & 0xffff
    m[12] = (m[12] & ~0x4000) | (nba.other_read16(HT, img + 0xc0) & 0x4000)
    m[13], m[14], m[15] = sc(hw(img + 0xd0)) & 0xffff, sc(hw(img + 0xe0)) & 0xffff, hw(img + 0xf0) & 0xffff
    m[16] = nba.other_read16(HT, img + 0x100)
    for i = 0, hdr_words - 1 do put(m[i]) end
  end
  -- the scripts
  local script = {}
  for d = 0, 7 do
    script[d] = at
    for _, f in ipairs(dirs[d]) do put(TICKS); put32(hdr[f.img]); put(f.flags) end
    put(0)
  end
  -- the end routine: clr a14 / move a14,*a13(plyr_dribmode) / movk RUNDRIB_SEQ,a0 / ja plyr_setseq
  local code = at
  put(0x57CE); put(0xB1CD); put(0x0210); put(0x1800 | (g.rundrib << 5)); put(0xC080); put32(g.setseq)
  -- the table, and entry 0 of the sequence table
  local tab = at
  put(FLAGS); put32(code)
  for d = 0, 7 do put32(script[d]) end
  assert(at <= limit)
  nba.rom_write32(g.pseq + 32 * g.elbo2, tab)
  return #order
end

function on_load()
  g = GAMES[nba.game]
  MAP = nba.game == "nbajam" and MAPS.jam or MAPS.te
  gs, procs, objs = nba.sym("GAMSTATE"), nba.sym("plyrproc_t"), nba.sym("plyrobj_t")
  if not g or not gs or not procs or not objs then nba.log("spin move: not this ROM; not changed"); g = nil; return end
  local function setseq_ok()        -- plyr_setseq stores the number first: move a0,*a13(plyr_seq) (T.E. and SE check a lockup before)
    for i = 0, 15 do if nba.rom_read16(g.setseq + i * 16) == 0xB00D and nba.rom_read16(g.setseq + i * 16 + 16) == SEQ then return true end end
  end
  local function elbo_ok(n) local t = nba.rom_read32(g.pseq + 32 * n); return t >= 0xFF800000 and nba.rom_read16(t) == ELBO_FLAGS end
  if not setseq_ok() or not elbo_ok(g.elbo) or not elbo_ok(g.elbo2) then
    nba.log("spin move: this ROM is not NBA JAM, T.E. 4.0 or SE 5.02; not changed"); g = nil; return
  end
  local ok, why = nba.other_game(HT)
  if not ok then nba.log("spin move: the NBA Hangtime ROMs are needed for the frames (" .. tostring(why) .. "); not changed"); g = nil; return end
  guard = nba.include("lib/records.lua").guard()
  aoop = nba.include("lib/aoop.lua")
  if not aoop.install() then g = nil; return end
  local n, err = build()
  if not n then nba.log("spin move: " .. err .. "; not changed"); g = nil; return end
  nba.log(string.format("spin move: %d Hangtime frames added", n))
end

function on_frame(f)
  if not g then return end
  guard.update()
  if nba.read16(gs) ~= 3 then state = {}; return end
  for p = 0, 3 do
    local pr, o = nba.read32(procs + 32 * p), nba.read32(objs + 32 * p)
    local s = state[p] or { last = -COOLDOWN }
    state[p] = s
    local seq = nba.read16(pr + SEQ)
    if s.spin then
      if seq ~= g.elbo2 then
        s.spin = nil
        nba.log(string.format("spin move: player %d done, sequence %d (frame %d)", p, seq, f))
      else                                                -- keep his run going, curling round his man, on the court
        local side = f - s.t0 < 20 and 1 or -1
        local vx, vz = (s.vx + side * s.vz * 0.5) * 0.9, (s.vz - side * s.vx * 0.5) * 0.9
        local x, z = s16(nba.read16(o + OXPOS)) + s16(nba.read16(o + OXANI)), s16(nba.read16(o + OZPOS))
        if (vx < 0 and x + vx <= MINX) or (vx > 0 and x + vx >= MAXX) then vx = 0 end
        if (vz < 0 and z + vz <= MINZ) or (vz > 0 and z + vz >= MAXZ) then vz = 0 end
        nba.write32(o + OXVEL, math.floor(vx * 65536) & 0xffffffff)
        nba.write32(o + OZVEL, math.floor(vz * 65536) & 0xffffffff)
      end
    elseif seq == g.elbo2 and s.prev ~= g.elbo2 then     -- the double tap: a spin, or elbows
      if s.prev == g.rundrib and f - s.last >= COOLDOWN then
        s.spin, s.t0, s.last, s.vx, s.vz = true, f, f, s.pvx or 0, s.pvz or 0
        guard.mark()
        nba.log(string.format("spin move: player %d spins (frame %d)", p, f))
      elseif aoop.seq(p, g.elbo) then
        nba.log(string.format("spin move: player %d throws elbows (frame %d)", p, f))
      end
    end
    if not s.spin then
      s.pvx = ((nba.read32(o + OXVEL) ~ 0x80000000) - 0x80000000) / 65536
      s.pvz = ((nba.read32(o + OZVEL) ~ 0x80000000) - 0x80000000) / 65536
    end
    s.prev = seq
  end
end
