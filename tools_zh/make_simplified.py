#!/usr/bin/env python3
"""Generate Simplified-Chinese variant of the extracted Traditional string table.

Uses OpenCC t2s (with Taiwan phrase corrections). Keeps the traditional table
untouched and writes a parallel zh-cn table with the same IDs.
"""
import json
import sys

import opencc

src = sys.argv[1] if len(sys.argv) > 1 else 'zh_traditional.json'
dst = sys.argv[2] if len(sys.argv) > 2 else 'zh_simplified.json'

data = json.load(open(src, encoding='utf-8'))
conv = opencc.OpenCC('t2s')

all_cn = {}
chinese_cn = {}
for k, v in data['all'].items():
    s = conv.convert(v)
    all_cn[k] = s
    if k in data['chinese']:
        chinese_cn[k] = s

out = {
    'source': data['source'],
    'converted_from': src,
    'converter': 'opencc t2s',
    'total_strings': data['total_strings'],
    'chinese_strings': data['chinese_strings'],
    'all': all_cn,
    'chinese': chinese_cn,
}
with open(dst, 'w', encoding='utf-8') as f:
    json.dump(out, f, ensure_ascii=False, indent=2)

print(f'converted {len(all_cn)} strings -> {dst}')
for k in ['10000', '10001', '10006', '16432', '16433']:
    if k in all_cn:
        print(f'  {k}:')
        print(f'    TW: {data["all"][k][:90]!r}')
        print(f'    CN: {all_cn[k][:90]!r}')
