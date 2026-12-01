# -*- coding: utf-8 -*-
"""
Offline reproduction of gosRenderer::drawText() for the MC2 legal/copyright
strings.  Every number here comes from the runtime log produced by the patched
engine (zh_text_draw.log) so the output matches the real frame.

Engine facts reproduced:
  CJK glyph   : unified em box, box_w = box_h = fontPx, advance = fontPx
                gm.minx=0, gm.maxx=box_w, gm.miny=0, gm.maxy=box_h
  ASCII glyph : stock ink bbox (no padding), advance = TTF_GetMetrics
  ascent      : fontPx + 1
  line_skip   : fontPx + 3
  drawText    : char_off_y = ascent - gm.maxy ; x += getCharAdvance(cp)
  findTextBreak: breaks on space/newline only; a single unbreakable run that
                 does not fit is emitted whole (stock behaviour).
  WrapType 2  : x = start_x + (region_width - str_width) / 2

Usage:  python render_drawtext.py [px] [--lang tw|cn]
"""
import ctypes, os, sys
from PIL import Image, ImageDraw

DLL_DIR = r"G:\Projects\mc2-pi-zh\3rdparty\lib\x64"
FONT_PATH = r"C:\Windows\Fonts\msyhbd.ttc"

# Runtime values logged by the patched engine for the legal text object.
REGION_LEFT = 37
REGION_W = 725
REGION_H = 40
POS_Y = 553
WRAP = 2
SCREEN_W, SCREEN_H = 800, 600

TEXT_TW = ("(c) & (p) 1999-2001 Microsoft Corporation. 著作權所有，並保留一切權利。\n"
           "本程式著作係受美國及國際著作權法之保護，詳情請按右上角之 i 按鈕。")
TEXT_CN = ("(c) & (p) 1999-2001 Microsoft Corporation. 版权所有，并保留一切权利。\n"
           "本程序著作受美国及国际著作权法保护，详情请按右上角之 i 按钮。")

os.add_dll_directory(DLL_DIR)
s = ctypes.CDLL(os.path.join(DLL_DIR, "SDL2.dll"))
t = ctypes.CDLL(os.path.join(DLL_DIR, "SDL2_ttf.dll"))


class SDL_Color(ctypes.Structure):
    _fields_ = [("r", ctypes.c_uint8), ("g", ctypes.c_uint8),
                ("b", ctypes.c_uint8), ("a", ctypes.c_uint8)]


class SDL_Surface(ctypes.Structure):
    _fields_ = [("flags", ctypes.c_uint32), ("format", ctypes.c_void_p),
                ("w", ctypes.c_int), ("h", ctypes.c_int),
                ("pitch", ctypes.c_int), ("pixels", ctypes.c_void_p),
                ("clip_rect", ctypes.c_void_p), ("refcount", ctypes.c_int)]


s.SDL_Init.argtypes = [ctypes.c_uint32]; s.SDL_Init.restype = ctypes.c_int
s.SDL_GetRGBA.argtypes = [ctypes.c_uint32, ctypes.c_void_p,
                          ctypes.POINTER(ctypes.c_uint8), ctypes.POINTER(ctypes.c_uint8),
                          ctypes.POINTER(ctypes.c_uint8), ctypes.POINTER(ctypes.c_uint8)]
s.SDL_FreeSurface.argtypes = [ctypes.POINTER(SDL_Surface)]
t.TTF_Init.argtypes = []; t.TTF_Init.restype = ctypes.c_int
t.TTF_OpenFont.argtypes = [ctypes.c_char_p, ctypes.c_int]; t.TTF_OpenFont.restype = ctypes.c_void_p
t.TTF_CloseFont.argtypes = [ctypes.c_void_p]
t.TTF_RenderUTF8_Blended.argtypes = [ctypes.c_void_p, ctypes.c_char_p, SDL_Color]
t.TTF_RenderUTF8_Blended.restype = ctypes.POINTER(SDL_Surface)
t.TTF_GlyphMetrics.argtypes = [ctypes.c_void_p, ctypes.c_uint16] + [ctypes.POINTER(ctypes.c_int)] * 5
t.TTF_GlyphMetrics.restype = ctypes.c_int

s.SDL_Init(0); t.TTF_Init()
WHITE = SDL_Color(255, 255, 255, 255)


def make_glyph(font, cp, px):
    """Mirror of zhBuildRuntimeAtlas(): returns (mask_rows, iw, ih, maxy, advance)."""
    surf = t.TTF_RenderUTF8_Blended(font, chr(cp).encode("utf-8"), WHITE)
    adv = ctypes.c_int(0)
    t.TTF_GlyphMetrics(font, ctypes.c_uint16(cp), None, None, None, None, ctypes.byref(adv))
    if not surf:
        return ([], 0, 0, 0, adv.value or px // 3)
    sr = surf.contents
    w, h, pitch = sr.w, sr.h, sr.pitch
    base = ctypes.cast(sr.pixels, ctypes.POINTER(ctypes.c_ubyte))
    base_addr = ctypes.addressof(base.contents)
    alpha = [[0] * w for _ in range(h)]
    x0, y0, x1, y1 = w, h, -1, -1
    for y in range(h):
        row_addr = base_addr + y * pitch
        for x in range(w):
            v = ctypes.cast(row_addr + x * 4, ctypes.POINTER(ctypes.c_uint32)).contents.value
            rr, gg, bb, aa = (ctypes.c_uint8() for _ in range(4))
            s.SDL_GetRGBA(v, sr.format, ctypes.byref(rr), ctypes.byref(gg),
                          ctypes.byref(bb), ctypes.byref(aa))
            a = aa.value
            alpha[y][x] = a
            if a > 8:
                x0 = min(x0, x); x1 = max(x1, x); y0 = min(y0, y); y1 = max(y1, y)
    s.SDL_FreeSurface(surf)
    if x1 < x0:
        return ([], 0, 0, 0, adv.value or px // 3)
    ink = [row[x0:x1 + 1] for row in alpha[y0:y1 + 1]]
    iw, ih = x1 - x0 + 1, y1 - y0 + 1
    if cp > 127:
        # unified em box: ink centred in a px*px cell
        padded = [[0] * px for _ in range(px)]
        ox, oy = max(0, (px - iw) // 2), max(0, (px - ih) // 2)
        for yy in range(min(ih, px - oy)):
            for xx in range(min(iw, px - ox)):
                padded[oy + yy][ox + xx] = ink[yy][xx]
        return (padded, px, px, px, px)   # maxy = box_h = px, advance = px
    return (ink, iw, ih, ih, adv.value if adv.value > 0 else px // 2)


def find_text_break(text, count, font_metrics_fn, region_width):
    """Port of findTextBreak() including the stock single-word fallback."""
    width, pos = 0, 0
    while pos < count and text[pos]:
        brk = 0
        while pos + brk < count and text[pos + brk] not in (" ", "\n"):
            brk += 1
        cur = 0
        i = 0
        while i < brk:
            cur += font_metrics_fn(text[pos + i])
            i += 1
        if width + cur >= region_width:
            if pos == 0:
                width, pos = cur, pos + brk
            break
        width += cur
        pos += brk
        if pos < count and text[pos] == "\n":
            pos += 1
            break
        if pos < count and text[pos] == " ":
            width += font_metrics_fn(" ")
            pos += 1
    return pos, width


def render(px, text, out_path, extra_note=""):
    font = t.TTF_OpenFont(FONT_PATH.encode(), px)
    assert font, "TTF_OpenFont failed at %d" % px
    cache = {}

    def glyph(cp):
        if cp not in cache:
            cache[cp] = make_glyph(font, cp, px)
        return cache[cp]

    def advance(ch):
        return glyph(ord(ch))[4]

    ascent = px + 1
    line_skip = px + 3

    img = Image.new("RGB", (SCREEN_W, SCREEN_H), (8, 10, 8))
    d = ImageDraw.Draw(img)
    # region box (dashed-ish) and screen edge marker
    d.rectangle([REGION_LEFT, POS_Y - 2, REGION_LEFT + REGION_W, POS_Y + line_skip * 2],
                outline=(0, 90, 0))
    d.line([SY := REGION_LEFT + REGION_W, 0, SY, SCREEN_H], fill=(0, 120, 0))
    d.line([SCREEN_W - 1, 0, SCREEN_W - 1, SCREEN_H], fill=(190, 0, 0))
    d.text((4, 4), "px=%d  region=%d..%d  text=%s" % (
        px, REGION_LEFT, REGION_LEFT + REGION_W, extra_note), fill=(140, 140, 140))

    # split into logical lines first (the engine only breaks on \n/space)
    pos, total = 0, len(text)
    y = POS_Y
    worst = 0
    while pos < total:
        n, str_w = find_text_break(text[pos:], total - pos, advance, REGION_W)
        if n <= 0:
            break
        line_text = text[pos:pos + n].rstrip("\n")
        start_x = REGION_LEFT
        if WRAP == 1:
            start_x += REGION_W - str_w
        elif WRAP in (2, 3):
            start_x += (REGION_W - str_w) // 2

        x = start_x
        for ch in line_text:
            cp = ord(ch)
            mask, iw, ih, maxy, adv = glyph(cp)
            oy = ascent - maxy
            for yy, row in enumerate(mask):
                for xx, a in enumerate(row):
                    if a > 8:
                        px_x, px_y = x + xx, y + oy + yy
                        if 0 <= px_x < SCREEN_W and 0 <= px_y < SCREEN_H:
                            d.point((px_x, px_y), fill=(255, 170, 70))
            x += adv
        worst = max(worst, x)
        y += line_skip
        pos += n

    t.TTF_CloseFont(font)
    img = img.resize((SCREEN_W * 2, SCREEN_H * 2), Image.NEAREST)
    img.save(out_path)
    print("px=%2d  region_right=%d  text_right=%d  screen_w=%d  %s  -> %s"
          % (px, REGION_LEFT + REGION_W, worst, SCREEN_W,
             "OVERFLOW!" if worst > SCREEN_W else "fits", out_path))
    return worst


if __name__ == "__main__":
    px_list = [12, 18]
    lang = "tw"
    args = sys.argv[1:]
    if args and args[0].isdigit():
        px_list = [int(args[0])]
    if "--lang" in args:
        lang = args[args.index("--lang") + 1]
    text = TEXT_TW if lang == "tw" else TEXT_CN
    for p in px_list:
        render(p, text, os.path.join(r"G:\Projects\mc2-pi-zh",
                                     "drawtext_%d_%s.png" % (p, lang)),
               "(%s)" % lang)
