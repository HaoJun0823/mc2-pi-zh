#!/usr/bin/env python3
"""Tests for scripts/offmap_scan.py: finding missions (loose and in FST
archives) and reading the game's [OFFMAP] lines. No game is run.

Run: python3 -m unittest discover -s scripts/tests
"""

import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import offmap_scan as om  # noqa: E402


def make_fst(path, names):
    """An FST holding empty files with these names."""
    head = struct.pack('<II', 0xFADDECAF, len(names))
    entries = b''.join(om.FST_ENTRY.pack(0, 0, 0, 0, n.encode()) for n in names)
    with open(path, 'wb') as f:
        f.write(head + entries)


class FindMissions(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.game = self.dir.name
        os.makedirs(os.path.join(self.game, 'data', 'missions', 'warriors'))

    def tearDown(self):
        self.dir.cleanup()

    def touch(self, *parts):
        with open(os.path.join(self.game, *parts), 'w') as f:
            f.write('x')

    def test_loose_mission_needs_a_pak(self):
        self.touch('data', 'missions', 'Lasko11.fit')
        self.touch('data', 'missions', 'lasko11.pak')
        self.touch('data', 'missions', 'gamesys.fit')          # no .pak: not a mission
        self.touch('data', 'missions', 'warriors', 'x.fit')   # below missions/
        self.assertEqual(om.find_missions(self.game), ['lasko11'])

    def test_packed_missions_with_backslashes(self):
        make_fst(os.path.join(self.game, 'mission.fst'),
                 ['data\\missions\\mc2_01.fit', 'data\\missions\\mc2_01.pak',
                  'data/missions/tut_02.fit', 'data/missions/tut_02.pak',
                  'data\\missions\\gamesys.fit'])
        self.assertEqual(om.find_missions(self.game), ['mc2_01', 'tut_02'])

    def test_fit_loose_and_pak_packed(self):
        self.touch('data', 'missions', 'lasko5.fit')
        make_fst(os.path.join(self.game, 'mission.fst'), ['data\\missions\\lasko5.pak'])
        self.assertEqual(om.find_missions(self.game), ['lasko5'])

    def test_not_an_fst(self):
        with open(os.path.join(self.game, 'junk.fst'), 'wb') as f:
            f.write(b'\x00\x01')
        self.assertEqual(om.fst_names(os.path.join(self.game, 'junk.fst')), [])


class ReportLines(unittest.TestCase):
    def test_unit_line(self):
        m = om.UNIT_RE.match('[OFFMAP] lasko11: Bushwacker, enemy (team 1, commander 1), '
                             'starts off the map at 917 -3605 (cell 174,111)')
        self.assertIsNotNone(m)
        self.assertEqual(m.group(1), 'OFFMAP')
        self.assertEqual(m.group(2), 'lasko11')
        self.assertEqual(m.group(3), 'Bushwacker')
        self.assertEqual(m.group(4), 'enemy')
        self.assertEqual((m.group(7), m.group(8)), ('917', '-3605'))

    def test_after_line_and_name_with_comma(self):
        m = om.UNIT_RE.match('[OFFMAP-AFTER] mc2_12: LRM Carrier, Mk II, ally (team 0, commander 2), '
                             'starts off the map at -12 3700 (cell 2,89)')
        self.assertIsNotNone(m)
        self.assertEqual(m.group(1), 'OFFMAP-AFTER')
        self.assertEqual(m.group(3), 'LRM Carrier, Mk II')
        self.assertEqual(m.group(4), 'ally')

    def test_count_line(self):
        m = om.COUNT_RE.match('[OFFMAP] lasko5: 14 unit(s) start off the map')
        self.assertEqual((m.group(1), m.group(2), m.group(3)), ('OFFMAP', 'lasko5', '14'))


if __name__ == '__main__':
    unittest.main()
