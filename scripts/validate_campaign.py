#!/usr/bin/env python3
"""Check MechCommander 2 missions and campaigns before they are run.

Stage 7 of the campaign pipeline (planning/future-features/MISSION-AUTHORING.md):
the mistakes a run does not report, or reports only by crashing, found from
the files alone. Every check is one the engine relies on:

  mission   block counts (warriors, parts, cells, objectives, conditions,
            actions) match their blocks; every part's pilot is a warrior;
            every brain, the mission script and the map .pak exist; the
            map's ground textures exist (found by the .pak's name unless
            [ColorMap] names others: missing, the terrain draws pink and
            nothing says so); each unit an objective names is a part's start
            position, as the engine matches them; every flag an objective
            waits on is set by some objective; FIT text parses.
  campaign  group and mission counts match their blocks; no group needs more
            missions than it has; every mission, purchase file and operation
            screen exists; then each mission as above.

Errors make the exit status 1. Warnings (a missing movie or sound, which the
engine skips; a comment line that names a block, which a block search can
find instead of the block) do not.

Not checked yet: buildings named by objectives (needs the map's object
list), unit profiles and variants, purchase components.

Data is looked up in the --root directories in order, as mc2srcdata lays it
out (missions/, textures/, ...) or as a game directory does (data/missions/,
..., and names inside its .fst archives). FIT text is read from loose files
only.

usage: scripts/validate_campaign.py --root DIR [--root DIR ...]
           (--mission NAME ... | --campaign FILE ... | --all-missions) [-q]
"""

import argparse
import os
import re
import struct
import sys

# objective condition species that name a unit by its start position
# (condition_species_type in code/objective.h)
UNIT_CONDITIONS = {3: 'DestroySpecificEnemyUnit', 8: 'CaptureOrDestroySpecificEnemyUnit',
                   13: 'DeadOrFledSpecificEnemyUnit', 14: 'CaptureUnit', 16: 'GuardSpecificUnit'}
# action species (action_species_type)
PLAY_BIK, PLAY_WAV, SET_BOOLEAN_FLAG = 0, 1, 4

FST_VERSIONS = (0xCADDECAF, 0xFADDECAF)
FST_ENTRY = struct.Struct('<IIII250s')     # offset, size, realSize, hash, name


#---------------------------------------------------------------- FIT files
class Fit:
    """A parsed FIT file: blocks of key = value, in file order. Keys are kept
    in lower case (the engine matches them ignoring case) with their type
    prefix (it matches only the prefix the code reads them with)."""

    def __init__(self, name):
        self.name = name
        self.blocks = {}        # block name -> {key (lower case): value}, values as text
        self.types = {}         # block name -> {key (lower case): type prefix}
        self.order = []
        self.errors = []        # (line, message)
        self.comments = []      # (line, text)
        self.indented = []      # (line, text): not read by the engine
        self.spelling = {}      # key (lower case) -> as written

    def has_block(self, block):
        return block in self.blocks

    def get(self, block, key, default=None):
        return self.blocks.get(block, {}).get(key.lower(), default)

    def type_of(self, block, key):
        return self.types.get(block, {}).get(key.lower())


LINE = re.compile(r'^([A-Za-z]+)(\[\d+\])?\s+(.+?)\s*=\s*(.*)$')


def parse_fit(text, name):
    """Parse FIT text as FitIniFile reads it. A block starts at a line whose
    first character is '[' (findNextBlockStart); a key is a line that starts
    with '<type> <key>' followed by '=' (readIdLong and friends). Neither is
    found anywhere else, so comment lines are harmless and indented lines are
    not read. A string may run over several lines to its closing quote, but a
    line in it that starts with '[' is read by the engine as a new block."""
    fit = Fit(name)
    block = None
    lines = text.replace('\r', '').split('\n')
    i = 0
    while i < len(lines):
        raw = lines[i]
        line = raw.strip()
        i += 1
        if not line or line.lower() in ('fitini', 'fitend'):   # stock has "FitEnd" too
            continue
        if line.startswith('//'):
            fit.comments.append((i, line))
            continue
        if raw[0].isspace():
            fit.indented.append((i, line))
            continue
        if line.startswith('['):
            if not line.endswith(']'):
                fit.errors.append((i, 'block name "%s" has no closing ]' % line[:60]))
                continue
            block = line[1:-1]
            if block not in fit.blocks:
                fit.blocks[block] = {}
                fit.types[block] = {}
                fit.order.append(block)
            continue
        m = LINE.match(line)
        if not m or block is None:
            fit.errors.append((i, 'cannot read "%s"' % line[:60]))
            continue
        kind, key, value = m.group(1), m.group(3), m.group(4)
        if kind == 'st':
            start = i
            if not value.startswith('"'):
                fit.errors.append((i, 'string %s does not start with a quote' % key))
                continue
            value = value[1:]
            while '"' not in value:
                if i >= len(lines):
                    fit.errors.append((start, 'string %s has no closing quote' % key))
                    value = None
                    break
                if lines[i].startswith('['):
                    fit.errors.append((i + 1, 'string %s goes on to a line that starts with "[", '
                                              'which the engine reads as a new block' % key))
                value += '\n' + lines[i]
                i += 1
            if value is None:
                continue
            value = value[:value.index('"')]
        else:
            value = value.split('//', 1)[0].strip()
        fit.blocks[block][key.lower()] = value
        fit.types[block][key.lower()] = kind
        fit.spelling[key.lower()] = key
    return fit


#---------------------------------------------------------------- data lookup
class DataTree:
    """Files under one or more roots, by lower-case path relative to data/.
    Earlier roots win."""

    def __init__(self, roots):
        self.files = {}         # rel path -> real path (loose files)
        self.archived = set()   # rel paths inside .fst archives
        for root in roots:
            self._add_root(root)

    def _add_root(self, root):
        for dirpath, _dirs, names in os.walk(root):
            for n in names:
                full = os.path.join(dirpath, n)
                rel = os.path.relpath(full, root).replace(os.sep, '/').lower()
                if rel.startswith('data/'):
                    rel = rel[5:]
                if rel.endswith('.fst') and '/' not in rel:
                    self._add_fst(full)
                self.files.setdefault(rel, full)

    def _add_fst(self, path):
        try:
            with open(path, 'rb') as f:
                head = f.read(8)
                if len(head) < 8:
                    return
                version, count = struct.unpack('<II', head)
                if version not in FST_VERSIONS:
                    return
                table = f.read(count * FST_ENTRY.size)
        except OSError:
            return
        for k in range(len(table) // FST_ENTRY.size):
            name = FST_ENTRY.unpack_from(table, k * FST_ENTRY.size)[4]
            name = name.split(b'\0', 1)[0].decode('latin-1').replace('\\', '/').lower()
            if name.startswith('data/'):
                name = name[5:]
            self.archived.add(name)

    @staticmethod
    def _key(rel):
        rel = rel.replace('\\', '/').lower()
        return rel[5:] if rel.startswith('data/') else rel

    def exists(self, rel):
        k = self._key(rel)
        return k in self.files or k in self.archived

    def path(self, rel):
        return self.files.get(self._key(rel))

    def read(self, rel):
        p = self.path(rel)
        if not p:
            return None
        with open(p, 'rb') as f:
            return f.read().decode('latin-1')

    def names(self, folder, ext):
        """Base names of loose files in folder with extension ext."""
        folder = folder.lower().rstrip('/') + '/'
        out = []
        for k in self.files:
            if k.startswith(folder) and '/' not in k[len(folder):] and k.endswith(ext):
                out.append(k[len(folder):-len(ext)])
        return sorted(out)


#---------------------------------------------------------------- issues
class Issue:
    def __init__(self, level, where, message):
        self.level, self.where, self.message = level, where, message

    def __str__(self):
        return '%s: %s: %s' % (self.level.upper(), self.where, self.message)


def _int(value, default=None):
    try:
        return int(str(value).strip())
    except (TypeError, ValueError):
        return default


def _float(value):
    try:
        return float(str(value).strip())
    except (TypeError, ValueError):
        return None


def _bool(value):
    return str(value).strip().upper() in ('TRUE', '1')


def _ext(name, ext):
    """name + ext unless name already ends with ext, as FullPathFileName::init
    (mclib/cident.cpp) builds it: stock mc2_12 names a brain "....abl"."""
    return name if name.lower().endswith(ext) else name + ext


def _base(name):
    """A file name as the engine reduces it: no folder, no extension."""
    name = name.replace('\\', '/').split('/')[-1]
    return name.rsplit('.', 1)[0] if '.' in name else name


def _close_enough(a, b):
    """areCloseEnough in code/objective.cpp: relative difference under 1e-5."""
    bigger = max(abs(a), abs(b))
    return bigger == 0.0 or abs(a - b) / bigger < 1e-5


def _movie_exists(data, name):
    base = _base(name)
    return data.exists('movies/%s.mpg' % base) or data.exists('movies/%s.mp4' % base)


#---------------------------------------------------------------- missions
# The type prefix the engine reads each key with (readIdULong looks for
# "ul Key", readIdLong for "l Key", ...): with another prefix it is not read.
# Objective counts are left out: sReadIdWholeNum tries several types.
KEY_TYPES = {
    'numwarriors': 'ul', 'numparts': 'ul',                  # code/mission.cpp
    'numcells': 'l',                                        # code/warrior.cpp
    'groupcount': 'l', 'missioncount': 'l', 'numbertocomplete': 'l',  # logisticsmissioninfo.cpp
    'brain': 'st', 'scenarioscript': 'st', 'filename': 'st', 'purchasefile': 'st',
    'operationfile': 'st', 'colormapname': 'st',
}


def _check_fit(fit, err):
    """What parse_fit found that the engine reads differently: syntax
    errors, indented lines it skips, keys with a type prefix it does not
    read them with."""
    for line, msg in fit.errors:
        err('line %d: %s' % (line, msg))
    for line, text in fit.indented:
        err('line %d: indented, so the engine does not read it ("%s")' % (line, text[:50]))
    for block in fit.order:
        for key, kind in fit.types[block].items():
            want = KEY_TYPES.get(key)
            if want and kind != want:
                name = fit.spelling.get(key, key)
                err('[%s] "%s %s": the engine reads it as "%s %s", so it is not read'
                    % (block, kind, name, want, name))


def _check_count(what, declared, found, blocks, err, warn):
    """The engine reads the first <declared> blocks: fewer is an error, more
    are ignored (a warning)."""
    if found < declared:
        err('%s = %d but there are only %d %s' % (what, declared, found, blocks))
    elif found > declared:
        warn('%s = %d but there are %d %s; the engine ignores the rest' % (what, declared, found, blocks))


def _count_blocks(fit, fmt, start=0):
    n = start
    while fit.has_block(fmt % n):
        n += 1
    return n - start


def check_mission(data, name):
    issues = []
    where = 'missions/%s.fit' % name

    def err(msg, w=None):
        issues.append(Issue('error', w or where, msg))

    def warn(msg, w=None):
        issues.append(Issue('warning', w or where, msg))

    text = data.read('missions/%s.fit' % name)
    if text is None:
        err('no mission file %s.fit' % name)
        return issues
    fit = parse_fit(text, where)
    for line, msg in fit.errors:
        err('line %d: %s' % (line, msg))
    _check_fit(fit, err)

    # map and script
    if not data.exists('missions/%s.pak' % name):
        err('no map %s.pak (the map is found by the mission name)' % name)
    script = fit.get('Script', 'ScenarioScript')
    if not script:
        err('[Script] has no ScenarioScript')
    elif not data.exists('missions/' + _ext(script, '.abl')):
        err('no mission script missions/%s' % _ext(script, '.abl'))
    _check_color_map(data, name, fit.get('ColorMap', 'ColorMapName'), err, warn)

    # warriors and parts
    num_warriors = _int(fit.get('Warriors', 'NumWarriors'), 0)
    found = _count_blocks(fit, 'Warrior%d', 1)
    _check_count('NumWarriors', num_warriors, found, '[WarriorN] blocks', err, warn)
    for w in range(1, min(found, num_warriors) + 1):
        block = 'Warrior%d' % w
        brain = fit.get(block, 'Brain')
        if brain and not data.exists('missions/warriors/' + _ext(brain, '.abl')):
            err('[%s] brain %s: no missions/warriors/%s' % (block, brain, _ext(brain, '.abl').lower()))
        cells = _int(fit.get(block, 'NumCells'), 0)
        have = _count_blocks(fit, block + 'Cell%d')
        _check_count('[%s] NumCells' % block, cells, have, 'cell blocks', err, warn)
    num_parts = _int(fit.get('Parts', 'NumParts'), 0)
    found = _count_blocks(fit, 'Part%d', 1)
    _check_count('NumParts', num_parts, found, '[PartN] blocks', err, warn)
    starts = []
    for p in range(1, min(found, num_parts) + 1):
        block = 'Part%d' % p
        pilot = _int(fit.get(block, 'Pilot'))
        if pilot is not None and not 1 <= pilot <= num_warriors:
            err('[%s] Pilot = %d is not one of the %d warriors' % (block, pilot, num_warriors))
        x, y = _float(fit.get(block, 'PositionX')), _float(fit.get(block, 'PositionY'))
        if x is not None and y is not None:
            starts.append((x, y))

    # objectives
    version = _int(fit.get('Objectives Version', 'Version'), 3)
    flags_set, flags_waited = set(), []
    for team in range(8):
        tblock = 'Team%dObjectives' % team
        if not fit.has_block(tblock):
            continue
        num = _int(fit.get(tblock, 'NumObjectives'), 0)
        found = _count_blocks(fit, 'Team%dObjective%%d' % team)
        _check_count('[%s] NumObjectives' % tblock, num, found, 'objective blocks', err, warn)
        for o in range(min(found, num)):
            ob = 'Team%dObjective%d' % (team, o)
            if _bool(fit.get(ob, 'ActivateOnFlag')):
                flag = fit.get(ob, 'ActivateFlagID')
                if flag is None and fit.get(ob, 'ActivateFlagIndex') is not None:
                    flag = str(_int(fit.get(ob, 'ActivateFlagIndex'), 0))
                flags_waited.append((ob, flag))
            for kind, count_key in (('Condition', 'NumConditions'), ('Action', 'NumActions'),
                                    ('FailureCondition', 'NumFailureConditions'),
                                    ('FailureAction', 'NumFailureActions')):
                want = _int(fit.get(ob, count_key), 0)
                prefix = 'Objective%d' % o if (version == 2 and kind == 'Condition') else ob
                fmt = prefix + kind + '%d'
                have = _count_blocks(fit, fmt)
                if have < want:
                    err('[%s] %s = %d but there are %d %s blocks' % (ob, count_key, want, have, kind))
                for k in range(min(want, have)):
                    sub = fmt % k
                    if 'Condition' in kind:
                        _check_condition(fit, sub, starts, err)
                    else:
                        _check_action(fit, sub, data, flags_set, warn)
    for ob, flag in flags_waited:
        if flag not in flags_set:
            err('[%s] waits on flag "%s", which no objective action sets' % (ob, flag))
    return issues


def _has_color_map(data, name):
    return any(data.exists('textures/%s%s' % (name, ext))
               for ext in ('.tga', '.burnin.tga', '.burnin.jpg'))


def _check_color_map(data, name, color_name, err, warn):
    """The ground, detail and water textures are textures/<name>.tga (or
    .burnin.*), <name> being [ColorMap] ColorMapName or the .pak's name
    (Terrain::init, TerrainColorMap::init). Without one the engine falls
    back to per-tile textures: right for old maps (stock m0101), pink for a
    map made for a color map. A .pak identical to another mission's that has
    textures is such a map, reused under a new name."""
    color = color_name or name
    if _has_color_map(data, color):
        return
    if not color_name:
        twin = _same_map(data, name)
        if twin:
            err('no ground textures textures/%s.tga or .burnin.*: %s.pak is %s\'s map, whose '
                'textures are found by %s\'s name, so the terrain draws pink. '
                'Add [ColorMap] ColorMapName = "%s"' % (color, name, twin, twin, twin))
            return
    warn('no ground textures textures/%s.tga, .burnin.tga or .burnin.jpg: right only for '
         'an old map with per-tile textures; otherwise the terrain draws pink (a reused map is '
         'recognised only when the source data, loose .pak files, is one of the roots)' % color)


def _same_map(data, name):
    """Another mission whose .pak has the same bytes as name's and which has
    its own color map, or None. Loose .pak files only."""
    mine = data.path('missions/%s.pak' % name)
    if not mine:
        return None
    size = os.path.getsize(mine)
    with open(mine, 'rb') as f:
        body = f.read()
    for other in data.names('missions', '.pak'):
        if other == name.lower() or not _has_color_map(data, other):
            continue
        path = data.path('missions/%s.pak' % other)
        if os.path.getsize(path) != size:
            continue
        with open(path, 'rb') as f:
            if f.read() == body:
                return other
    return None


def _check_condition(fit, block, starts, err):
    # a failure condition's species is under its own key (stock mc2_10)
    species = _int(fit.get(block, 'ConditionSpecies'))
    if species is None:
        species = _int(fit.get(block, 'FailureConditionSpecies'))
    if species not in UNIT_CONDITIONS or fit.get(block, 'MoverWID') is not None:
        return
    x, y = _float(fit.get(block, 'PositionX')), _float(fit.get(block, 'PositionY'))
    if x is None or y is None:
        err('[%s] %s has no position' % (block, UNIT_CONDITIONS[species]))
    elif not any(_close_enough(x, sx) and _close_enough(y, sy) for sx, sy in starts):
        err('[%s] %s at (%s, %s): no part starts there (the engine finds the unit by '
            'its exact start position)' % (block, UNIT_CONDITIONS[species],
                                           fit.get(block, 'PositionX'), fit.get(block, 'PositionY')))


def _check_action(fit, block, data, flags_set, warn):
    species = _int(fit.get(block, 'ActionSpecies'))
    if species == SET_BOOLEAN_FLAG:
        flag = fit.get(block, 'FlagID')
        if flag is None and fit.get(block, 'FlagIndex') is not None:
            flag = str(_int(fit.get(block, 'FlagIndex'), 0))
        if _bool(fit.get(block, 'Value', 'TRUE')):
            flags_set.add(flag)
    elif species == PLAY_BIK:
        movie = fit.get(block, 'AVIFileName') or ''
        if not _movie_exists(data, movie):
            warn('[%s] movie %s: no movies/%s.mpg (the comms window shows nothing)'
                 % (block, movie, _base(movie)))
    elif species == PLAY_WAV:
        wav = fit.get(block, 'WAVFileName') or ''
        if not data.exists('sound/%s.wav' % _base(wav)):
            warn('[%s] sound %s: no sound/%s.wav' % (block, wav, _base(wav)))


#---------------------------------------------------------------- campaigns
def check_campaign(data, path, missions_seen=None):
    issues = []
    where = os.path.basename(path)

    def err(msg):
        issues.append(Issue('error', where, msg))

    def warn(msg):
        issues.append(Issue('warning', where, msg))

    try:
        with open(path, 'rb') as f:
            fit = parse_fit(f.read().decode('latin-1'), where)
    except OSError as e:
        err('cannot read: %s' % e)
        return issues
    _check_fit(fit, err)

    def video(block, key):
        name = fit.get(block, key)
        if name and not _movie_exists(data, name):
            warn('[%s] %s %s: no movies/%s.mpg (skipped)' % (block, key, name, _base(name)))

    video('Campaign', 'FinalVideo')
    groups = _int(fit.get('Campaign', 'GroupCount'), 0)
    found = _count_blocks(fit, 'Group%d')
    _check_count('GroupCount', groups, found, '[GroupN] blocks', err, warn)
    found = min(found, groups)
    missions = []
    for g in range(found):
        gb = 'Group%d' % g
        count = _int(fit.get(gb, 'MissionCount'), 0)
        have = _count_blocks(fit, gb + 'Mission%d')
        _check_count('[%s] MissionCount' % gb, count, have, 'mission blocks', err, warn)
        have = min(have, count)
        need = _int(fit.get(gb, 'NumberToComplete'), 0)
        if need > have:
            err('[%s] NumberToComplete = %d but the group has %d missions' % (gb, need, have))
        op = fit.get(gb, 'OperationFile')
        if op and not data.exists('art/' + _ext(op, '.fit')):
            err('[%s] OperationFile %s: no art/%s.fit' % (gb, op, op.lower()))
        script = fit.get(gb, 'ABLScript')
        if script and not data.exists('missions/' + _ext(script, '.abl')):
            warn('[%s] ABLScript %s: no missions/%s.abl (skipped)' % (gb, script, script.lower()))
        video(gb, 'Video')
        video(gb, 'PreVideo')
        for m in range(have):
            mb = '%sMission%d' % (gb, m)
            name = fit.get(mb, 'FileName')
            if not name:
                err('[%s] has no FileName' % mb)
                continue
            purchase = fit.get(mb, 'PurchaseFile') or 'purchase_All'
            if not data.exists('missions/' + _ext(purchase, '.fit')):
                err('[%s] PurchaseFile %s: no missions/%s.fit' % (mb, purchase, purchase.lower()))
            video(mb, 'VideoOverride')
            missions.append(name)
    for name in missions:
        if missions_seen is not None:
            if name.lower() in missions_seen:
                continue
            missions_seen.add(name.lower())
        issues += check_mission(data, name)
    return issues


#---------------------------------------------------------------- main
def all_missions(data):
    """Every loose missions/*.fit that is a mission (has a [Script] block)."""
    out = []
    for name in data.names('missions', '.fit'):
        fit = parse_fit(data.read('missions/%s.fit' % name) or '', name)
        if fit.has_block('Script') and fit.has_block('Parts'):
            out.append(name)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--root', action='append', required=True,
                    help='data directory (mc2srcdata or a game directory); repeat, first wins')
    ap.add_argument('--mission', action='append', default=[], help='mission name, e.g. mc2_01')
    ap.add_argument('--campaign', action='append', default=[], help='campaign .fit file')
    ap.add_argument('--all-missions', action='store_true', help='every mission in the roots')
    ap.add_argument('-q', '--quiet', action='store_true', help='only the summary line')
    args = ap.parse_args(argv)

    missing = [r for r in args.root if not os.path.isdir(r)]
    if missing:
        print('validate_campaign: no such directory: %s' % ', '.join(missing), file=sys.stderr)
        return 2
    data = DataTree(args.root)
    issues, seen = [], set()
    for path in args.campaign:
        issues += check_campaign(data, path, seen)
    names = list(args.mission)
    if args.all_missions:
        names += all_missions(data)
    for name in names:
        if name.lower() not in seen:
            seen.add(name.lower())
            issues += check_mission(data, name)

    errs = [i for i in issues if i.level == 'error']
    if not args.quiet:
        for i in issues:
            print(i)
    print('validate_campaign: %d mission(s), %d error(s), %d warning(s)'
          % (len(seen), len(errs), len(issues) - len(errs)))
    return 1 if errs else 0


if __name__ == '__main__':
    sys.exit(main())
