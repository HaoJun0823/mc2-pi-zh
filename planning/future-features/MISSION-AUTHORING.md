# Mission and campaign authoring (with skills)

Status: study, nothing built. Written 2026-11-20 from a read of the stock data
(`mc2srcdata/campaign`, `mc2srcdata/missions`), `code/logisticsmissioninfo.cpp`,
`code/objective.*`, `code/missionbriefingscreen.cpp`, the Omnitech work
(`MOD-COMPAT.md`) and the remaster's editor (`mc2-opengl-remastered/editor`).

## Problem

The port plays stock MC2 and the Omnitech campaigns, but there is no way to
make new content short of the 2001 editor, and no shared knowledge of what
makes an MC2 mission good. The aim is a set of Claude Code skills that take a
BattleTech conflict from canon and turn it into a playable, validated
campaign: research, design, build, check.

BattleTech has a deep body of published setting material, and several
sourcebooks are explicitly about structuring missions and campaigns. Those
supply both the canon (who fought where, with what, when) and the design
patterns (tracks, optional objectives, a warchest economy).

## Scope

In:

- New missions on **existing maps** (24 stock, about 100 Omnitech): new
  `.fit` and `.abl` on an existing `.pak`.
- New campaigns: `campaign.fit`, purchase files, operation screens, text.
- Five skills (below) and a validator script they share.
- Small engine changes only where authoring is blocked (see "Gaps").

Out (for now):

- New terrain. Needs an editor; see "Gaps" item 1 and open questions.
- New unit types, models or textures.
- Recorded voice acting and filmed or rendered movies. Narration and stills
  built by script are in: the media spike (2026-11-29,
  `campaigns/testbed/media/`, findings 14 to 18 in its README) makes an
  intro, a briefing and radio calls from spoken lines and still images with
  ffmpeg, played through the stock hooks (`PreVideo`, `Video`, `PlayBIK`)
  with no engine change. The media skill writes the lines and picks the
  images; a person chooses the voice and image providers.
- Multiplayer missions.

## Affected areas

- **Data**: new files only, in a campaign folder; no stock file changed.
- **Game**: possibly a loose-file override for the campaign name and
  operation screens, and the remaining Omnitech ABL commands (see "Gaps").
- **Tooling**: a validator (`scripts/`, Python, unit tested) and `.claude/skills/`.
- **Renderer, platform, shaders**: untouched.
- **CI**: the validator could run on any campaign folder checked in as a fixture.

## What the engine loads

### A mission

| File | Contents | Authoring |
|---|---|---|
| `<name>.pak` | Terrain, heights, textures, the pathing grid, placed buildings and forests | Editor only. Reused, not made |
| `<name>.fit` | Text (FIT/ini). `[Cameras]`, `[Water]`, `[Terrain]`, `[Warriors]`, `[Parts]`, one `[WarriorN]` (pilot profile, brain) and `[PartN]` (object number, team, commander, position, rotation, `ObjectProfile`, `CSVFile`, `VariantNumber`, squad) per unit, `[Teams]`, `[CommanderNGroup:M]`, `[NavMarkerN]`, `[ForestN]`, `[Artillery]`, `[MissionSettings]`, `[Weather]`, `[TheSky]`, objectives | Generated. Stock `mc2_01.fit` is 2,345 lines of regular blocks |
| `<name>.abl` | Mission brain (ABL): triggers, reinforcements, scripted orders | Written; 36 stock examples |
| `missions/warriors/*.abl` | Unit brains (guard, patrol, attack) | Mostly reused |
| `missions/purchaseNN.fit` | `[Mechs]`, `[Pilots]`, `[Components]` for sale before this mission | Generated |

Note: `[PartN]` positions must be on passable ground of that `.pak`; buildings
come from the `.pak`, and objectives name a building (or a unit) by its exact
position.

### Objectives (declarative, in the mission `.fit`)

Each `[Team0ObjectiveN]` has a title and description, priority (primary or
secondary), `ResourcePoints` reward, a marker, ordering flags
(`PreviousPrimaryObjectiveMustBeComplete`, `AllPrevious...`), hidden and
flag-activated triggers (`HiddenTrigger`, `ActivateOnFlag`,
`ActivateFlagID`), and lists of conditions, actions, failure conditions and
failure actions as sub-blocks.

Conditions (`condition_species_type` in `code/objective.h`): destroy all /
a number / a group / a specific unit / a specific structure; the same with
"capture or destroy" and "dead or fled"; capture unit or structure; guard unit
or structure; move any / all / all surviving units / all surviving mechs to an
area; boolean flag is set; elapsed mission time.

Actions: play a movie, play a WAV, display a text message (literal or string
id), set a boolean flag, make new technology available, remove a structure.

Flags chain objectives: stock `mc2_01` has objective 0 ("reach the airfield")
set flag 0, which reveals the next one. A large share of mission pacing (twists,
staged reveals, timed reinforcement warnings) can therefore be pure data, with
ABL kept for unit orders.

### Text

Every player-facing string can be literal text in the file:
`MissionName`/`MissionNameUseResourceString`, `Blurb`, `Blurb2` (briefing
panes), objective `Title`/`Description` with their `...UseResourceString`
flags, and `DisplayTextMessage` actions. The campaign reads `CampaignName` when
`NameID` is absent (`logisticsmissioninfo.cpp:93-100`). Stock uses string ids
into `mc2res.dll`; new content does not need to. A string may span several
lines of the file and keeps its line breaks (`FitIniFile::readIdString`, fixed
in PR #174, up to 8 KB); objective text has its own handling
(`objective.cpp:271-290`), to confirm on the first test mission.

### A campaign (`campaign/campaign.fit`)

`[Campaign]`: `GroupCount`, starting `CBills`, `NameID` or `CampaignName`,
`FinalVideo`.

`[GroupN]`: `NumberToComplete`, `MissionCount`, `OperationFile` (the
operation map screen, an `art/*.fit` + `.tga` pair), `Video`, `PreVideo`,
`Tune` (music), `ABLScript` (group script, used by the tutorial).

`[GroupNMissionM]`: `FileName`, `Mandatory`, `CompletePrevious`, `Hidden`,
`VideoOverride`, `PurchaseFile` (default `purchase_All`), and switches
`PlayLogistics`, `PlaySalvage`, `PlayPilotPromotion`, `PlayPurchasing`,
`PlaySelection`.

Branching is built in: `NumberToComplete < MissionCount` gives the player a
choice of missions; `Hidden` missions appear once unlocked. Money, surviving
mechs, salvage and pilot experience carry between missions; that carry-over is
the campaign's main source of consequence.

## Gaps

1. **Terrain.** No editor in this tree. The remaster has the original MFC
   editor running on its v0.3 renderer (Windows only, its own changelog in
   `editor/EDITOR_CHANGELOG.md`). Options, cheapest first: reuse maps (this
   study's scope); make `.pak` files with the remaster's editor; port the
   editor or write a terrain generator (a project of its own).
2. **Operation screens.** Each group names an `art/mcl_cm_op*.fit` + `.tga`.
   Reuse stock ones at first; a generated screen needs the layout format
   checked (`/mc2-file-formats`).
3. **Mission text messages from ABL.** Stock ABL has no free-text message
   command. Objective `DisplayTextMessage` actions cover most needs; Omnitech's
   `settextmsg`, already supported here, covers the rest at the cost of the
   campaign not running on stock MC2.
4. **Unit availability.** Every `ObjectProfile`/`CSVFile`/`VariantNumber` and
   warrior `Profile` must exist in the loaded tables (stock, or the combined
   Omnitech table). Canon unit lists must be mapped onto what exists, and the
   gaps reported, not papered over.
5. **Where campaigns live.** Stock reads `campaign/campaign.fit`. A second
   campaign either replaces it (Omnitech's approach: a separate game folder) or
   needs a campaign picker. The planned mercenary mode (`merc.fit` in a
   separate game folder, see the 2026-11-17 `newcampaign-guard` log entry)
   meets the same question. Decide before the first campaign ships.

## Design guidance (what the skills enforce)

Sources, used for facts and structure only; text is paraphrased and cited,
never copied:

- **Chaos Campaign** rules (in *Total Chaos* and the *Turning Points* PDFs):
  campaigns as tracks with objectives, optional objectives and a warchest.
  Maps onto groups, secondary objectives with `ResourcePoints`, CBills and
  purchase files.
- **Turning Points** series: one planet and conflict each, with factions,
  terrain, and suggested tracks. Close to campaign outlines.
- **Campaign Operations**: mercenary contracts, salvage rights, repair and
  morale. Levers for the logistics layer.
- **Historical** and **Field Manual** books: orders of battle.
- **Sarna.net**: quick lookup of planets, units, people and dates, with
  citations back to the books.

Checklist a design must answer:

- **Arc**: premise, stakes, a turn in the middle, an ending that pays off.
- **Objective variety**: raid, defend, escort, recon, base assault, salvage,
  withdrawal. No two "destroy everything" missions in a row.
- **Pacing inside a mission**: contact, escalation (reinforcements on a flag
  or timer), a twist, the finish. Nav markers and terrain point the way.
- **Choice and consequence**: at least one branching group; secondary
  objectives that pay in salvage or money; losses that matter.
- **Economy curve**: starting CBills, purchase lists that bring in better
  technology over time, salvage. Most of a campaign's difficulty lives here.
- **Era coherence**: units, factions, colours and technology right for the
  date (no Clan units in the Inner Sphere before 3050).
- **Difficulty**: enemy tonnage against the player's expected tonnage, drop
  weight, brain mix; easier first missions.
- **Voice**: briefings in character; radio lines at objective flags.

## The pipeline

Campaign generation runs as stages. Each stage writes files the next one
reads (in `campaigns/<name>/`), so a person can review, edit or redo any
stage without redoing the rest, and a later stage's findings can send work
back to an earlier one (playtest to mission design is the usual loop).

| # | Stage | Input | Output | Done by |
|---|---|---|---|---|
| 1 | Sources | The user's BattleTech collection, Sarna | An indexed library the later stages cite | `mc2-lore` |
| 2 | Setting bible | A conflict or era | `bible.md`: dates, factions, places, people, units mapped to available variants, BV | `mc2-lore` |
| 3 | Campaign design | Bible, scope | `design.md`: arc on the beat sheet, mission graph, cast, economy curve, difficulty budget; `campaign.fit` | `mc2-campaign-design` |
| 4 | Mission design | A graph slot | `missions/<m>.md`: map, objectives and flags, forces, triggers, beats, spoken lines, image list | `mc2-mission-design` |
| 5 | Mission build | Mission spec | `<m>.mission.fit`, `<m>.abl`, brains, purchase file, autoplay brain | `mc2-mission-build` |
| 6 | Media | Spoken lines, image list, cast | voices, stills and portraits, then movies and radio WAVs | media step (`build_media.sh`) |
| 7 | Static checks | Built files | Validator report | `validate_campaign.py` |
| 8 | Run checks | Installed campaign | Smoke, in-game screenshots, autoplay win, UI walk | `mc2-mission-validate` |
| 9 | Playtest | The campaign, on PC and Quest | Notes: fun, difficulty, bugs; back to 3 or 4 | a person |
| 10 | Package | A finished campaign | Installed in a game folder or on the Quest; later, a release | `install.sh`, adb, `release.yml` |

### Status

What each stage has been tested on so far, and what is still to do. The
evidence is the testbed (`campaigns/testbed/`: tb_01 and a one-group
campaign, PR #178, #187), the media spike (PR #195), and the validator, map
catalogue and mission builder (PR #198, #199, #200). Tick an item only when
it ran end to end, and say where.

**1. Sources**
- [x] Where the user's collection lives, and in what formats
      (`campaigns/sources.md`: sourcebook PDFs, some scanned; novels as epub)
- [ ] Index it (and Sarna lookups) so later stages cite page and source.
      Done by hand for Thorin: a research agent read Sarna (2026-11-30),
      then the sourcebook's own pages were read (FCW pp. 34-35). Still to
      do: a searchable index of the scanned books (needs OCR)
- [x] Copyright rule applied: facts and structure only, paraphrased, cited
      (`campaigns/thorin/bible.md`)

**2. Setting bible**
- [x] Bible format (`bible.md`) written and tried on one real conflict:
      Thorin, Dec 3062 to Feb 3063 (FedCom Civil War)
- [x] Canon units mapped to the available profiles and variants, gaps listed
      (no Penetrator or Salamander; stand-ins named)
- [ ] Battle Value for each variant, from the Master Unit List or Sarna
- [x] Checked against the sourcebook itself, not only Sarna's summary: it
      changed the story (the militia wins at the ruins through sabotaged
      ammunition; the climax is Calenaton Spaceport on Muphrid, not a chase
      through Ecol City). Lesson: read the primary source before designing

**3. Campaign design**
- [x] `campaign.fit` by hand: one group, literal `CampaignName`, intro and
      briefing hooks (testbed)
- [ ] Arc on the beat sheet, cast with recurring characters and a rival:
      drafted for Thorin (`campaigns/thorin/design.md`), awaiting the
      user's review
- [ ] Mission graph with a branching group (`NumberToComplete < MissionCount`)
- [ ] Economy curve: CBills, purchase lists over time, salvage. First data
      point: the testbed's starting cash sized from the lance it is
      balanced for (testbed finding 19); the builder could compute it
- [ ] Difficulty budget per mission (enemy BV against expected player BV)
- [ ] Operation screen of its own (finding 12: the stock one brings its
      marker position)
- [ ] Installed under its own name, not `campaign.fit` (finding 18)

**4. Mission design**
- [x] One mission designed by hand on a reused stock map (tb_01)
- [x] Spec format: a TOML mission spec (`campaigns/testbed/tb_01.toml`,
      `tb_02.toml`) that `scripts/build_mission.py` builds (#200)
- [ ] A design-level `missions/<m>.md` (beats, spoken lines, shot list)
      that the TOML spec and the media files come from
- [x] Map catalogue: every stock map's size, buildings with exact
      positions and part ids, known-passable start points (`campaigns/maps.md`,
      #199); 42 of 46 maps, no passable regions beyond the starts yet
- [ ] A reused map's own turrets counted, removed or neutralised (tb_02)
- [ ] Objective patterns beyond tb_01's (escort, defend, timed, withdrawal,
      failure conditions)

**5. Mission build**
- [x] Mission file from the map's blocks plus authored blocks, `[ColorMap]`
      pointed at the map's textures (`install.sh`)
- [x] Objectives chained by flags, literal text, a trigger-released wave
      (`tb_01_wave.abl`), a guard brain
- [x] Purchase file that actually offers its mechs (finding 6)
- [x] Generated from a spec rather than written by hand (tb_01, tb_02, #200)
- [x] Autoplay brain generated from the objective list; tb_01 wins under
      it (#200)
- [ ] `campaign.fit` for several missions generated too

**6. Media**
- [x] Narrated intro (`PreVideo`), briefing (`Video`) and radio calls
      (`PlayBIK`) built by script, no engine change; the user found
      narration far more compelling than text (2026-11-30)
- [x] Intro and first radio call seen on screen (Linux desktop GL)
- [x] Voice casting: one Kokoro voice per character (`media/cast.txt`,
      `media/voice.py`: local, CPU, Apache-2.0), any line replaceable by a
      recording; levels even across lines. Judged by ear on the Quest 3 by
      the user: "voices are great now" (2026-11-30)
- [x] Radio calls show the pilot's own stock video clip (static, then the
      pilot talking, looped), not a still portrait
- [x] A shot list with an image prompt per shot (`media/shots.txt`); a
      shot's `art/<shot>.png` replaces its stand-in (checked with a test image)
- [x] Real art: the testbed intro's three stills made from their prompts
      in Gemini (one chat, so the style holds), driven through the browser
      (2026-11-30); the intro uses them
- [x] Consistent characters and mechs: a look per subject (`media/looks.txt`)
      and a reference sheet per subject (`media/art/ref/`: Flash, Chopper,
      Hacksaw, Werewolf, Bushwacker); intro3 remade in a new chat with the
      mech sheets attached holds both designs. Asking the old chat to "use
      the sheets above" mixed them up (2026-11-30)
- [ ] Pilots in a shot from their sheets; art for briefings and portraits
- [ ] Image list and prompts written by mission design (stage 4); the
      testbed's are by hand
- [ ] Briefing pane seen on screen; sound checked by ear on PC and Quest
- [ ] Pacing: the win call fits before the mission ends (finding 17)

**7. Static checks**
- [x] `scripts/validate_campaign.py`, test-first against every stock
      mission: 46 missions, no errors (#198); the builder runs it on
      everything it builds
- [x] Counts, references, exact positions, flags, no comments, map textures,
      movies and sounds
- [ ] Purchase components, unit profiles and variants, text lengths

**8. Run checks**
- [x] Smoke: loads and runs without `STOP` (`smoke.sh`)
- [x] Autoplay: wins headless with every objective logged in order
      (`--autoplay`, `[OBJECTIVE]`, `[MISSION] ended: won`, also under
      `--deterministic`)
- [x] UI walk: New Campaign through purchase to launch
- [x] In-game screenshot (`-bench`, `MC2_SHOT_FRAME`), looked at by the agent
- [ ] All of it from one command per campaign, every mission
- [ ] In CI, on a campaign kept as a fixture

**9. Playtest**
- [x] Played on a Quest 3: the mission works (found the pink terrain)
- [x] Narrated media watched and judged by the user
- [ ] Played by hand on the PC (`HARDWARE-TESTS.md`)
- [ ] A difficulty pass: too easy, too hard, too short; tuned and replayed
- [ ] A multi-mission campaign played start to finish

**10. Package**
- [x] Installed into a WSL game folder (`install.sh`) and pushed to the
      Quest's stock app by adb
- [ ] A campaign in its own folder or package that a player can install
- [ ] Catalyst's fan-content policy checked before anything is published

## Approach: five skills and a validator

| Skill | Input | Output (in `campaigns/<name>/`) |
|---|---|---|
| `mc2-lore` | A conflict or era | `bible.md`: dates, factions, units per side mapped to available profiles and variants (gaps listed), planets and terrain, key people, citations |
| `mc2-campaign-design` | Bible, scope | `design.md`: arc, mission graph, economy curve, purchase plan; `campaign.fit` |
| `mc2-mission-design` | A graph slot, a map | `missions/<name>.md`: objectives as condition/action/flag tables, forces, triggers, beats, text |
| `mc2-mission-build` | Mission spec | `<name>.fit`, `<name>.abl`, `purchaseNN.fit` |
| `mc2-mission-validate` | Built files | Validator report, then a headless run, then a playtest list |

Underneath them: a **map catalogue** (`campaigns/maps.md` or generated):
every stock and Omnitech map with size, biome, buildings (exact positions and
cells, which is how objectives name them), passable regions and stock start
points (every stock part position is known-passable ground). It is how a "jungle base assault" is
matched to a real `.pak`, and how the builder places units on passable ground.

The validator (`scripts/validate_campaign.py`, unit tested):

- `campaign.fit`: every `FileName`, `PurchaseFile`, `OperationFile` exists;
  counts match blocks; at least `NumberToComplete` reachable missions per group.
- Mission `.fit`: block counts match (`NumParts`, `NumObjectives`,
  `NumConditions`...); every profile, CSV, variant and brain exists (brains
  in `data/missions/warriors/`); part positions inside the map; every
  objective condition's `PositionX`/`PositionY` equals a part's start
  position or a building's position exactly (that is how the engine finds
  them; an unmatched building leaves a null for `Status()`); every flag that
  activates an objective is set somewhere; every line is read as the engine
  reads it (blocks and keys only from the first character, keys with the type
  prefix the code reads them with, no string line starting with `[`;
  comments are harmless); a reused map's textures are
  found: `[ColorMap] ColorMapName` (or else the `.pak`'s name) has a
  `textures/<name>.tga`, `.burnin.tga` or `.burnin.jpg`. Without it the
  terrain draws pink and nothing in the log or any run says so.
- Purchase files: every component of every mech on sale is in the
  component list (else the mech is not offered on stock data).
- Text: length limits per field (8 KB for a FIT string, less where the
  reading code's buffer is smaller).
- Then: `scripts/smoke.sh --missions "<name>"` (loads, ABL compiles, runs
  N frames without `STOP`), and an in-game screenshot (`-bench` with
  `MC2_SHOT_FRAME`) that a person or the reviewing agent looks at: front-end
  screenshots alone missed the pink terrain.
- Then an autoplay run: a test brain on the player's units plays the
  objectives, and the run must end `[MISSION] ended: won` with every
  primary objective's `[OBJECTIVE] ... successful` line in order. The
  testbed's `tb_autoplay.abl` is hand-written for one mission; the build
  skill would generate one from the spec's objective list.

Rejected: writing a terrain generator first (largest cost, least certain, and
reused maps are enough to prove the pipeline); a single "make me a campaign"
skill (no review point between research, design and build, and too much
context in one pass).

## Order of work

What is tested and what is left is tracked per stage under "The pipeline"
above; this is the order the stages get built in.

1. **Hand-built test mission.** Done 2026-11-20 (`campaigns/testbed/`, branch
   `mission-testbed`): tb_01 on mc2_01's map, three primaries chained by
   flags, a relief lance released by a trigger, a secondary, literal text, a
   one-group campaign. It loads, an autoplay run wins it, and the campaign
   walks through logistics to launch. Thirteen findings in
   `campaigns/testbed/README.md`; the ones that change the plan are folded
   into the validator above. It also found and fixed a crash at the end of
   every won `-mission` run. Not yet played by a person.
2. **Validator**, test-first against stock missions (all must pass) and broken
   fixtures. Built 2026-11-30 (`scripts/validate_campaign.py`, branch
   `campaign-validator`; 39 tests in `scripts/tests/`): counts, references,
   unit positions, flags, comment lines, map textures (a reused map's pink
   terrain is an error that names the fix), movies and sounds. All 46 stock
   missions and both stock campaigns pass with no errors; `install.sh` runs
   it on what it installs. Not yet: buildings named by objectives (needs the
   map catalogue), unit profiles and variants, purchase components, text
   lengths.
3. **Map catalogue** for stock maps. Built 2026-11-30 (branch `map-catalogue`):
   `scripts/map_catalogue.py` writes `campaigns/maps.md` and `maps.json` from
   each mission file (size, sky, rain, water, color map, part starts with
   team and unit, nav markers, the buildings its objectives name) and an
   engine dump (`MC2_DUMP_OBJECTS=1`, `code/mission.cpp`: every building and
   turret with type, name, team, exact position and map cell, as objectives
   see them). The dump settled the cell convention: an objective's `CellX`
   is the map row, `CellY` the column. Not yet: passable regions beyond the
   known starts, a picture of each map.
4. `mc2-mission-design` + `mc2-mission-build` + `mc2-mission-validate`, proved
   by rebuilding the test mission from a spec. Builder done 2026-11-30
   (`scripts/build_mission.py`, branch `mission-builder`): a TOML spec
   (`campaigns/testbed/tb_01.toml`, `tb_02.toml`) of units at catalogue
   starts, objectives (reach, destroy a building by name near a point,
   destroy a group) with `after` chaining, guard and wave brains from
   templates, a purchase list whose components come from a stock list that
   sells the same mechs, and an autoplay brain. tb_01 built from its spec
   validates, wins under autoplay and looks right in game. tb_02, on mc2_03's
   map, validates and its chain works (depot, released reserve), and a
   fixed-step run wins; free runs do not always, because **a reused map keeps
   its own turrets on their stock teams** (five enemy turrets near tb_02's
   route): mission design must count them, and a spec option to remove or
   neutralise them is the next builder feature. Also found: ABL attack
   orders need a building's real part id (now in the catalogue), a
   known-passable point to walk to first, and "obliterate" for neutral
   buildings. Not yet: `mc2-mission-design` (writing the spec), the
   turret option, more objective kinds (escort, defend, timed).
5. `mc2-lore` + `mc2-campaign-design`, proved by a three-mission campaign from
   one canon conflict.

Media (stage 6) was proved early, out of this order, by the media spike
(2026-11-29, PR #195): it decides how much of a campaign is spoken, which the
design skills need to know.

## Verification

- Validator: unit tests; every stock mission and campaign validates clean.
- Generated missions: `smoke.sh` on desktop GL and GLES (the content is
  renderer-agnostic, but smoke on both is cheap); a played run by a person
  (`planning/HARDWARE-TESTS.md`).
- Design quality: a person plays it. Record what worked in the skills.

## Open questions

- Where a second campaign lives (Gaps item 5): its own game folder, or a
  picker in the campaign dialog?
- Stock-compatible output only, or allow Omnitech ABL commands and units
  (bigger palette, runs only on this port and Omnitech)?
- New terrain later: the remaster's editor on Windows, or a port?
- Which sourcebooks you own as PDFs, for the skills to read locally.
- Distribution: BattleTech names are Topps/Catalyst trademarks; check
  Catalyst's fan-content policy before a campaign is published.
- Images: which generator the user makes the prompted stills in, under what
  licence, and how characters stay consistent across stills. (Voices are
  settled: Kokoro, local and Apache-2.0, or recordings.)
