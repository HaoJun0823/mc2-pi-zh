#!/usr/bin/env python3
"""Build CJK-enhanced font atlases for mc2-pi-zh.

Reads the plain-text zh_cn.txt / zh_tw.txt dictionaries, collects every
non-ASCII codepoint, and for each font in assets/graphics generates:

  zh_<name>.bmp     original atlas on top, CJK glyph cells appended below
  zh_<name>.glyph   original glyph table + CJK entries + trailing cp map

The trailing cp map is:
  magic 'ZHCMP' (5 bytes) + uint32 count + count * uint32 codepoint
where codepoint[i] maps to glyph slot (original_num_glyphs + i).

The original C++ loader ignores the trailer, so old code stays compatible.
"""
import argparse
import os
import struct
import sys
from PIL import Image, ImageDraw, ImageFont

CP_MAP_MAGIC = b"ZHCM"   # 4-byte marker at the very end of the file
CELL = 32
COLS = 64
FONT_CANDIDATES = [
    "C:/Windows/Fonts/msyh.ttc",
    "C:/Windows/Fonts/simhei.ttf",
    "C:/Windows/Fonts/msyhbd.ttc",
]


def collect_codepoints(dict_dir):
    cps = set()
    for name in ("zh_cn.txt", "zh_tw.txt"):
        path = os.path.join(dict_dir, name)
        if not os.path.isfile(path):
            continue
        with open(path, encoding="utf-8") as f:
            for line in f:
                if "\t" not in line:
                    continue
                text = line.rstrip("\n").split("\t", 1)[1]
                cps.update(ord(c) for c in text if ord(c) > 127)
    # Common punctuation used by the game UI even in English strings
    cps.update(ord(c) for c in "：，。、？！（）《》“”‘’—…·")
    return sorted(cps)


def font_size_from_name(name):
    digits = ""
    for c in name:
        if c.isdigit():
            digits += c
        elif digits:
            break
    n = int(digits) if digits else 9
    return max(12, min(24, n))


def load_font(size):
    for path in FONT_CANDIDATES:
        if os.path.isfile(path):
            try:
                return ImageFont.truetype(path, size)
            except Exception as e:
                print("font load failed", path, e, file=sys.stderr)
    raise RuntimeError("no usable Chinese TTF found")


def build_one(assets, name, cps):
    bmp_path = os.path.join(assets, name + ".bmp")
    glyph_path = os.path.join(assets, name + ".glyph")
    if not (os.path.isfile(bmp_path) and os.path.isfile(glyph_path)):
        return False

    with open(glyph_path, "rb") as f:
        raw = f.read()
    num, start, maxadv, ascent, skip = struct.unpack_from("<5i", raw, 0)
    # strip any previous zh trailer, keep original table only
    glyph_bytes = raw[20:20 + num * 32]
    if len(glyph_bytes) != num * 32:
        print("bad glyph file", glyph_path, file=sys.stderr)
        return False

    orig = Image.open(bmp_path).convert("RGBA")
    ow, oh = orig.size
    rows = (len(cps) + COLS - 1) // COLS
    new_h = oh + rows * CELL
    atlas = Image.new("RGBA", (max(ow, COLS * CELL), new_h), (0, 0, 0, 0))
    atlas.paste(orig, (0, 0))

    size = font_size_from_name(name)
    font = load_font(size)
    draw = ImageDraw.Draw(atlas)

    extra = []
    for i, cp in enumerate(cps):
        col, row = i % COLS, i // COLS
        gx, gy = col * CELL, oh + row * CELL
        # Render into a scratch tile, then crop to the real ink bbox
        tile = Image.new("RGBA", (CELL, CELL), (0, 0, 0, 0))
        td = ImageDraw.Draw(tile)
        try:
            td.text((0, 0), chr(cp), font=font, fill=(255, 255, 255, 255),
                    anchor="lt", stroke_width=0)
        except TypeError:
            td.text((0, 0), chr(cp), font=font, fill=(255, 255, 255, 255))
        bbox = tile.getbbox()
        if bbox is None:
            # Fall back to a full-width blank slot so indices stay stable
            bbox = (0, 0, size, size)
        x0, y0, x1, y1 = bbox
        w, h = max(1, x1 - x0), max(1, y1 - y0)
        crop = tile.crop(bbox)
        atlas.paste(crop, (gx, gy))

        # loadBMP() flips rows: PIL (gx,gy) -> texture (gx, new_h-gy-CELL)
        u = gx
        v = new_h - gy - CELL
        entry = struct.pack("<8i", 0, w, 0, h, size, 1, u, v)
        extra.append(entry)

    out_glyph = os.path.join(assets, "zh_" + name + ".glyph")
    with open(out_glyph, "wb") as f:
        f.write(struct.pack("<5i", num + len(cps), start, max(size, maxadv),
                            max(size, ascent), max(size + 2, skip)))
        f.write(glyph_bytes)
        f.write(b"".join(extra))
        for cp in cps:
            f.write(struct.pack("<I", cp))
        f.write(struct.pack("<I", len(cps)))
        f.write(CP_MAP_MAGIC)

    out_bmp = os.path.join(assets, "zh_" + name + ".bmp")
    atlas.save(out_bmp, format="BMP")
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--assets", required=True, help="assets/graphics directory")
    ap.add_argument("--dict", default=None, help="directory with zh_cn.txt/zh_tw.txt")
    ap.add_argument("--only", default=None, help="comma separated font base names")
    args = ap.parse_args()

    dict_dir = args.dict or os.path.join(os.path.dirname(__file__))
    cps = collect_codepoints(dict_dir)
    print("codepoints:", len(cps))

    if args.only:
        names = [n.strip() for n in args.only.split(",") if n.strip()]
    else:
        names = sorted(
            f[:-6] for f in os.listdir(args.assets)
            if f.endswith(".glyph") and not f.startswith("zh_")
        )

    for name in names:
        ok = build_one(args.assets, name, cps)
        print(("OK  " if ok else "SKIP"), name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
