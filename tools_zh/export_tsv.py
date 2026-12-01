#!/usr/bin/env python3
"""Export the JSON string tables to plain-text TSV for runtime loading.

Format: one "id<TAB>utf8-text" per line. Text is JSON-decoded, so embedded
newlines/tabs are escaped as \\n / \\t and unescaped at load time.
"""
import json
import sys

src = sys.argv[1]
dst = sys.argv[2]

data = json.load(open(src, encoding='utf-8'))
with open(dst, 'w', encoding='utf-8') as f:
    for k, v in sorted(data['chinese'].items(), key=lambda kv: int(kv[0])):
        # escape control chars so one entry stays on one line
        s = v.replace('\\', '\\\\').replace('\t', '\\t').replace('\n', '\\n').replace('\r', '\\r')
        f.write(f'{k}\t{s}\n')
print(f'wrote {len(data["chinese"])} entries -> {dst}')
