#!/usr/bin/env python3
"""Tests for scripts/build_campaign.py, on the made-up data tree and
catalogue of test_build_mission.py.

Run: python3 -m unittest discover -s scripts/tests
"""

import json
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_campaign as bc  # noqa: E402
import build_mission as bm  # noqa: E402
import validate_campaign as vc  # noqa: E402
from test_build_mission import CATALOGUE, SPEC, Tree  # noqa: E402

CAMPAIGN = """
[campaign]
id = "thor"
name = "Thorin"
cbills = 160000

[[group]]
missions = ["t1.toml"]
pre_video = "th_intro"

[[group]]
missions = ["t2.toml"]
video = "th_brief2"
"""


class Campaign(unittest.TestCase):
    def setUp(self):
        self.t = Tree(self)
        self.dir = os.path.join(self.t.dir.name, 'campaign')
        os.makedirs(self.dir)
        self.spec('t1.toml', SPEC)
        self.spec('t2.toml', SPEC.replace('id = "t1"', 'id = "t2"'))
        self.t.put('art/mcl_cm_op1_1.fit', 'FITini\nFITend\n')
        self.t.data = vc.DataTree([self.t.root])

    def spec(self, name, text):
        with open(os.path.join(self.dir, name), 'w') as f:
            f.write(text)

    def build(self, text=CAMPAIGN):
        return bc.build(text, self.dir, self.t.data, CATALOGUE, bm.unit_table(self.t.data))

    def test_campaign_file_lists_the_groups_in_order(self):
        files, _ = self.build()
        fit = vc.parse_fit(files['data/campaign/thor.fit'], 'thor')
        self.assertEqual(fit.get('Campaign', 'GroupCount'), '2')
        self.assertEqual(fit.get('Campaign', 'CBills'), '160000')
        self.assertEqual(fit.get('Campaign', 'CampaignName'), 'Thorin')
        self.assertEqual(fit.get('Group0Mission0', 'FileName'), 't1')
        self.assertEqual(fit.get('Group0Mission0', 'PurchaseFile'), 'purchase_t1')
        self.assertEqual(fit.get('Group1Mission0', 'FileName'), 't2')
        self.assertEqual(fit.get('Group0', 'PreVideo'), 'th_intro')
        self.assertEqual(fit.get('Group1', 'Video'), 'th_brief2')
        self.assertEqual(fit.get('Group0', 'NumberToComplete'), '1')

    def test_every_mission_is_built(self):
        files, missions = self.build()
        self.assertEqual(missions, [('t1', 'stock'), ('t2', 'stock')])
        self.assertIn('data/missions/t1.fit', files)
        self.assertIn('data/missions/t2.fit', files)

    def test_the_built_campaign_validates(self):
        files, missions = self.build()
        out = self.t.write(files)
        for m, _map in missions:
            with open(os.path.join(out, 'data', 'missions', '%s.pak' % m), 'w') as f:
                f.write('pak')
        data = vc.DataTree([out, self.t.root])
        issues = vc.check_campaign(data, os.path.join(out, 'data', 'campaign', 'thor.fit'))
        self.assertEqual([str(i) for i in issues if i.level == 'error'], [])

    def test_a_mission_in_two_groups_is_an_error(self):
        with self.assertRaises(bm.SpecError) as cm:
            self.build(CAMPAIGN.replace('missions = ["t2.toml"]', 'missions = ["t1.toml"]'))
        self.assertIn('twice', str(cm.exception))

    def test_a_missing_spec_is_an_error(self):
        with self.assertRaises(bm.SpecError) as cm:
            self.build(CAMPAIGN.replace('t2.toml', 'nope.toml'))
        self.assertIn('nope.toml', str(cm.exception))

    def test_a_missing_map_pak_writes_nothing(self):
        # checked before any file is written, so no half-installed campaign
        os.remove(os.path.join(self.t.root, 'missions', 'stock.pak'))
        cat = os.path.join(self.t.dir.name, 'maps.json')
        with open(cat, 'w') as f:
            json.dump(list(CATALOGUE.values()), f)
        self.spec('campaign.toml', CAMPAIGN)
        out = os.path.join(self.t.dir.name, 'game')
        status = bc.main(['--campaign', os.path.join(self.dir, 'campaign.toml'), '--src-data', self.t.root,
                          '--catalogue', cat, '--out', out])
        self.assertEqual(status, 2)
        self.assertFalse(os.path.exists(out))

    def test_a_group_needs_missions(self):
        with self.assertRaises(bm.SpecError) as cm:
            self.build(CAMPAIGN.replace('missions = ["t2.toml"]', 'missions = []'))
        self.assertIn('no missions', str(cm.exception))


if __name__ == '__main__':
    unittest.main()
