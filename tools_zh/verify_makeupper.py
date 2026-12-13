# -*- coding: utf-8 -*-
"""V6 根因验证：MakeUpper()/CharUpperA 破坏 UTF-8 末字节 -> 大百科乱码 □□？

不启动游戏。用真实 Win32 CharUpperA 复现"修复前"，用 ASCII-only 复刻"修复后"，
再经 V5 的严格 zhUtf8Next 解码，证明：
  修复前：最后一个汉字末字节被写成 0x3F -> 解出 U+FFFD,U+FFFD,'?' -> □□？
  修复后：UTF-8 字节原样保留 -> 每字命中字形 -> 正常显示
"""
import ctypes
import sys

u32 = ctypes.windll.user32


def char_upper_a_buggy(utf8_bytes):
    """修复前：EString::MakeUpper -> KToUpper(CharUpperA)，系统 ACP 当 DBCS 处理。"""
    buf = ctypes.create_string_buffer(utf8_bytes)
    u32.CharUpperA(buf)
    return buf.value


def zh_ascii_upper_fixed(utf8_bytes):
    """修复后：zhAsciiUpper，只转 ASCII，>=0x80 字节原样保留。"""
    out = bytearray()
    for c in utf8_bytes:
        if c >= 0x80:
            out.append(c)
        elif 97 <= c <= 122:
            out.append(c - 32)
        else:
            out.append(c)
    return bytes(out)


def zh_utf8_next(buf, pos, count):
    """V5 的 zhUtf8Next：完整续字节校验，非法序列消耗 1 字节返回 U+FFFD。"""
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
            v = 0x80 <= c1 <= 0xBF and 0x80 <= c2 <= 0xBF
            if c == 0xE0:
                v = v and c1 >= 0xA0
            if c == 0xED:
                v = v and c1 <= 0x9F
            if v:
                return ((c & 0xF) << 12) | ((c1 & 0x3F) << 6) | (c2 & 0x3F), pos + 3
        return 0xFFFD, pos + 1
    if 0xF0 <= c <= 0xF4:
        if pos + 3 < count:
            c1, c2, c3 = buf[pos + 1], buf[pos + 2], buf[pos + 3]
            v = all(0x80 <= x <= 0xBF for x in (c1, c2, c3))
            if c == 0xF0:
                v = v and c1 >= 0x90
            if c == 0xF4:
                v = v and c1 <= 0x8F
            if v:
                return ((c & 7) << 18) | ((c1 & 0x3F) << 12) | \
                       ((c2 & 0x3F) << 6) | (c3 & 0x3F), pos + 4
        return 0xFFFD, pos + 1
    return 0xFFFD, pos + 1


def decode_display(utf8_bytes):
    """按渲染链路解码成码点序列，返回 (显示串, 是否有 U+FFFD)。"""
    out, i, n = [], 0, len(utf8_bytes)
    while i < n:
        cp, i = zh_utf8_next(utf8_bytes, i, n)
        out.append(cp)
    disp = ''.join(chr(cp) for cp in out)
    return disp, (0xFFFD in out)


WORDS = [
    '彈藥庫', '人員運輸機', '感應器控制', '感應器塔', '發電廠', '吉普車',
    '小型燃料箱', '佈雷艇', '攪局者', '哨兵', '彎刀', '動力裝甲', '武器設施',
    '中型自動砲', '大型脈衝雷射砲塔', '長程飛彈車', '增程粒子砲', '操控台',
]

print('=== V6 根因验证（不启动游戏）===')
print('系统 ACP =', ctypes.windll.kernel32.GetACP())
print()
print('%-22s %-12s %-12s' % ('字符串', '修复前显示', '修复后显示'))
buggy_count = 0
fixed_count = 0
for w in WORDS:
    orig = w.encode('utf-8')
    before = char_upper_a_buggy(orig)
    after = zh_ascii_upper_fixed(orig)
    disp_before, bad_before = decode_display(before)
    disp_after, bad_after = decode_display(after)
    if bad_before:
        buggy_count += 1
    if bad_after:
        fixed_count += 1
    mark_b = 'BAD □□？' if bad_before else 'OK'
    mark_a = 'BAD □□？' if bad_after else 'OK'
    print('%-22s %-12s %-12s' % (w, mark_b, mark_a))

print()
print('修复前损坏字符串数: %d / %d' % (buggy_count, len(WORDS)))
print('修复后损坏字符串数: %d / %d' % (fixed_count, len(WORDS)))

# 英文大写仍生效
for t in [b'fuel tank', b'large laser', b'admin cpu']:
    assert zh_ascii_upper_fixed(t) == t.upper(), t
print('英文 MakeUpper 仍正确: OK')
print()
print('结论:', 'PASS - MakeUpper ASCII-only 修复消除了 UTF-8 末字节损坏'
      if fixed_count == 0 else 'FAIL')
