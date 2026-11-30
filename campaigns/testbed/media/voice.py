#!/usr/bin/env python3
"""Speak the lines of lines.txt with Kokoro (kokoro-onnx, Apache-2.0, runs
on the CPU) into voice/<id>.wav, one voice per speaker as cast.txt says.

lines.txt: id | speaker | text      cast.txt: speaker | voice | speed
A voice is a Kokoro voice name (af_*, am_* US, bf_*, bm_* UK). A line's
wav can be replaced by a real recording; build_media.sh takes whatever is
in voice/.

Setup, once (WSL or Linux; about 340 MB):
    python3 -m venv ~/kokoro/venv && ~/kokoro/venv/bin/pip install kokoro-onnx soundfile
    curl -LO https://github.com/thewh1teagle/kokoro-onnx/releases/download/model-files-v1.0/kokoro-v1.0.onnx
    curl -LO https://github.com/thewh1teagle/kokoro-onnx/releases/download/model-files-v1.0/voices-v1.0.bin
    (both into ~/kokoro)

usage: ~/kokoro/venv/bin/python voice.py [--kokoro DIR] [--only ID ...]
"""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def table(path, fields):
    rows = []
    with open(path, encoding='utf-8') as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            parts = [p.strip() for p in line.split('|', fields - 1)]
            if len(parts) != fields:
                sys.exit('%s:%d: expected %d fields separated by |' % (path, n, fields))
            rows.append(parts)
    return rows


def read_cast(path):
    """speaker -> (voice, speed)"""
    cast = {}
    for name, voice, speed in table(path, 3):
        try:
            cast[name] = (voice, float(speed))
        except ValueError:
            sys.exit('%s: %s: speed %r is not a number' % (path, name, speed))
    return cast


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--kokoro', default=os.path.expanduser('~/kokoro'),
                    help='directory with kokoro-v1.0.onnx and voices-v1.0.bin')
    ap.add_argument('--only', nargs='*', help='line ids to speak (default: all)')
    args = ap.parse_args()

    cast = read_cast(os.path.join(HERE, 'cast.txt'))
    lines = table(os.path.join(HERE, 'lines.txt'), 3)
    for lid, speaker, _ in lines:
        if speaker not in cast:
            sys.exit('lines.txt: %s: no %s in cast.txt' % (lid, speaker))
    unknown = set(args.only or ()) - {lid for lid, _, _ in lines}
    if unknown:
        sys.exit('--only: no line %s in lines.txt' % ', '.join(sorted(unknown)))

    import soundfile
    from kokoro_onnx import Kokoro
    kokoro = Kokoro(os.path.join(args.kokoro, 'kokoro-v1.0.onnx'), os.path.join(args.kokoro, 'voices-v1.0.bin'))
    out = os.path.join(HERE, 'voice')
    os.makedirs(out, exist_ok=True)
    for lid, speaker, text in lines:
        if args.only and lid not in args.only:
            continue
        voice, speed = cast[speaker]
        # the b* voices are British: speak them with British phonemes
        lang = 'en-gb' if voice.startswith('b') else 'en-us'
        samples, rate = kokoro.create(text, voice=voice, speed=speed, lang=lang)
        soundfile.write(os.path.join(out, lid + '.wav'), samples, rate, subtype='PCM_16')
        print('%-8s %-8s %-11s %.1fs' % (lid, speaker, voice, len(samples) / rate))


if __name__ == '__main__':
    main()
