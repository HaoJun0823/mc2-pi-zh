#!/usr/bin/env python3
"""Tests for scripts/build_mission.py on a made-up data tree and catalogue.

Run: python3 -m unittest discover -s scripts/tests
"""

import copy
import os
import re
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import build_mission as bm  # noqa: E402
import validate_campaign as vc  # noqa: E402

STOCK = """FITini

[Cameras]
f PositionX = 1.0

[Terrain]
f TerrainMinX = -6400.000000

[Forest0]
l Count = 3

[Warriors]
ul NumWarriors = 2

[Parts]
ul NumParts = 2

[Warrior1]
st Brain = "PBrain"

[Part1]
ul ObjectNumber = 45
ul ControlDataType = 1
b PlayerPart = TRUE
c TeamID = 0
f PositionX = 100.000000
f PositionY = 200.000000
st CSVFile = "Werewolf"

[Warrior2]
st Brain = "x"

[Part2]
ul ObjectNumber = 118
ul ControlDataType = 2
b PlayerPart = FALSE
c TeamID = 1
f PositionX = 900.000000
f PositionY = 950.000000
st CSVFile = "Harasser"

[Script]
st ScenarioScript = "stock"
FITend
"""

PURCHASE = """FITini
[Components]
b AllComponents = False
l Component0 = 7
l Component1 = 25
[Mechs]
st Mech0 = "werewolf"
FITend
"""

CATALOGUE = {'stock': {
    'name': 'stock', 'dumped': True,
    'starts': [{'x': 100.0, 'y': 200.0}, {'x': 900.0, 'y': 950.0}, {'x': 950.0, 'y': 900.0},
               {'x': 520.0, 'y': 560.0}],    # the last near the Hangar: its approach point
    'objects': [
        {'kind': 'building', 'type': 559, 'team': 1, 'x': 500.5, 'y': 600.25, 'row': 40, 'col': 50,
         'id': 122301, 'name': 'Hangar'},
        {'kind': 'building', 'type': 559, 'team': -1, 'x': -3000.0, 'y': 0.0, 'row': 70, 'col': 10, 'name': 'Hangar'},
    ]}}

SPEC = """
[mission]
id = "t1"
name = "Test"
map = "stock"
briefing = "Go."

[[unit]]
side = "player"
unit = "Werewolf"
at = 0

[[unit]]
side = "enemy"
unit = "Harasser"
at = 1
group = "guards"
brain = "guard"

[[unit]]
side = "enemy"
unit = "Harasser"
skill = "veteran"
at = 2
group = "wave"
brain = "wave"
release = "hangar"
target = "field"

[[objective]]
id = "field"
kind = "reach"
area = [300, 300]
message = "There."

[[objective]]
id = "hangar"
kind = "destroy_building"
building = "Hangar"
near = [450, 650]
after = "field"

[[objective]]
id = "wave"
kind = "destroy_units"
units = "wave"
after = "hangar"

[[objective]]
id = "guards"
kind = "destroy_units"
units = "guards"
secondary = true

[purchase]
mechs = ["werewolf"]
pilots = ["PMWFlash"]
"""


class Tree:
    def __init__(self, test):
        self.dir = tempfile.TemporaryDirectory()
        test.addCleanup(self.dir.cleanup)
        self.root = os.path.join(self.dir.name, 'src')
        self.put('missions/stock.fit', STOCK)
        self.put('missions/stock.pak', 'pak')
        self.put('missions/purchase01.fit', PURCHASE)
        self.put('missions/warriors/pbrain.abl', 'fsm pbrain;')
        self.put('missions/stock.abl', 'module stock;')
        self.put('textures/stock.burnin.tga', 'tga')
        self.data = vc.DataTree([self.root])
        self.catalogue = copy.deepcopy(CATALOGUE)    # a test may change its copy

    def put(self, rel, text):
        path = os.path.join(self.root, *rel.split('/'))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w') as f:
            f.write(text)

    def build(self, spec=SPEC, autoplay=False):
        return bm.build(spec, self.data, self.catalogue, bm.unit_table(self.data), autoplay)

    def write(self, files):
        out = os.path.join(self.dir.name, 'out')
        for rel, text in files.items():
            path = os.path.join(out, *rel.split('/'))
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'w') as f:
                f.write(text)
        with open(os.path.join(out, 'data', 'missions', 't1.pak'), 'w') as f:
            f.write('pak')
        return out


class Build(unittest.TestCase):
    def setUp(self):
        self.t = Tree(self)

    def test_the_built_mission_validates(self):
        files, _ = self.t.build()
        out = self.t.write(files)
        issues = vc.check_mission(vc.DataTree([out, self.t.root]), 't1')
        self.assertEqual([str(i) for i in issues], [])

    def test_map_blocks_and_color_map(self):
        files, _ = self.t.build()
        fit = vc.parse_fit(files['data/missions/t1.fit'], 't1')
        self.assertTrue(fit.has_block('Cameras') and fit.has_block('Forest0') and fit.has_block('Terrain'))
        self.assertEqual(fit.get('ColorMap', 'ColorMapName'), 'stock')
        self.assertFalse(fit.has_block('Script') and fit.get('Script', 'ScenarioScript') == 'stock')

    def test_units_from_the_stock_table_and_the_catalogue(self):
        files, _ = self.t.build()
        fit = vc.parse_fit(files['data/missions/t1.fit'], 't1')
        self.assertEqual(fit.get('Part1', 'ObjectNumber'), '45')
        self.assertEqual(fit.get('Part1', 'ObjectProfile'), 'PM207300')
        self.assertEqual(fit.get('Part2', 'ObjectProfile'), 'pv20500')
        self.assertEqual(fit.get('Part3', 'PositionX'), '950.000000')
        self.assertEqual(fit.get('Warrior3', 'Profile'), 'PMWVeteran')
        self.assertEqual(fit.get('Warrior2', 'Brain'), 't1_guard')

    def test_building_is_the_nearest_of_its_name_at_its_exact_position(self):
        files, _ = self.t.build()
        fit = vc.parse_fit(files['data/missions/t1.fit'], 't1')
        self.assertEqual(fit.get('Team0Objective1Condition0', 'PositionX'), '500.500000')
        self.assertEqual(fit.get('Team0Objective1Condition0', 'CellX'), '40')
        self.assertEqual(fit.get('Team0Objective1Condition0', 'CellY'), '50')

    def test_flags_follow_after(self):
        files, _ = self.t.build()
        fit = vc.parse_fit(files['data/missions/t1.fit'], 't1')
        self.assertEqual(fit.get('Team0Objective1', 'ActivateFlagID'), 'field')
        self.assertEqual(fit.get('Team0Objective1', 'ActivateOnFlag'), 'TRUE')
        self.assertEqual(fit.get('Team0Objective0Action0', 'FlagID'), 'field')
        self.assertEqual(fit.get('Team0Objective3', 'Priority'), '2')

    def test_the_wave_waits_on_its_objectives_index(self):
        files, _ = self.t.build()
        wave = files['data/missions/warriors/t1_wave_hangar_field.abl']
        self.assertIn('checkObjectiveStatus(1) == 1', wave)
        self.assertIn('300.0', wave)

    def test_autoplay_attacks_the_building_by_its_part_id(self):
        # the cell formula names nothing for some buildings (mc2_03's fuel tank)
        files, _ = self.t.build(autoplay=True)
        auto = files['data/missions/warriors/t1_autoplay.abl']
        self.assertIn('coreMoveTo(approach1, 0)', auto)
        self.assertIn('approach1[0] = 520.0', auto)   # the map start nearest the building
        self.assertIn('coreAttack(122301, TACORDER_PARAM_PURSUE + TACORDER_PARAM_OBLITERATE)', auto)
        self.assertNotIn('getTerrainObjectPartID', auto)
        self.assertIn('checkObjectiveStatus(2) == 1', auto)
        # the wave marches on the field: the autoplay waits for it there
        self.assertIn('point2[0] = 300.0', auto)
        fit = vc.parse_fit(files['data/missions/t1.fit'], 't1')
        self.assertEqual(fit.get('Warrior1', 'Brain'), 't1_autoplay')

    def test_purchase_components_come_from_a_stock_list(self):
        files, _ = self.t.build()
        self.assertIn('l Component1 = 25', files['data/missions/purchase_t1.fit'])


class Errors(unittest.TestCase):
    def setUp(self):
        self.t = Tree(self)

    def fails(self, old, new, words):
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(SPEC.replace(old, new, 1))
        self.assertIn(words, str(cm.exception))

    def test_unknown_unit(self):
        self.fails('unit = "Werewolf"', 'unit = "Atlas"', 'no stock mission uses')

    def test_start_out_of_range(self):
        self.fails('at = 0', 'at = 9', 'starts 0 to 3')

    def test_unknown_map(self):
        self.fails('map = "stock"', 'map = "nowhere"', 'not in the catalogue')

    def test_no_such_building(self):
        self.fails('building = "Hangar"', 'building = "Silo"', 'no building named Silo')

    def test_empty_group(self):
        self.fails('units = "wave"', 'units = "nobody"', 'no enemy units in group nobody')

    def test_after_must_be_an_objective(self):
        self.fails('after = "field"', 'after = "nowhere"', 'not an objective')

    def test_wave_release_must_be_an_objective(self):
        self.fails('release = "hangar"', 'release = "later"', 'release later')

    def test_bad_toml(self):
        self.fails('[mission]', '[mission', 'not valid TOML')

    def test_no_stock_list_sells_the_mechs(self):
        self.fails('mechs = ["werewolf"]', 'mechs = ["atlas"]', 'no stock purchase file sells')

    def test_ids_must_be_abl_identifiers(self):
        # they become ABL module, fsm and file names
        self.fails('id = "t1"', 'id = "t-1"', 'letters, digits and _')
        self.fails('id = "hangar"', 'id = "the hangar"', 'letters, digits and _')
        self.fails('group = "wave"', 'group = "wave 2"', 'letters, digits and _')

    def test_numbers_must_be_numbers(self):
        self.fails('kind = "reach"', 'kind = "reach"\nreward = "lots"', 'reward must be a number')
        self.fails('at = 0', 'at = 0.5', 'at must be a start number or [x, y]')

    def test_a_primary_objective_is_needed(self):
        spec = SPEC
        for oid in ('field', 'hangar', 'wave'):
            spec = spec.replace('id = "%s"\n' % oid, 'id = "%s"\nsecondary = true\n' % oid)
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(spec)
        self.assertIn('no primary objective', str(cm.exception))

    def test_a_far_approach_must_be_given(self):
        far = SPEC.replace('near = [450, 650]', 'near = [-2900, 50]')   # the other Hangar, no start near it
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(far)
        self.assertIn('approach', str(cm.exception))
        files, _ = self.t.build(far.replace('near = [-2900, 50]', 'near = [-2900, 50]\napproach = [-2800, 0]'),
                                autoplay=True)
        self.assertIn('approach1[0] = -2800.0', files['data/missions/warriors/t1_autoplay.abl'])


CONVOY = 'brain = "convoy"\nroute = [[400, 400], [600, 700]]\n'
PROTECT = '[[objective]]\nid = "keep"\nkind = "protect"\nbuilding = "Hangar"\nnear = [450, 650]\n'


class Kinds(unittest.TestCase):
    """The objective kinds and options the Thorin campaign needs."""

    def setUp(self):
        self.t = Tree(self)

    def fit(self, spec, autoplay=False):
        files, model = self.t.build(spec, autoplay=autoplay)
        self.files = files
        return vc.parse_fit(files['data/missions/t1.fit'], 't1'), model

    def test_capture_units_names_each_unit(self):
        fit, _ = self.fit(SPEC.replace('kind = "destroy_units"\nunits = "guards"',
                                       'kind = "capture_units"\nunits = "guards"'))
        b = 'Team0Objective3Condition0'
        self.assertEqual(fit.get(b, 'ConditionSpeciesString'), 'CaptureSpecificUnit')
        self.assertEqual(fit.get(b, 'ConditionSpecies'), '14')
        self.assertEqual(fit.get(b, 'PositionX'), '900.000000')

    def test_drive_off_counts_dead_or_fled(self):
        fit, _ = self.fit(SPEC.replace('kind = "destroy_units"\nunits = "guards"',
                                       'kind = "drive_off"\nunits = "guards"'))
        b = 'Team0Objective3Condition0'
        self.assertEqual(fit.get(b, 'ConditionSpeciesString'), 'DeadOrFledSpecificEnemyUnit')
        self.assertEqual(fit.get(b, 'ConditionSpecies'), '13')

    def test_a_deadline_is_a_failure_condition_on_time(self):
        fit, _ = self.fit(SPEC.replace('near = [450, 650]', 'near = [450, 650]\ndeadline = 300'))
        self.assertEqual(fit.get('Team0Objective1', 'NumFailureConditions'), '1')
        b = 'Team0Objective1FailureCondition0'
        self.assertEqual(fit.get(b, 'FailureConditionSpeciesString'), 'ElapsedMissionTime')
        self.assertEqual(fit.get(b, 'FailureConditionSpecies'), '23')
        self.assertEqual(fit.get(b, 'Time'), '300.000000')

    def test_protect_a_building_until_an_objective(self):
        # succeeds when "wave" succeeds (its flag), fails if the Hangar falls first
        fit, _ = self.fit(SPEC.replace('[purchase]', PROTECT + 'until = "wave"\nsecondary = true\n\n[purchase]'))
        b = 'Team0Objective4'
        self.assertEqual(fit.get(b + 'Condition0', 'ConditionSpeciesString'), 'BooleanFlagIsSet')
        self.assertEqual(fit.get(b + 'Condition0', 'FlagID'), 'wave')
        self.assertEqual(fit.get(b + 'FailureCondition0', 'FailureConditionSpeciesString'), 'DestroySpecificStructure')
        self.assertEqual(fit.get(b + 'FailureCondition0', 'CellX'), '40')
        # the objective it waits on sets the flag
        self.assertEqual(fit.get('Team0Objective2Action0', 'FlagID'), 'wave')
        issues = vc.check_mission(vc.DataTree([self.t.write(self.files), self.t.root]), 't1')
        self.assertEqual([str(i) for i in issues], [])

    def test_protect_needs_until(self):
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(SPEC.replace('[purchase]', PROTECT + 'secondary = true\n\n[purchase]'))
        self.assertIn('until', str(cm.exception))

    def test_variant_and_paint(self):
        fit, _ = self.fit(SPEC.replace('at = 0\n', 'at = 0\nvariant = 2\npaint = "enemy"\n', 1))
        self.assertEqual(fit.get('Part1', 'VariantNumber'), '2')
        self.assertEqual(fit.get('Part1', 'BaseColor'), str(bm.COLORS[('enemy', 1)][0]))

    def test_part_ids_follow_the_group_blocks(self):
        # 512 + commander * 16 * 12 + group * 12 + mate (calcPartId)
        _, model = self.fit(SPEC)
        self.assertEqual(bm.part_ids(model['parts']), [512, 512 + 192, 512 + 192 + 12])

    def guards(self, keys):
        return self.fit(SPEC.replace('group = "guards"\nbrain = "guard"\n', 'group = "guards"\n' + keys))

    def test_convoy_drives_its_route_and_ignores_contacts(self):
        fit, _ = self.guards(CONVOY)
        self.assertEqual(fit.get('Warrior2', 'Brain'), 't1_convoy_guards')
        abl = self.files['data/missions/warriors/t1_convoy_guards.abl']
        self.assertIn('convoyPath[1, 0] = 600.0', abl)
        self.assertIn('convoyState[1] = 2', abl)
        self.assertIn('convoyState[4] = 0', abl)          # from the first point, not the nearest
        self.assertIn('corePatrol(convoyState, convoyPath, -1)', abl)
        self.assertNotIn('trans noWeapons', abl)          # trucks carry no weapons
        self.assertIn('released = true;', abl.split('function update')[0])

    def test_convoy_released_by_an_objective(self):
        self.guards(CONVOY + 'release = "field"\n')
        abl = self.files['data/missions/warriors/t1_convoy_guards.abl']
        self.assertIn('checkObjectiveStatus(0) == 1', abl)
        self.assertNotIn('released = true;', abl.split('function update')[0])

    def test_convoy_needs_a_route(self):
        with self.assertRaises(bm.SpecError) as cm:
            self.guards('brain = "convoy"\n')
        self.assertIn('route', str(cm.exception))

    def test_a_group_shares_one_route(self):
        spec = SPEC.replace('group = "guards"\nbrain = "guard"\n', 'group = "guards"\n' + CONVOY)
        spec = spec.replace('[[objective]]', '[[unit]]\nside = "enemy"\nunit = "Harasser"\nat = 3\n'
                            'group = "guards"\nbrain = "convoy"\nroute = [[1, 1]]\n\n[[objective]]', 1)
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(spec)
        self.assertIn('group guards', str(cm.exception))

    def test_withdraw_on_an_objective(self):
        fit, _ = self.guards('brain = "guard"\nwithdraw = "hangar"\nexit = [0, 10]\n')
        self.assertEqual(fit.get('Warrior2', 'Brain'), 't1_guard_guards_withdraw')
        abl = self.files['data/missions/warriors/t1_guard_guards_withdraw.abl']
        self.assertIn('checkObjectiveStatus(1) == 1', abl)
        self.assertIn('exitPath[0, 1] = 10.0', abl)
        self.assertIn('corePatrol(exitState, exitPath, -1)', abl)
        self.assertIn('orderWithdraw;', abl)

    def test_a_convoy_can_withdraw_too(self):
        self.guards(CONVOY + 'withdraw = "field"\nexit = [0, 0]\n')
        self.assertIn('orderWithdraw;', self.files['data/missions/warriors/t1_convoy_guards_withdraw.abl'])

    def test_withdraw_needs_an_exit_and_an_objective(self):
        with self.assertRaises(bm.SpecError) as cm:
            self.guards('brain = "guard"\nwithdraw = "hangar"\n')
        self.assertIn('exit', str(cm.exception))
        with self.assertRaises(bm.SpecError) as cm:
            self.guards('brain = "guard"\nwithdraw = "nothing"\nexit = [0, 0]\n')
        self.assertIn('not an objective', str(cm.exception))

    def test_an_off_map_start_is_refused(self):
        self.t.catalogue['stock']['starts'][1]['offmap'] = True
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(SPEC)
        self.assertIn('off-map', str(cm.exception))

    def test_the_default_approach_skips_off_map_starts(self):
        self.t.catalogue['stock']['starts'][3]['offmap'] = True    # the one by the Hangar
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(SPEC)
        self.assertIn('approach', str(cm.exception))

    def test_a_deadline_cannot_go_on_a_protect(self):
        # the engine fails an objective only when all its failure conditions
        # succeed: a deadline would need the building lost as well
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(SPEC.replace('[purchase]', PROTECT + 'until = "wave"\ndeadline = 60\nsecondary = true\n\n'
                                      '[purchase]'))
        self.assertIn('deadline', str(cm.exception))

    def test_a_group_shares_one_withdraw(self):
        spec = SPEC.replace('group = "guards"\nbrain = "guard"\n',
                            'group = "guards"\nbrain = "guard"\nwithdraw = "hangar"\nexit = [0, 0]\n')
        spec = spec.replace('[[objective]]', '[[unit]]\nside = "enemy"\nunit = "Harasser"\nat = 3\n'
                            'group = "guards"\nbrain = "guard"\nwithdraw = "field"\nexit = [0, 0]\n\n'
                            '[[objective]]', 1)
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(spec)
        self.assertIn('withdraw', str(cm.exception))

    def test_too_many_enemy_groups(self):
        # part ids hold 16 group blocks per commander (calcPartId)
        extra = ''.join('[[unit]]\nside = "enemy"\nunit = "Harasser"\nat = [%d, 100]\ngroup = "g%d"\n\n'
                        % (10 * k, k) for k in range(15))
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(SPEC.replace('[[objective]]', extra + '[[objective]]', 1))
        self.assertIn('16', str(cm.exception))

    def test_autoplay_needs_something_to_play(self):
        spec = SPEC.replace('kind = "reach"\narea = [300, 300]\n',
                            'kind = "reach"\narea = [300, 300]\nsecondary = true\n')
        for oid in ('hangar', 'wave'):
            spec = spec.replace('id = "%s"\n' % oid, 'id = "%s"\nsecondary = true\n' % oid)
        spec = spec.replace('[purchase]', PROTECT + 'until = "wave"\n\n[purchase]')
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(spec, autoplay=True)
        self.assertIn('autoplay', str(cm.exception))

    def test_no_on_map_start_to_approach_from(self):
        for s in self.t.catalogue['stock']['starts']:
            s['offmap'] = True
        spec = SPEC.replace('at = 0\n', 'at = [100, 200]\n', 1).replace('at = 1\n', 'at = [900, 950]\n')
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(spec.replace('at = 2\n', 'at = [950, 900]\n'))
        self.assertIn('approach', str(cm.exception))
        self.assertIn('no on-map start', str(cm.exception))

    def test_autoplay_fits_the_engines_state_limit(self):
        # nine states per fsm (MAX_STATE_HANDLES_PER_MODULE 10, handle 0
        # unused): one state per objective, captures and approaches inside it
        self.fit(SPEC.replace('kind = "destroy_units"\nunits = "wave"', 'kind = "capture_units"\nunits = "wave"'),
                 autoplay=True)
        auto = self.files['data/missions/warriors/t1_autoplay.abl']
        self.assertLessEqual(len(re.findall(r'^state ', auto, re.M)), bm.MAX_FSM_STATES)
        self.assertNotIn('state s1a', auto)
        self.assertIn('state start;', auto)

    def test_autoplay_refuses_more_objectives_than_states(self):
        extra = ''.join('[[objective]]\nid = "r%d"\nkind = "reach"\narea = [%d, 300]\n\n' % (k, 100 * k)
                        for k in range(4))
        with self.assertRaises(bm.SpecError) as cm:
            self.t.build(SPEC.replace('[purchase]', extra + '[purchase]'), autoplay=True)
        self.assertIn('autoplay', str(cm.exception))
        files, _ = self.t.build(SPEC.replace('[purchase]', extra + '[purchase]'))   # fine without autoplay
        self.assertNotIn('data/missions/warriors/t1_autoplay.abl', files)

    def test_autoplay_captures_by_part_id(self):
        self.fit(SPEC.replace('kind = "destroy_units"\nunits = "wave"', 'kind = "capture_units"\nunits = "wave"'),
                 autoplay=True)
        self.assertIn('coreCapture(%d, 0)' % (512 + 192 + 12), self.files['data/missions/warriors/t1_autoplay.abl'])


class Defaults(unittest.TestCase):
    def test_player_pilots_differ_by_default(self):
        t = Tree(self)
        spec = SPEC.replace('[[unit]]\nside = "enemy"',
                            '[[unit]]\nside = "player"\nunit = "Werewolf"\nat = [120, 220]\n\n[[unit]]\nside = "enemy"', 1)
        _, model = t.build(spec)
        pilots = [p['pilot'] for p in model['parts'] if p['side'] == 'player']
        self.assertEqual(len(pilots), len(set(pilots)), pilots)

    def test_autoplay_plays_a_secondary_a_primary_waits_on(self):
        t = Tree(self)
        spec = SPEC.replace('id = "field"\n', 'id = "field"\nsecondary = true\n')
        files, _ = t.build(spec, autoplay=True)
        auto = files['data/missions/warriors/t1_autoplay.abl']
        self.assertIn('patrolPath0[0, 0] = 300.0', auto)    # the field is played first


if __name__ == '__main__':
    unittest.main()
