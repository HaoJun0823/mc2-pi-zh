#!/usr/bin/env python3
"""List the units that start each mission in the off-map strip.

Every map has a strip along its edge (between one and two terrain vertices in
from the border) that the editor can place units in but players cannot
select: reinforcements and convoys wait there and drive onto the map later.
A unit that never gets out can leave an objective that needs it impossible
(Omnitech lasko5's supply truck, lasko11's Bushwacker).

The game knows which cells are off-map (from the terrain), so this script
asks it: it loads each mission headless for a few frames with
MC2_OFFMAP_REPORT=1 and collects the [OFFMAP] lines the game prints on the
mission's first frame (code/mission.cpp, reportOffMapUnits).

  scripts/offmap_scan.py --game-dir ../mc2game --mc2 build/mc2 [--jobs 4]
      [--missions mc2_01 lasko11] [--csv offmap.csv]

Runs under Xvfb and Mesa llvmpipe like scripts/smoke.sh. The game directory
needs options.cfg (copy minprefs.cfg, as smoke.sh does); the user config
goes to a temporary directory, so nothing outside it is written.
"""

import argparse
import concurrent.futures
import csv
import os
import re
import struct
import subprocess
import sys
import tempfile

UNIT_RE = re.compile(r"^\[(OFFMAP|OFFMAP-AFTER)\] (.+?): (.*), (enemy|ally|player) \(team (-?\d+), "
                     r"commander (-?\d+)\), starts off the map at (-?\d+) (-?\d+) \(cell (\d+),(\d+)\)")
COUNT_RE = re.compile(r"^\[(OFFMAP|OFFMAP-AFTER)\] (.+?): (\d+) unit\(s\) start off the map")


FST_VERSIONS = (0xCADDECAF, 0xFADDECAF)    # mclib/ffile.h, as scripts/fst_manifest.py
FST_ENTRY = struct.Struct("<IIII250s")       # offset, size, realSize, hash, name


def fst_names(path):
    """The file names inside an FST archive (lower case, / separators)."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 8:
        return []
    version, count = struct.unpack_from("<II", data, 0)
    if version not in FST_VERSIONS or len(data) < 8 + count * FST_ENTRY.size:
        return []
    names = []
    for i in range(count):
        name = FST_ENTRY.unpack_from(data, 8 + i * FST_ENTRY.size)[4]
        names.append(name.split(b"\0", 1)[0].decode("latin-1").replace("\\", "/").lower())
    return names


def find_missions(game_dir):
    """Missions: a .fit directly in data/missions with a terrain .pak of the
    same name, loose or in an FST archive (stock data packs them, mostly LZ
    compressed, so their contents are not read here)."""
    files = set()
    folder = os.path.join(game_dir, "data", "missions")
    if os.path.isdir(folder):
        files.update("data/missions/" + e.lower() for e in os.listdir(folder))
    for entry in os.listdir(game_dir):
        if entry.lower().endswith(".fst"):
            files.update(fst_names(os.path.join(game_dir, entry)))
    names = []
    for f in sorted(files):
        if f.startswith("data/missions/") and f.endswith(".fit") and f.count("/") == 2:
            base = f[:-4]
            if base + ".pak" in files:
                names.append(base[len("data/missions/"):])
    return names


def shadow_game_dir(game_dir, res_lib, where):
    """A folder of links to the game folder's files, with this build's
    resource library: the game loads ./libmc2res_64.so from where it runs,
    and one built with other flags (a sanitizer build's) will not load. The
    game folder itself is left as it is."""
    for entry in os.listdir(game_dir):
        if entry == "libmc2res_64.so" and res_lib:
            continue
        os.symlink(os.path.abspath(os.path.join(game_dir, entry)), os.path.join(where, entry))
    if res_lib:
        os.symlink(os.path.abspath(res_lib), os.path.join(where, "libmc2res_64.so"))
    return where


def scan(mission, args):
    """Runs one mission; returns (mission, status, units, log tail)."""
    with tempfile.TemporaryDirectory(prefix="offmap-") as home:
        env = dict(os.environ)
        env.update({
            "HOME": home,
            "XDG_CONFIG_HOME": home,
            "LIBGL_ALWAYS_SOFTWARE": "1",
            "SDL_AUDIODRIVER": "dummy",
            "MC2_STOP_EXITS": "1",
            "MC2_OFFMAP_REPORT": "1",
        })
        if args.after:
            env["MC2_OFFMAP_AFTER"] = str(args.after)
        env.pop("WAYLAND_DISPLAY", None)
        cmd = ["xvfb-run", "-a", "-s", "-screen 0 800x600x24",
               os.path.abspath(args.mc2), "-mission", mission, "-autoexit", str(args.frames)]
        try:
            run = subprocess.run(cmd, cwd=args.run_dir, env=env, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, timeout=args.timeout)
        except subprocess.TimeoutExpired:
            return mission, "timeout", [], ""
        out = run.stdout.decode("latin-1", "replace")
    units = []
    counted = set()
    for line in out.splitlines():
        m = UNIT_RE.match(line)
        if m:
            units.append({
                "after": m.group(1) == "OFFMAP-AFTER",
                "name": m.group(3), "side": m.group(4), "team": int(m.group(5)),
                "commander": int(m.group(6)), "x": int(m.group(7)), "y": int(m.group(8)),
                "row": int(m.group(9)), "col": int(m.group(10)),
            })
            continue
        m = COUNT_RE.match(line)
        if m:
            counted.add(m.group(1))
    if "OFFMAP" not in counted:
        status = "failed (exit %d)" % run.returncode if run.returncode != 0 else "no report"
    elif args.after and "OFFMAP-AFTER" not in counted:
        status = "ended before %d s" % args.after
    else:
        status = "ok"
    # why it failed: its STOP or fatal lines, else the end of the log
    reasons = [line for line in out.splitlines() if "STOP" in line or "FATAL" in line]
    return mission, status, units, "\n".join(reasons[:3] or out.splitlines()[-5:])


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--game-dir", required=True, help="game folder (data/, *.fst, options.cfg)")
    parser.add_argument("--mc2", required=True, help="the game binary to run")
    parser.add_argument("--missions", nargs="*", help="mission names (default: every mission file)")
    parser.add_argument("--jobs", type=int, default=2, help="missions at once (default 2)")
    parser.add_argument("--frames", type=int, default=3, help="gameplay frames per mission (default 3)")
    parser.add_argument("--timeout", type=int, default=300, help="seconds per mission (default 300)")
    parser.add_argument("--res-lib", help="the resource library to run with (default: out/res/libmc2res_64.so "
                                              "beside --mc2, else the game folder's own)")
    parser.add_argument("--after", type=int, help="also list who is still off the map after this many "
                                                 "seconds of mission time (give --frames enough to get there)")
    parser.add_argument("--csv", help="write one row per off-map unit here")
    args = parser.parse_args()

    if not os.path.isfile(os.path.join(args.game_dir, "options.cfg")):
        sys.exit("offmap_scan: %s has no options.cfg (copy minprefs.cfg, as scripts/smoke.sh does)" % args.game_dir)
    if not args.res_lib:
        beside = os.path.join(os.path.dirname(os.path.abspath(args.mc2)), "out", "res", "libmc2res_64.so")
        args.res_lib = beside if os.path.isfile(beside) else None
    missions = args.missions or find_missions(args.game_dir)
    # the game splits -mission at a space (Omnitech's "azure sea" loads azure.fit)
    unlaunchable = [m for m in missions if " " in m]
    missions = [m for m in missions if " " not in m]
    print("offmap_scan: %d mission(s) in %s" % (len(missions), args.game_dir))
    if unlaunchable:
        print("offmap_scan: skipped, a name with a space cannot be launched by name: %s" % ", ".join(unlaunchable))

    shadow = tempfile.TemporaryDirectory(prefix="offmap-game-")
    args.run_dir = shadow_game_dir(args.game_dir, args.res_lib, shadow.name)
    results = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        for mission, status, units, tail in pool.map(lambda m: scan(m, args), missions):
            results.append((mission, status, units))
            note = "" if status == "ok" else "  <- " + status
            start = [u for u in units if not u["after"]]
            still = [u for u in units if u["after"]]
            if args.after:
                print("%-28s %3d off-map unit(s), %d still there after %d s%s"
                      % (mission, len(start), len(still), args.after, note))
            else:
                print("%-28s %3d off-map unit(s)%s" % (mission, len(start), note))
            for u in (still if args.after else start):
                print("    %-24s %-6s team %d cmdr %d at %d %d" % (u["name"], u["side"], u["team"],
                                                                  u["commander"], u["x"], u["y"]))
            if status != "ok" and tail:
                print("    " + tail.replace("\n", "\n    "))
            sys.stdout.flush()

    if args.csv:
        with open(args.csv, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["mission", "status", "when", "unit", "side", "team", "commander", "x", "y", "row", "col"])
            for mission, status, units in results:
                if not units:
                    w.writerow([mission, status, "", "", "", "", "", "", "", "", ""])
                for u in units:
                    w.writerow([mission, status, "after" if u["after"] else "start", u["name"], u["side"],
                                u["team"], u["commander"], u["x"], u["y"], u["row"], u["col"]])

    with_units = [r for r in results if any(not u["after"] for u in r[2])]
    failed = [r for r in results if r[1] != "ok"]
    print("offmap_scan: %d of %d mission(s) start units off the map; %d did not report"
          % (len(with_units), len(results), len(failed)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
