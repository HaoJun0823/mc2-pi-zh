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
           (--game-dir DIR | --from-logs DIR) [--missions "a b"] [--log-dir DIR]
           [--allow-undumped "a b"] [-q]
  exit 1 when a map could not be dumped (unless allowed) or its dump is
  incomplete, 2 when --game-dir cannot run the game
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
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import validate_campaign as vc  # noqa: E402

STRUCTURE_CONDITIONS = {4: 'DestroySpecificStructure', 9: 'CaptureOrDestroySpecificStructure',
                        15: 'CaptureStructure', 17: 'GuardSpecificStructure'}

OBJECT_LINE = re.compile(r'^\[OBJECT\] (\w+) type=(-?\d+) class=(-?\d+) team=(-?\d+) '
                         r'x=(-?[\d.]+) y=(-?[\d.]+) row=(-?\d+) col=(-?\d+)(?: id=(-?\d+))? '
                         r'name="(.*)"\s*$')
# [OFFMAP] lines (code/mission.cpp, reportOffMapUnits): one per unit, then a count
OFFMAP_LINE = re.compile(r'^\[OFFMAP\] .+?: (?:.*starts off the map at (-?\d+) (-?\d+) |\d+ unit)')
OFFMAP_TOLERANCE = 1.0    # the report rounds positions to the metre
MAP_LINE = re.compile(r'^\[MAP\] (\S+) side=([\d.]+) vertices=(\d+) buildings=(\d+) turrets=(\d+)')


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
    # conditions as the engine reads them: by the counts, and in version 2
    # missions named ObjectiveKConditionN (CObjective::Read)
    version = _num(fit.get('Objectives Version', 'Version'), int) or 3
    for team in range(8):
        tblock = 'Team%dObjectives' % team
        if not fit.has_block(tblock):
            continue
        for o in range(_num(fit.get(tblock, 'NumObjectives'), int) or 0):
            objective = 'Team%dObjective%d' % (team, o)
            if not fit.has_block(objective):
                break
            for kind, count in (('Condition', 'NumConditions'), ('FailureCondition', 'NumFailureConditions')):
                prefix = 'Objective%d' % o if (version == 2 and kind == 'Condition') else objective
                for k in range(_num(fit.get(objective, count), int) or 0):
                    block = '%s%s%d' % (prefix, kind, k)
                    species = _num(fit.get(block, 'ConditionSpecies'), int)
                    if species not in STRUCTURE_CONDITIONS:
                        continue
                    facts['objective_buildings'].append({
                        'x': _num(fit.get(block, 'PositionX')), 'y': _num(fit.get(block, 'PositionY')),
                        'condition': STRUCTURE_CONDITIONS[species],
                        'objective': fit.get(objective, 'Title') or objective,
                    })
    return facts


#---------------------------------------------------------------- engine dump
def parse_dump(text):
    """The [MAP] and [OBJECT] lines of a run with MC2_DUMP_OBJECTS=1, or None.
    'expected' is the [MAP] line's building and turret counts: stderr can
    land inside a buffered stdout line and spoil it, so a short list shows."""
    side, objects, seen, expected, offmap = None, [], False, None, None
    for line in text.replace('\r', '').split('\n'):
        m = OFFMAP_LINE.match(line)
        if m:
            # MC2_OFFMAP_REPORT: a unit standing in the strip along the
            # map's edge, where units cannot be moved (to the metre)
            offmap = offmap or []
            if m.group(1) is not None:
                offmap.append((float(m.group(1)), float(m.group(2))))
            continue
        m = MAP_LINE.match(line)
        if m:
            seen, side = True, float(m.group(2))
            expected = {'building': int(m.group(4)), 'turret': int(m.group(5))}
            continue
        m = OBJECT_LINE.match(line)
        if m:
            seen = True
            obj = {'kind': m.group(1), 'type': int(m.group(2)), 'class': int(m.group(3)),
                   'team': int(m.group(4)), 'x': float(m.group(5)), 'y': float(m.group(6)),
                   'row': int(m.group(7)), 'col': int(m.group(8)), 'name': m.group(10)}
            if m.group(9) is not None:
                # the part id ABL orders take (coreAttack); older dumps lack it
                obj['id'] = int(m.group(9))
            objects.append(obj)
    return {'side': side, 'objects': objects, 'expected': expected, 'offmap': offmap} if seen else None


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
    # which starts are in the off-map strip, when the game reported it
    # (None: a game without MC2_OFFMAP_REPORT, so unknown)
    offmap = dump.get('offmap') if dump else None
    if offmap is not None:
        entry['starts'] = [dict(s, offmap=any(abs(s['x'] - x) <= OFFMAP_TOLERANCE and
                                              abs(s['y'] - y) <= OFFMAP_TOLERANCE for x, y in offmap))
                           for s in entry['starts']]
    entry['buildings_total'] = sum(1 for o in objects if o['kind'] == 'building')
    entry['turrets_total'] = sum(1 for o in objects if o['kind'] == 'turret')
    expected = dump.get('expected') if dump else None
    entry['dump_incomplete'] = bool(expected) and (
        expected['building'] != entry['buildings_total'] or expected['turret'] != entry['turrets_total'])
    # the objective's building, as the engine places it
    for ob in entry['objective_buildings']:
        if ob['x'] is None or ob['y'] is None:
            continue
        for o in objects:
            if vc._close_enough(ob['x'], o['x']) and vc._close_enough(ob['y'], o['y']):
                ob.update({'name': o['name'], 'type': o['type'], 'row': o['row'], 'col': o['col']})
                break
    return entry


def _xy(x, y):
    if x is None or y is None:
        return '(?, ?)'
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
        if e.get('dump_incomplete'):
            out.append('')
            out.append('The dump is incomplete: its [MAP] line counted more objects than were read '
                       '(a log line was spoiled). Run the map again.')
    out.append('')
    return '\n'.join(out)


#---------------------------------------------------------------- running
def prepare_game_dir(game_dir):
    """Without options.cfg a game folder only runs the hardware sniffer on
    its first launch and exits (code/mechcmd2.cpp): do what smoke.sh does."""
    for cfg in ('options.cfg', 'orgprefs.cfg'):
        path = os.path.join(game_dir, cfg)
        minprefs = os.path.join(game_dir, 'minprefs.cfg')
        if not os.path.exists(path) and os.path.exists(minprefs):
            shutil.copyfile(minprefs, path)


def game_dir_problem(game_dir):
    """Why missions cannot be run from game_dir, or None."""
    if not shutil.which('xvfb-run'):
        return 'xvfb-run not found (install xvfb)'
    if not os.path.isfile(os.path.join(game_dir, 'mc2')):
        return 'no mc2 in %s (copy a build in, as smoke.sh --build-dir does)' % game_dir
    return None


def dump_mission(game_dir, name, log_path, frames=3, timeout=180):
    """Run a mission headless with MC2_DUMP_OBJECTS=1; the log text."""
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE='1', SDL_AUDIODRIVER='dummy',
               MC2_STOP_EXITS='1', MC2_DUMP_OBJECTS='1', MC2_OFFMAP_REPORT='1')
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
    ap.add_argument('--allow-undumped', default='',
                    help='maps that may fail to dump without failing the run (stock: '
                         '"ai_glenn m0101 mc2_demo objtest")')
    ap.add_argument('-q', '--quiet', action='store_true')
    args = ap.parse_args(argv)

    if args.game_dir:
        problem = game_dir_problem(args.game_dir)
        if problem:
            print('map_catalogue: %s' % problem, file=sys.stderr)
            return 2
        prepare_game_dir(args.game_dir)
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
    incomplete = [e['name'] for e in entries if e.get('dump_incomplete')]
    print('map_catalogue: %d maps, %d without a building dump%s%s' % (
        len(entries), len(missing), (': ' + ' '.join(missing)) if missing else '',
        ('; incomplete dumps: ' + ' '.join(incomplete)) if incomplete else ''))
    allowed = {n.lower() for n in args.allow_undumped.split()}
    unexpected = [n for n in missing if n.lower() not in allowed] + incomplete
    return 1 if unexpected else 0


if __name__ == '__main__':
    sys.exit(main())
