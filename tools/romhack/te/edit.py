"""edit.py <te folder>: the three small edits that hook AOOP.ASM into the T.E. source."""
import sys, os
d = sys.argv[1]
def edit(name, a, b):
    p = os.path.join(d, name)
    s = open(p, encoding='latin-1', newline='').read()
    crlf = '\r\n' in s
    s = s.replace('\r\n', '\n')
    assert s.count(a) == 1, (name, a, s.count(a))
    s = s.replace(a, b)
    if crlf: s = s.replace('\n', '\r\n')
    open(p, 'w', encoding='latin-1', newline='').write(s)
# the per-frame loop of every player: the call does the "MOVE @HALT,A0" itself
edit('PLYR.ASM', '#lp\n\tmove\t@HALT,a0\n\tjrnz\t#halted\n\n;MJT\n\tclr\ta9\n',
     '#lp\n\tcalla\taoop_tick\t\t;AOOP.ASM: does MOVE @HALT,A0\n\tjrnz\t#halted\n\n;MJT\n\tclr\ta9\n')
edit('PLYR.ASM', ' SUBRP\tplyr_startjmp\n', '\t.def\tplyr_startjmp\n SUBRP\tplyr_startjmp\n')
edit('PLYR.ASM', '\t.ref\tballobj_p\n', '\t.ref\tballobj_p\n\t.ref\taoop_tick\n')
# link it after everything (code after the images, its variables after SYSWORK)
edit('BB.CMD', 'HSTD.OBJ\n', 'HSTD.OBJ\nAOOP.OBJ\t\t/*ALLEY-OOP SERVICE (JAM RECOMP)*/\n')
edit('BB.CMD', '\t\tSYSWORK: {}\n', '\t\tSYSWORK: {}\n\t\taoopvars: {}\n')
edit('BB.CMD', '\t\timg_tbl: {}\n', '\t\timg_tbl: {}\n\t\taoopcode: {}\n')
