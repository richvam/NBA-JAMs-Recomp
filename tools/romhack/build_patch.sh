#!/bin/bash
# build_patch.sh <te|se> <source folder> <out lua>
# Makes the ROM patch that dist/NBAJamRecomp/mods/lib/aoop.lua applies.
#
#  te  the folder build_roms.sh leaves for T.E. (WORK=<dir> tools/build_roms.sh ...: <dir>/te,
#      the source with its art tables made)
#  se  the checkout of nba-jam-tournament-edition-SE
#
# It copies the folder, adds AOOP.ASM (new code, linked last so nothing else moves) and the
# small edits in edit.py (a call in every player's frame loop, the link entries), builds with
# gspasm, and writes what changed against the original program ROM as a Lua table: for each
# changed run of words, the original words (checked before the patch is applied) and the new
# ones, plus the addresses of the new variables. Nothing of the original code is kept except
# the few words that are checked.
set -e
HERE=$(dirname "$(realpath "$0")"); TOOLS=$(dirname "$HERE")
GAME=$1; SRC=$(realpath "$2"); OUT=$(realpath -m "$3")
case $GAME in
  te) FLAGS="" ;;
  se) FLAGS="--no-preasm --ext .axx --asm IMGTBL,BGNDTBL --irw rom/BBVDA.IRW" ;;
  *) echo "usage: build_patch.sh te|se <source folder> <out lua>"; exit 1 ;;
esac
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
cp -r "$SRC" "$W/src"; rm -rf "$W/src/.git"
cp "$HERE/AOOP.ASM" "$W/src/"
python3 "$HERE/edit.py" "$W/src" $GAME
( cd "$SRC" && python3 "$TOOLS/gspasm/gspasm.py" . BB.CMD "$W/orig" $FLAGS >/dev/null )
( cd "$W/src" && python3 "$TOOLS/gspasm/gspasm.py" . BB.CMD "$W/new" $FLAGS > "$W/new.log" 2>&1 ) || { cat "$W/new.log"; exit 1; }
python3 "$HERE/diff_patch.py" "$W/orig" "$W/new" "$OUT"
