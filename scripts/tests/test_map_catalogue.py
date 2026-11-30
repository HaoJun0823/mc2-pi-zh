#!/usr/bin/env python3
"""Tests for scripts/map_catalogue.py on made-up mission files and logs.

Run: python3 -m unittest discover -s scripts/tests
"""

import contextlib
import io
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import map_catalogue as mc  # noqa: E402

MISSION = """FITini

[Water]
f Elevation = 350.000000

[Terrain]
f TerrainMinX = -6400.000000
f TerrainMinY = 6400.000000

[Warriors]
ul NumWarriors = 2

[Parts]
ul NumParts = 2

[Warrior1]
st Brain = "PBrain"

[Part1]
ul ObjectNumber = 45
b PlayerPart = TRUE
c TeamID = 0
f PositionX = 2496.000244
f PositionY = -1941.333618
st CSVFile = "Werewolf"

[Warrior2]
st Brain = "guard"

[Part2]
ul ObjectNumber = 118
b PlayerPart = FALSE
c TeamID = 1
f PositionX = 3989.333496
f PositionY = 362.666473
st CSVFile = "Harasser"

[NavMarker0]
f xPos = 3136.000000
f yPos = -789.333313
f radius = 256.000000

[NavMarkers]
ul NumNavMarkers = 1

[Weather]
l ChanceOfRain = 30

[TheSky]
l SkyNumber = 4

[Team0Objectives]
ul NumObjectives = 1

[Team0Objective0]
st Title = "Destroy Hangar"
ul NumConditions = 1
ul NumActions = 0

[Team0Objective0Condition0]
ul ConditionSpecies = 4
st ConditionSpeciesString = "DestroySpecificStructure"
f PositionX = 3221.333008
f PositionY = -277.333344

[Script]
st ScenarioScript = "m1"
FITend
"""

LOG = """some startup noise
[MISSION] m1 started
[MAP] m1 side=12800.0 vertices=101 buildings=3 turrets=1
[OBJECT] building type=559 class=16 team=1 x=3221.333008 y=-277.333344 row=225 col=156 name="Hangar"
[OBJECT] building type=600 class=16 team=-1 x=100.000000 y=200.000000 row=10 col=20 name="Hangar"
[OBJECT] building type=601 class=16 team=-1 x=150.000000 y=250.000000 row=11 col=21 name=""
[OBJECT] turret type=700 class=30 team=1 x=4000.000000 y=300.000000 row=30 col=40 name="Gun Turret"
[AUTOEXIT] 3 gameplay frames
"""


class Facts(unittest.TestCase):
    def test_mission_facts(self):
        f = mc.mission_facts(MISSION, 'm1')
        self.assertEqual(f['side'], 12800.0)
        self.assertEqual(f['sky'], 4)
        self.assertEqual(f['rain'], 30)
        self.assertEqual(f['water'], 350.0)
        self.assertEqual(f['color_map'], 'm1')
        self.assertEqual(len(f['starts']), 2)
        player = [s for s in f['starts'] if s['player']]
        self.assertEqual(player[0]['unit'], 'Werewolf')
        self.assertEqual(player[0]['x'], 2496.000244)
        self.assertEqual(f['nav'], [{'x': 3136.0, 'y': -789.333313, 'radius': 256.0}])
        self.assertEqual(f['objective_buildings'], [{'x': 3221.333008, 'y': -277.333344,
                                                     'condition': 'DestroySpecificStructure',
                                                     'objective': 'Destroy Hangar'}])

    def test_color_map_from_the_block(self):
        f = mc.mission_facts(MISSION.replace('[Script]', '[ColorMap]\nst ColorMapName = "mc2_01"\n\n[Script]'), 'tb')
        self.assertEqual(f['color_map'], 'mc2_01')


class Dump(unittest.TestCase):
    def test_parse_dump(self):
        d = mc.parse_dump(LOG)
        self.assertEqual(d['side'], 12800.0)
        self.assertEqual(len(d['objects']), 4)
        hangar = d['objects'][0]
        self.assertEqual(hangar, {'kind': 'building', 'type': 559, 'class': 16, 'team': 1,
                                  'x': 3221.333008, 'y': -277.333344, 'row': 225, 'col': 156,
                                  'name': 'Hangar'})
        self.assertEqual(d['objects'][3]['kind'], 'turret')

    def test_no_dump_lines(self):
        self.assertIsNone(mc.parse_dump('nothing here\n'))

    def test_counts_by_name(self):
        d = mc.parse_dump(LOG)
        self.assertEqual(mc.count_by_name(d['objects']),
                         [('Hangar', 2), ('Gun Turret', 1), ('(unnamed type 601)', 1)])


class Render(unittest.TestCase):
    def entry(self):
        return mc.catalogue_entry('m1', mc.mission_facts(MISSION, 'm1'), mc.parse_dump(LOG))

    def test_entry_links_objective_buildings_to_the_dump(self):
        e = self.entry()
        self.assertEqual(e['objective_buildings'][0]['name'], 'Hangar')
        self.assertEqual(e['objective_buildings'][0]['row'], 225)

    def test_markdown(self):
        md = mc.render_markdown([self.entry()])
        self.assertIn('## m1', md)
        self.assertIn('12800', md)
        self.assertIn('Hangar', md)
        self.assertIn('2496', md)          # a known-passable start
        self.assertIn('Werewolf', md)

    def test_markdown_without_a_dump(self):
        e = mc.catalogue_entry('m2', mc.mission_facts(MISSION, 'm2'), None)
        self.assertIn('not dumped', mc.render_markdown([e]))

    def test_why_a_dump_failed(self):
        log = 'noise\nSTOP:  [FATAL 0]  Mission.init: unreadable move data\nSTOP: exiting\n'
        self.assertEqual(mc.failure_reason(log), 'Mission.init: unreadable move data')
        self.assertIsNone(mc.failure_reason('all fine\n'))
        e = mc.catalogue_entry('m2', mc.mission_facts(MISSION, 'm2'), None, 'unreadable move data')
        self.assertIn('unreadable move data', mc.render_markdown([e]))

    def test_unknown_values_print_as_a_question_mark(self):
        e = mc.catalogue_entry('m2', mc.mission_facts(MISSION.replace('l SkyNumber = 4', ''), 'm2'), None)
        self.assertNotIn('None', mc.render_markdown([e]))

    def test_json_round_trip(self):
        out = json.loads(json.dumps([self.entry()]))
        self.assertEqual(out[0]['name'], 'm1')


class Main(unittest.TestCase):
    def test_from_logs(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, 'src')
            os.makedirs(os.path.join(src, 'missions'))
            with open(os.path.join(src, 'missions', 'm1.fit'), 'w') as f:
                f.write(MISSION)
            logs = os.path.join(d, 'logs')
            os.makedirs(logs)
            with open(os.path.join(logs, 'm1.log'), 'w') as f:
                f.write(LOG)
            out = os.path.join(d, 'maps')
            with contextlib.redirect_stdout(io.StringIO()):
                status = mc.main(['--src-data', src, '--from-logs', logs, '--out', out, '-q'])
            self.assertEqual(status, 0)
            with open(out + '.json') as f:
                self.assertEqual(json.load(f)[0]['buildings_total'], 3)
            with open(out + '.md') as f:
                self.assertIn('## m1', f.read())


if __name__ == '__main__':
    unittest.main()
