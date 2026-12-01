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

    def test_objective_buildings_follow_the_counts(self):
        # a stale condition past NumConditions is not read by the engine
        stale = MISSION.replace('[Script]', '[Team0Objective0Condition1]\nul ConditionSpecies = 4\n'
                                            'f PositionX = 1.0\nf PositionY = 2.0\n\n[Script]')
        self.assertEqual(len(mc.mission_facts(stale, 'm1')['objective_buildings']), 1)

    def test_version_2_conditions_have_no_team(self):
        old = (MISSION.replace('[Team0Objective0Condition0]', '[Objective0Condition0]')
                      .replace('[Team0Objectives]', '[Objectives Version]\nul Version = 2\n\n[Team0Objectives]'))
        self.assertEqual(len(mc.mission_facts(old, 'm1')['objective_buildings']), 1)

    def test_missing_coordinates_do_not_crash(self):
        text = MISSION.replace('f xPos = 3136.000000\n', '').replace(
            'f PositionY = -277.333344\n', '')
        e = mc.catalogue_entry('m1', mc.mission_facts(text, 'm1'), mc.parse_dump(LOG))
        self.assertIn('?', mc.render_markdown([e]))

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

    def test_a_lost_object_line_is_noticed(self):
        # stderr can land inside a buffered stdout line and spoil it
        broken = LOG.replace('[OBJECT] building type=600', 'STOP: x [OBJECT] building type=600')
        e = mc.catalogue_entry('m1', mc.mission_facts(MISSION, 'm1'), mc.parse_dump(broken))
        self.assertIn('incomplete', mc.render_markdown([e]))
        whole = mc.catalogue_entry('m1', mc.mission_facts(MISSION, 'm1'), mc.parse_dump(LOG))
        self.assertNotIn('incomplete', mc.render_markdown([whole]))

    def test_part_id(self):
        # newer dumps carry the part id ABL orders take; older ones do not
        line = ('[OBJECT] building type=600 class=16 team=-1 x=1.000000 y=2.000000 '
                'row=3 col=4 id=1234567 name="Large Fuel Tank"\n')
        o = mc.parse_dump('[MAP] m side=1.0 vertices=1 buildings=1 turrets=0\n' + line)['objects'][0]
        self.assertEqual((o['id'], o['name']), (1234567, 'Large Fuel Tank'))
        self.assertNotIn('id', mc.parse_dump(LOG)['objects'][0])

    def test_starts_in_the_off_map_strip_are_marked(self):
        # the engine's MC2_OFFMAP_REPORT line, positions rounded to the metre
        log = LOG + ('[OFFMAP] m1: Harasser, enemy (team 1, commander 1), starts off the map at '
                     '3989 363 (cell 40,200)\n[OFFMAP] m1: 1 unit(s) start off the map\n')
        e = mc.catalogue_entry('m1', mc.mission_facts(MISSION, 'm1'), mc.parse_dump(log))
        self.assertEqual([s['offmap'] for s in e['starts']], [False, True])
        # no report (an older game): unknown, not "on the map"
        e = mc.catalogue_entry('m1', mc.mission_facts(MISSION, 'm1'), mc.parse_dump(LOG))
        self.assertNotIn('offmap', e['starts'][0])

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
    def run_main(self, args):
        with contextlib.redirect_stdout(io.StringIO()) as out, contextlib.redirect_stderr(out):
            return mc.main(args), out.getvalue()

    def tree(self, d, logs=True):
        src = os.path.join(d, 'src')
        os.makedirs(os.path.join(src, 'missions'))
        for name in ('m1', 'm2'):
            with open(os.path.join(src, 'missions', name + '.fit'), 'w') as f:
                f.write(MISSION)
        logdir = os.path.join(d, 'logs')
        os.makedirs(logdir)
        if logs:
            with open(os.path.join(logdir, 'm1.log'), 'w') as f:
                f.write(LOG)
        return src, logdir

    def test_an_undumped_map_fails_unless_allowed(self):
        with tempfile.TemporaryDirectory() as d:
            src, logs = self.tree(d)
            out = os.path.join(d, 'maps')
            self.assertEqual(self.run_main(['--src-data', src, '--from-logs', logs, '--out', out])[0], 1)
            self.assertEqual(self.run_main(['--src-data', src, '--from-logs', logs, '--out', out,
                                            '--allow-undumped', 'm2'])[0], 0)

    def test_a_game_dir_without_the_game_is_reported(self):
        with tempfile.TemporaryDirectory() as d:
            src, _ = self.tree(d)
            status, text = self.run_main(['--src-data', src, '--game-dir', d, '--out', os.path.join(d, 'maps')])
            self.assertEqual(status, 2)
            self.assertIn('mc2', text)

    def test_options_cfg_is_made_from_minprefs(self):
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, 'minprefs.cfg'), 'w') as f:
                f.write('prefs')
            mc.prepare_game_dir(d)
            with open(os.path.join(d, 'options.cfg')) as f:
                self.assertEqual(f.read(), 'prefs')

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
            status, _ = self.run_main(['--src-data', src, '--from-logs', logs, '--out', out, '-q'])
            self.assertEqual(status, 0)
            with open(out + '.json') as f:
                self.assertEqual(json.load(f)[0]['buildings_total'], 3)
            with open(out + '.md') as f:
                self.assertIn('## m1', f.read())


if __name__ == '__main__':
    unittest.main()
