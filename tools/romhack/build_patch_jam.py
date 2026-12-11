#!/usr/bin/env python3
"""build_patch_jam.py <program.lo> <program.hi> <out.lua>

The alley-oop patch for NBA JAM (1993), which has no source: the same AOOP.ASM as the other
games, assembled by tools/gspasm into free ROM space, plus the hook in plyr_main's frame loop,
with the game's own routines at the addresses found in its program ROM by comparing the
code with T.E. (the same instructions; checked below against the words the ROM holds).

  hook          0xFF85A8A0  MOVE @HALT,A0 (3 words) at the top of plyr_main's per-frame loop
  plyr_startjmp 0xFF863D60  the static routine that starts a jump, a shot or a dunk
  plyr_setseq   0xFF861580  (only used by command 2, which the alley-oop does not use)
  mailbox       0x01060000  three words of RAM that stayed zero in 59500 frames of two whole
                            games (the symbol file shows nothing there)
  code          0xFFFB3670  free ROM (all 0xFFFF)
"""
import os, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
GSPASM = os.path.join(os.path.dirname(HERE), 'gspasm', 'gspasm.py')
BASE = 0xFF800000
HOOK, STARTJMP, SETSEQ, HALT = 0xFF85A8A0, 0xFF863D60, 0xFF861580, 0x010E4920
CODE, VARS = 0xFFFB3670, 0x01060000
lo_p, hi_p, out = sys.argv[1:4]
lo, hi = open(lo_p, 'rb').read(), open(hi_p, 'rb').read()
rom = bytearray(len(lo) * 2); rom[0::2] = lo; rom[1::2] = hi
W = lambda a: rom[(a - BASE) // 16 * 2] | rom[(a - BASE) // 16 * 2 + 1] << 8
expect = {HOOK: [0x05A0, 0x4920, 0x010E, 0xCB00], STARTJMP: [0xA2CF, 0xA2EF, 0xB5A5, 0x0260],
          SETSEQ: [0xB00D, 0x0170, 0x24A0, 0x0B20], CODE: [0xFFFF] * 8}
for a, ws in expect.items():
    got = [W(a + 16 * i) for i in range(len(ws))]
    if got != ws: sys.exit('this is not NBA JAM 1993 (CRC 13680337): %08X holds %s, expected %s' % (a, got, ws))
tmp = tempfile.mkdtemp()
src = open(os.path.join(HERE, 'AOOP.ASM')).read()
src = src.replace('\t.ref\tplyr_setseq,plyr_startjmp\n\t.ref\tHALT\n',
                  'plyr_setseq\t.equ\t0%Xh\nplyr_startjmp\t.equ\t0%Xh\nHALT\t.equ\t0%Xh\n' % (SETSEQ, STARTJMP, HALT))
assert 'plyr_setseq\t.equ' in src
open(os.path.join(tmp, 'AOOP.ASM'), 'w').write(src)
open(os.path.join(tmp, 'AOOPJ.CMD'), 'w').write('''-f 0xFFFF
-o aoopj.out
-m aoopj.map
-s
AOOP.OBJ
MEMORY
{
 SCRATCH : org = 0x%08X, len = 0x1000
 ROM : org = 0x%08X, len = 0x1000
}
SECTIONS
{
 GROUP: { aoopvars: {} } > SCRATCH
 GROUP: { aoopcode: {} } > ROM
}
''' % (VARS, CODE))
subprocess.run([sys.executable, GSPASM, '.', 'AOOPJ.CMD', os.path.join(tmp, 'new')], cwd=tmp, check=True, stdout=subprocess.DEVNULL)
nlo, nhi = open(os.path.join(tmp, 'new.lo'), 'rb').read(), open(os.path.join(tmp, 'new.hi'), 'rb').read()
assert len(nlo) == len(lo)
new = bytearray(rom)
i0 = (CODE - BASE) // 16
for i in range(i0, i0 + 0x200):
    new[2 * i], new[2 * i + 1] = nlo[i], nhi[i]
tick = None
for l in open(os.path.join(tmp, 'new.map')):
    t = l.split()
    if len(t) == 2 and t[0] == 'aoop_tick': tick = int(t[1], 16)
assert tick == CODE
h = (HOOK - BASE) // 16
for k, w in enumerate([0x0D5F, tick & 0xFFFF, tick >> 16]):
    new[2 * (h + k)], new[2 * (h + k) + 1] = w & 255, w >> 8
for name, b in (('orig', rom), ('new', new)):
    open(os.path.join(tmp, name + '.lo'), 'wb').write(b[0::2]); open(os.path.join(tmp, name + '.hi'), 'wb').write(b[1::2])
open(os.path.join(tmp, 'new.map'), 'a').write('')
subprocess.run([sys.executable, os.path.join(HERE, 'diff_patch.py'), os.path.join(tmp, 'orig'), os.path.join(tmp, 'new'), out], check=True, env=dict(os.environ, AOOP_TOOL='build_patch_jam.py'))
