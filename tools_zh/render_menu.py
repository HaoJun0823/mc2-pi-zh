# -*- coding: utf-8 -*-
"""
Offline CJK text-layout renderer for mc2-pi-zh.

Reproduces the *exact* logic of GameOS/gameos/gameos_graphics.cpp:
  - glyph rasterisation via SDL_ttf TTF_RenderUTF8_Blended (same as the game)
  - ink bbox crop
  - glyph box / advance / baseline placement (drawText)
  - abutton.cpp centring: x = region_left + (region_width - str_width)/2
                          y = (top+bottom)/2 - height/2 + 1
Renders the menu buttons into a PNG so layout can be inspected offline.

Usage: python render_menu.py cn|tw [mode]   mode = inkbox|unified|both
"""
import ctypes, ctypes.wintypes as wt, os, sys
from PIL import Image, ImageDraw, ImageFont

DLL_DIR = r"G:\Projects\mc2-pi-zh\3rdparty\lib\x64"
FONT = r"C:\Windows\Fonts\msyhbd.ttc"
FONT_PX = 14
ASCENT = FONT_PX + 1        # 15
LINE_SKIP = FONT_PX + 3     # 17
ZH_CELL = 32
LANG = sys.argv[1] if len(sys.argv) > 1 else "cn"
MODE = sys.argv[2] if len(sys.argv) > 2 else "both"
DICT = os.path.join(r"G:\Projects\mc2-pi-zh\tools_zh", "zh_%s.txt" % LANG)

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
s.SDL_Init.argtypes = [ctypes.c_uint32]
s.SDL_Init.restype = ctypes.c_int
for lib in (s,):
    lib.SDL_GetRGBA.argtypes = [ctypes.c_uint32, ctypes.c_void_p,
                                ctypes.POINTER(ctypes.c_uint8), ctypes.POINTER(ctypes.c_uint8),
                                ctypes.POINTER(ctypes.c_uint8), ctypes.POINTER(ctypes.c_uint8)]
    lib.SDL_FreeSurface.argtypes = [ctypes.POINTER(SDL_Surface)]
    lib.SDL_GetPixelFormatName.restype = ctypes.c_char_p
t.TTF_Init.argtypes = []; t.TTF_Init.restype = ctypes.c_int
t.TTF_OpenFont.argtypes = [ctypes.c_char_p, ctypes.c_int]; t.TTF_OpenFont.restype = ctypes.c_void_p
t.TTF_RenderUTF8_Blended.argtypes = [ctypes.c_void_p, ctypes.c_char_p, SDL_Color]
t.TTF_RenderUTF8_Blended.restype = ctypes.POINTER(SDL_Surface)
t.TTF_GlyphMetrics.argtypes = [ctypes.c_void_p, ctypes.c_uint16] + [ctypes.POINTER(ctypes.c_int)]*5
t.TTF_CloseFont.argtypes = [ctypes.c_void_p]
s.SDL_Init(0); t.TTF_Init()
font = t.TTF_OpenFont(FONT.encode(), FONT_PX)
assert font, "TTF_OpenFont failed"

# Load menu dictionary entries (ids used by the main menu)
targets = {}
for line in open(DICT, encoding="utf-8"):
    if "\t" not in line: continue
    k, v = line.rstrip("\n").split("\t", 1)
    targets[k] = v
MENU = [
    ("27600", "新战役"), ("27601", "载入游戏"), ("27602", "储存游戏"),
    ("27603", "多人连线"), ("27617", "单人任务"), ("27605", "选项"),
    ("27606", "战争大百科"), ("27604", "返回游戏"), ("27607", "离开"),
]
if LANG == "tw":
    MENU = [
        ("27600", "新戰役"), ("27601", "載入遊戲"), ("27602", "儲存遊戲"),
        ("27603", "多人連線"), ("27617", "單人任務"), ("27605", "選項"),
        ("27606", "戰爭大百科"), ("27604", "返回遊戲"), ("27607", "離開"),
    ]

WHITE = SDL_Color(255, 255, 255, 255)

def glyph_ink(cp):
    """Return (alpha_mask rows, ink_w, ink_h, advance) - mirrors C++ atlas gen."""
    ch = chr(cp).encode("utf-8")
    surf = t.TTF_RenderUTF8_Blended(font, ch, WHITE)
    if not surf:
        return None
    sr = surf.contents
    w, h, pitch = sr.w, sr.h, sr.pitch
    base = ctypes.cast(sr.pixels, ctypes.POINTER(ctypes.c_ubyte))
    alpha = [[0]*w for _ in range(h)]
    x0, y0, x1, y1 = w, h, -1, -1
    for y in range(h):
        row_addr = ctypes.addressof(base.contents) + y*pitch
        for x in range(w):
            px = ctypes.cast(row_addr + x*4, ctypes.POINTER(ctypes.c_uint32)).contents.value
            rr, gg, bb, aa = ctypes.c_uint8(), ctypes.c_uint8(), ctypes.c_uint8(), ctypes.c_uint8()
            s.SDL_GetRGBA(px, sr.format, ctypes.byref(rr), ctypes.byref(gg), ctypes.byref(bb), ctypes.byref(aa))
            a = aa.value
            alpha[y][x] = a
            if a > 8:
                x0 = min(x0, x); x1 = max(x1, x); y0 = min(y0, y); y1 = max(y1, y)
    s.SDL_FreeSurface(surf)
    adv = ctypes.c_int()
    if t.TTF_GlyphMetrics(font, ctypes.c_uint16(cp), None, None, None, None, ctypes.byref(adv)) != 0 or adv.value <= 0:
        adv.value = (x1-x0+1) if x1 >= x0 else FONT_PX//3
    if x1 < x0:
        return ([], 0, 0, adv.value)
    ink = [row[x0:x1+1] for row in alpha[y0:y1+1]]
    return (ink, x1-x0+1, y1-y0+1, adv.value)

G = {}
def get(cp):
    if cp not in G: G[cp] = glyph_ink(cp)
    return G[cp]

def layout(text, mode):
    """Return list of (mask, draw_x, draw_y, w, h) in glyph-local screen coords."""
    cps = [ord(c) for c in text]
    out = []
    # findTextBreak: whole string (no spaces) width = sum advances
    str_width = 0
    metrics = []
    for cp in cps:
        ink, iw, ih, adv = get(cp)
        is_cjk = cp > 127
        if mode == "unified" and is_cjk:
            box_w = box_h = FONT_PX; adv_u = FONT_PX
            put_x = max(0, (box_w - iw)//2); put_y = max(0, (box_h - ih)//2)
        else:
            box_w, box_h, adv_u = iw, ih, adv
            put_x = put_y = 0
        metrics.append((ink, iw, ih, box_w, box_h, adv_u, put_x, put_y))
        str_width += adv_u
    # drawText: x starts at region_left, char_off_y = ascent - box_h
    x = 0
    for (ink, iw, ih, box_w, box_h, adv_u, put_x, put_y) in metrics:
        char_off_y = ASCENT - box_h
        out.append((ink, x + put_x, char_off_y + put_y, iw, ih))
        x += adv_u
    return out, str_width

# ---- render a simulated button menu (orange border, like the game) ----
BTN_W, BTN_H = 300, 48
GAP = 12
SCALE = 3   # upscale for inspection
PAD = 20
rows = len(MENU)
img = Image.new("RGB", ((BTN_W + 2*PAD)*SCALE, (rows*(BTN_H+GAP) + 2*PAD)*SCALE), (0, 0, 0))
d = ImageDraw.Draw(img)

def render_menus(mode, y_offset):
    for idx, (key, fallback) in enumerate(MENU):
        text = targets.get(key, fallback)
        glyphs, str_width = layout(text, mode)
        region_left, region_top = PAD, PAD + idx*(BTN_H+GAP)
        region_w, region_h = BTN_W, BTN_H
        # button frame (orange)
        bx0, by0 = region_left*SCALE, (region_top+y_offset)*SCALE
        bx1, by1 = (region_left+region_w)*SCALE, (region_top+y_offset+region_h)*SCALE
        d.rectangle([bx0, by0, bx1, by1], outline=(230, 140, 60), width=2*SCALE)
        # abutton.cpp: y = (top+bottom)/2 - height/2 + 1 ; height = line_skip * lines
        height = LINE_SKIP
        base_y = (region_top + region_top + region_h)//2 - height//2 + 1
        cx = region_left + (region_w - str_width)//2   # WrapType 2 = centered
        for (ink, gx, gy, iw, ih) in glyphs:
            px0 = (cx + gx)*SCALE
            py0 = (base_y + gy)*SCALE
            for yy, row in enumerate(ink):
                for xx, a in enumerate(row):
                    if a > 8:
                        # orange text like the game
                        col = (255, 165, 70)
                        d.rectangle([px0+xx*SCALE, py0+yy*SCALE,
                                     px0+(xx+1)*SCALE-1, py0+(yy+1)*SCALE-1], fill=col)
        # label
        d.text((bx0+4, by0+2), "%s [%s]" % (text, mode), fill=(120,120,120))

if MODE == "both":
    render_menus("inkbox", 0)
    # shift second block down
    render_menus("unified", rows*(BTN_H+GAP) + PAD)
    # Actually render into two separate images for clarity
    def render_one(mode):
        im = Image.new("RGB", ((BTN_W+2*PAD)*SCALE, (rows*(BTN_H+GAP)+2*PAD)*SCALE), (0,0,0))
        global d, img
        d, img = ImageDraw.Draw(im), im
        render_menus(mode, 0)
        return im
    a = render_one("inkbox")
    b = render_one("unified")
    a.save("menu_inkbox_%s.png" % LANG)
    b.save("menu_unified_%s.png" % LANG)
    print("saved menu_inkbox_%s.png (旧: per-ink bbox) and menu_unified_%s.png (新: unified box)" % (LANG, LANG))
else:
    im = Image.new("RGB", ((BTN_W+2*PAD)*SCALE, (rows*(BTN_H+GAP)+2*PAD)*SCALE), (0,0,0))
    d, img = ImageDraw.Draw(im), im
    render_menus(MODE, 0)
    out = "menu_%s_%s.png" % (MODE, LANG)
    im.save(out)
    print("saved", out)

# report a few glyph metrics
for ch in "役戏戰戲新遊":
    cp = ord(ch)
    if cp in G:
        ink, iw, ih, adv = G[cp]
        print("%s U+%04X ink=%dx%d adv=%d" % (ch, cp, iw, ih, adv))
