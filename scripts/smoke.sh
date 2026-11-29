#!/bin/bash
# Smoke test: launch missions, let each run a fixed number of frames, and fail
# on a crash, a hang, a non-zero exit, GL errors, shader errors or STOP lines.
# Then walk the front-end screens (main menu, options, campaign logistics)
# with -uismoke, under the same failure rules.
#
# Runs headless (Xvfb) even when a display is available: WSLg sets one, and
# a run there opens a window that takes the desktop's mouse and keyboard.
# Rendering is Mesa's software rasterizer (llvmpipe), which supports desktop
# GL 4.5 and GLES 3.2, so the same script covers MC2_GLES=OFF and =ON builds.
# Frame times from llvmpipe say nothing about the Pi: this checks "does it
# run", not "how fast".
#
# usage: scripts/smoke.sh --game-dir DIR [options]
#   --game-dir DIR    built game data (data/, assets/, *.fst, *.cfg); required
#   --build-dir DIR   copy mc2, libmc2res_64.so and shaders/ from this build
#                     into the game dir first (default: use what is there)
#   --missions "..."  missions to run (default: mc2_01 mc2_03); separate
#                     them with "|" instead when a name has spaces
#   --frames N        frames per mission before -autoexit (default: 600)
#   --ui "..."        front-end walks to run, space separated; each is a
#                     comma-separated list of screens for -uismoke, each
#                     optionally "<screen>+<action>" (names in
#                     code/uismokewalk.cpp; "campaign+pick" picks the campaign
#                     named in MC2_UISMOKE_CAMPAIGN, see walk_campaigns.sh).
#                     "" skips them. Default: the three
#                     walks below (walk 1 for MechCommander Omnitech data
#                     when the game dir has it)
#   --timeout S       seconds before a run counts as hung (default: 300)
#   --screen WxH      Xvfb screen size (default: 800x600); larger for a game
#                     dir whose options.cfg asks for more (wolfman-MC2X
#                     needs 1024x768 or more)
#   --log-dir DIR     where to keep per-run logs (default: ./smoke-logs)
#   --display         run on the current display instead of Xvfb (to watch)
#   --deterministic   run each mission with -deterministic (fixed game step
#                     and seed, sound off) twice, and fail when the two end
#                     in a different game state ([STATEHASH] lines differ).
#                     Off by default: it drops sound, which the plain runs
#                     cover.
#   --nethost N       run each mission with -nethost N (multiplayer host code
#                     for N players, no network, no clients); for the mc2_m*
#                     multiplayer maps.
#   --scenario FILE   play this scenario (bench/README.md) in each mission: an
#                     absolute path, for runs that need a battle.
#
# Exit status: 0 if every run passed, 1 otherwise.

set -u

# 1: the four options tabs and the six Mechlopedia tabs, then a new campaign
#    (its first mission, mc2_01, skips logistics and loads at once). The
#    mission's options (Ctrl+O, two tabs, Cancel), then the walk wins it
#    (the driver's win, not a fight): pilot review (mc2_01 skips salvage),
#    mission selection. The main menu from there: save the campaign (as
#    "uismoke", in the temporary config directory), back, main menu again,
#    load that save. Launch mc2_02 and win it too: salvage, a pilot
#    promotion (pick a skill), pilot review, back to mission selection.
# 2: a single mission (mc2_02), which starts with no mechs: buy one, put it
#    in the force, open the mech lab (Cancel; then again, swap to another
#    variant and back, Accept), back to the briefing, give the mech a pilot
#    and launch.
# 3: the tutorial, from the new campaign dialog: its five missions launch
#    from mission selection (no logistics, no results); win the first four,
#    launch the fifth (winning it would end the campaign: the final video,
#    no results; the driver refuses that win).
UI_OPTIONS="mainmenu,options-graphics,options-audio,options-gameplay,options-hotkeys,mainmenu"
UI_OPTIONS="$UI_OPTIONS,mechlopedia-mechs,mechlopedia-buildings,mechlopedia-vehicles"
UI_OPTIONS="$UI_OPTIONS,mechlopedia-weapons,mechlopedia-pilots,mechlopedia-history,mainmenu"
UI_OPTIONS_MCO="$UI_OPTIONS"
UI_SAVE_LOAD="mainmenu,save+name,missionselection,mainmenu,load+pick,missionselection"
UI_OPTIONS="$UI_OPTIONS,campaign,mission,options-graphics,options-hotkeys,mission"
UI_OPTIONS="$UI_OPTIONS,pilotreview,missionselection,$UI_SAVE_LOAD"
UI_OPTIONS="$UI_OPTIONS,briefing,mechbay,pilotready,mission"
UI_OPTIONS="$UI_OPTIONS,salvage,promotion+skill,pilotreview,missionselection"
# MechCommander Omnitech's new campaign opens mission selection instead, with
# no mechs: save and load there, buy a mech, put it in the force, give it a
# pilot, launch, the mission's options, win: salvage, pilot review, mission
# selection.
UI_OPTIONS_MCO="$UI_OPTIONS_MCO,campaign,missionselection,$UI_SAVE_LOAD,briefing,mechbay"
UI_OPTIONS_MCO="$UI_OPTIONS_MCO,mechpurchase+buy,mechbay+add,pilotready+pilot,mission"
UI_OPTIONS_MCO="$UI_OPTIONS_MCO,options-graphics,options-hotkeys,mission"
UI_OPTIONS_MCO="$UI_OPTIONS_MCO,salvage,pilotreview,missionselection"
UI_LOGISTICS="mainmenu,singlemission,briefing,mechbay,mechpurchase+buy,mechbay+add,mechlab"
UI_LOGISTICS="$UI_LOGISTICS,mechbay,mechlab+swap,mechlab+own,mechlab+accept,mechbay"
UI_LOGISTICS="$UI_LOGISTICS,briefing,mechbay,pilotready+mech,mechbay,pilotready+pilot,mission"
UI_TUTORIAL="mainmenu,campaign+tutorial,missionselection"
UI_TUTORIAL="$UI_TUTORIAL,mission,missionselection,mission,missionselection"
UI_TUTORIAL="$UI_TUTORIAL,mission,missionselection,mission,missionselection,mission"
# 4: the mercenary mode (planning/future-features/OPEN-WORLD.md): buy a mech, a
#    generated contract, the licence fight, the jump it opens, the rival who has
#    come due, a loss to the rival, then save and load.
UI_MERC="mainmenu,campaign+merc,missionselection,briefing,mechbay,mechpurchase+buy,mechbay+add"
UI_MERC="$UI_MERC,pilotready+pilot,mission,salvage,pilotreview,missionselection+champion"
UI_MERC="$UI_MERC,briefing,mechbay,pilotready,mission,salvage,pilotreview,missionselection+jump"
UI_MERC="$UI_MERC,missionselection+rival,briefing,mechbay,pilotready,mission+lose,missionselection"
UI_MERC="$UI_MERC,mainmenu,save+name,missionselection,mainmenu,load+pick,missionselection"

GAME_DIR=""
BUILD_DIR=""
MISSIONS="mc2_01 mc2_03"
UI_WALKS=""
UI_SET=0
FRAMES=600
TIMEOUT=300
SCREEN=800x600
LOG_DIR="$PWD/smoke-logs"
USE_DISPLAY=0
DETERMINISTIC=0
SRC_DIR="$(cd "$(dirname "$0")/.." && pwd)"

while [ $# -gt 0 ]; do
    case "$1" in
        --game-dir)  GAME_DIR="$2"; shift 2 ;;
        --build-dir) BUILD_DIR="$2"; shift 2 ;;
        --missions)  MISSIONS="$2"; shift 2 ;;
        --frames)    FRAMES="$2"; shift 2 ;;
        --ui)        UI_WALKS="$2"; UI_SET=1; shift 2 ;;
        --timeout)   TIMEOUT="$2"; shift 2 ;;
        --screen)    SCREEN="$2"; shift 2 ;;
        --log-dir)   LOG_DIR="$2"; shift 2 ;;
        --display)   USE_DISPLAY=1; shift ;;
        --deterministic) DETERMINISTIC=1; shift ;;
        --nethost) NETHOST="$2"; shift 2 ;;
        --scenario) SCENARIO="$2"; shift 2 ;;
        -h|--help)   sed -n '2,/^$/p' "$0"; exit 0 ;;
        *) echo "smoke: unknown option $1" >&2; exit 2 ;;
    esac
done

if [ -z "$GAME_DIR" ] || [ ! -d "$GAME_DIR/data" ]; then
    echo "smoke: --game-dir must point at built game data (no data/ in '$GAME_DIR')" >&2
    exit 2
fi

# Omnitech ships its front-end layouts as loose files, each with a
# [HiresOffsets] block that no stock layout has
if [ "$UI_SET" = 0 ]; then
    if grep -qs HiresOffsets "$GAME_DIR/data/art/mcl_mm.fit"; then
        UI_WALKS="$UI_OPTIONS_MCO $UI_LOGISTICS $UI_TUTORIAL"
    else
        UI_WALKS="$UI_OPTIONS $UI_LOGISTICS $UI_TUTORIAL $UI_MERC"
    fi
fi

# the mercenary mode's data lives in this repo: CI's cached game data predates it
if ! grep -qs HiresOffsets "$GAME_DIR/data/art/mcl_mm.fit"; then
    cp -r "$SRC_DIR/merc/data/." "$GAME_DIR/data/" || exit 2
fi

if [ -n "$BUILD_DIR" ]; then
    cp "$BUILD_DIR/mc2" "$BUILD_DIR/out/res/libmc2res_64.so" "$GAME_DIR/" || exit 2
    rm -rf "$GAME_DIR/shaders" && cp -r "$SRC_DIR/shaders" "$GAME_DIR/" || exit 2
fi

# Without options.cfg the game's first launch only runs the hardware "sniffer"
# and exits (code/mechcmd2.cpp). Do what that launch does to the config
# (minprefs.cfg -> options.cfg / orgprefs.cfg) so every smoke run plays the
# mission, with fixed minimum graphics settings.
if [ ! -f "$GAME_DIR/options.cfg" ]; then
    cp "$GAME_DIR/minprefs.cfg" "$GAME_DIR/options.cfg" || exit 2
    [ -f "$GAME_DIR/orgprefs.cfg" ] || cp "$GAME_DIR/minprefs.cfg" "$GAME_DIR/orgprefs.cfg"
fi

mkdir -p "$LOG_DIR"
LOG_DIR="$(cd "$LOG_DIR" && pwd)"

export LIBGL_ALWAYS_SOFTWARE=1
export SDL_AUDIODRIVER=dummy
# a STOP (Fatal, Assert, ABL fatal) ends the run: the default, set here so
# an MC2_STOP_EXITS=0 left in the environment cannot keep a broken run going
export MC2_STOP_EXITS=1

RUN=()
if [ "$USE_DISPLAY" = 1 ]; then
    if [ -z "${DISPLAY:-}" ] && [ -z "${WAYLAND_DISPLAY:-}" ]; then
        echo "smoke: --display given but there is no display" >&2
        exit 2
    fi
else
    if ! command -v xvfb-run >/dev/null; then
        echo "smoke: xvfb-run not installed (or pass --display to use the current display)" >&2
        exit 2
    fi
    # xvfb-run sets DISPLAY; drop a Wayland session (WSLg) so SDL cannot
    # pick it instead of the X server
    unset WAYLAND_DISPLAY
    export SDL_VIDEODRIVER=x11
    # The game's resolution (800x600, minprefs.cfg). -autoexit runs are
    # windowed at that size anyway (FullScreen is ignored), so the screen
    # size only has to be big enough.
    RUN=(xvfb-run -a -s "-screen 0 ${SCREEN}x24")
fi

# Log lines that mean something went wrong even if the game kept running.
# STOP is not anchored: stderr is unbuffered and stdout is not, so a STOP
# can land in the middle of a line of buffered stdout output.
BAD='OpenGL Error|: ERROR: |STOP: |FATAL|runtime error: |ERROR: AddressSanitizer|ERROR: LeakSanitizer'

# bad_lines LOG: the lines matching BAD, leaving out [OBJECTIVE] lines, which
# quote mission text ("STOP: hold fire" is a briefing, not an error). The game
# flushes each of them as it prints it, so a STOP cannot land inside one.
bad_lines() {
    grep -v '^\[OBJECTIVE\]' "$1" | grep -E "$BAD"
}

failed=0

# run_game LOG ARGS...: run ./mc2 ARGS in the game dir, output to LOG. Sets
# secs, and starts reasons (why the run failed) with the exit status.
run_game() {
    local log="$1"; shift
    local start
    start=$(date +%s)
    ( cd "$GAME_DIR" && "${RUN[@]}" timeout -s KILL "$TIMEOUT" ./mc2 "$@" ) > "$log" 2>&1
    local rc=$?
    secs=$(( $(date +%s) - start ))
    reasons=()
    [ $rc -eq 137 ] && reasons+=("hung (killed after ${TIMEOUT}s)")
    [ $rc -ne 0 ] && [ $rc -ne 137 ] && reasons+=("exit status $rc")
}

# report NAME LOG SUMMARY: add error lines to reasons, print PASS or FAIL
report() {
    local name="$1" log="$2" summary="$3"
    local nbad
    nbad=$(bad_lines "$log" | wc -l)
    [ "$nbad" -gt 0 ] && reasons+=("$nbad error line(s)")

    if [ ${#reasons[@]} -eq 0 ]; then
        echo "PASS $name (${secs}s) $summary"
    else
        failed=1
        echo "FAIL $name (${secs}s): $(printf '%s; ' "${reasons[@]}")"
        bad_lines "$log" | sort | uniq -c | sort -rn | head -10 | sed 's/^/    /'
        echo "    log: $log"
    fi
}

EXTRA=()
[ "$DETERMINISTIC" = 1 ] && EXTRA=(-deterministic)
[ -n "${NETHOST:-}" ] && EXTRA+=(-nethost "$NETHOST")
[ -n "${SCENARIO:-}" ] && EXTRA+=(-bench "$LOG_DIR/frames.csv" -benchscenario "$SCENARIO")

# mission_checks LOG NAME: add to reasons when the run never reached
# [AUTOEXIT], spent its frames before the mission started, or started another
# mission. code/mission.cpp prints "[MISSION] <name> started" on the
# mission's first frame; it must come before [AUTOEXIT] or the frames were
# spent in menus / loading.
mission_checks() {
    local log="$1" name="$2" mline aline started
    # A mission won before the frames ran out (one played by a test brain,
    # campaigns/testbed --autoplay) ends the run with "[MISSION] ended: won".
    if ! grep -q '^\[AUTOEXIT\]' "$log" && ! grep -q '^\[MISSION\] ended: won' "$log"; then
        reasons+=("never reached $FRAMES frames")
    fi
    mline=$(grep -n -m1 '^\[MISSION\]' "$log" | cut -d: -f1)
    aline=$(grep -n -m1 '^\[AUTOEXIT\]' "$log" | cut -d: -f1)
    if [ -z "$mline" ] || { [ -n "$aline" ] && [ "$mline" -gt "$aline" ]; }; then
        reasons+=("mission never started")
    fi
    # a name the game cut short can load another mission ("regis city
    # battle" as "regis")
    started=$(grep -m1 '^\[MISSION\]' "$log" | sed 's/^\[MISSION\] //; s/ started$//')
    if [ -n "$started" ] && [ "${started,,}" != "${name,,}" ]; then
        reasons+=("started mission '$started'")
    fi
    # a scenario is there to stage a battle: fail if it did not
    if [ -n "${SCENARIO:-}" ]; then
        grep -q '^\[BENCH\] ERROR' "$log" && reasons+=("scenario error: $(grep -m1 '^\[BENCH\] ERROR' "$log")")
        grep -q '^\[BENCH\] gathered' "$log" || reasons+=("scenario gathered no units")
        if [ -n "${NETHOST:-}" ] && ! grep -q '^\[NETHOST\].* weapon hit [1-9]' "$log"; then
            reasons+=("no weapon hits: the battle did not happen")
        fi
    fi
}

# Mission names with spaces (some fan campaigns: "azure sea"): --missions
# separated by "|" instead of spaces. The game splits its command line at
# spaces and keeps a quoted name whole (ParseCommandLine, mechcmd2.cpp).
if [[ "$MISSIONS" == *"|"* ]]; then
    IFS='|' read -ra MISSION_LIST <<< "$MISSIONS"
else
    read -ra MISSION_LIST <<< "$MISSIONS"
fi

for m in "${MISSION_LIST[@]}"; do
    log="$LOG_DIR/$m.log"
    arg="$m"
    case "$m" in *" "*) arg="\"$m\"" ;; esac
    run_game "$log" -mission "$arg" -autoexit "$FRAMES" "${EXTRA[@]}"
    mission_checks "$log" "$m"
    summary="$(grep -m1 -e '^\[AUTOEXIT\]' -e '^\[MISSION\] ended:' "$log")"
    if [ "$DETERMINISTIC" = 1 ]; then
        # A second run must end in the same game state: [STATEHASH] is the
        # game-state checksum after the last frame (GameOS, fixed step only).
        # MC2_BENCH_DUMP=<frame> prints every unit's state from that frame
        # on, to find where two runs part (code/benchdirector.cpp).
        first=("${reasons[@]}"); first_secs=$secs
        log2="$LOG_DIR/$m.again.log"
        run_game "$log2" -mission "$arg" -autoexit "$FRAMES" "${EXTRA[@]}"
        mission_checks "$log2" "$m"
        nbad2=$(bad_lines "$log2" | wc -l)
        [ "$nbad2" -gt 0 ] && reasons+=("$nbad2 error line(s) ($log2)")
        second=("${reasons[@]}")
        reasons=("${first[@]}")
        for r in "${second[@]}"; do reasons+=("second run: $r"); done
        secs=$((first_secs + secs))
        h1=$(grep -m1 '^\[STATEHASH\]' "$log" | cut -d' ' -f2)
        h2=$(grep -m1 '^\[STATEHASH\]' "$log2" | cut -d' ' -f2)
        if [ ${#reasons[@]} -gt 0 ]; then
            :   # a run failed on its own; its reasons say why
        elif [ -z "$h1" ] || [ -z "$h2" ]; then
            reasons+=("no [STATEHASH] line")
        elif [ "$h1" != "$h2" ]; then
            reasons+=("game state differs between two runs ($h1, $h2; second log $log2)")
        fi
        summary="$summary state $h1 (twice)"
    fi
    report "$m" "$log" "$summary"
done

# Front-end walks: code/uismokedriver.cpp prints "[SCREEN] <name> shown" as
# each screen settles, then "[UISMOKE] done" (or "[UISMOKE] FAIL: <why>")
# and quits. Each walk gets a fresh config directory (XDG_CONFIG_HOME) holding
# only tests/smoke/campaign-save.fit, so the "Single Mission" list has a
# mission in it, and nothing the walk saves reaches the real one.
# MC2_UISMOKE_SAVES tells the driver it may save there: without it, a walk
# that saves fails rather than write into a player's config.
# The path must be lower case: the game lowercases the save path
# (FullPathFileName), so a TMPDIR with capitals falls back to /tmp.
CFG_BASE="${TMPDIR:-/tmp}"
case "$CFG_BASE" in *[A-Z]*) CFG_BASE=/tmp ;; esac
n=0
for w in $UI_WALKS; do
    n=$((n + 1))
    log="$LOG_DIR/ui$n.log"
    cfg="$CFG_BASE/mc2-uismoke-$$-$n"
    rm -rf "$cfg"
    if ! mkdir -p "$cfg/.mechcommander2/savegame" \
            || ! cp "$SRC_DIR/tests/smoke/campaign-save.fit" "$cfg/.mechcommander2/savegame/"; then
        failed=1
        echo "FAIL ui$n: cannot set up a config directory in $CFG_BASE"
        continue
    fi
    XDG_CONFIG_HOME="$cfg" MC2_UISMOKE_SAVES=1 run_game "$log" -uismoke "$w"
    rm -rf "$cfg"
    why=$(grep -m1 '^\[UISMOKE\] FAIL' "$log" | sed 's/^\[UISMOKE\] FAIL: //')
    [ -n "$why" ] && reasons+=("$why")
    grep -q '^\[UISMOKE\] done' "$log" || [ -n "$why" ] || reasons+=("walk never finished")
    # every screen of the walk, in order
    # ("<screen>+<action>" steps show as "<screen>"; the driver fails the walk
    # itself if an action's button cannot be pressed)
    shown=$(sed -n 's/^\[SCREEN\] \(.*\) shown$/\1/p' "$log" | paste -sd, -)
    [ "$shown" = "$(printf '%s' "$w" | sed 's/+[a-z]*//g')" ] \
        || reasons+=("screens shown: ${shown:-none}")
    report "ui$n" "$log" "$(grep -m1 '^\[UISMOKE\] done' "$log")"
done

exit $failed
