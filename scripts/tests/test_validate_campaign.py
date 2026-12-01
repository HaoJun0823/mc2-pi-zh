#!/usr/bin/env python3
"""Tests for scripts/validate_campaign.py on small made-up data trees.

Run: python3 -m unittest discover -s scripts/tests
"""

import contextlib
import io
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import validate_campaign as vc  # noqa: E402


# A minimal mission that passes: one player mech, one enemy, one objective
# that kills the enemy, a second objective gated on a flag the first sets.
MISSION = """FITini

[Warriors]
ul NumWarriors = 2

[Parts]
ul NumParts = 2

[Warrior1]
st Profile = "pmwflash"
st Brain = "PBrain"
l NumCells = 0

[Part1]
ul ObjectNumber = 45
c TeamID = 0
ul Pilot = 1
f PositionX = 2496.000244
f PositionY = -1941.333618

[Warrior2]
st Profile = "PMWGreen"
st Brain = "guard"
l NumCells = 1

[Warrior2Cell0]
l Cell = 2
l MemType = 1
f Value = 150.000000

[Part2]
ul ObjectNumber = 16
c TeamID = 1
ul Pilot = 2
f PositionX = 3264.000244
f PositionY = 1983.999878

[MissionSettings]
st MissionName = "Test"
b MissionNameUseResourceString = FALSE
st Blurb = "First line
second line"

[Objectives Version]
ul Version = 3

[Team0Objectives]
ul NumObjectives = 2

[Team0Objective0]
st Title = "Kill it"
b ActivateOnFlag = FALSE
st ActivateFlagID = "0"
ul NumConditions = 1
ul NumActions = 2
ul NumFailureConditions = 0
ul NumFailureActions = 0

[Team0Objective0Condition0]
ul ConditionSpecies = 3
st ConditionSpeciesString = "DestroySpecificEnemyUnit"
f PositionX = 3264.000244
f PositionY = 1983.999878

[Team0Objective0Action0]
ul ActionSpecies = 4
st ActionSpeciesString = "SetBooleanFlag"
st FlagID = "go"
b Value = TRUE

[Team0Objective0Action1]
ul ActionSpecies = 0
st ActionSpeciesString = "PlayBIK"
st AVIFileName = "data\\movies\\call1.bik"

[Team0Objective1]
st Title = "Then this"
b ActivateOnFlag = TRUE
st ActivateFlagID = "go"
ul NumConditions = 0
ul NumActions = 0
ul NumFailureConditions = 0
ul NumFailureActions = 0

[Team1Objectives]
ul NumObjectives = 0

[Script]
st ScenarioScript = "m1"
FITend
"""

CAMPAIGN = """FITini

[Campaign]
l GroupCount = 1
l CBills = 50000
st CampaignName = "Test"
st FinalVideo = ""

[Group0]
l NumberToComplete = 1
l MissionCount = 1
st OperationFile = "op1"
st Video = "brief"

[Group0Mission0]
st FileName = "m1"
st PurchaseFile = "buy1"

FITend
"""


class Tree:
    """A made-up data tree in a temporary directory, laid out as mc2srcdata."""

    def __init__(self, test):
        self.dir = tempfile.TemporaryDirectory()
        test.addCleanup(self.dir.cleanup)
        self.root = self.dir.name

    def put(self, rel, text=''):
        path = os.path.join(self.root, *rel.split('/'))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        mode = 'wb' if isinstance(text, bytes) else 'w'
        with open(path, mode) as f:
            f.write(text)
        return path

    def standard(self, mission=MISSION, campaign=CAMPAIGN):
        self.put('missions/m1.fit', mission)
        self.put('missions/m1.pak', 'pak')
        self.put('missions/m1.abl', 'module m1;')
        self.put('missions/warriors/pbrain.abl', 'fsm pbrain;')
        self.put('missions/warriors/guard.abl', 'fsm guard;')
        self.put('missions/buy1.fit', 'FITini\n[Mechs]\nst Mech0 = "werewolf"\nFITend\n')
        self.put('textures/m1.burnin.tga', 'tga')
        self.put('art/op1.fit', 'FITini\nFITend\n')
        self.put('movies/brief.mpg', 'mpg')
        self.put('movies/call1.mpg', 'mpg')
        self.put('campaign/campaign.fit', campaign)
        return self

    def data(self):
        return vc.DataTree([self.root])


def errors(issues):
    return [i for i in issues if i.level == 'error']


def warnings(issues):
    return [i for i in issues if i.level == 'warning']


def messages(issues):
    return ' | '.join(i.message for i in issues)


class Parse(unittest.TestCase):
    def test_blocks_values_and_multiline_strings(self):
        fit = vc.parse_fit(MISSION, 'm1.fit')
        self.assertEqual(fit.errors, [])
        self.assertEqual(fit.get('Warriors', 'NumWarriors'), '2')
        self.assertEqual(fit.get('Part1', 'PositionX'), '2496.000244')
        self.assertEqual(fit.get('MissionSettings', 'Blurb'), 'First line\nsecond line')
        self.assertEqual(fit.get('Script', 'ScenarioScript'), 'm1')
        self.assertTrue(fit.has_block('Objectives Version'))

    def test_arrays_and_trailing_comments(self):
        fit = vc.parse_fit('FITini\n[A]\nl[3] Mates = 1,2,3,\nl Component0 = 7\t\t//Heat Sink\nFITend\n', 'a.fit')
        self.assertEqual(fit.get('A', 'Mates'), '1,2,3,')
        self.assertEqual(fit.get('A', 'Component0'), '7')

    def test_unterminated_string_is_an_error(self):
        fit = vc.parse_fit('FITini\n[A]\nst Name = "no end\nFITend\n', 'a.fit')
        self.assertTrue(fit.errors)

    def test_end_marker_in_any_case(self):
        # two stock campaign files end with "FitEnd"
        fit = vc.parse_fit('FITini\n[A]\nl X = 1\nFitEnd\n', 'a.fit')
        self.assertEqual(fit.errors, [])

    def test_a_string_line_starting_a_block_is_an_error(self):
        # FitIniFile starts a block at any line whose first character is '['
        fit = vc.parse_fit('FITini\n[A]\nst Blurb = "one\n[two] three"\nFITend\n', 'a.fit')
        self.assertTrue(any('[' in m and 'block' in m for _l, m in fit.errors), fit.errors)

    def test_indented_lines_are_not_read(self):
        # the engine reads blocks and keys from the first character of a line
        fit = vc.parse_fit('FITini\n[A]\n  l X = 1\nl Y = 2\nFITend\n', 'a.fit')
        self.assertIsNone(fit.get('A', 'X'))
        self.assertEqual(fit.get('A', 'Y'), '2')
        self.assertEqual([line for line, _t in fit.indented], [3])

    def test_keys_any_case_with_their_type(self):
        fit = vc.parse_fit('FITini\n[A]\nst brain = "x"\nl NumParts = 3\nFITend\n', 'a.fit')
        self.assertEqual(fit.get('A', 'Brain'), 'x')
        self.assertEqual(fit.type_of('A', 'numparts'), 'l')

    def test_comment_lines_are_recorded(self):
        fit = vc.parse_fit('FITini\n// see [Cameras]\n[A]\nl X = 1\nFITend\n', 'a.fit')
        self.assertEqual(fit.comments, [(2, '// see [Cameras]')])


class Data(unittest.TestCase):
    def test_finds_loose_files_any_case_with_or_without_data_prefix(self):
        t = Tree(self)
        t.put('missions/M1.fit', 'x')
        t.put('data/missions/m2.fit', 'x')
        d = t.data()
        self.assertTrue(d.exists('missions/m1.fit'))
        self.assertTrue(d.exists('missions/M2.FIT'))
        self.assertFalse(d.exists('missions/m3.fit'))

    def test_finds_names_inside_fst_archives(self):
        t = Tree(self)
        entry = struct.Struct('<IIII250s')
        name = b'data/textures/m9.burnin.tga'
        blob = struct.pack('<II', 0xCADDECAF, 1) + entry.pack(8 + entry.size, 1, 1, 0, name) + b'x'
        t.put('textures.fst', blob)
        self.assertTrue(t.data().exists('textures/m9.burnin.tga'))

    def test_first_root_wins(self):
        a, b = Tree(self), Tree(self)
        a.put('missions/m1.fit', 'from a')
        b.put('missions/m1.fit', 'from b')
        d = vc.DataTree([a.root, b.root])
        self.assertEqual(d.read('missions/m1.fit'), 'from a')


class Mission(unittest.TestCase):
    def check(self, mission=MISSION, edit=None):
        t = Tree(self).standard(mission)
        if edit:
            edit(t)
        return vc.check_mission(t.data(), 'm1')

    def test_a_good_mission_passes(self):
        issues = self.check()
        self.assertEqual(errors(issues), [], messages(issues))
        self.assertEqual(warnings(issues), [], messages(issues))

    def test_missing_mission_file(self):
        issues = vc.check_mission(Tree(self).data(), 'nope')
        self.assertIn('nope.fit', messages(errors(issues)))

    def test_part_count_must_match_the_blocks(self):
        issues = self.check(MISSION.replace('ul NumParts = 2', 'ul NumParts = 3'))
        self.assertIn('NumParts', messages(errors(issues)))

    def test_blocks_past_the_count_are_only_a_warning(self):
        # the engine reads the first NumParts parts and ignores the rest
        issues = self.check(MISSION.replace('ul NumParts = 2', 'ul NumParts = 1')
                                   .replace('[Team0Objective0Condition0]\nul ConditionSpecies = 3',
                                            '[Team0Objective0Condition0]\nul ConditionSpecies = 1'))
        self.assertEqual(errors(issues), [], messages(issues))
        self.assertIn('NumParts', messages(warnings(issues)))

    def test_a_count_with_the_wrong_type_is_not_read(self):
        # mission.cpp reads NumParts with readIdULong, which looks for "ul NumParts"
        issues = self.check(MISSION.replace('ul NumParts = 2', 'l NumParts = 2'))
        self.assertIn('"ul NumParts"', messages(errors(issues)))

    def test_an_indented_key_is_an_error(self):
        issues = self.check(MISSION.replace('ul NumParts = 2', '  ul NumParts = 2'))
        self.assertIn('indented', messages(errors(issues)))

    def test_cell_count_must_match_the_blocks(self):
        issues = self.check(MISSION.replace('l NumCells = 1', 'l NumCells = 3'))
        self.assertIn('NumCells', messages(errors(issues)))

    def test_pilot_must_be_a_warrior(self):
        issues = self.check(MISSION.replace('ul Pilot = 2', 'ul Pilot = 7'))
        self.assertIn('Pilot', messages(errors(issues)))

    def test_brain_must_exist(self):
        issues = self.check(MISSION.replace('"guard"', '"nobrain"'))
        self.assertIn('nobrain', messages(errors(issues)))

    def test_a_name_may_carry_its_extension(self):
        # stock mc2_12 names a brain "....abl"; FullPathFileName::init adds
        # the extension only when it is missing
        issues = self.check(MISSION.replace('"guard"', '"guard.abl"'))
        self.assertEqual(errors(issues), [], messages(issues))

    def test_script_must_exist(self):
        issues = self.check(MISSION.replace('st ScenarioScript = "m1"', 'st ScenarioScript = "gone"'))
        self.assertIn('gone.abl', messages(errors(issues)))

    def test_map_pak_must_exist(self):
        issues = self.check(edit=lambda t: os.remove(os.path.join(t.root, 'missions', 'm1.pak')))
        self.assertIn('m1.pak', messages(errors(issues)))

    def test_a_reused_map_needs_its_textures_named(self):
        # the testbed's pink terrain: m1.pak is a copy of stock's map, whose
        # textures are found by stock's name, not m1's
        def edit(t):
            os.remove(os.path.join(t.root, 'textures', 'm1.burnin.tga'))
            t.put('missions/stock.pak', 'pak')
            t.put('textures/stock.burnin.tga', 'tga')
        issues = self.check(edit=edit)
        self.assertIn('pink', messages(errors(issues)))
        self.assertIn('ColorMapName = "stock"', messages(errors(issues)))

    def test_a_map_without_a_color_map_is_a_warning(self):
        # older maps (stock m0101, ai_glenn) draw with per-tile textures and
        # have no color map: not an error unless the map is a reused one
        issues = self.check(edit=lambda t: os.remove(os.path.join(t.root, 'textures', 'm1.burnin.tga')))
        self.assertEqual(errors(issues), [])
        self.assertIn('pink', messages(warnings(issues)))

    def test_color_map_name_points_the_textures_elsewhere(self):
        def edit(t):
            os.remove(os.path.join(t.root, 'textures', 'm1.burnin.tga'))
            t.put('textures/stock.tga', 'tga')
        mission = MISSION.replace('[Script]', '[ColorMap]\nst ColorMapName = "stock"\n\n[Script]')
        self.assertEqual(errors(self.check(mission, edit)), [])

    def test_unit_condition_must_match_a_part_start(self):
        issues = self.check(MISSION.replace('f PositionX = 3264.000244\nf PositionY = 1983.999878\n\n[Team0Objective0Action0]',
                                            'f PositionX = 3300.0\nf PositionY = 1983.999878\n\n[Team0Objective0Action0]'))
        self.assertIn('no part starts', messages(errors(issues)))

    def test_unit_condition_matches_within_the_engines_tolerance(self):
        issues = self.check(MISSION.replace('f PositionX = 3264.000244\nf PositionY = 1983.999878\n\n[Team0Objective0Action0]',
                                            'f PositionX = 3264.0003\nf PositionY = 1983.999878\n\n[Team0Objective0Action0]'))
        self.assertEqual(errors(issues), [], messages(issues))

    def failure_condition(self, x):
        # objective 1 fails if the unit at x is destroyed (key names as in
        # stock mc2_10: FailureConditionSpecies, not ConditionSpecies)
        return MISSION.replace(
            'st ActivateFlagID = "go"\nul NumConditions = 0\nul NumActions = 0\nul NumFailureConditions = 0',
            'st ActivateFlagID = "go"\nul NumConditions = 0\nul NumActions = 0\nul NumFailureConditions = 1').replace(
            '[Team1Objectives]',
            '[Team0Objective1FailureCondition0]\nul FailureConditionSpecies = 3\n'
            'st FailureConditionSpeciesString = "DestroySpecificEnemyUnit"\n'
            'f PositionX = %s\nf PositionY = 1983.999878\n\n[Team1Objectives]' % x)

    def test_failure_condition_must_match_a_part_start(self):
        issues = self.check(self.failure_condition('3300.0'))
        self.assertIn('no part starts', messages(errors(issues)))

    def test_failure_condition_at_a_part_start_passes(self):
        issues = self.check(self.failure_condition('3264.000244'))
        self.assertEqual(errors(issues), [], messages(issues))

    def test_condition_count_must_match_the_blocks(self):
        issues = self.check(MISSION.replace('ul NumActions = 2', 'ul NumActions = 3'))
        self.assertIn('NumActions', messages(errors(issues)))

    def test_objective_count_must_match_the_blocks(self):
        issues = self.check(MISSION.replace('ul NumObjectives = 2', 'ul NumObjectives = 3'))
        self.assertIn('NumObjectives', messages(errors(issues)))

    def test_a_flag_nothing_sets_is_an_error(self):
        issues = self.check(MISSION.replace('st FlagID = "go"', 'st FlagID = "went"'))
        self.assertIn('"go"', messages(errors(issues)))

    def test_old_numeric_flags_match_ids(self):
        mission = (MISSION.replace('st FlagID = "go"', 'ul FlagIndex = 4')
                          .replace('st ActivateFlagID = "go"', 'ul ActivateFlagIndex = 4'))
        self.assertEqual(errors(self.check(mission)), [])

    def test_a_missing_movie_is_a_warning(self):
        issues = self.check(edit=lambda t: os.remove(os.path.join(t.root, 'movies', 'call1.mpg')))
        self.assertEqual(errors(issues), [])
        self.assertIn('call1', messages(warnings(issues)))

    def test_source_movies_count(self):
        def edit(t):
            os.remove(os.path.join(t.root, 'movies', 'call1.mpg'))
            t.put('movies/call1.mp4', 'mp4')
        self.assertEqual(warnings(self.check(edit=edit)), [])

    def test_comments_are_harmless(self):
        # the engine finds blocks and keys only at the start of a line, so a
        # comment can never be read as either
        issues = self.check(MISSION.replace('FITini\n', 'FITini\n// copied from [Cameras]\n', 1))
        self.assertEqual(errors(issues) + warnings(issues), [], messages(issues))

    def test_parse_errors_are_errors(self):
        issues = self.check(MISSION.replace('st MissionName = "Test"', 'st MissionName = "Test'))
        self.assertTrue(errors(issues))


class Campaign(unittest.TestCase):
    def check(self, campaign=CAMPAIGN, edit=None):
        t = Tree(self).standard(campaign=campaign)
        if edit:
            edit(t)
        return vc.check_campaign(t.data(), os.path.join(t.root, 'campaign', 'campaign.fit'))

    def test_a_good_campaign_passes(self):
        issues = self.check()
        self.assertEqual(errors(issues), [], messages(issues))
        self.assertEqual(warnings(issues), [], messages(issues))

    def test_group_count_must_match_the_blocks(self):
        issues = self.check(CAMPAIGN.replace('l GroupCount = 1', 'l GroupCount = 2'))
        self.assertIn('GroupCount', messages(errors(issues)))

    def test_mission_count_must_match_the_blocks(self):
        issues = self.check(CAMPAIGN.replace('l MissionCount = 1', 'l MissionCount = 2'))
        self.assertIn('MissionCount', messages(errors(issues)))

    def test_cannot_need_more_missions_than_the_group_has(self):
        issues = self.check(CAMPAIGN.replace('l NumberToComplete = 1', 'l NumberToComplete = 2'))
        self.assertIn('NumberToComplete', messages(errors(issues)))

    def test_missions_are_checked_too(self):
        issues = self.check(edit=lambda t: os.remove(os.path.join(t.root, 'missions', 'm1.pak')))
        self.assertIn('m1.pak', messages(errors(issues)))

    def test_purchase_file_must_exist(self):
        issues = self.check(CAMPAIGN.replace('"buy1"', '"buy9"'))
        self.assertIn('buy9', messages(errors(issues)))

    def test_operation_screen_must_exist(self):
        issues = self.check(CAMPAIGN.replace('"op1"', '"op9"'))
        self.assertIn('op9', messages(errors(issues)))

    def test_a_missing_group_video_is_a_warning(self):
        issues = self.check(CAMPAIGN.replace('st Video = "brief"', 'st Video = "nobrief"'))
        self.assertEqual(errors(issues), [])
        self.assertIn('nobrief', messages(warnings(issues)))


class Main(unittest.TestCase):
    def run_main(self, args):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            return vc.main(args), out.getvalue()

    def test_exit_status(self):
        t = Tree(self).standard()
        self.assertEqual(self.run_main(['--root', t.root, '--mission', 'm1', '-q'])[0], 0)
        self.assertEqual(self.run_main(['--root', t.root, '--mission', 'nope', '-q'])[0], 1)
        self.assertEqual(self.run_main(['--root', t.root, '--campaign',
                                        os.path.join(t.root, 'campaign', 'campaign.fit'), '-q'])[0], 0)

    def test_a_missing_root_is_reported(self):
        status, out = self.run_main(['--root', '/no/such/dir', '--mission', 'm1'])
        self.assertEqual(status, 2)
        self.assertIn('/no/such/dir', out)


if __name__ == '__main__':
    unittest.main()
