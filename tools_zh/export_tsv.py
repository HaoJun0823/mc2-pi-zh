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
# newline='\n' keeps LF on Windows; the runtime splits on '\n' and a stray
# '\r' would be carried into the text (git also enforces eol=lf for these).
with open(dst, 'w', encoding='utf-8', newline='\n') as f:
    for k, v in sorted(data['chinese'].items(), key=lambda kv: int(kv[0])):
        # The original TW DLL stores long strings with leading alignment
        # spaces (up to 105). Runtime parses "id<TAB>text" with text = tab+1,
        # so those spaces land in the string and can break mission briefings.
        # Strip them at export time: an entry is exactly id<TAB>text.
        s = v.lstrip(' \t')
        # escape control chars so one entry stays on one line
        s = s.replace('\\', '\\\\').replace('\t', '\\t').replace('\n', '\\n').replace('\r', '\\r')
        f.write(f'{k}\t{s}\n')
print(f'wrote {len(data["chinese"])} entries -> {dst}')
