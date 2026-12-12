# -*- coding: utf-8 -*-
"""
Offline simulation of the MC2 Chinese font pipeline.
Reproduces, without launching the game:
  zhCollectDictionaryCodepoints -> zhBuildRuntimeAtlas(cp_map_) -> glyphIndex
Feeds every string in the zh table plus the user-reported strings and reports
any codepoint that would map to -1 (blank glyph slot 0).
"""
import re, sys

ROOT = r"G:/Projects/mc2-pi-zh/tools_zh"

def zh_utf8_next(buf, pos, count):
    """Exact port of zhUtf8Next in gameos_graphics.cpp (V5: validated)."""
    c = buf[pos]
    if c < 0x80:
        return c, pos + 1
    if 0xC2 <= c <= 0xDF:
        if pos + 1 < count and 0x80 <= buf[pos + 1] <= 0xBF:
            return ((c & 0x1F) << 6) | (buf[pos + 1] & 0x3F), pos + 2
        return 0xFFFD, pos + 1
    if 0xE0 <= c <= 0xEF:
        if pos + 2 < count:
            c1, c2 = buf[pos + 1], buf[pos + 2]
            v = (0x80 <= c1 <= 0xBF) and (0x80 <= c2 <= 0xBF)
            if c == 0xE0: v = v and c1 >= 0xA0
            if c == 0xED: v = v and c1 <= 0x9F
            if v:
                return ((c & 0x0F) << 12) | ((c1 & 0x3F) << 6) | (c2 & 0x3F), pos + 3
        return 0xFFFD, pos + 1
    if 0xF0 <= c <= 0xF4:
        if pos + 3 < count:
            c1, c2, c3 = buf[pos + 1], buf[pos + 2], buf[pos + 3]
            v = (0x80 <= c1 <= 0xBF) and (0x80 <= c2 <= 0xBF) and (0x80 <= c3 <= 0xBF)
            if c == 0xF0: v = v and c1 >= 0x90
            if c == 0xF4: v = v and c1 <= 0x8F
            if v:
                return ((c & 0x07) << 18) | ((c1 & 0x3F) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F), pos + 4
        return 0xFFFD, pos + 1
    return 0xFFFD, pos + 1

def collect_cps(path):
    """Exact port of zhTextToCodepoints over the whole table file bytes."""
    raw = open(path, "rb").read()
    out = set(c for c in range(32, 127))
    i, n = 0, len(raw)
    while i < n:
        cp, i = zh_utf8_next(raw, i, n)
        if cp > 127:
            out.add(cp)
    return out

def build_cp_map(cps):
    """Exact port of the CJK half of zhBuildRuntimeAtlas."""
    ascii_count = 95
    total = ascii_count + (len(cps) - ascii_count)
    cp_map = {}
    it = sorted(cps)
    k = 0
    for slot in range(total):
        if slot < ascii_count:
            continue
        while k < len(it) and it[k] < 127:
            k += 1
        if k >= len(it):
            cp = 0xFFFD
        else:
            cp = it[k]; k += 1
        cp_map[cp] = slot
    return cp_map

def glyph_index(cp, cp_map):
    """Exact port of current glyphIndex (post 563ecbb)."""
    if cp in cp_map:
        return cp_map[cp]
    if cp_map:
        if 32 <= cp < 127:
            return cp - 32
        return -1
    # stock font path (not used in ZH mode)
    pos = cp - 32
    return pos if 0 <= pos < 0 else -1

def table_strings(path):
    out = []
    for line in open(path, "r", encoding="utf-8", errors="replace"):
        if "\t" not in line:
            continue
        out.append(line.split("\t", 1)[1].rstrip("\r\n"))
    return out

USER_STRINGS = [
    "中型自動砲", "中型自動炮", "增程粒子砲", "大型增程雷射",
    "增程雷射", "彈藥庫", "小型燃料箱", "大型燃料箱",
    "人員運輸機", "佈雷艇", "攻擊直昇機", "星際聯盟興起與滅亡",
    "內天體", "強力中型自動砲",
]

def main():
    tables = {
        "zh_tw.txt": ROOT + "/zh_tw.txt",
        "zh_cn.txt": ROOT + "/zh_cn.txt",
    }
    maps = {}
    for lang, path in tables.items():
        cps = collect_cps(path)
        cp_map = build_cp_map(cps)
        maps[lang] = (cps, cp_map)
        print(f"[{lang}] cps={len(cps)} cp_map={len(cp_map)} slots_max={max(cp_map.values())}")

    # A. cross-table coverage difference
    tw_cps, tw_map = maps["zh_tw.txt"]
    cn_cps, cn_map = maps["zh_cn.txt"]
    print("\n[A] codepoints in TW table but missing from CN atlas:", len(tw_cps - cn_cps))
    print("    samples:", "".join(sorted(chr(c) for c in (tw_cps - cn_cps))[:120]))
    print("[A] codepoints in CN table but missing from TW atlas:", len(cn_cps - tw_cps))
    print("    samples:", "".join(sorted(chr(c) for c in (cn_cps - tw_cps))[:120]))

    # B. every string in each table, decoded as the game would
    for lang, path in tables.items():
        cps, cp_map = maps[lang]
        missing = {}
        for s in table_strings(path):
            b = s.encode("utf-8", errors="replace")
            i, n = 0, len(b)
            while i < n:
                cp, i = zh_utf8_next(b, i, n)
                if cp > 127 and glyph_index(cp, cp_map) < 0:
                    missing[cp] = missing.get(cp, 0) + 1
        print(f"\n[B] {lang}: table strings with unmapped CJK = {len(missing)} distinct cps")
        for cp, cnt in sorted(missing.items(), key=lambda x: -x[1])[:30]:
            print(f"    U+{cp:04X} {chr(cp)!r} x{cnt}")

    # C. user-reported strings against each atlas
    print("\n[C] user-reported strings:")
    for s in USER_STRINGS:
        b = s.encode("utf-8")
        row = []
        for lang in ("zh_tw.txt", "zh_cn.txt"):
            cp_map = maps[lang][1]
            bad = []
            # decode full bytes INCLUDING a trailing truncation probe
            i, n = 0, len(b)
            while i < n:
                cp, i = zh_utf8_next(b, i, n)
                if glyph_index(cp, cp_map) < 0:
                    bad.append(chr(cp))
            row.append(f"{lang}:{'OK' if not bad else 'MISS ' + ''.join(bad)}")
        print(f"    {s!r:<20} " + "  ".join(row))

    # D. truncation probe: what does an incomplete UTF-8 tail decode to?
    print("\n[D] truncated-tail probe (simulates ctx ending in E7 A0 / E7 B3):")
    cp_map = maps["zh_tw.txt"][1]
    for tail in (b"\xe7\xa0", b"\xe7\xb3", b"\xe5\xba", b"\xe7\xa0\xb2"):
        i, n = 0, len(tail)
        seq = []
        while i < n:
            cp, i = zh_utf8_next(tail, i, n)
            seq.append((f"U+{cp:04X}", glyph_index(cp, cp_map)))
        print("   ", tail.hex(" "), "->", seq)

if __name__ == "__main__":
    main()
