"""edit.py <source folder> <te|se>: the small edits that hook AOOP.ASM into the source of one game.
T.E. is built from .ASM files; SE from .axx files (the same code with local labels renamed)."""
import sys, os
d, game = sys.argv[1], sys.argv[2]
def edit(name, a, b):
    p = os.path.join(d, name)
    s = open(p, encoding='latin-1', newline='').read()
    crlf = '\r\n' in s
    s = s.replace('\r\n', '\n')
    assert s.count(a) == 1, (name, a, s.count(a))
    s = s.replace(a, b)
    if crlf: s = s.replace('\n', '\r\n')
    open(p, 'w', encoding='latin-1', newline='').write(s)
call = '\tcalla\taoop_tick\t\t;AOOP.ASM: does MOVE @HALT,A0\n'
if game == 'te':
    # the per-frame loop of every player: the call does the "MOVE @HALT,A0" itself
    edit('PLYR.ASM', '#lp\n\tmove\t@HALT,a0\n\tjrnz\t#halted\n', '#lp\n' + call + '\tjrnz\t#halted\n')
    plyr, last = 'PLYR.ASM', 'HSTD.OBJ\n'
else:
    shutil_src = os.path.join(d, 'AOOP.ASM')
    edit('PLYR.axx', 'huxulp\n\tmove\t@HALT,a0\n\tjrnz\thuxuhalted\n', 'huxulp\n' + call + '\tjrnz\thuxuhalted\n')
    plyr, last = 'PLYR.axx', 'UNZIP.OBJ\n'
    os.replace(shutil_src, os.path.join(d, 'AOOP.axx'))
edit(plyr, ' SUBRP\tplyr_startjmp\n', '\t.def\tplyr_startjmp\n SUBRP\tplyr_startjmp\n')
edit(plyr, '\t.ref\tballobj_p\n', '\t.ref\tballobj_p\n\t.ref\taoop_tick\n')
# link it after everything (code after the images, its variables after SYSWORK)
edit('BB.CMD', last, last + 'AOOP.OBJ\t\t/*ALLEY-OOP SERVICE (JAM RECOMP)*/\n')
edit('BB.CMD', '\t\tSYSWORK: {}\n', '\t\tSYSWORK: {}\n\t\taoopvars: {}\n')
edit('BB.CMD', '\t\timg_tbl: {}\n', '\t\timg_tbl: {}\n\t\taoopcode: {}\n')
