# Testbed mission (tb_01)

A hand-built mission on a stock map, written to find out what authoring new
content takes before skills are written for it. Step 1 of the order of work in
`planning/future-features/MISSION-AUTHORING.md`; what it found is at the end
of this file.

tb_01 is also written as a spec, `tb_01.toml`, which `scripts/build_mission.py`
builds into an equivalent mission; `tb_02.toml` ("Fuel Run", on mc2_03's map)
exists only as a spec. The hand-written files below stay as the reference.

## The mission

"Testbed: Airfield Raid", on mc2_01's map. A player lance (Werewolf, two
Bushwackers) raids an airfield:

1. Reach the airfield (move any unit into the area). Sets flag 0 and shows a
   text message.
2. Destroy the hangar (shown when flag 0 is set). Sets flag 1 and warns of a
   relief lance.
3. Destroy the relief lance (shown when flag 1 is set): a Hunchback and two
   Fleas that hold position until objective 2 succeeds, then march on the
   airfield (`warriors/tb_01_wave.abl`).

Secondary: destroy the two hover tanks guarding the field
(`warriors/tb_01_guard.abl`). Every player-facing string is literal text; no
`mc2res.dll` string ids.

## Files

| File | What |
|---|---|
| `tb_01.mission.fit` | The authored blocks of the mission file: units, teams, nav marker, settings and briefing, objectives, script name. `//` lines are notes, stripped on install |
| `tb_01.abl` | Mission script: keeps the mission running; objectives and the engine decide win and loss |
| `warriors/tb_01_guard.abl` | Guard brain: hold position, engage within 400 m |
| `warriors/tb_01_wave.abl` | Relief lance brain: wait for objective 2 (index 1), then patrol to the airfield and hold it |
| `warriors/tb_autoplay.abl` | Test only (`--autoplay`): the player's units play the objectives themselves |
| `purchase_tb01.fit` | What logistics sells before the mission |
| `campaign.fit` | A one-group campaign holding tb_01, with an intro (`PreVideo`) and a briefing (`Video`) |
| `install.sh` | Assembles and copies it all into a game directory (`--media` also builds the media) |
| `media/lines.txt` | The spoken lines: id, speaker, text |
| `media/cast.txt` | One Kokoro voice (and speed) per speaker |
| `media/voice.py` | Speaks the lines with Kokoro into `media/voice/<id>.wav` |
| `media/shots.txt` | The stills, with an image prompt for each; `media/art/<shot>.png` replaces a stand-in |
| `media/build_media.sh` | Turns the voice lines, art and stock stand-ins into the movies and radio WAVs |

## Install and run

`install.sh` builds `tb_01.fit` from mc2_01's map blocks (`[Cameras]`,
`[Water]`, `[Terrain]`, `[ForestN]`, `[Weather]`, `[TheSky]`) plus the authored
blocks, copies `mc2_01.pak` as `tb_01.pak` (the map is found by mission name),
and copies the scripts and purchase file as loose files, which the game reads
before `mission.fst`. Use a copy of the game directory: `--campaign` replaces
its `data/campaign/campaign.fit` (the stock one is kept as `.stock`).

```bash
cp -a ../mc2game ../mc2game-testbed
campaigns/testbed/install.sh --src-data ../mc2srcdata --game-dir ../mc2game-testbed --campaign
# loads and runs (the player's units stand still)
scripts/smoke.sh --game-dir ../mc2game-testbed --build-dir build --missions tb_01 --ui ""
# the campaign, through logistics to launch
scripts/smoke.sh --game-dir ../mc2game-testbed --missions "" \
    --ui mainmenu,campaign,missionselection,briefing,mechbay,mechpurchase+buy,mechbay+add,pilotready+pilot,mission
# to play it yourself
cd ../mc2game-testbed && ./mc2 -mission tb_01
```

Autoplay: install with `--autoplay` and run long enough to finish
(`--frames 36000 --timeout 600`: the relief lance falls anywhere from 90 s to
140 s in, and the win follows a few seconds later, so 27000 frames is too
tight). The run passes on `[MISSION] ended: won`, and
the `[OBJECTIVE]` lines show the chain with mission times. On 2026-11-20
(Linux desktop GL, llvmpipe): airfield 19.5 s, hangar 28.9 s, guards 58.2 s,
relief lance 101.0 s, won.

## What it found

1. **Unit brains go in `data/missions/warriors/`**: `system.cfg` sets
   `warriorPath` there (the default in `paths.cpp` is `profiles/`).
2. **What the FIT reader really reads** (corrected 2026-11-30, from
   `mclib/inifile.cpp`): a block starts only at a line whose first character
   is `[`, and a key only at a line that starts with its type and name
   (`ul NumParts`, matched ignoring case, and only with the type the code
   reads it as). So `//` comment lines are harmless (the first note here said
   otherwise), but an indented line is not read, a key with the wrong type
   prefix is not read, and a line inside a multi-line string that starts with
   `[` ends the string and starts a block. `scripts/validate_campaign.py`
   checks all three. `install.sh` still strips `//` lines.
3. **A map is reused by copying its `.pak`** under the new mission's name (it
   is found by name; 171 KB here). The map's own blocks are `[Cameras]`,
   `[Water]`, `[Terrain]`, `[ForestN]`, `[Weather]`, `[TheSky]` and
   `[ColorMap]` (see 13); everything else is the mission's.
4. **Objectives find units and buildings by exact start position.** `Group`,
   `Mate` and `CellX`/`CellY` are not used. A building condition whose
   position matches nothing fails to read, and its `Status()` would then
   dereference a null building: the validator must check every position.
5. **Literal text works everywhere it was tried.** Mission selection shows
   `MissionName` and `Blurb2`; the briefing shows `Blurb` (a multi-line
   string reflows and keeps its blank-line paragraph break) and each
   objective's `Description`, not its `Title`. Objectives gated on a flag
   stay out of the briefing until the flag is set, so later objectives are
   reveals.
6. **A mech is for sale only if every component of its loadout is in the
   purchase file's component list** (stock data; `variantOnSale` in
   `logisticsdata.cpp`). With a short list the purchase screen was empty.
   The list has to be derived from the mechs on sale.
7. **The mission script can be ten lines.** The engine ends the mission on
   the objectives (won) or when every player unit is down (lost). Unit brains
   read triggers themselves (`checkObjectiveStatus` in `update`, then
   `trans`), as stock `mc2_17_a1_liaoson` does; stock brains hard-code map
   coordinates.
8. **Scripts cannot log** (`print` and `mcprint` go to a debug window this
   build does not have). The engine now prints `[OBJECTIVE] <time>s
   successful|failed|message: <text>` (`code/objective.cpp`).
9. **A won `-mission` run crashed** (exit 139): logistics called
   `missionBegin->beginSplash()` on a null pointer, and a splash would then
   have opened mission selection with no campaign loaded. It now ends the
   game, as a lost `-mission` run already did, and prints `[MISSION] ended:
   won|lost|draw`; `smoke.sh` counts a win before the frame budget as a pass.
   Stock smoke runs never got there: their missions do not end in 600 or
   3000 frames.
10. **A test brain can play a mission headless** (`tb_autoplay.abl`), which is
    how the validator can check that an objective chain completes.
11. **The UI driver will not win a campaign's last mission** (the final video),
    so a one-mission campaign is walked to launch only.
12. **The operation screen comes with its marker position** (`OperationFile`,
    reused from stock here); a new campaign needs its own, or the stock
    marker sits wherever the stock mission was.
13. **The ground and water textures are found by the map's name too**
    (`textures/<name>.tga`, `<name>.detail`, `<name>.water`, in
    `Terrain::init` and `TerrainColorMap::init`), so tb_01's terrain drew
    bright pink, on the PC and on a Quest 3, until `install.sh` added
    `[ColorMap] ColorMapName = "mc2_01"`. Nothing reported it: no log line, and
    every smoke, autoplay and UI run passed. Found by playing it on the Quest;
    the PC screenshots had only been of front-end screens. The validator must
    check that the color map's textures exist, and a review of a new mission
    needs an in-game screenshot (`-bench` with `MC2_SHOT_FRAME`).

## Media (the spike)

Voice and stills, no engine changes: does narration plus still images, built
by script, carry a briefing and radio chatter? The voices are Kokoro, one per
character (`media/cast.txt`); the intro's images are stand-ins from stock art
until the prompted stills in `media/shots.txt` are made; any voice line or
still can be replaced by a file.

| Movie | Plays | Hook | Built from |
|---|---|---|---|
| `tb_intro.mpg` (960x540, 16 s) | full screen at New Campaign | group `PreVideo` | `art/intro1-3.png`, else planet, map pan, the lance's mech-lab schematics; Narrator (`bm_george`) |
| `tb_brief.mpg` (512x512, 16 s) | mission selection's video pane | group `Video` | the map with a grid and labelled markers, panning drop point, airfield, north; Command (`bf_emma`) |
| `tb_radioN.mpg` (256x144, 5-6 s) | the in-mission comms window | objective `PlayBIK` action | the pilot's card with the pilot's own stock video clip; radio-filtered voice (Flash `af_bella`, Chopper `am_fenrir`) |

To redo a line: change `media/lines.txt` or `media/cast.txt` and run
`media/voice.py` (setup in its header; `--only radio2` for one line), or drop
a recording in as `media/voice/<id>.wav`. To add art: make the image from its
prompt in `media/shots.txt`, save it as `media/art/<shot>.png`. Then
`install.sh --media`.

Seen working on Linux desktop GL (Xvfb captures and in-game screenshots):
with the first version (Windows voices, 640x360 intro), the intro played
full screen with its captions; with this version (Kokoro, pilot video), the
first radio call plays in the comms window as the airfield objective
completes, and the 960x540 intro was checked only as frames from the file.
The briefing in mission selection was not caught on screen (the UI walk
moves on too fast); the code path is the stock one
(`MissionSelectionScreen::begin`). Sound not heard: the headless runs have
no audio device. The first version was pushed to a Quest 3, not yet watched
there; this version is not on the Quest. Checks for a person:
`planning/HARDWARE-TESTS.md`.

What it found:

14. **Movies are MPEG-1 at `data/movies/<name>.mpg`**, read straight from
    disk by pl_mpeg (`code/mc2movie.cpp`), whatever extension the data names
    (`.bik` in stock files). Stock recipe: `mpeg1video` + `mp2`
    (`mc2srcdata/build_scripts/movie.mk`). The engine scales any size, so new
    movies can be sharper than stock's 320x180 intros and 128x72 comms clips.
15. **Three hooks cover cutscene, briefing and radio**: group `PreVideo`
    (full screen), group `Video` (mission selection), objective `PlayBIK`
    (comms window, one at a time). The last two take their sound from
    `data/sound/<name>.wav` when it exists (22,050 Hz mono, as stock), else
    from the movie. `PlayWAV` plays a sound alone.
16. **ffmpeg 8's `drawtext` draws each line break as a box glyph**, so
    captions are drawn by ImageMagick and laid over; this install's
    ImageMagick policy also refuses `label:@file`.
17. **The win's radio call may be cut short**: the mission ends about 5 s
    after its last objective. The call was 8 s with the Windows voices and
    is about 5 s with Kokoro, so it may now just fit; not checked by ear.
18. **A loose `data/campaign/campaign.fit` is listed twice** in the New
    Campaign dialog (the disk scan and the built-in default both add it).
    Installed under another name (`testbed.fit`, as on the Quest) it is listed
    once, next to the stock campaign.
19. **A first mission with purchasing starts the player with nothing**: the
    stock first mission turns logistics off and hands over the lance placed
    in the mission; with `PlayPurchasing` on, the lance has to be bought.
    The testbed's 50,000 C-Bills bought one Werewolf and made the mission
    too hard (the user, on the Quest, 2026-11-30). A mech's price is its
    `ChassisC-Bills` (row 11 of `objects/<mech>.csv`) plus its components'
    C-Bills: Werewolf 30 t 29,450, Flea 30 t 19,400, Hunchback 50 t 35,750,
    Bushwacker 55 t 54,550. Now 150,000 C-Bills (the intended Werewolf and
    two Bushwackers, 140 t, cost 138,550) and the Hunchback on sale as a
    cheaper medium; the 190 t drop weight takes any three of them. Size
    starting cash from the prices of the lance the mission is balanced for.
