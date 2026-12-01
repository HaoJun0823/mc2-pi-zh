#!/usr/bin/env python3
"""Extract RT_STRING table from a Windows PE (mc2res.dll) as ID -> UTF-16 text.

Mirrors GameOS/gameos/utils/pe_strings.cpp readPeStringTable(), but keeps the
original UTF-16 text instead of down-converting to cp1252 (which turns every
Chinese character into '?').

Usage: python extract_zh_strings.py <dll> <out.json>
"""
import json
import struct
import sys

RT_STRING = 6
SUBDIR = 0x80000000


def u16(d, o):
    return d[o] | (d[o + 1] << 8)


def u32(d, o):
    return d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (d[o + 3] << 24)


def entries(d, base, off):
    out = []
    if off + 16 > len(d):
        return out
    n = u16(d, off + 12) + u16(d, off + 14)
    for k in range(n):
        p = off + 16 + 8 * k
        if p + 8 > len(d):
            break
        out.append((u32(d, p), u32(d, p + 4)))
    return out


def extract(path):
    d = open(path, 'rb').read()
    if d[:2] != b'MZ':
        raise ValueError('not a PE')
    pe = u32(d, 0x3c)
    if d[pe:pe + 4] != b'PE\0\0':
        raise ValueError('bad PE signature')
    nsec = u16(d, pe + 6)
    optsz = u16(d, pe + 20)
    opt = pe + 24
    magic = u16(d, opt)
    dirs = opt + (96 if magic == 0x10b else 112)
    res_rva = u32(d, dirs + 16)
    if not res_rva:
        raise ValueError('no resource directory')

    sections = []
    sect = opt + optsz
    for i in range(nsec):
        s = sect + i * 40
        sections.append((u32(d, s + 12), u32(d, s + 8), u32(d, s + 20), u32(d, s + 16)))

    def file_off(rva):
        for va, vsize, rawptr, rawsize in sections:
            span = max(vsize, rawsize)
            if va <= rva < va + span and rva - va < rawsize:
                return rawptr + (rva - va)
        return -1

    base = file_off(res_rva)
    result = {}
    for typ, typ_off in entries(d, base, base):
        if typ != RT_STRING or not (typ_off & SUBDIR):
            continue
        for blk, blk_off in entries(d, base, base + (typ_off & ~SUBDIR)):
            if (blk & SUBDIR) or blk == 0 or not (blk_off & SUBDIR):
                continue
            langs = entries(d, base, base + (blk_off & ~SUBDIR))
            if not langs or (langs[0][1] & SUBDIR):
                continue
            ent = base + langs[0][1]
            if ent + 8 > len(d):
                continue
            p0 = file_off(u32(d, ent))
            ln = u32(d, ent + 4)
            if p0 < 0 or p0 + ln > len(d):
                continue
            p = p0
            end = p0 + ln
            for i in range(16):
                if p + 2 > end:
                    break
                n = u16(d, p)
                p += 2
                if n > (end - p) // 2:
                    break
                if n:
                    raw = d[p:p + 2 * n]
                    result[(blk - 1) * 16 + i] = raw.decode('utf-16le', errors='replace')
                p += 2 * n
    return result


if __name__ == '__main__':
    src, out = sys.argv[1], sys.argv[2]
    table = extract(src)
    zh = {str(k): v for k, v in table.items()
          if any('\u4e00' <= c <= '\u9fff' for c in v)}
    data = {
        'source': src,
        'total_strings': len(table),
        'chinese_strings': len(zh),
        'all': {str(k): v for k, v in sorted(table.items())},
        'chinese': dict(sorted(zh.items(), key=lambda kv: int(kv[0]))),
    }
    with open(out, 'w', encoding='utf-8') as f:
        json.dump(data, f, ensure_ascii=False, indent=2)
    print(f'extracted {len(table)} strings, {len(zh)} contain Chinese -> {out}')
    for k in list(sorted(zh, key=int))[:12]:
        print(f'  {k}: {zh[k][:70]!r}')
