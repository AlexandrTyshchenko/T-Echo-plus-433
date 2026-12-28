#!/usr/bin/env python3
"""Generate an Adafruit-GFX font header with Cyrillic (Ukrainian) glyphs.

The glyphs are rendered the same way as Adafruit's fontconvert does it
(FreeType, 141 dpi, monochrome hinting), so they sit next to the stock
FreeSans*7b fonts.  Glyph codes are NOT Unicode: the font starts at 0x80 and
the table CODEPOINTS below gives the Unicode value of every slot.  The
firmware (GxEPDDisplay.cpp, EINK_CYRILLIC) has the same table.

Source font: GNU FreeFont 20120503 (FreeSans.ttf, FreeSansBold.ttf),
https://ftp.gnu.org/gnu/freefont/ - the same family the Adafruit GFX
FreeSans fonts come from.  Needs Pillow and fontTools.

  make_cyr_font.py FreeSans.ttf      9 FreeSans9ptCyr      FreeSans9ptCyr.h
  make_cyr_font.py FreeSansBold.ttf 12 FreeSansBold12ptCyr FreeSansBold12ptCyr.h --fallback FreeSans.ttf
  make_cyr_font.py FreeSans.ttf     18 FreeSans18ptCyr     FreeSans18ptCyr.h

--check <Adafruit header> renders ASCII with the same settings and compares it
with the stock font (a few glyphs differ by one pixel: newer FreeType), and
takes yAdvance from it.

usage: make_cyr_font.py <font.ttf> <size_pt> <name> <out.h> [--check <ref.h>] [--fallback other.ttf] [--preview out.png]
"""
import sys
import re
from PIL import ImageFont, Image, ImageDraw

DPI = 141
FIRST = 0x80

# slot order = glyph code - 0x80.  Keep in sync with GxEPDDisplay.cpp
CODEPOINTS = (
    list(range(0x0410, 0x0450)) +                      # А..я
    [0x0401, 0x0451,                                   # Ё ё
     0x0404, 0x0454,                                   # Є є
     0x0406, 0x0456,                                   # І і
     0x0407, 0x0457,                                   # Ї ї
     0x0490, 0x0491,                                   # Ґ ґ
     0x040E, 0x045E,                                   # Ў ў
     0x00AB, 0x00BB,                                   # « »
     0x2014,                                           # —
     0x2116,                                           # №
     0x00B0,                                           # °
     0x20B4,                                           # ₴
     0x20AC,                                           # €
     0x2026,                                           # …
     0x25A1]                                           # □ (shown for a character with no glyph)
)


def render(font, ch):
    """returns (bitmap rows as list of lists of 0/1, w, h, xadv, xoff, yoff)"""
    adv = int(round(font.getlength(ch, mode="1")))
    pad = 48
    img = Image.new("1", (adv + 2 * pad, 4 * pad), 0)
    d = ImageDraw.Draw(img)
    d.fontmode = "1"
    d.text((pad, 2 * pad), ch, font=font, fill=1, anchor="ls")
    ink = img.getbbox()
    if ink is None:
        return [], 0, 0, adv, 0, 0
    left, top, right, bottom = ink
    w, h = right - left, bottom - top
    px = img.load()
    rows = [[1 if px[x, y] else 0 for x in range(left, right)] for y in range(top, bottom)]
    # fontconvert stores yOffset as 1 - bitmap_top
    return rows, w, h, adv, left - pad, top - 2 * pad + 1


def pack(rows):
    bits = [b for row in rows for b in row]
    out = []
    for i in range(0, len(bits), 8):
        chunk = bits[i:i + 8]
        chunk += [0] * (8 - len(chunk))
        v = 0
        for b in chunk:
            v = (v << 1) | b
        out.append(v)
    return out


def build(ttf, size_pt, chars, fallback=None):
    from fontTools.ttLib import TTFont
    px = size_pt * DPI / 72.0
    font = ImageFont.truetype(ttf, px, layout_engine=ImageFont.Layout.BASIC)
    cmap = TTFont(ttf).getBestCmap()
    fb = ImageFont.truetype(fallback, px, layout_engine=ImageFont.Layout.BASIC) if fallback else None
    bitmaps, glyphs = [], []
    for ch in chars:
        use = font
        if ord(ch) not in cmap:
            if fb is None:
                raise SystemExit(f"U+{ord(ch):04X} is not in {ttf}; give --fallback")
            print(f"  U+{ord(ch):04X} taken from the fallback font")
            use = fb
        rows, w, h, adv, xo, yo = render(use, ch)
        off = len(bitmaps)
        bitmaps += pack(rows)
        glyphs.append((off, w, h, adv, xo, yo))
    asc, desc = font.getmetrics()
    return font, bitmaps, glyphs


def parse_ref(path):
    """parse an Adafruit GFX header: returns (bitmaps, glyphs, first, last, yadv)"""
    txt = open(path, encoding="latin-1").read()
    txt = re.sub(r"/\*.*?\*/", "", txt, flags=re.S)
    txt = re.sub(r"//[^\n]*", "", txt)
    m = re.search(r"Bitmaps\[\]\s*PROGMEM\s*=\s*\{(.*?)\};", txt, re.S)
    bitmaps = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]+", m.group(1))]
    m = re.search(r"Glyphs\[\]\s*PROGMEM\s*=\s*\{(.*?)\};", txt, re.S)
    glyphs = [tuple(int(v) for v in g.split(","))
              for g in re.findall(r"\{\s*([-\d,\s]+?)\s*\}", m.group(1))]
    m = re.search(r"Glyphs,\s*(0x[0-9A-Fa-f]+|\d+),\s*(0x[0-9A-Fa-f]+|\d+),\s*(\d+)\s*\}", txt)
    return bitmaps, glyphs, int(m.group(1), 0), int(m.group(2), 0), int(m.group(3))


def main():
    a = sys.argv[1:]
    ttf, size_pt, name, out = a[0], int(a[1]), a[2], a[3]
    ref = a[a.index("--check") + 1] if "--check" in a else None
    preview = a[a.index("--preview") + 1] if "--preview" in a else None
    fallback = a[a.index("--fallback") + 1] if "--fallback" in a else None

    yadv = None
    if ref:
        rb, rg, rfirst, rlast, yadv = parse_ref(ref)
        chars = [chr(c) for c in range(rfirst, rlast + 1)]
        _, b, g = build(ttf, size_pt, chars)
        same_g = sum(1 for x, y in zip(g, rg) if x[1:] == y[1:])
        same_b = 0
        for x, y in zip(g, rg):
            n = (x[1] * x[2] + 7) // 8
            if x[1:3] == y[1:3] and b[x[0]:x[0] + n] == rb[y[0]:y[0] + n]:
                same_b += 1
        print(f"check vs {ref}: glyph metrics equal {same_g}/{len(rg)}, bitmaps equal {same_b}/{len(rg)}, yAdvance {yadv}")
        for i, (x, y) in enumerate(zip(g, rg)):
            if x[1:] != y[1:]:
                print(f"  diff '{chars[i]}': mine {x[1:]} ref {y[1:]}")

    chars = [chr(c) for c in CODEPOINTS]
    font, bitmaps, glyphs = build(ttf, size_pt, chars, fallback)
    if yadv is None:
        asc, desc = font.getmetrics()
        yadv = asc + desc

    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(f"// Cyrillic (Ukrainian) glyphs for Adafruit GFX, {size_pt}pt, 141 dpi.\n")
        f.write("// Generated by make_cyr_font.py from GNU FreeFont; do not edit.\n")
        f.write("// Glyph codes start at 0x80 and follow cyrGlyph() in GxEPDDisplay.cpp.\n")
        f.write("#pragma once\n#include <Adafruit_GFX.h>\n\n")
        f.write(f"const uint8_t {name}Bitmaps[] PROGMEM = {{\n")
        for i in range(0, len(bitmaps), 12):
            f.write("  " + ", ".join(f"0x{v:02X}" for v in bitmaps[i:i + 12]) + ",\n")
        f.write("};\n\n")
        f.write(f"const GFXglyph {name}Glyphs[] PROGMEM = {{\n")
        for i, (off, w, h, adv, xo, yo) in enumerate(glyphs):
            f.write(f"  {{ {off:5d}, {w:3d}, {h:3d}, {adv:3d}, {xo:4d}, {yo:4d} }},   // 0x{FIRST + i:02X} U+{CODEPOINTS[i]:04X}\n")
        f.write("};\n\n")
        f.write(f"const GFXfont {name} PROGMEM = {{\n")
        f.write(f"  (uint8_t  *){name}Bitmaps,\n  (GFXglyph *){name}Glyphs,\n")
        f.write(f"  0x{FIRST:02X}, 0x{FIRST + len(glyphs) - 1:02X}, {yadv} }};\n")
    size = len(bitmaps) + len(glyphs) * 7 + 7
    print(f"{out}: {len(glyphs)} glyphs, {len(bitmaps)} bitmap bytes, about {size} bytes total")

    if preview:
        # draw the generated bitmaps (not the TTF) to see what the device will show
        text = CODEPOINTS[0:32], CODEPOINTS[32:64], CODEPOINTS[64:]
        W, H = 760, yadv * 3 + 20
        img = Image.new("L", (W, H), 255)
        px = img.load()
        y0 = yadv
        for line in text:
            x0 = 4
            for cp in line:
                off, w, h, adv, xo, yo = glyphs[CODEPOINTS.index(cp)]
                bit = 0
                for yy in range(h):
                    for xx in range(w):
                        v = bitmaps[off + bit // 8] & (0x80 >> (bit % 8))
                        bit += 1
                        if v and 0 <= x0 + xo + xx < W and 0 <= y0 + yo + yy < H:
                            px[x0 + xo + xx, y0 + yo + yy] = 0
                x0 += adv
            y0 += yadv
        img = img.resize((W * 2, H * 2), Image.NEAREST)
        img.save(preview)


if __name__ == "__main__":
    main()
