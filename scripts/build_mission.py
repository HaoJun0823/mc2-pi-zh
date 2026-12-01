#!/usr/bin/env python3
"""Build a playable mission from a spec (stage 5 of the campaign pipeline).

A spec is a TOML file (campaigns/<campaign>/<mission>.toml; example
campaigns/testbed/tb_01.toml):

  [mission]   id, name, map (the stock mission whose map is reused),
              briefing, summary, drop_weight, resource_points
  [[unit]]    side ("player" | "enemy"), unit (a stock unit, e.g.
              "Hunchback"), at (a start of the map in the catalogue, or
              [x, y]), pilot (player) or skill ("green" | "regular" |
              "veteran" | "elite"), group, brain ("guard" | "wave" |
              "convoy"; players: their own orders), release + target (wave:
              the objective that releases it and the objective whose area
              it marches on), route (convoy: [[x, y], ...], driven once,
              ignoring contacts; release optional), withdraw + exit (any
              enemy: when that objective succeeds, it walks to exit and
              withdraws, counting as fled once out of the player's view),
              rotation, variant
              (VariantNumber), paint ("player" | "enemy" | [base,
              highlight1, highlight2]); a group's units share one brain,
              so the same route, exit, release and withdraw
  [[objective]] id, title, description, kind ("reach" | "destroy_building"
              | "destroy_units" | "capture_units" | "drive_off" |
              "protect"), area + radius (reach), building + near
              (destroy_building, protect: the building of that name nearest
              the point), units (destroy_units, capture_units, drive_off
              (destroyed or fled), protect: a group), until (protect: it
              succeeds when that objective does, and fails if what it
              protects is destroyed first; for a group, only when all of
              it is), deadline (seconds: the objective fails once the
              mission has run that long), after (shown once that objective
              succeeds), secondary, marker, reward, message, radio (a movie
              for the comms window)
  [purchase]  mechs, pilots

Positions come from the map catalogue (campaigns/maps.json,
scripts/map_catalogue.py), so units stand on known-passable ground and
objectives name buildings and units by the exact positions the engine
matches. Unit object numbers and profiles are looked up from how the stock
missions use each unit. Brains come from templates; an autoplay brain
(<id>_autoplay) that plays the primary objectives is written too, and
--autoplay puts it on the player's units for a headless test run.

Writes, laid out as a game directory: data/missions/<id>.fit, <id>.pak (the
map's), <id>.abl, purchase_<id>.fit, warriors/<id>_*.abl. Then runs
scripts/validate_campaign.py on the result: the exit status is its.

usage: scripts/build_mission.py --spec FILE --src-data DIR --catalogue maps.json
           --out DIR [--autoplay]
"""

import argparse
import json
import os
import re
import shutil
import sys

try:
    import tomllib
except ImportError:          # Python < 3.11
    tomllib = None

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import validate_campaign as vc  # noqa: E402

SKILLS = {'green': 'PMWGreen', 'regular': 'PMWRegular', 'veteran': 'PMWVeteran', 'elite': 'PMWElite'}
# ObjectProfile by side and control data type (1 mech, 2 vehicle), as every
# stock mission sets it
PROFILES = {('player', 1): 'PM207300', ('enemy', 1): 'PM101100',
            ('player', 2): 'pv20600', ('enemy', 2): 'pv20500'}
COLORS = {'player': (-16711936, -16760832, -16760832),
          ('enemy', 1): (-16760704, -79310, -79310),
          ('enemy', 2): (-1944008, -2968202, -10342144)}
MAP_BLOCKS = ('Cameras', 'Water', 'Terrain', 'Weather', 'TheSky', 'ColorMap')
KINDS = ('reach', 'destroy_building', 'destroy_units', 'capture_units', 'drive_off', 'protect')
# kinds that name a group of enemy units, and the condition each unit gets
# (condition_species_type in code/objective.h)
GROUP_KINDS = {'destroy_units': (3, 'DestroySpecificEnemyUnit'),
               'capture_units': (14, 'CaptureSpecificUnit'),
               'drive_off': (13, 'DeadOrFledSpecificEnemyUnit')}
# part ids of movers (GameObjectManager::calcPartId, code/unitdesg.h)
BRAINS = ('guard', 'wave', 'convoy')
# states one fsm may have: MAX_STATE_HANDLES_PER_MODULE is 10 and handle 0 is
# never used (mclib/ablenv.h, ablrtn.cpp; its error message says 19)
MAX_FSM_STATES = 9
AUTOPLAY_FIXED_STATES = 3     # noWeapons, attack, done
MAX_PATROL_POINTS = 60      # corebrain.abx
MIN_MOVER_PART_ID, MAX_MOVERGROUPS, MAX_MOVERGROUP_COUNT_START = 512, 16, 12
# ids become ABL module, fsm and file names
IDENT = re.compile(r'^[A-Za-z_][A-Za-z0-9_]*$')
# stock pilots for player units that name none, so no two share one
PLAYER_PILOTS = ('pmwflash', 'pmwhacksaw', 'pmwchopper', 'pmwdagger', 'pmwcreep', 'pmwhammer',
                 'pmwjinx', 'pmwlongshot', 'pmwpsycho', 'pmwshadow', 'pmwcobra', 'pmwpalerider',
                 'pmwtwitch', 'pmwworm', 'pmwmeat')
# how far from a building its approach point may be before the spec must
# name one: an attack order does not close in (MechWarrior::coreAttack)
MAX_APPROACH = 400.0


class SpecError(Exception):
    pass


#---------------------------------------------------------------- inputs
def load_spec(text):
    if tomllib is None:
        raise SpecError('needs Python 3.11 or later (tomllib)')
    try:
        return tomllib.loads(text)
    except tomllib.TOMLDecodeError as e:
        raise SpecError('spec is not valid TOML: %s' % e)


def unit_table(data):
    """Every unit the stock missions use: CSV name (lower case) ->
    (name, object number, control data type)."""
    table = {}
    for name in vc.all_missions(data):
        fit = vc.parse_fit(data.read('missions/%s.fit' % name), name)
        p = 1
        while fit.has_block('Part%d' % p):
            b = 'Part%d' % p
            unit = fit.get(b, 'CSVFile')
            obj, ctl = vc._int(fit.get(b, 'ObjectNumber')), vc._int(fit.get(b, 'ControlDataType'))
            if unit and obj is not None and ctl in (1, 2):
                table.setdefault(unit.lower(), (unit, obj, ctl))
            p += 1
    return table


def map_blocks(text):
    """The map's own blocks of a stock mission file, as written."""
    out, keep = [], False
    for line in text.replace('\r', '').split('\n'):
        if line.startswith('['):
            name = line.strip()[1:-1]
            keep = name in MAP_BLOCKS or (name.startswith('Forest') and name[6:].isdigit())
        if keep:
            out.append(line)
    return '\n'.join(out).strip() + '\n'


def stock_components(data, mechs):
    """The component list of the first stock purchase file that sells all
    of mechs: a mech is only on sale when every component of its loadout
    is listed (finding 6 in campaigns/testbed/README.md)."""
    want = {m.lower() for m in mechs}
    for name in data.names('missions', '.fit'):
        if not name.startswith('purchase'):
            continue
        fit = vc.parse_fit(data.read('missions/%s.fit' % name), name)
        sold = {v.lower() for k, v in fit.blocks.get('Mechs', {}).items() if k.startswith('mech')}
        if want <= sold:
            comps = fit.blocks.get('Components', {})
            return name, [comps[k] for k in sorted((k for k in comps if k.startswith('component')),
                                                   key=lambda k: int(k[9:]))]
    raise SpecError('no stock purchase file sells all of %s' % ', '.join(sorted(want)))


#---------------------------------------------------------------- resolving
def _ident(value, what):
    if not isinstance(value, str) or not IDENT.match(value):
        raise SpecError('%s %r: use letters, digits and _ only (it names ABL scripts)' % (what, value))
    return value


def _number(table, key, default, what):
    value = table.get(key, default)
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise SpecError('%s: %s must be a number' % (what, key))
    return value


def _point(value, what):
    if not (isinstance(value, list) and len(value) == 2 and all(isinstance(v, (int, float)) for v in value)):
        raise SpecError('%s must be [x, y]' % what)
    return float(value[0]), float(value[1])


def _building(entry, o, where, mapname):
    """The building of that name nearest o's near point, as objectives name it."""
    nx, ny = _point(o.get('near'), '%s: near' % where)
    named = [b for b in entry['objects'] if b['kind'] == 'building'
             and b['name'].lower() == str(o.get('building', '')).lower()]
    if not named:
        raise SpecError('%s: map %s has no building named %s' % (where, mapname, o.get('building')))
    b = min(named, key=lambda b: (b['x'] - nx) ** 2 + (b['y'] - ny) ** 2)
    return {'x': b['x'], 'y': b['y'], 'row': b['row'], 'col': b['col'], 'part_id': b.get('id'),
            'team': b['team'] if b['team'] >= 0 else 1, 'building': b['name']}


def _group(parts, o, where):
    group = [p for p in parts if p['group'] == o.get('units') and p['side'] == 'enemy']
    if not group:
        raise SpecError('%s: no enemy units in group %s' % (where, o.get('units')))
    return group


def _centre(group):
    return (sum(p['x'] for p in group) / len(group), sum(p['y'] for p in group) / len(group))


def team_groups(parts):
    """The [CommanderNGroup:G] blocks: (commander, group, [part numbers from
    1]), the player's units first, then each enemy group, 12 to a block."""
    blocks = []
    player = [n for n, p in enumerate(parts, 1) if p['side'] == 'player']
    for g in range(0, len(player), MAX_MOVERGROUP_COUNT_START):
        blocks.append((0, g // MAX_MOVERGROUP_COUNT_START, player[g:g + MAX_MOVERGROUP_COUNT_START]))
    groups = []
    for n, p in enumerate(parts, 1):
        if p['side'] == 'enemy':
            for grp in groups:
                if grp[0] == p['group'] and len(grp[1]) < MAX_MOVERGROUP_COUNT_START:
                    grp[1].append(n)
                    break
            else:
                groups.append((p['group'], [n]))
    blocks += [(1, g, numbers) for g, (_name, numbers) in enumerate(groups)]
    if len(groups) > MAX_MOVERGROUPS or len(player) > MAX_MOVERGROUPS * MAX_MOVERGROUP_COUNT_START:
        # part ids hold 16 group blocks per commander (calcPartId)
        raise SpecError('%d enemy group blocks (12 units each): the engine holds %d per side'
                        % (len(groups), MAX_MOVERGROUPS))
    return blocks


def part_ids(parts):
    """Each part's ABL object id, in part order (GameObjectManager::calcPartId)."""
    ids = [0] * len(parts)
    for commander, group, numbers in team_groups(parts):
        for mate, n in enumerate(numbers):
            ids[n - 1] = (MIN_MOVER_PART_ID + commander * MAX_MOVERGROUPS * MAX_MOVERGROUP_COUNT_START
                          + group * MAX_MOVERGROUP_COUNT_START + mate)
    return ids


def resolve(spec, catalogue, units):
    """The spec with every reference made concrete, or SpecError."""
    m = spec.get('mission') or {}
    for key in ('id', 'name', 'map'):
        if not m.get(key):
            raise SpecError('[mission] needs %s' % key)
    _ident(m['id'], '[mission] id')
    for key in ('drop_weight', 'resource_points'):
        _number(m, key, 0, '[mission]')
    entry = catalogue.get(m['map'].lower())
    if not entry:
        raise SpecError('map %s is not in the catalogue' % m['map'])
    if not entry.get('dumped'):
        raise SpecError('map %s has no building dump in the catalogue' % m['map'])

    parts = []
    for i, u in enumerate(spec.get('unit') or []):
        where = 'unit %d (%s)' % (i + 1, u.get('unit'))
        side = u.get('side')
        if side not in ('player', 'enemy'):
            raise SpecError('%s: side must be "player" or "enemy"' % where)
        info = units.get(str(u.get('unit', '')).lower())
        if not info:
            raise SpecError('%s: no stock mission uses that unit' % where)
        at = u.get('at')
        if isinstance(at, float) or isinstance(at, bool) or at is None or isinstance(at, str):
            raise SpecError('%s: at must be a start number or [x, y]' % where)
        if isinstance(at, int):
            if not 0 <= at < len(entry['starts']):
                raise SpecError('%s: map %s has starts 0 to %d' % (where, m['map'], len(entry['starts']) - 1))
            if entry['starts'][at].get('offmap'):
                raise SpecError('%s: start %d of map %s is in the off-map strip along the edge, '
                                'where units cannot move: pick another' % (where, at, m['map']))
            x, y = entry['starts'][at]['x'], entry['starts'][at]['y']
        else:
            x, y = _point(at, '%s: at' % where)
        if side == 'player':
            brain, pilot = 'PBrain', u.get('pilot')
        else:
            brain = u.get('brain', 'guard')
            if brain not in BRAINS:
                raise SpecError('%s: brain must be one of %s' % (where, ', '.join(BRAINS)))
            skill = u.get('skill', 'regular')
            if skill not in SKILLS:
                raise SpecError('%s: skill must be one of %s' % (where, ', '.join(SKILLS)))
            pilot = SKILLS[skill]
        variant = _number(u, 'variant', 0, where)
        if not isinstance(variant, int) or variant < 0:
            raise SpecError('%s: variant must be a whole number from 0' % where)
        paint = u.get('paint', side)
        if paint in ('player', 'enemy'):
            colors = COLORS['player'] if paint == 'player' else COLORS[('enemy', info[2])]
        elif (isinstance(paint, list) and len(paint) == 3
              and all(isinstance(c, int) and not isinstance(c, bool) for c in paint)):
            colors = tuple(paint)
        else:
            raise SpecError('%s: paint must be "player", "enemy" or [base, highlight1, highlight2]' % where)
        route = None
        if brain == 'convoy':
            route = u.get('route')
            if not isinstance(route, list) or not 1 <= len(route) <= MAX_PATROL_POINTS:
                raise SpecError('%s: a convoy needs route = [[x, y], ...], 1 to %d points'
                                % (where, MAX_PATROL_POINTS))
            route = [_point(r, '%s: route' % where) for r in route]
        exit_at = None
        if u.get('withdraw') is not None:
            if u.get('exit') is None:
                raise SpecError('%s: withdraw needs exit = [x, y], where it leaves the map' % where)
            exit_at = _point(u['exit'], '%s: exit' % where)
        parts.append({'side': side, 'unit': info[0], 'object': info[1], 'control': info[2],
                      'x': x, 'y': y, 'pilot': pilot, 'brain': brain,
                      'group': _ident(u.get('group', side), '%s: group' % where),
                      'release': u.get('release'), 'target': u.get('target'),
                      'route': route, 'withdraw': u.get('withdraw'), 'exit': exit_at,
                      'variant': variant, 'colors': colors,
                      'rotation': float(_number(u, 'rotation', 180 if side == 'player' else 0, where))})
    if not any(p['side'] == 'player' for p in parts):
        raise SpecError('no player units')
    # player units that name no pilot get stock pilots nobody else flies
    taken = {p['pilot'].lower() for p in parts if p['side'] == 'player' and p['pilot']}
    spare = [n for n in PLAYER_PILOTS if n not in taken]
    for p in parts:
        if p['side'] == 'player' and not p['pilot']:
            if not spare:
                raise SpecError('more player units than stock pilots: name each unit\'s pilot')
            p['pilot'] = spare.pop(0)

    objectives, ids = [], {}
    for i, o in enumerate(spec.get('objective') or []):
        oid = _ident(o.get('id') or 'objective%d' % i, 'objective id')
        where = 'objective %s' % oid
        if oid in ids:
            raise SpecError('%s: id used twice' % where)
        kind = o.get('kind')
        if kind not in KINDS:
            raise SpecError('%s: kind must be one of %s' % (where, ', '.join(KINDS)))
        ob = {'id': oid, 'index': i, 'kind': kind, 'title': o.get('title', oid),
              'description': o.get('description', o.get('title', oid)),
              'secondary': bool(o.get('secondary', False)), 'marker': bool(o.get('marker', True)),
              'reward': int(_number(o, 'reward', 0, where)), 'message': o.get('message'), 'radio': o.get('radio'),
              'after': o.get('after'), 'until': o.get('until'), 'deadline': None}
        if o.get('deadline') is not None:
            ob['deadline'] = float(_number(o, 'deadline', 0, where))
            if ob['deadline'] <= 0:
                raise SpecError('%s: deadline must be seconds after the mission starts, above 0' % where)
            if kind == 'protect':
                # the engine fails an objective only when all its failure
                # conditions succeed: the deadline would need the loss too
                raise SpecError('%s: a protect objective cannot have a deadline' % where)
        if kind == 'reach':
            ob['x'], ob['y'] = _point(o.get('area'), '%s: area' % where)
            ob['radius'] = float(_number(o, 'radius', 256, where))
        elif kind == 'protect':
            # succeeds when another objective does (through its flag), fails if
            # what it protects is destroyed first
            if not o.get('until'):
                raise SpecError('%s: protect needs until = "<objective id>", the objective it lasts until' % where)
            if o.get('building'):
                ob.update(_building(entry, o, where, m['map']))
            else:
                ob['targets'] = _group(parts, o, where)
                ob['x'], ob['y'] = _centre(ob['targets'])
        elif kind == 'destroy_building':
            b = _building(entry, o, where, m['map'])
            ob.update(b)
            # where to stand to attack it: the spec's approach point, or the
            # nearest start of the map, known passable (the building's own
            # centre is inside its footprint), if it is near enough
            if o.get('approach') is not None:
                ob['approach'] = _point(o['approach'], '%s: approach' % where)
            else:
                onmap = [s for s in entry['starts'] if not s.get('offmap')]
                if not onmap:
                    raise SpecError('%s: map %s has no on-map start to approach the %s from; give approach = '
                                    '[x, y], a passable point within %.0f m' % (where, m['map'], b['building'],
                                                                              MAX_APPROACH))
                near = min(onmap, key=lambda s: (s['x'] - b['x']) ** 2 + (s['y'] - b['y']) ** 2)
                dist = ((near['x'] - b['x']) ** 2 + (near['y'] - b['y']) ** 2) ** 0.5
                if dist > MAX_APPROACH:
                    raise SpecError('%s: the nearest known-passable start is %.0f m from the %s; '
                                    'give approach = [x, y], a passable point within %.0f m'
                                    % (where, dist, b['building'], MAX_APPROACH))
                ob['approach'] = (near['x'], near['y'])
        else:
            ob['targets'] = _group(parts, o, where)
            ob['x'], ob['y'] = _centre(ob['targets'])
        ids[oid] = ob
        objectives.append(ob)
    if not any(not ob['secondary'] for ob in objectives):
        raise SpecError('no primary objective: the mission could never be won')
    for p, pid in zip(parts, part_ids(parts)):
        p['part_id'] = pid
    for ob in objectives:
        for key in ('after', 'until'):
            if ob[key] and ob[key] not in ids:
                raise SpecError('objective %s: %s %s, which is not an objective' % (ob['id'], key, ob[key]))
    shared = {}
    for p in parts:
        keys = {'wave': ('release', 'target'), 'convoy': ('release',) if p['release'] else ()}.get(p['brain'], ())
        for key in keys + (('withdraw',) if p['withdraw'] else ()):
            if p[key] not in ids:
                raise SpecError('%s %s: %s %s is not an objective' % (p['unit'], p['group'], key, p[key]))
        # a group's brain is one script: its units share its route and exit
        if p['side'] == 'enemy':
            mine = (p['route'], p['exit'], p['release'], p['withdraw'])
            if shared.setdefault(brain_name(p), mine) != mine:
                raise SpecError('units of group %s share one brain: give them the same route, exit, release '
                                'and withdraw' % p['group'])
    return {'mission': m, 'map': entry, 'parts': parts, 'objectives': objectives,
            'purchase': spec.get('purchase') or {}}


#---------------------------------------------------------------- mission file
def _f(v):
    return '%.6f' % v


def _str(v):
    return '"%s"' % str(v).replace('"', "'")


def render_fit(model, map_text):
    m, parts, objectives = model['mission'], model['parts'], model['objectives']
    out = ['FITini', '', map_text.strip(), '']
    if '[ColorMap]' not in map_text:
        out += ['[ColorMap]', 'st ColorMapName = %s' % _str(m['map']), '']
    out += ['[Warriors]', 'ul NumWarriors = %d' % len(parts), '', '[Parts]', 'ul NumParts = %d' % len(parts), '']
    for n, p in enumerate(parts, 1):
        enemy = p['side'] == 'enemy'
        out += ['[Warrior%d]' % n, 'st Profile = %s' % _str(p['pilot']),
                'st Brain = %s' % _str(p['brain'] if not enemy else '%s_%s' % (m['id'], brain_name(p))),
                'l NumCells = %d' % (3 if enemy else 0), 'l NumStaticVars = 0', '']
        if enemy:
            for c, (cell, mem, value) in enumerate(((2, 1, 150.0), (9, 0, 0.0), (28, 0, 0.0))):
                out += ['[Warrior%dCell%d]' % (n, c), 'l Cell = %d' % cell, 'l MemType = %d' % mem,
                        'f Value = %s' % _f(value), '']
        colors = p['colors']
        out += ['[Part%d]' % n, 'ul ObjectNumber = %d' % p['object'], 'ul ControlType = 2',
                'b PlayerPart = %s' % ('FALSE' if enemy else 'TRUE'), 'c MyIcon = 0',
                'c TeamID = %d' % (1 if enemy else 0), 'c CommanderID = %d' % (1 if enemy else 0),
                'ul Pilot = %d' % n, 'f PositionX = %s' % _f(p['x']), 'f PositionY = %s' % _f(p['y']),
                'f Rotation = %s' % _f(p['rotation']), 'l Active = 1', 'l Exists = 1', 'f Damage = 0.000000',
                'ul BaseColor = %d' % colors[0], 'ul HighlightColor1 = %d' % colors[1],
                'ul HighlightColor2 = %d' % colors[2], 'ul SelfRepairBehavior = 1',
                'ul ControlDataType = %d' % p['control'],
                'st ObjectProfile = %s' % _str(PROFILES[(p['side'], p['control'])]),
                'st CSVFile = %s' % _str(p['unit']), 'ul VariantNumber = %d' % p['variant'],
                'ul SquadNum = %d' % (n + 1),
                'ul NumAlternatives = 0', 'ul AlternativeStartIndex = %d' % n,
                'l[15] IndicesOfAlternatives = ' + '-1,' * 15, '']

    # teams: the player's units, then each enemy group, 12 to a group block
    out += ['[Teams]', '']
    for commander, group, numbers in team_groups(parts):
        out += ['[Commander%dGroup:%d]' % (commander, group),
                'l[12] Mates = ' + ''.join('%d,' % n for n in (numbers + [0] * 12)[:12]), '']

    nav = [o for o in objectives if o['kind'] == 'reach' and o['marker']]
    for k, o in enumerate(nav):
        out += ['[NavMarker%d]' % k, 'f xPos = %s' % _f(o['x']), 'f yPos = %s' % _f(o['y']),
                'f radius = %s' % _f(o['radius']), '']
    out += ['[NavMarkers]', 'ul NumNavMarkers = %d' % len(nav), '',
            '[Artillery]', 'l NumLargeStrikes = 0', 'l NumSmallStrikes = 0', 'l NumSensorStrikes = 0',
            'l NumCameraStrikes = 0', '']
    out += ['[MissionSettings]', 'st MissionName = %s' % _str(m['name']), 'b MissionNameUseResourceString = FALSE',
            'st Author = %s' % _str(m.get('author', 'build_mission.py')),
            'st Blurb = %s' % _str(m.get('briefing', '')), 'b BlurbUseResourceString = FALSE',
            'st Blurb2 = %s' % _str(m.get('summary', '')), 'b Blurb2UseResourceString = FALSE',
            'f TimeLimit = -1.000000', 'f DropWeightLimit = %s' % _f(m.get('drop_weight', 190)),
            'l ResourcePoints = %d' % m.get('resource_points', 20000), 'ul IsSinglePlayer = 1',
            'ul MaximumNumberOfTeams = 2', 'ul MaximumNumberOfPlayers = 2', 'uc scenarioTuneNum = 0',
            'st AVIFilename = ""', 'l AdditionalCBills = 0', 'ul NumRandomRPbuildings = 0',
            'st DownloadURL = ""', 'ul MissionType = 0']
    for key in ('AirStrikes', 'MineLayers', 'ScoutCopters', 'SensorProbes', 'UnlimitedAmmo', 'AllTech',
                'RepairVehicle', 'SalvageCraft', 'ResourceBuildings', 'NoVariants', 'ArtilleryPiece', 'RPsForMechs'):
        out.append('b %sEnabledDefault = TRUE' % key)
    out += ['', '[Objectives Version]', 'ul Version = 3', '',
            '[Team0Objectives]', 'ul NumObjectives = %d' % len(objectives), '']
    released = {o[key] for o in objectives for key in ('after', 'until') if o[key]}
    for o in objectives:
        out += render_objective(o, released)
    for team in range(1, 8):
        out += ['[Team%dObjectives]' % team, 'ul NumObjectives = 0', '']
    for player in range(8):
        out += ['[Player%d]' % player, 'ul DefaultTeam = %d' % (1 if player == 1 else 0), '']
    out += ['[Music]', 'uc scenarioTuneNum = 0', '', '[Script]', 'st ScenarioScript = %s' % _str(m['id']), 'FITend', '']
    return '\n'.join(out)


def _structure(o):
    return ['f PositionX = %s' % _f(o['x']), 'f PositionY = %s' % _f(o['y']),
            'ul CellX = %d' % o['row'], 'ul CellY = %d' % o['col'], 'ul Commander = %d' % o['team']]


def _unit(p):
    return ['f PositionX = %s' % _f(p['x']), 'f PositionY = %s' % _f(p['y']), 'ul Commander = 1']


def _species(number, name, failure=False):
    key = 'FailureConditionSpecies' if failure else 'ConditionSpecies'
    return ['ul %s = %d' % (key, number), 'st %sString = "%s"' % (key, name)]


def render_objective(o, released):
    b = 'Team0Objective%d' % o['index']
    conditions, actions, failures = [], [], []
    if o['kind'] == 'reach':
        conditions.append(_species(18, 'MoveAnyUnitToArea') +
                          ['f TargetCenterX = %s' % _f(o['x']), 'f TargetCenterY = %s' % _f(o['y']),
                           'f TargetRadius = %s' % _f(o['radius'])])
    elif o['kind'] == 'destroy_building':
        conditions.append(_species(4, 'DestroySpecificStructure') + _structure(o))
    elif o['kind'] == 'protect':
        # the engine fails an objective when all its failure conditions
        # succeed, so a group is lost only when every unit in it is
        conditions.append(_species(22, 'BooleanFlagIsSet') + ['st FlagID = %s' % _str(o['until']), 'b Value = TRUE'])
        if 'targets' in o:
            failures += [_species(3, 'DestroySpecificEnemyUnit', True) + _unit(p) for p in o['targets']]
        else:
            failures.append(_species(4, 'DestroySpecificStructure', True) + _structure(o))
    else:
        number, name = GROUP_KINDS[o['kind']]
        conditions += [_species(number, name) + _unit(p) for p in o['targets']]
    if o['deadline'] is not None:
        failures.append(_species(23, 'ElapsedMissionTime', True) + ['f Time = %s' % _f(o['deadline'])])
    if o['id'] in released:
        actions.append(['ul ActionSpecies = 4', 'st ActionSpeciesString = "SetBooleanFlag"',
                        'st FlagID = %s' % _str(o['id']), 'b Value = TRUE'])
    if o['message']:
        actions.append(['ul ActionSpecies = 2', 'st ActionSpeciesString = "DisplayTextMessage"',
                        'st Message = %s' % _str(o['message'])])
    if o['radio']:
        actions.append(['ul ActionSpecies = 0', 'st ActionSpeciesString = "PlayBIK"',
                        'st AVIFileName = %s' % _str('data\\movies\\%s.bik' % o['radio'])])
    out = [('[%s]' % b), 'st Title = %s' % _str(o['title']), 'b TitleUseResourceString = FALSE',
           'st Description = %s' % _str(o['description']), 'b DescriptionUseResourceString = FALSE',
           'ul Priority = %d' % (2 if o['secondary'] else 1), 'ul ResourcePoints = %d' % o['reward'],
           'b PreviousPrimaryObjectiveMustBeComplete = FALSE', 'b AllPreviousPrimaryObjectivesMustBeComplete = FALSE',
           'b DisplayMarker = %s' % ('TRUE' if o['marker'] else 'FALSE'),
           'f MarkerX = %s' % _f(o['x']), 'f MarkerY = %s' % _f(o['y']), 'b HiddenTrigger = FALSE',
           'b ActivateOnFlag = %s' % ('TRUE' if o['after'] else 'FALSE'),
           'st ActivateFlagID = %s' % _str(o['after'] or '0'), 'b ResetStatusOnFlag = FALSE', 'st ResetStatusFlagID = ""',
           'ul NumConditions = %d' % len(conditions), 'ul NumActions = %d' % len(actions),
           'ul NumFailureConditions = %d' % len(failures), 'ul NumFailureActions = 0',
           'st ObjectiveModel = ""', 'l ModelType = 0',
           'l BaseColor = -1', 'l HighlightColor = -1', 'l HighlightColor2 = -1', 'ul ModelID Version = 2',
           'l ModelID = -1', 'f ModelScale = 1.000000', '']
    for k, c in enumerate(conditions):
        out += ['[%sCondition%d]' % (b, k)] + c + ['']
    for k, a in enumerate(actions):
        out += ['[%sAction%d]' % (b, k)] + a + ['']
    for k, c in enumerate(failures):
        out += ['[%sFailureCondition%d]' % (b, k)] + c + ['']
    return out


#---------------------------------------------------------------- scripts
def brain_name(p):
    if p['brain'] == 'guard':
        name = 'guard'
    elif p['brain'] == 'convoy':
        name = 'convoy_%s' % p['group']
    else:
        name = 'wave_%s_%s' % (p['release'], p['target'])
    if p.get('withdraw'):
        name += '_withdraw' if p['brain'] == 'convoy' else '_%s_withdraw' % p['group']
    return name


PILOT_EVENTS = """		processingPilotEvents = TRUE;
		while (processingPilotEvents) do
			pilotEventID = getNextPilotEvent(pilotEventParams);
			if (pilotEventID == PILOT_EVENT_NONE) then
				processingPilotEvents = FALSE;
			else
				switch (pilotEventID)
					case PILOT_EVENT_TARGETED:
						curTarget = getTarget(-1);
						if (curStateHandle <> AttackStateHandle) then
							if ((numFunctionalWeapons > 0) and (curTarget == 0)) then
								coreAttack(pilotEventParams[0], TACORDER_PARAM_PURSUE);
								setState(AttackStateHandle);
							endif;
						endif;
						endcase;
					case PILOT_EVENT_ATTACK_ORDER:
						curTarget = getTarget(-1);
						if (curStateHandle <> AttackStateHandle) then
							if ((numFunctionalWeapons > 0) and (curTarget == 0)) then
								coreAttack(pilotEventParams[0], TACORDER_PARAM_PURSUE);
								setState(AttackStateHandle);
							endif;
						endif;
						endcase;
				endswitch;
			endif;
		endwhile;
"""

COMMON = """state noWeapons;
	code
		if (objectClass(-1) == 2) then
			coreEject;
		else
			corePower(false);
		endif;
endstate;

state attack;
	code
		update;
		coreAttack(0, TACORDER_PARAM_PURSUE);
		resetOrders(1);
		transBack;
endstate;
"""

UPDATE_VARS = """	var
		boolean		processingPilotEvents;
		integer		pilotEventID;
		integer[20]		pilotEventParams;
		integer		curTarget;
		integer		curStateHandle;
	code
		curStateHandle = getCurrentStateHandle;
		numFunctionalWeapons = getWeapons(weaponList, 1);
		if (numFunctionalWeapons == 0) then
			trans noWeapons;
		endif;
"""

def _withdraw(w):
    """The withdraw pieces of a brain: (vars, init, update check, states).
    w = (objective index, objective id, (x, y)) or None. On the objective's
    success the unit walks to the exit ignoring contacts, then withdraws:
    the engine removes it once it is out of the player's view, and it
    counts as fled (DeadOrFledSpecificEnemyUnit). With USE_TEAMS off the
    withdraw goal is where it stands (MechWarrior::calcWithdrawGoal), so a
    unit the player keeps watching waits at the exit and is not fled yet:
    put exits where the fight does not look, or make drive_off secondary."""
    if not w:
        return '', '', '', ''
    index, _, (x, y) = w
    return ('''		static boolean			withdrawn;
		static PatrolState		exitState;
		static PatrolPath			exitPath;
''', '''		withdrawn = false;
%s		exitPath[0, 0] = %.1f;
		exitPath[0, 1] = %.1f;
''' % (_patrol('exitState', 1), x, y), '''		if ((not withdrawn) and (checkObjectiveStatus(%d) == 1)) then
			withdrawn = true;
			trans withdraw;
		endif;
''' % index, '''state withdraw;
	code
		corePatrol(exitState, exitPath, -1);
		orderWithdraw;
		trans gone;
endstate;

state gone;
	code
		withdrawn = true;
endstate;

''')


def _wnote(w):
    return '' if not w else '\n// When objective %d (%s) succeeds it leaves by (%.0f, %.0f) and withdraws.' % (
        w[0], w[1], w[2][0], w[2][1])


def _patrol(state, points):
    """Init lines for a one-pass PatrolState from the first point (corebrain.abx)."""
    return ''.join('		%s[%d] = %s;\n' % (state, k, v) for k, v in enumerate(
        ('PATROL_TYPE_LINEAR', points, 1, 'PATROL_DIRECTION_FORWARD', 0, -1, CRITERIA)))


CRITERIA = 'CONTACT_CRITERIA_ENEMY + CONTACT_CRITERIA_VISUAL_OR_SENSOR + CONTACT_CRITERIA_NOT_DISABLED'


def render_guard(name, radius=400, withdraw=None):
    wv, wi, wu, ws = _withdraw(withdraw)
    return """// %(name)s: generated by scripts/build_mission.py. Holds its start
// position and engages any enemy mover within %(radius)d m.%(wnote)s
fsm %(name)s;
	var
		static WorldPosition		startPosition;
		static integer			AttackStateHandle;
		static integer			numFunctionalWeapons;
		static integer[20]		weaponList;
%(wv)s
function init;
	code
		getObjectPosition(-1, startPosition);
		setTargetPriority(0, TARGET_PRIORITY_CURTARGET, -1, %(engage)d, %(crit)s);
		setTargetPriority(1, TARGET_PRIORITY_MOVER, 0, %(radius)d, %(crit)s);
		setTargetPriority(2, TARGET_PRIORITY_NONE, 0, 0, 0);
		AttackStateHandle = getStateHandle("attack");
%(wi)sendfunction;

function update : integer;
%(vars)s%(wu)s%(events)s		return(0);
endfunction;

%(common)s
%(ws)sstate start;
	code
		update;
		coreGuard(startPosition, -1, AttackStateHandle);
		resetOrders(1);
endstate;

endfsm.
""" % {'name': name, 'radius': radius, 'engage': int(radius * 1.5), 'crit': CRITERIA,
       'vars': UPDATE_VARS, 'events': PILOT_EVENTS, 'common': COMMON,
       'wv': wv, 'wi': wi, 'wu': wu, 'ws': ws, 'wnote': _wnote(withdraw)}


def render_wave(name, release_index, release_id, tx, ty, withdraw=None):
    wv, wi, wu, ws = _withdraw(withdraw)
    return """// %(name)s: generated by scripts/build_mission.py. Holds its start
// position (fighting back if attacked) until objective %(index)d (%(rid)s)
// succeeds, then marches on (%(tx).0f, %(ty).0f), engaging movers within 800 m.%(wnote)s
fsm %(name)s;
	var
		static WorldPosition		startPosition;
		static PatrolState		attackPatrolState;
		static PatrolPath			attackPatrolPath;
		static boolean			released;
		static integer			AttackStateHandle;
		static integer			numFunctionalWeapons;
		static integer[20]		weaponList;
%(wv)s
function init;
	code
		getObjectPosition(-1, startPosition);
		setTargetPriority(0, TARGET_PRIORITY_CURTARGET, -1, 300, %(crit)s);
		setTargetPriority(1, TARGET_PRIORITY_MOVER, 0, 0, %(crit)s);
		setTargetPriority(2, TARGET_PRIORITY_NONE, 0, 0, 0);
		AttackStateHandle = getStateHandle("attack");
		released = false;
		attackPatrolState[0] = PATROL_TYPE_LINEAR;
		attackPatrolState[1] = 1;
		attackPatrolState[2] = 1;
		attackPatrolState[3] = PATROL_DIRECTION_FORWARD;
		attackPatrolState[4] = -1;
		attackPatrolState[5] = -1;
		attackPatrolState[6] = %(crit)s;
		attackPatrolPath[0, 0] = %(tx).1f;
		attackPatrolPath[0, 1] = %(ty).1f;
%(wi)sendfunction;

function update : integer;
%(vars)s%(wu)s		if ((not released) and (checkObjectiveStatus(%(index)d) == 1)) then
			released = true;
			setTargetPriority(1, TARGET_PRIORITY_MOVER, 0, 800, %(crit)s);
			trans moveIn;
		endif;
%(events)s		return(0);
endfunction;

%(common)s
%(ws)sstate moveIn;
	code
		update;
		corePatrol(attackPatrolState, attackPatrolPath, AttackStateHandle);
		resetOrders(1);
		trans holdTarget;
endstate;

state holdTarget;
	var
		worldPosition		target;
	code
		target[0] = %(tx).1f;
		target[1] = %(ty).1f;
		target[2] = 0;
		update;
		coreGuard(target, -1, AttackStateHandle);
		resetOrders(1);
endstate;

state start;
	code
		update;
		coreGuard(startPosition, -1, AttackStateHandle);
		resetOrders(1);
endstate;

endfsm.
""" % {'name': name, 'index': release_index, 'rid': release_id, 'tx': tx, 'ty': ty, 'crit': CRITERIA,
       'vars': UPDATE_VARS, 'events': PILOT_EVENTS, 'common': COMMON,
       'wv': wv, 'wi': wi, 'wu': wu, 'ws': ws, 'wnote': _wnote(withdraw)}


def render_convoy(name, route, release=None, withdraw=None):
    """Drives its route once, from the first point, ignoring contacts, then
    stops at the end. Unarmed units (trucks) are fine: no weapons check.
    release = (objective index, id) or None (drives at once)."""
    wv, wi, wu, ws = _withdraw(withdraw)
    points = ''.join('		convoyPath[%d, 0] = %.1f;\n		convoyPath[%d, 1] = %.1f;\n' % (k, x, k, y)
                     for k, (x, y) in enumerate(route))
    if release:
        when = 'objective %d (%s) succeeds' % release
        start = '		released = false;\n'
        check = '''		if ((not released) and (checkObjectiveStatus(%d) == 1)) then
			released = true;
		endif;
''' % release[0]
    else:
        when, start, check = 'the mission starts', '		released = true;\n', ''
    return """// %(name)s: generated by scripts/build_mission.py. Waits until %(when)s,
// then drives its route of %(n)d points once, ignoring contacts, and stops
// at the end.%(wnote)s
fsm %(name)s;
	var
		static boolean			released;
		static PatrolState		convoyState;
		static PatrolPath			convoyPath;
%(wv)s
function init;
	code
%(start)s%(patrol)s%(points)s%(wi)sendfunction;

function update : integer;
	code
%(wu)s%(check)s		return(0);
endfunction;

%(ws)sstate drive;
	code
		update;
		corePatrol(convoyState, convoyPath, -1);
		trans arrived;
endstate;

state arrived;
	code
		update;
endstate;

state start;
	code
		update;
		if (released) then
			trans drive;
		endif;
endstate;

endfsm.
""" % {'name': name, 'when': when, 'n': len(route), 'start': start, 'check': check,
       'patrol': _patrol('convoyState', len(route)), 'points': points,
       'wv': wv, 'wi': wi, 'wu': wu, 'ws': ws, 'wnote': _wnote(withdraw)}


def render_autoplay(name, objectives):
    """Plays the primary objectives in order: moves to an area, attacks a
    building (by its map cell), guards where a group of units is until it
    is destroyed. Test only."""
    # the primaries, and any secondary a primary waits on (through after)
    by_id = {o['id']: o for o in objectives}
    needed = set()
    for o in objectives:
        if not o['secondary']:
            a = o['after']
            while a and a not in needed:
                needed.add(a)
                a = by_id[a]['after']
    # a protect objective succeeds when the one it waits on does: nothing to play
    steps = [o for o in objectives if (not o['secondary'] or o['id'] in needed) and o['kind'] != 'protect']
    if not steps:
        raise SpecError('autoplay has nothing to play: every primary objective is protect')
    if len(steps) + AUTOPLAY_FIXED_STATES > MAX_FSM_STATES:
        raise SpecError('autoplay plays at most %d objectives (one ABL state each, %d states per script); '
                        'this mission has %d to play' % (MAX_FSM_STATES - AUTOPLAY_FIXED_STATES,
                                                         MAX_FSM_STATES, len(steps)))
    # one state per objective, the first named start: an order that has
    # finished is skipped when its state runs again (ablxstmt.cpp), so a
    # state can chain orders (walk, then attack; capture one unit, then the
    # next), and coming back from the attack state resumes where it was
    name_of = lambda k: 'start' if k == 0 else 's%d' % k  # noqa: E731
    states, checks, inits = [], [], []
    for k, o in enumerate(steps):
        nxt = name_of(k + 1) if k + 1 < len(steps) else 'done'
        px, py = o['x'], o['y']
        if o['kind'] == 'destroy_units':
            # a wave that marches on one objective's area comes to the
            # player there: wait for it at that area, rather than walking to
            # where it started and maybe passing it on the way
            marches = {p['target'] for p in o['targets']}
            if all(p['brain'] == 'wave' for p in o['targets']) and len(marches) == 1:
                area = by_id.get(marches.pop())
                if area:
                    px, py = area['x'], area['y']
        inits.append('		point%d[0] = %.1f;\n		point%d[1] = %.1f;\n		point%d[2] = 0;' % (k, px, k, py, k))
        if o['kind'] == 'reach':
            # a one-point patrol with the attack state, as the wave brain
            # marches: a plain move ignores enemies, and a lance walking
            # home under fire without shooting back can be lost
            inits.append('		patrolState%d[0] = PATROL_TYPE_LINEAR;\n		patrolState%d[1] = 1;\n'
                         '		patrolState%d[2] = 1;\n		patrolState%d[3] = PATROL_DIRECTION_FORWARD;\n'
                         '		patrolState%d[4] = -1;\n		patrolState%d[5] = -1;\n		patrolState%d[6] = %s;\n'
                         '		patrolPath%d[0, 0] = %.1f;\n		patrolPath%d[0, 1] = %.1f;'
                         % (k, k, k, k, k, k, k, CRITERIA, k, o['x'], k, o['y']))
            order = ('		corePatrol(patrolState%d, patrolPath%d, AttackStateHandle);\n'
                     '		resetOrders(1);\n		trans %s;' % (k, k, nxt))
            checks.append('		if ((stage == %d) and (checkObjectiveStatus(%d) == 1)) then\n'
                          '			stage = %d;\n			trans %s;\n		endif;' % (k, o['index'], k + 1, nxt))
        elif o['kind'] == 'destroy_building':
            # the building's part id from the catalogue's dump; the cell
            # formula (older catalogues) names nothing for some buildings
            target = (str(o['part_id']) if o.get('part_id') is not None
                      else 'getTerrainObjectPartID(%d, %d)' % (o['row'], o['col']))
            # walk to a known-passable point near it first: an attack order
            # turns to the target but does not close in on one out of range
            # (MechWarrior::coreAttack), and a move to the building's own
            # centre ends at once (it is inside its footprint).
            # Obliterate: an attack on a disabled object (a neutral building
            # can be) otherwise counts as done at once (TacticalOrder::status)
            ax, ay = o.get('approach') or (o['x'], o['y'])
            inits.append('		approach%d[0] = %.1f;\n		approach%d[1] = %.1f;\n		approach%d[2] = 0;'
                         % (k, ax, k, ay, k))
            order = ('		coreMoveTo(approach%d, 0);\n'
                     '		coreAttack(%s, TACORDER_PARAM_PURSUE + TACORDER_PARAM_OBLITERATE);\n'
                     '		resetOrders(1);\n		trans %s;' % (k, target, nxt))
            # move on as soon as the objective succeeds: a destroyed building
            # no longer exists, so the attack order would find nothing and
            # fall back to fighting whatever enemy is near
            checks.append('		if ((stage == %d) and (checkObjectiveStatus(%d) == 1)) then\n'
                          '			stage = %d;\n			trans %s;\n		endif;' % (k, o['index'], k + 1, nxt))
        elif o['kind'] == 'capture_units':
            # one capture order per unit, by part id, in turn
            order = ''.join('		coreCapture(%d, 0);\n' % p['part_id'] for p in o['targets'])
            order += '		resetOrders(1);\n		trans %s;' % nxt
            checks.append('		if ((stage == %d) and (checkObjectiveStatus(%d) == 1)) then\n'
                          '			stage = %d;\n			trans %s;\n		endif;' % (k, o['index'], k + 1, nxt))
        else:
            # destroy_units, drive_off: hold where they are, or come
            order = '		coreGuard(point%d, -1, AttackStateHandle);\n		resetOrders(1);' % k
            checks.append('		if ((stage == %d) and (checkObjectiveStatus(%d) == 1)) then\n'
                          '			stage = %d;\n			trans %s;\n		endif;' % (k, o['index'], k + 1, nxt))
        states.append('state %s;\n	code\n		stage = %d;\n		update;\n%s\nendstate;\n' % (name_of(k), k, order))
    last = len(steps) - 1
    decls = ''.join('		static WorldPosition		point%d;\n' % k for k in range(len(steps)))
    decls += ''.join('		static WorldPosition		approach%d;\n' % k
                     for k, o in enumerate(steps) if o['kind'] == 'destroy_building')
    decls += ''.join('		static PatrolState		patrolState%d;\n		static PatrolPath		patrolPath%d;\n' % (k, k)
                     for k, o in enumerate(steps) if o['kind'] == 'reach')
    return """// %(name)s: generated by scripts/build_mission.py, test only (build
// with --autoplay): the player's units play the primary objectives.
fsm %(name)s;
	var
%(decls)s		static integer			stage;
		static integer			AttackStateHandle;
		static integer			numFunctionalWeapons;
		static integer[20]		weaponList;

function init;
	code
%(inits)s
		stage = 0;
		setTargetPriority(0, TARGET_PRIORITY_CURTARGET, -1, 1000, %(crit)s);
		setTargetPriority(1, TARGET_PRIORITY_MOVER, 0, 1500, %(crit)s);
		setTargetPriority(2, TARGET_PRIORITY_NONE, 0, 0, 0);
		AttackStateHandle = getStateHandle("attack");
endfunction;

function update : integer;
	code
		numFunctionalWeapons = getWeapons(weaponList, 1);
		if (numFunctionalWeapons == 0) then
			trans noWeapons;
		endif;
%(checks)s
		return(0);
endfunction;

state noWeapons;
	code
		corePower(false);
endstate;

state attack;
	code
		update;
		coreAttack(0, TACORDER_PARAM_PURSUE);
		resetOrders(1);
		transBack;
endstate;

%(states)s
state done;
	code
		update;
		coreGuard(point%(last)d, -1, AttackStateHandle);
		resetOrders(1);
endstate;

endfsm.
""" % {'name': name, 'decls': decls, 'inits': '\n'.join(inits), 'crit': CRITERIA,
       'checks': '\n'.join(checks), 'states': '\n'.join(states), 'last': max(last, 0)}


def render_script(mid):
    return """// %s: mission script, generated by scripts/build_mission.py. Win and
// loss come from the objectives and the engine (all player units down).
module %s : integer;
	const
		#include_ "misconst.abi"
	var
		static integer		ScenarioResult;

function init;
	code
		ScenarioResult = PLAYING;
endfunction;

	code
		return (ScenarioResult);
endmodule.
""" % (mid, mid)


def render_purchase(model, data):
    mechs = model['purchase'].get('mechs') or []
    pilots = model['purchase'].get('pilots') or []
    out = ['FITini', '', '[Components]', '', 'b AllComponents = False', '']
    if mechs:
        _source, comps = stock_components(data, mechs)
        out += ['l Component%d = %s' % (i, c) for i, c in enumerate(comps)]
    out += ['', '[Mechs]', '']
    out += ['st Mech%d = %s' % (i, _str(mm)) for i, mm in enumerate(mechs)]
    out += ['', '[Pilots]', '']
    out += ['st Pilot%d = %s' % (i, _str(p)) for i, p in enumerate(pilots)]
    out += ['', 'FITend', '']
    return '\n'.join(out)


#---------------------------------------------------------------- build
def build(spec_text, data, catalogue, units, autoplay=False):
    """{relative path: text} for the mission, and the model."""
    model = resolve(load_spec(spec_text), catalogue, units)
    m = model['mission']
    mid = m['id']
    stock = data.read('missions/%s.fit' % m['map'])
    if stock is None:
        raise SpecError('no missions/%s.fit in the source data' % m['map'])
    files = {}
    if autoplay:
        for p in model['parts']:
            if p['side'] == 'player':
                p['brain'] = '%s_autoplay' % mid
    files['data/missions/%s.fit' % mid] = render_fit(model, map_blocks(stock))
    files['data/missions/%s.abl' % mid] = render_script(mid)
    files['data/missions/purchase_%s.fit' % mid] = render_purchase(model, data)
    ids = {o['id']: o for o in model['objectives']}
    for p in model['parts']:
        if p['side'] != 'enemy':
            continue
        name = '%s_%s' % (mid, brain_name(p))
        path = 'data/missions/warriors/%s.abl' % name
        if path in files:
            continue
        w = (ids[p['withdraw']]['index'], p['withdraw'], p['exit']) if p['withdraw'] else None
        if p['brain'] == 'guard':
            files[path] = render_guard(name, withdraw=w)
        elif p['brain'] == 'convoy':
            r = (ids[p['release']]['index'], p['release']) if p['release'] else None
            files[path] = render_convoy(name, p['route'], r, w)
        else:
            t = ids[p['target']]
            files[path] = render_wave(name, ids[p['release']]['index'], p['release'], t['x'], t['y'], w)
    try:
        files['data/missions/warriors/%s_autoplay.abl' % mid] = render_autoplay('%s_autoplay' % mid,
                                                                                model['objectives'])
    except SpecError:
        if autoplay:     # only a test run needs it
            raise
    return files, model


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--spec', required=True)
    ap.add_argument('--src-data', required=True)
    ap.add_argument('--catalogue', required=True, help='maps.json from scripts/map_catalogue.py')
    ap.add_argument('--out', required=True, help='game directory (or a staging one) to write into')
    ap.add_argument('--autoplay', action='store_true', help='test only: the player units play the objectives')
    args = ap.parse_args(argv)

    if not os.path.isfile(args.catalogue):
        print('build_mission: no catalogue %s (scripts/map_catalogue.py makes it)' % args.catalogue,
              file=sys.stderr)
        return 2
    data = vc.DataTree([args.src_data])
    with open(args.catalogue) as f:
        catalogue = {e['name'].lower(): e for e in json.load(f)}
    with open(args.spec) as f:
        spec_text = f.read()
    try:
        files, model = build(spec_text, data, catalogue, unit_table(data), args.autoplay)
    except SpecError as e:
        print('build_mission: %s: %s' % (args.spec, e), file=sys.stderr)
        return 2
    mapname = model['mission']['map']
    pak = data.path('missions/%s.pak' % mapname)
    if not pak:
        print('build_mission: no loose missions/%s.pak in %s (give the source data, mc2srcdata)'
              % (mapname, args.src_data), file=sys.stderr)
        return 2
    for rel, text in files.items():
        path = os.path.join(args.out, *rel.split('/'))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', newline='\n') as f:
            f.write(text)
    mid = model['mission']['id']
    shutil.copyfile(pak, os.path.join(args.out, 'data', 'missions', '%s.pak' % mid))
    print('build_mission: %s: %d files into %s' % (mid, len(files) + 1, args.out))
    return vc.main(['--root', args.out, '--root', args.src_data, '--mission', mid])


if __name__ == '__main__':
    sys.exit(main())
