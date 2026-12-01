# MC2 (pi-port)

MechCommander 2 in VR: the focus is the standalone Meta Quest 2 build
(Android, OpenXR, GLES 3.1), playable today
(`planning/future-features/VR-TABLETOP.md`). It sits on a maintained update
of the MechCommander 2 open-source engine (alariq's Linux/Windows port):
fixes, mod support (Omnitech, MC2X), LAN multiplayer, tests and CI. The
flat builds (Windows, Linux x64 and arm64, the Raspberry Pi 4/400 through
the same OpenGL ES 3.1 renderer) are kept working as cross-platform extras;
a change must not break them. Desktop GL stays the default everywhere but
the Pi and the Quest. The main branch is `pi-port` (historical name, from
where the work started; it is the default branch).

## Repos, remotes and upstream policy

| Remote | Repo | Use |
|---|---|---|
| `pi` | `nicholasthorn/mc2-pi` | **Ours.** Push here. CI runs here. |
| `origin` | `alariq/mc2` | Upstream. Pull from it; never push to it. |
| `fork` | `nicholasthorn/mc2-opengl-remastered` | Read-only source of back-port fixes (`/mc2-backport`). |

- **Never open issues or PRs against `alariq/mc2`.** Its README says AI-written
  code is not welcome there. Anything offered upstream is the user's call and the
  user's own work.
- Keep diffs focused so merges from `origin/master` stay painless: no
  wholesale reformatting, no renames of legacy files.
- Game data lives in a separate repo, `alariq/mc2srcdata` (git-lfs), checked out
  as a sibling directory. It is not a submodule.

## Project structure

```
mc2/
├── GameOS/        ← platform layer: SDL window/input/sound, GL renderer core, Win32 shims
│   ├── gameos/    ← gameos_*.cpp, gos_render.cpp, utils/ (graphics.h, gl_utils, shader_builder)
│   ├── include/   ← gos_* API headers
│   └── src/       ← platform_*.cpp Win32 API emulation for Linux
├── mclib/         ← engine: files/FST/packets, terrain, textures (txmmgr), ABL script VM, heap
│   ├── stuff/     ← Microsoft math/containers library (+ legacy *_test.cpp self-checks)
│   ├── mlr/       ← MLR renderer (meshes, clipping)
│   └── gosfx/     ← particle effects
├── code/          ← game: missions, mechs, AI, movers, logistics/UI screens, save/load
├── gui/           ← UI widget framework
├── shaders/       ← GLSL, valid as both GLSL 4.20 and GLSL ES 3.10
├── data_tools/    ← makefst, pak, aseconv, makersp (build the game data)
├── res/           ← mc2res resource library (libmc2res_64.so / mc2res.dll)
├── Viewer/ text_tool/  ← side tools
├── scripts/       ← validate_shaders.py
└── planning/      ← PROGRESS.md, QUALITY-ROADMAP.md, RELEASES.md, future-features/
```

`MechCmd2.vcproj` and `mc2res.vcproj` are vestigial. CMake is the build.

## Common commands

```bash
# Linux desktop GL (x64)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build

# Linux / Pi GLES
cmake -S . -B build-gles -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMC2_GLES=ON
cmake --build build-gles

# Windows MSVC (extract 3rdparty.zip first)
cmake -S . -B build64 -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=<abs path>/3rdparty -DCMAKE_LIBRARY_ARCHITECTURE=x64
cmake --build build64 --config RelWithDebInfo --target mc2 mc2_tests

# Meta Quest test APK (Android NDK; Git Bash on Windows or Linux; android/README.md)
scripts/android/build.sh                         # needs JAVA_HOME and the SDK's NDK r28c + CMake 3.31.6
scripts/android/run_bench.sh --data ../mc2game   # headset on adb: install, push, bench mono + stereo

# Unit tests (doctest, built by default; Windows adds -C RelWithDebInfo)
ctest --test-dir build --output-on-failure

# ASan + UBSan build (GCC/Clang); runtime options: .claude/rules/testing-conventions.md
cmake -S . -B build-san -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMC2_SANITIZE=address,undefined

# Shaders: compile-check every shader as GLSL ES 3.10 and GLSL 4.20 (needs glslang-tools)
python3 scripts/validate_shaders.py

# cppcheck against the baseline: changed files only (seconds) or the whole tree (slow)
python3 scripts/cppcheck_gate.py --build-dir build --files code/foo.cpp

# Check missions and campaigns before running them (counts, references, map textures, flags)
python3 scripts/validate_campaign.py --root ../mc2srcdata --all-missions
python3 scripts/validate_campaign.py --root ../mc2game-testbed --root ../mc2srcdata --campaign ../mc2game-testbed/data/campaign/campaign.fit
# Map catalogue: every stock map's buildings (engine dump, headless) and starts -> campaigns/maps.md, .json
python3 scripts/map_catalogue.py --src-data ../mc2srcdata --game-dir ../mc2game --out campaigns/maps --allow-undumped "ai_glenn m0101 mc2_demo objtest"
# Build a mission from a spec (TOML) into a game dir; validates it; --autoplay for headless test runs
python3 scripts/build_mission.py --spec campaigns/testbed/tb_01.toml --src-data ../mc2srcdata --catalogue campaigns/maps.json --out ../mc2game-testbed
# Build a whole campaign (every mission spec it names, plus data/campaign/<id>.fit); validates it
python3 scripts/build_campaign.py --campaign campaigns/thorin/campaign.toml --src-data ../mc2srcdata --catalogue campaigns/maps.json --out ../mc2game-thorin

# Game data from an alariq/mc2srcdata checkout (platform independent; copy to the Pi)
scripts/build_gamedata.sh --src-data ../mc2srcdata --build-dir build --out ../mc2game [--no-movies]

# Run (from the game directory: mc2, libmc2res_64.so, shaders/, data/, assets/, *.fst)
./mc2 -mission mc2_01
./mc2 -mission mc2_01 -autoexit 600   # quit cleanly after 600 gameplay frames
./mc2 -mission mc2_01 -autoexit 3000 -bench frames.csv   # deterministic run, per-frame timings + [BENCH] summary
./mc2 -mission mc2_01 -autoexit 3000 -deterministic      # same fixed step and seed, no CSV; prints [STATEHASH]
LIBGL_ALWAYS_SOFTWARE=1 ./mc2     # WSL2 / no GPU: Mesa llvmpipe, closest PC match to the Pi

# Smoke: run missions headless (Xvfb + llvmpipe), fail on crash/hang/GL error/STOP
scripts/smoke.sh --game-dir ../mc2game --build-dir build [--missions "mc2_01 mc2_03"]
# ... and each mission twice with a fixed step and seed, failing if the end states differ
scripts/smoke.sh --game-dir ../mc2game --build-dir build --ui "" --deterministic

# Multiplayer: a host and a client on this machine play a battle to its result
scripts/net_smoke.sh --game-dir ../mc2game --build-dir build [--lag-ms 100 --loss-percent 2]

# Benchmark (on the Pi, own display): -bench runs, results.csv with p50/p95/p99 and the CPU split
scripts/bench.sh --game-dir ../mc2game --build-dir build --renderers gpu --label "fan on"
# CPU profile of gameplay frames (perf, frame-pointer build: -DMC2_FRAME_POINTERS=ON)
scripts/bench.sh --game-dir ../mc2game --build-dir build-fp --renderers gpu --runs 0 --perf
# Scripted battle with timed segments and screenshots (format: bench/README.md)
scripts/bench.sh --game-dir ../mc2game --build-dir build --renderers gpu --scenario bench/mc2_19.fit
```

Full setup: `BUILD-LINUX.md`, `BUILD-WIN.md`, `BUILD-PI.md`.

## Every change: both renderers, three platforms

> **Rendering or platform work: always cover both renderers.** Any change that
> touches GL calls, shaders or textures must work with `MC2_GLES=OFF` (desktop GL
> 4.2, or 4.x + `420pack`) **and** `MC2_GLES=ON` (GLES 3.1). Any change to
> platform code must build on Windows MSVC, Linux x64 (GCC and Clang) and Linux
> arm64. If you can only verify one, say which one was not verified.

CI (`.github/workflows/ci.yml`) builds all four configurations, runs the unit
tests on each, and validates the shaders on every push to `pi-port` and every PR.
`.github/workflows/smoke.yml` runs five missions nightly, on demand and on PRs that touch
code, on x64 desktop GL, arm64 GLES, and x64 under ASan + UBSan. The multiplayer battles
run with them nightly, on demand and on PRs that change multiplayer code
(`scripts/ci_multiplayer.sh`); other code PRs run the two-process battle only sanitized,
without the game modes. Nightly and on-demand runs add the rest of the campaign, the other
multiplayer maps and, on the sanitized job, a 250 ms, 5% loss battle and repeats of the
support battle.
`ci.yml` also runs the unit tests under ASan + UBSan and cppcheck on changed
files; both workflows skip a push that changes only docs or only merges
`pi-port` in (`scripts/ci_skip.sh`);
`.github/workflows/static.yml` runs cppcheck on the whole tree nightly;
`.github/workflows/fuzz.yml` runs the libFuzzer targets nightly and on PRs that
change the fuzzed readers (`tests/unit/fuzz/README.md`). New
code builds with `-Wall -Wextra -Werror` (`.claude/rules/build-conventions.md`). See `.claude/rules/` for the
detailed conventions.

## Architecture in one screen

- **Layers:** `code/` (game) calls `mclib/` (engine) and `gui/`, which call
  `GameOS/` (platform). GameOS calls back into the game through the
  `Environment` callbacks (`InitializeGameEngine`, etc.) set in `code/mechcmd2.cpp`.
  (`code/logmain.cpp` sets them too but is not in the build.)
- **Frame:** game render functions only *enqueue* triangles. `mcTextureManager->renderLists()`
  (called from `code/gamecam.cpp`) sends them to GL, and `gos_RendererEndFrame()`
  in `gameos_graphics.cpp` ends the frame.
- **GL entry point:** `GameOS/gameos/utils/graphics.h` is the only header that
  includes GL. GLES/desktop differences are handled there and in `gl_utils.cpp`.
- **Shader headers:** `#version` and precision lines are injected at runtime by
  `buildShaderHeader()`; shader files never contain `#version`.
- **The whole engine builds with `-DLINUX_BUILD`, on Windows too.** `PLATFORM_WINDOWS`
  is the real "this is MSVC" flag. `PATH_SEPARATOR` is therefore `/` everywhere.
- **Networking has the original screens for a game on the local network** (main menu, Multiplayer: host, browse, or TCP/IP to join
  by address, which a PC in WSL needs as its NAT hides it from the network; then the parameters screen, with the map's own units or, with Quickstart off, the mech bay; chat through the 2001 chat window), and flags:
  `-nethost <players> -netlisten [port]`
  and `-netjoin <address>[:port]` play a mission between processes (or, for a host that cannot
  be reached, as in WSL, `-netcall <address>` and `-netjoin wait`; to find a host on the local
  network, `-netjoin lan`; add `-netlobby` for a lobby with nobody at the screen, where the client
  hears the map from the host) (`multplyr.cpp`, `code/netsession.*`, `code/netwire.*`, `code/netlan.*`, `code/netlobby.*`,
  `GameOS/gameos/gos_net*`); `-nethost` alone runs a
  host's code with no network. Mech selection's screens and most of the `MultiPlayer`
  stage messages behind them are still empty. `cmake/mc2_gns.cmake` downloads and builds the libraries
  (`-DMC2_NET=OFF` leaves them out).

## Testing

Unit tests are doctest in `tests/unit/` (one `mc2_tests` binary under CTest),
linking real engine files against a heap shim; CI runs them on all four
configurations, also under ASan + UBSan. Smoke runs: `scripts/smoke.sh` (needs
built game data), in CI nightly and on PRs. Benchmarks: `scripts/bench.sh`.
Still to come (coverage and more): `planning/QUALITY-ROADMAP.md`. How to write
and run tests:
`.claude/rules/testing-conventions.md`.

## Workflow: worktrees and three tiers of checks

Details in `.claude/rules/agent-workflow.md`. In short:

- **Two permanent worktrees per session**, `../mc2-wt<N>a` and `b`, claimed
  with `git worktree lock` and kept with their build directories. Each new
  branch starts off the latest `pi-port` inside a free one, so builds stay
  incremental.
- **Every commit:** `scripts/check.sh --build-dir <dir>`: incremental build,
  unit tests, shader validation, cppcheck on changed files, diff hygiene.
- **Every 3 to 5 commits:** push to a draft PR (opened after the first
  batch), then run `/simplify` and `/code-review` **while** CI runs the full
  build matrix and the five-mission smoke; never wait for green to start
  review. Local `check.sh --level batch` only for crash debugging or
  GLES-only changes.
- **The PR:** `/simplify` and `/code-review high` on the branch, started with
  the last push, not after CI is green; mark it ready when both are done.

Once coverage is measured, the threshold is a **ratchet**:

- **Never lower a threshold to make a red build green.** Add the tests.
- **Raise the threshold whenever coverage rises above it.**

## Progress tracking

Update `planning/PROGRESS.md` at the end of every task: a line in the dated log,
and the "Current state" section if what is built has changed. If a task spans
sessions, update it as you go. Specced-but-not-built work goes in
`planning/future-features/`, one file per feature.

## "Can we merge?"

When I ask **"can we merge"** (or any variant), that is a **status request, not an
instruction**. Answer **yes or no**, then the reasons.

- **Never merge on this question.** Wait for a separate, explicit instruction.
- **Ignore CI.** Do not check it or run it: I check CI myself. Base the answer on
  the code: is the work complete, is anything unverified (which renderer, which
  platform), are there known gaps, conflicts with the base branch, or open review
  comments.
- Say no when something real is outstanding, and name it. "Yes, but..." is a yes
  with a caveat: still lead with the word.

## After a merge: summarise what landed

When work **lands** (a PR merged, or a branch merged into `pi-port`), tell me in
chat what went in, unprompted. Pulling `origin/master` or `pi-port` into a feature
branch is bookkeeping, not landing: just report conflicts and how they were
resolved.

Write it for someone who has not followed the branch:

- **What changed and why**, led by the problem it fixes, not the files it touches.
- **Which areas**: renderer (GL / GLES), platform layer, engine, game, shaders,
  build/CI, data tools. Say plainly when one is untouched.
- **What was verified where**: which builds, which platforms, whether it was run.
- **Anything deferred**, including known gaps and unfixed review findings.
- **The PR number and the merge commit.**

Keep it proportional: a one-line fix gets a few sentences.

## Writing: no em dashes, no emoji

Never use the em dash character in anything you produce: chat, code comments,
commit messages, PR text, docs. Use a comma, a colon, brackets, a semicolon, or two
sentences (usually the right answer). Hyphens in compound words and en dashes in
numeric ranges are fine. No emoji in code, comments, commits or docs.

## Response format

At the end of every response that changes something, include:

**Request summary:** One or two sentences restating what was asked.

**Changes made:** Bullet list of every file changed and what was done.

**Tests to run:** The exact commands to verify the change, and which renderer /
platform each one covers.

Then the **Session status** (every branch and PR the session touched), exactly one of:

- **Further work required**: something is not done yet. Say what.
- **Ready to merge**: complete and pushed, not merged.
- **Merged with further work needed**: landed, but something is outstanding. Say what.
- **Merged and complete: we can close the session.**

## Detailed docs (read when relevant)

- `BUILD-LINUX.md`, `BUILD-WIN.md`, `BUILD-PI.md`: per-platform build and data setup
- `planning/QUALITY-ROADMAP.md`: tests, static analysis, CI, performance to-do list
- `planning/RELEASES.md`: release packages (Pi 4/400 first, plus Linux and Windows for everyone), support levels, how a release is made
- `planning/PROGRESS.md`: what is built, what is in progress, dated log
- `planning/HARDWARE-TESTS.md`: checks only a person, a display or the Pi can run; add to it when a PR leaves one
- `planning/future-features/`: specced, not built
- `devdoc.txt`, `docs` (a text file, not a folder): alariq's original dev notes

## Skills (`.claude/skills/`)

Invoke the matching skill before working in its area:

- `/mc2-build`: CMake options, dependencies, the CI matrix, warnings, adding a source file
- `/mc2-platform`: GameOS layer: SDL window, input, sound, file IO, Win32 shims
- `/mc2-renderer`: desktop GL and GLES backends, `graphics.h`, textures, shaders, frame flow
- `/mc2-file-formats`: File/FST/packet/FIT/CSV, path handling, data tools, `mc2srcdata`
- `/mc2-backport`: porting a fix from `mc2-opengl-remastered` into this repo

General-purpose skills (TDD, code review, debugging, planning) come from
`~/.claude/skills` and apply here as well.
