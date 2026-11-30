#!/usr/bin/env python3
"""Tests for the line and cast tables of campaigns/testbed/media/voice.py
(the Kokoro part needs the model and is not tested here).

Run: python3 -m unittest discover -s scripts/tests
"""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                '..', '..', 'campaigns', 'testbed', 'media'))
import voice  # noqa: E402


class Tables(unittest.TestCase):
    def file(self, text):
        f = tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False, encoding='utf-8')
        f.write(text)
        f.close()
        self.addCleanup(os.remove, f.name)
        return f.name

    def test_comments_and_blank_lines_are_skipped(self):
        rows = voice.table(self.file('# id | speaker | text\n\nradio1 | Flash | Go.\n'), 3)
        self.assertEqual(rows, [['radio1', 'Flash', 'Go.']])

    def test_the_text_may_hold_a_bar(self):
        rows = voice.table(self.file('a | Flash | left | right\n'), 3)
        self.assertEqual(rows, [['a', 'Flash', 'left | right']])

    def test_too_few_fields_is_an_error(self):
        with self.assertRaises(SystemExit) as cm:
            voice.table(self.file('a | Flash\n'), 3)
        self.assertIn(':1: expected 3 fields', str(cm.exception))

    def test_cast_speeds_are_numbers(self):
        cast = voice.read_cast(self.file('Flash | af_bella | 1.05\n'))
        self.assertEqual(cast, {'Flash': ('af_bella', 1.05)})
        with self.assertRaises(SystemExit) as cm:
            voice.read_cast(self.file('Flash | af_bella | fast\n'))
        self.assertIn('not a number', str(cm.exception))

    def test_the_testbed_lines_all_have_a_voice(self):
        here = os.path.dirname(voice.__file__)
        cast = voice.read_cast(os.path.join(here, 'cast.txt'))
        for lid, speaker, _ in voice.table(os.path.join(here, 'lines.txt'), 3):
            self.assertIn(speaker, cast, lid)


if __name__ == '__main__':
    unittest.main()
