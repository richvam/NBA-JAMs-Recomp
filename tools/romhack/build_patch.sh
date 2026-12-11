#!/bin/bash
# build_patch.sh <te build dir> <out lua>
# Roadmap alley-oop. Makes the ROM patch that dist/NBAJamRecomp/mods/alley_oop.lua applies.
#
#  <te build dir>  the working folder build_roms.sh leaves for T.E. (run it with WORK=<dir>;
#                  it holds the source with the art tables made: <dir>/te)
#
# It copies that folder, adds te/AOOP.ASM (new code, linked last so nothing else moves) and
# the two small edits in te/edit.py (PLYR.ASM calls it once a frame for each player; BB.CMD
# links it), builds with gspasm, and writes what changed against the original program ROM as
# a Lua table: for each changed run of words, the original words (checked before the patch
# is applied) and the new ones, plus the addresses of the new variables. Nothing of the
# original code is kept except the few words that are checked.
set -e
HERE=$(dirname "$(realpath "$0")"); TOOLS=$(dirname "$HERE")
SRC=$(realpath "$1"); OUT=$(realpath -m "$2")
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
cp -r "$SRC" "$W/te"
cp "$HERE/te/AOOP.ASM" "$W/te/"
python3 "$HERE/te/edit.py" "$W/te"
# the original ROM, from the untouched sources
( cd "$SRC" && python3 "$TOOLS/gspasm/gspasm.py" . BB.CMD "$W/orig" >/dev/null )
( cd "$W/te" && python3 "$TOOLS/gspasm/gspasm.py" . BB.CMD "$W/new" > "$W/new.log" 2>&1 ) || { cat "$W/new.log"; exit 1; }
python3 "$HERE/diff_patch.py" "$W/orig" "$W/new" "$OUT"
