#!/usr/bin/env python3
"""Build a campaign: every mission spec it names, and its campaign file
(stage 5 of the campaign pipeline; missions by scripts/build_mission.py).

A campaign spec is a TOML file (campaigns/<campaign>/campaign.toml):

  [campaign]  id (the file is data/campaign/<id>.fit, listed in New
              Campaign next to the stock one), name, cbills (starting
              C-Bills), final_video
  [[group]]   missions (mission spec files, relative to the campaign spec),
              need (how many to complete; default all), pre_video (full
              screen, before the group), video (mission selection's pane),
              operation (the operation screen; default the stock first
              one), tune

Groups are played in order. Each mission's purchase file is its own
(purchase_<id>), as build_mission.py writes it.

usage: scripts/build_campaign.py --campaign FILE --src-data DIR --catalogue maps.json
           --out DIR [--autoplay]
"""

import argparse
import json
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_mission as bm  # noqa: E402
import validate_campaign as vc  # noqa: E402

SpecError = bm.SpecError


def render_campaign(c, groups):
    """The campaign .fit: groups is [(group spec, [mission ids])]."""
    out = ['FITini', '', '[Campaign]', '', 'l GroupCount = %d' % len(groups),
           'l CBills = %d' % c['cbills'], 'st CampaignName = %s' % bm._str(c['name']),
           'st FinalVideo = %s' % bm._str(c.get('final_video', '')), '']
    for g, (grp, ids) in enumerate(groups):
        out += ['[Group%d]' % g, '', 'l NumberToComplete = %d' % grp['need'], 'l MissionCount = %d' % len(ids),
                'st OperationFile = %s' % bm._str(grp.get('operation', 'MCL_CM_op1_1'))]
        if grp.get('pre_video'):
            out.append('st PreVideo = %s' % bm._str(grp['pre_video']))
        # Video must be there, even empty (LogisticsMissionInfo asserts)
        out += ['st Video = %s' % bm._str(grp.get('video', '')), 'l Tune = %d' % grp.get('tune', 22), '']
        for k, mid in enumerate(ids):
            out += ['[Group%dMission%d]' % (g, k), '', 'st FileName = %s' % bm._str(mid), 'b Mandatory = TRUE',
                    'st PurchaseFile = %s' % bm._str('purchase_%s' % mid), 'b PlayLogistics = 1',
                    'b PlaySalvage = 1', 'b PlayPilotPromotion = 1', 'b PlayPurchasing = 1',
                    'b PlaySelection = 0', '']
    out += ['FITend', '']
    return '\n'.join(out)


def build(text, spec_dir, data, catalogue, units, autoplay=False):
    """({relative path: text} for the campaign and all its missions,
    [(mission id, map) in order])."""
    spec = bm.load_spec(text)
    c = spec.get('campaign') or {}
    for key in ('id', 'name'):
        if not c.get(key):
            raise SpecError('[campaign] needs %s' % key)
    bm._ident(c['id'], '[campaign] id')
    c['cbills'] = int(bm._number(c, 'cbills', 0, '[campaign]'))
    files, groups, seen = {}, [], {}
    for g, grp in enumerate(spec.get('group') or []):
        where = 'group %d' % g
        names = grp.get('missions') or []
        if not names:
            raise SpecError('%s has no missions' % where)
        ids = []
        for name in names:
            path = os.path.join(spec_dir, name)
            if not os.path.isfile(path):
                raise SpecError('%s: no mission spec %s' % (where, name))
            with open(path) as f:
                try:
                    mfiles, model = bm.build(f.read(), data, catalogue, units, autoplay)
                except SpecError as e:
                    raise SpecError('%s: %s' % (name, e))
            mid = model['mission']['id']
            if mid in seen:
                raise SpecError('%s: mission %s is in the campaign twice (also %s)' % (where, mid, seen[mid]))
            seen[mid] = where
            files.update(mfiles)
            ids.append((mid, model['mission']['map']))
        grp = dict(grp)
        grp['need'] = int(bm._number(grp, 'need', len(ids), where))
        if not 1 <= grp['need'] <= len(ids):
            raise SpecError('%s: need must be 1 to %d' % (where, len(ids)))
        groups.append((grp, ids))
    if not groups:
        raise SpecError('no [[group]]')
    files['data/campaign/%s.fit' % c['id']] = render_campaign(
        c, [(grp, [mid for mid, _map in ids]) for grp, ids in groups])
    return files, [pair for _grp, ids in groups for pair in ids]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--campaign', required=True)
    ap.add_argument('--src-data', required=True)
    ap.add_argument('--catalogue', required=True, help='maps.json from scripts/map_catalogue.py')
    ap.add_argument('--out', required=True, help='game directory (or a staging one) to write into')
    ap.add_argument('--autoplay', action='store_true', help='test only: the player units play the objectives')
    args = ap.parse_args(argv)

    if not os.path.isfile(args.catalogue):
        print('build_campaign: no catalogue %s (scripts/map_catalogue.py makes it)' % args.catalogue,
              file=sys.stderr)
        return 2
    data = vc.DataTree([args.src_data])
    with open(args.catalogue) as f:
        catalogue = {e['name'].lower(): e for e in json.load(f)}
    with open(args.campaign) as f:
        text = f.read()
    try:
        files, missions = build(text, os.path.dirname(os.path.abspath(args.campaign)), data, catalogue,
                                bm.unit_table(data), args.autoplay)
    except SpecError as e:
        print('build_campaign: %s: %s' % (args.campaign, e), file=sys.stderr)
        return 2
    # each mission's .pak is its map's: all found before anything is
    # written, so a failure leaves no half-installed campaign
    paks = []
    for mid, mapname in missions:
        pak = data.path('missions/%s.pak' % mapname)
        if not pak:
            print('build_campaign: %s: no loose missions/%s.pak in %s' % (mid, mapname, args.src_data),
                  file=sys.stderr)
            return 2
        paks.append((pak, mid))
    for rel, body in files.items():
        path = os.path.join(args.out, *rel.split('/'))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', newline='\n') as f:
            f.write(body)
    for pak, mid in paks:
        shutil.copyfile(pak, os.path.join(args.out, 'data', 'missions', '%s.pak' % mid))
    cid = bm.load_spec(text)['campaign']['id']
    print('build_campaign: %s: %d missions, %d files into %s' % (cid, len(missions), len(files), args.out))
    roots = ['--root', args.out, '--root', args.src_data]
    status = vc.main(roots + ['--campaign', os.path.join(args.out, 'data', 'campaign', '%s.fit' % cid)])
    return status


if __name__ == '__main__':
    sys.exit(main())
