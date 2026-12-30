#!/usr/bin/env python3
"""Writes src/app/chat_font.h: the ASCII letters of DejaVu Sans Bold as small grey pictures
(4 bits a pixel), for the online chat over the game. Needs Pillow and the font file:

    python tools/ui/bake_chat_font.py DejaVuSans-Bold.ttf > src/app/chat_font.h
"""
import sys
from PIL import Image, ImageDraw, ImageFont

EM = 32
font = ImageFont.truetype(sys.argv[1], EM)
base = 32                                   # the baseline's row in the cell
glyphs, data = [], []
for c in range(32, 127):
    im = Image.new("L", (64, 48), 0)
    ImageDraw.Draw(im).text((8, base), chr(c), font=font, fill=255, anchor="ls")
    box = im.getbbox()
    adv = round(font.getlength(chr(c)) * 16)
    if not box:
        glyphs.append((len(data), 0, 0, 0, 0, adv))
        continue
    x0, y0, x1, y1 = box
    glyphs.append((len(data), x1 - x0, y1 - y0, x0 - 8, y0 - base, adv))
    px = [(im.getpixel((x, y)) + 8) // 17 for y in range(y0, y1) for x in range(x0, x1)]
    if len(px) & 1:
        px.append(0)
    data += [px[i] << 4 | px[i + 1] for i in range(0, len(px), 2)]

out = sys.stdout
out.reconfigure(newline="\n")
out.write("""// chat_font.h - made by tools/ui/bake_chat_font.py: do not edit.
// The letters 32 to 126 of DejaVu Sans Bold, drawn at %d pixels, 4 bits a pixel.
// Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved. Bitstream Vera is a trademark of
// Bitstream, Inc. DejaVu changes are in public domain. The licence is in dist/NBAJamRecomp/README.txt.
#pragma once
#include <cstdint>

namespace chat_font
{
constexpr int EM = %d;
struct glyph { uint16_t at; uint8_t w, h; int8_t x, y; uint16_t advance; };   // y: from the baseline; advance: 1/16 pixel
""" % (EM, EM))
out.write("static const glyph glyphs[95] = {\n")
for i in range(0, 95, 6):
    out.write("\t" + " ".join("{%d,%d,%d,%d,%d,%d}," % g for g in glyphs[i:i + 6]) + "\n")
out.write("};\nstatic const uint8_t pixels[%d] = {\n" % len(data))
for i in range(0, len(data), 40):
    out.write("\t" + ",".join(map(str, data[i:i + 40])) + ",\n")
out.write("};\n}\n")
