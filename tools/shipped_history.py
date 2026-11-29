#!/usr/bin/env python3
"""shipped_history.py - the list of every version of the shipped mod scripts and read-me files
(dist/NBAJamRecomp/mods/*.lua, *.txt and mods/lib/*.lua) that a release ever carried, as
"<path> <hash>" lines in dist/NBAJamRecomp/mods/shipped_history.lst.

The program copies a shipped script into the user's mods folder only when the user has none
of that name, so an edited script is never lost (src/app/paths.cpp, seed_data_dir). A copy
whose hash is on this list is a shipped version nobody edited: the program replaces it with
the new one. Hash: 64-bit FNV-1a of the file with carriage returns left out.

usage: tools/shipped_history.py            write the list from the git history
       tools/shipped_history.py --check    fail when a current file is not on the list (CI)
"""
import subprocess, sys, os

ROOT = 'dist/NBAJamRecomp/mods'
OUT = os.path.join(ROOT, 'shipped_history.lst')

def fnv(data):
    h = 0xcbf29ce484222325
    for b in data:
        if b == 13:
            continue
        h = ((h ^ b) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return '%016x' % h

def wanted(rel):
    if rel.startswith('lib/'):
        return rel.endswith('.lua') and rel.count('/') == 1
    return '/' not in rel and (rel.endswith('.lua') or rel.endswith('.txt'))

def git(*a):
    return subprocess.run(['git'] + list(a), check=True, capture_output=True).stdout

def current():
    out = set()
    for d, _, files in os.walk(ROOT):
        for f in files:
            rel = os.path.relpath(os.path.join(d, f), ROOT).replace(os.sep, '/')
            if wanted(rel):
                out.add((rel, fnv(open(os.path.join(d, f), 'rb').read())))
    return out

def main():
    if '--check' in sys.argv:
        have = set()
        for line in open(OUT):
            p = line.split()
            if len(p) == 2:
                have.add((p[0], p[1]))
        missing = sorted(current() - have)
        for rel, h in missing:
            print('not in %s: %s %s (run tools/shipped_history.py)' % (OUT, rel, h))
        sys.exit(1 if missing else 0)
    entries = set(current())
    if git('rev-parse', '--is-shallow-repository').strip() == b'true':
        sys.exit('the clone is shallow: git fetch --unshallow first')
    for commit in git('log', '--format=%H', 'HEAD', '--', ROOT).split():
        c = commit.decode()
        for line in git('ls-tree', '-r', '--full-tree', c, ROOT + '/').decode().splitlines():
            meta, path = line.split('\t', 1)
            rel = path[len(ROOT) + 1:]
            if meta.split()[1] == 'blob' and wanted(rel):
                entries.add((rel, fnv(git('cat-file', 'blob', meta.split()[2]))))
    with open(OUT, 'w', newline='\n') as f:
        f.write('# every shipped version of the mods\' scripts and read-me files: path, FNV-1a 64 (no CR)\n')
        f.write('# made by tools/shipped_history.py; a user copy with one of these hashes was never edited\n')
        for rel, h in sorted(entries):
            f.write('%s %s\n' % (rel, h))
    print('%d versions of %d files' % (len(entries), len({r for r, _ in entries})))

main()
