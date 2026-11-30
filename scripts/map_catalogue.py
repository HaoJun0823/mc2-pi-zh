#!/usr/bin/env python3
"""Catalogue the stock maps for campaign authoring (pipeline stage 4).

For each mission: the map's size, sky, rain and water; its color map; every
part's start position (known-passable ground) with team and unit; nav
markers; the buildings its objectives name; and every building and turret on
the map, as the engine places them (type, name, team, exact position, cell).

The buildings come from the engine itself: run with MC2_DUMP_OBJECTS=1, a
mission prints one [OBJECT] line per building and turret when it starts
(code/mission.cpp). Those positions are the ones objectives must name
exactly (scripts/validate_campaign.py). Everything else comes from the
mission file.

Writes <out>.json (everything, for the skills) and <out>.md (a summary to
read).

usage: scripts/map_catalogue.py --src-data DIR --out campaigns/maps
           (--game-dir DIR | --from-logs DIR) [--missions "a b"] [--log-dir DIR] [-q]
  --game-dir DIR   run each mission there headless (xvfb-run, llvmpipe) for a
                   few frames to dump its buildings; the logs are kept in
                   --log-dir (default: <out>-logs)
  --from-logs DIR  read <mission>.log files from an earlier run instead
  --missions LIST  default: every mission in --src-data
"""

import argparse
import json
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import validate_campaign as vc  # noqa: E402

STRUCTURE_CONDITIONS = {4: 'DestroySpecificStructure', 9: 'CaptureOrDestroySpecificStructure',
                        15: 'CaptureStructure', 17: 'GuardSpecificStructure'}

OBJECT_LINE = re.compile(r'^\[OBJECT\] (\w+) type=(-?\d+) class=(-?\d+) team=(-?\d+) '
                         r'x=(-?[\d.]+) y=(-?[\d.]+) row=(-?\d+) col=(-?\d+) name="(.*)"\s*$')
MAP_LINE = re.compile(r'^\[MAP\] (\S+) side=([\d.]+) vertices=(\d+)')


def _num(value, cast=float):
    try:
        return cast(str(value).strip())
    except (TypeError, ValueError):
        return None


#---------------------------------------------------------------- mission file
def mission_facts(text, name):
    """What the mission file says about its map."""
    fit = vc.parse_fit(text, name)
    min_x = _num(fit.get('Terrain', 'TerrainMinX'))
    facts = {
        'side': abs(min_x) * 2 if min_x is not None else None,
        'sky': _num(fit.get('TheSky', 'SkyNumber'), int),
        'rain': _num(fit.get('Weather', 'ChanceOfRain'), int),
        'water': _num(fit.get('Water', 'Elevation')),
        'color_map': fit.get('ColorMap', 'ColorMapName') or name,
        'starts': [],
        'nav': [],
        'objective_buildings': [],
    }
    p = 1
    while fit.has_block('Part%d' % p):
        b = 'Part%d' % p
        x, y = _num(fit.get(b, 'PositionX')), _num(fit.get(b, 'PositionY'))
        if x is not None and y is not None:
            facts['starts'].append({
                'x': x, 'y': y,
                'team': _num(fit.get(b, 'TeamID'), int),
                'player': vc._bool(fit.get(b, 'PlayerPart')),
                'object': _num(fit.get(b, 'ObjectNumber'), int),
                'unit': fit.get(b, 'CSVFile') or '',
            })
        p += 1
    n = 0
    while fit.has_block('NavMarker%d' % n):
        b = 'NavMarker%d' % n
        facts['nav'].append({'x': _num(fit.get(b, 'xPos')), 'y': _num(fit.get(b, 'yPos')),
                             'radius': _num(fit.get(b, 'radius'))})
        n += 1
    for block in fit.order:
        m = re.match(r'^Team\d+Objective(\d+)(Condition|FailureCondition)\d+$', block)
        if not m:
            continue
        species = _num(fit.get(block, 'ConditionSpecies'), int)
        if species not in STRUCTURE_CONDITIONS:
            continue
        objective = block[:block.index(m.group(2))]
        facts['objective_buildings'].append({
            'x': _num(fit.get(block, 'PositionX')), 'y': _num(fit.get(block, 'PositionY')),
            'condition': STRUCTURE_CONDITIONS[species],
            'objective': fit.get(objective, 'Title') or objective,
        })
    return facts


#---------------------------------------------------------------- engine dump
def parse_dump(text):
    """The [MAP] and [OBJECT] lines of a run with MC2_DUMP_OBJECTS=1, or None."""
    side, objects, seen = None, [], False
    for line in text.replace('\r', '').split('\n'):
        m = MAP_LINE.match(line)
        if m:
            seen, side = True, float(m.group(2))
            continue
        m = OBJECT_LINE.match(line)
        if m:
            seen = True
            objects.append({'kind': m.group(1), 'type': int(m.group(2)), 'class': int(m.group(3)),
                            'team': int(m.group(4)), 'x': float(m.group(5)), 'y': float(m.group(6)),
                            'row': int(m.group(7)), 'col': int(m.group(8)), 'name': m.group(9)})
    return {'side': side, 'objects': objects} if seen else None


def _label(obj):
    return obj['name'] or '(unnamed type %d)' % obj['type']


def count_by_name(objects):
    """[(label, count)], most first, named before unnamed, then by label."""
    counts = {}
    for o in objects:
        counts[_label(o)] = counts.get(_label(o), 0) + 1
    return sorted(counts.items(), key=lambda kv: (-kv[1], kv[0].startswith('('), kv[0]))


#---------------------------------------------------------------- catalogue
def failure_reason(log):
    """Why a run gave no dump: its first STOP line, without the STOP prefix."""
    for line in log.replace('\r', '').split('\n'):
        if 'STOP:' in line:
            reason = line.split('STOP:', 1)[1].strip()
            reason = re.sub(r'^\[FATAL \d+\]\s*', '', reason)
            if reason and not reason.startswith('exiting'):
                return reason
    return None


def catalogue_entry(name, facts, dump, reason=None):
    entry = dict(facts)
    entry['name'] = name
    entry['dumped'] = dump is not None
    entry['dump_failed'] = reason
    objects = dump['objects'] if dump else []
    if dump and dump['side']:
        entry['side'] = dump['side']
    entry['objects'] = objects
    entry['buildings_total'] = sum(1 for o in objects if o['kind'] == 'building')
    entry['turrets_total'] = sum(1 for o in objects if o['kind'] == 'turret')
    # the objective's building, as the engine places it
    for ob in entry['objective_buildings']:
        for o in objects:
            if ob['x'] is not None and vc._close_enough(ob['x'], o['x']) and vc._close_enough(ob['y'], o['y']):
                ob.update({'name': o['name'], 'type': o['type'], 'row': o['row'], 'col': o['col']})
                break
    return entry


def _xy(x, y):
    return '(%.0f, %.0f)' % (x, y)


def render_markdown(entries):
    out = ['# Map catalogue', '',
           'Generated by `scripts/map_catalogue.py` (stage 4 of the campaign pipeline,',
           '`planning/future-features/MISSION-AUTHORING.md`). Positions are world units;',
           'objectives must name a unit or building by its exact position, which',
           '`maps.json` holds in full. Part starts are known-passable ground.', '']
    out.append('| Map | Size | Sky | Rain | Buildings | Turrets | Starts | Color map |')
    out.append('|---|---|---|---|---|---|---|---|')
    for e in entries:
        out.append('| [%s](#%s) | %s | %s | %s%% | %s | %s | %d | %s |' % (
            e['name'], e['name'].lower(), '%.0f' % e['side'] if e['side'] else '?',
            e['sky'] if e['sky'] is not None else '?', e['rain'] if e['rain'] is not None else 0,
            e['buildings_total'] if e['dumped'] else '?', e['turrets_total'] if e['dumped'] else '?',
            len(e['starts']), e['color_map']))
    for e in entries:
        out += ['', '## %s' % e['name'], '']
        out.append('Size %s, sky %s, rain %s%%, water at %s, color map `%s`.' % (
            '%.0f' % e['side'] if e['side'] else '?', e['sky'] if e['sky'] is not None else '?',
            e['rain'] or 0,
            '%.0f' % e['water'] if e['water'] is not None else '?', e['color_map']))
        players = [s for s in e['starts'] if s['player']]
        others = [s for s in e['starts'] if not s['player']]
        if players:
            out.append('')
            out.append('Player starts: ' + ', '.join('%s %s' % (s['unit'] or s['object'], _xy(s['x'], s['y']))
                                                    for s in players) + '.')
        if others:
            teams = {}
            for s in others:
                teams.setdefault(s['team'], []).append(s)
            for team in sorted(teams, key=lambda t: (t is None, t)):
                units = teams[team]
                out.append('')
                out.append('Team %s: %d units, e.g. %s.' % (
                    team, len(units), ', '.join('%s %s' % (s['unit'] or s['object'], _xy(s['x'], s['y']))
                                                for s in units[:4])))
        if e['nav']:
            out.append('')
            out.append('Nav markers: ' + ', '.join(_xy(n['x'], n['y']) for n in e['nav']) + '.')
        if e['objective_buildings']:
            out.append('')
            out.append('Buildings its objectives name:')
            for ob in e['objective_buildings']:
                out.append('- %s %s, %s (%s)' % (ob.get('name') or 'building', _xy(ob['x'], ob['y']),
                                                ob['condition'], ob['objective']))
        out.append('')
        if not e['dumped']:
            why = e.get('dump_failed')
            out.append('Buildings: not dumped (%s).' % (
                'the mission did not load: %s' % why if why else 'run with --game-dir'))
            continue
        counts = count_by_name(e['objects'])
        out.append('Buildings and turrets (%d): %s.' % (
            len(e['objects']), ', '.join('%s x%d' % (n, c) if c > 1 else n for n, c in counts[:25])
            + (', ...' if len(counts) > 25 else '')))
    out.append('')
    return '\n'.join(out)


#---------------------------------------------------------------- running
def dump_mission(game_dir, name, log_path, frames=3, timeout=180):
    """Run a mission headless with MC2_DUMP_OBJECTS=1; the log text."""
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE='1', SDL_AUDIODRIVER='dummy',
               MC2_STOP_EXITS='1', MC2_DUMP_OBJECTS='1')
    cmd = ['xvfb-run', '-a', '-s', '-screen 0 800x600x24',
           './mc2', '-mission', name, '-autoexit', str(frames)]
    try:
        r = subprocess.run(cmd, cwd=game_dir, env=env, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, timeout=timeout)
        text = r.stdout.decode('latin-1')
    except subprocess.TimeoutExpired as e:
        text = (e.stdout or b'').decode('latin-1') + '\n[catalogue] timed out\n'
    with open(log_path, 'w') as f:
        f.write(text)
    return text


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--src-data', required=True)
    ap.add_argument('--out', required=True, help='output path without extension')
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument('--game-dir')
    src.add_argument('--from-logs')
    ap.add_argument('--missions', default='')
    ap.add_argument('--log-dir')
    ap.add_argument('-q', '--quiet', action='store_true')
    args = ap.parse_args(argv)

    data = vc.DataTree([args.src_data])
    names = args.missions.split() or vc.all_missions(data)
    log_dir = args.from_logs or args.log_dir or args.out + '-logs'
    os.makedirs(log_dir, exist_ok=True)
    entries, missing = [], []
    for name in names:
        text = data.read('missions/%s.fit' % name)
        if text is None:
            missing.append(name)
            continue
        log_path = os.path.join(log_dir, '%s.log' % name)
        if args.game_dir:
            if not args.quiet:
                print('dumping %s' % name, flush=True)
            log = dump_mission(args.game_dir, name, log_path)
        else:
            log = ''
            if os.path.exists(log_path):
                with open(log_path, encoding='latin-1') as f:
                    log = f.read()
        dump = parse_dump(log)
        if dump is None:
            missing.append(name)
        entries.append(catalogue_entry(name, mission_facts(text, name), dump,
                                       failure_reason(log) if dump is None else None))

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out + '.json', 'w') as f:
        json.dump(entries, f, indent=1)
    with open(args.out + '.md', 'w') as f:
        f.write(render_markdown(entries))
    print('map_catalogue: %d maps, %d without a building dump%s' % (
        len(entries), len(missing), (': ' + ' '.join(missing)) if missing else ''))
    return 0


if __name__ == '__main__':
    sys.exit(main())
