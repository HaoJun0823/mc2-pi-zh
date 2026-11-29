# Open-world mercenary mode: star map, contracts, shops, eras

Status: study and proposal, nothing built. Written 2026-11-04 from a read of
`pi-port` (`ddd7e5e1`) and the `mc2srcdata` files. No code was changed and no
experiment was run: every limit below comes from reading code, and every size is
a judgement to be tested by the spikes in phase 0.

## The short version

Yes, this is possible, and most of it does not touch the engine's hard parts. The
idea is **a new layer above the missions, not a rewrite of them**:

```
Star map  ->  Planet  ->  Town / contract board  ->  Zone (a mission map)  ->  back
 jump, era     faction      shops, hire, repair       MC2 as it is today
```

Three findings shape everything:

1. **The game is already most of a mercenary RPG.** C-Bills, a mech bay, a mech
   lab, salvage, pilots who level up, captured buildings, repair bays and bought
   support all exist. What is missing is the freedom to choose where to go next,
   and consequences that last.
2. **Going to a new map is cheap; seamless streaming is not.** Destroying one
   mission and starting another in the same process works today. Streaming would
   mean rebuilding pathfinding, object identity and the save format.
3. **A map 4x the stock area looks reachable; 16x does not.** The engine's IDs
   were laid out for 240 vertices a side, and the largest stock maps are 120.

The recommendation: build **zones with loading screens**, the way Pokemon Legends:
Arceus and Monster Hunter World do, which still feel open. Start with a small
slice: a star map, a contract board that reuses stock maps, and damage that
carries between missions. It can be played and judged long before any new map
exists.

## Problem

MC2 is a corridor: 24 missions in 13 groups, in order, on one planet. The only
branching is a choice of missions inside a group, and hidden missions that unhide
(`code/logisticsmissioninfo.cpp:837-861`). Once it is finished there is little
reason to return. Players who like Pokemon, or open-world RPGs, want a world to
wander, a roster to collect and grow, and goals they pick themselves.

The BattleTech setting suits this well: a mapped galaxy, factions with their own
politics, mercenary contracts as the everyday job, and centuries of history.

## Scope

**In:** a new game mode beside the stock campaign; a star map; a contract
generator; lasting damage, reputation and rivals; shops and hiring; bigger maps up
to 240 vertices; selectable eras.

**Out:**

- Changing the stock campaign. It stays playable and its saves keep loading.
- Seamless planet-sized worlds, and real streaming (see "Why not streaming").
- Procedural terrain. Reusing and stitching maps gives more for far less.
- Swapping mechs in the middle of a mission.
- Online play or trading: networking does not exist
  (`planning/future-features/NETWORKING.md`).
- Anything from Pokemon beyond design ideas: no names, creatures or art.

## What Pokemon and modern games offer

The useful question is what makes these games compelling, then what MC2 already
has that could carry it.

### From Pokemon

| Pokemon | MC2 version | Base already in the game |
|---|---|---|
| Choosing a starter | Pick one of three starting lances, each with a pilot and a personality | Purchase files, pilot data |
| Catching | **Salvage is catching.** Disable a mech cleanly to claim it; a wrecked one is worth less | Salvage screen, recovery |
| The Pokedex | Mech and pilot collection log: seen, fought, owned | Mechlopedia screens |
| Levels and moves | Pilot skills, plus a choice of specialty at each rank | Skills and specialty skills |
| Type advantages | Give weapon families clear strengths against mech types, and let scouted enemies show their weakness | Component data; rules and balance are new |
| Gyms and badges | Each planet has a faction champion lance. Beating it earns a **licence** that opens the next stretch of the star map | Mission scripts, new gating |
| Elite Four | The Solaris VII arena ladder: small, fixed fights against named pilots | Small maps, scripted missions |
| The rival | A rival mercenary commander who turns up across the campaign, and whose lance grows with yours | Fixed pilots; needs the rival system below |
| Routes with wild encounters | Travelling across a zone sets off patrols and ambushes, tougher further from town | Dormant units, trigger areas |
| Towns and the Pokemon Center | Town with a repair bay, mech shop, bar for hiring and a contract board | Logistics screens |
| Legendaries | A rumoured lost Star League cache or unique mech, tracked through clues across worlds | Script flags, unique variants |

### From modern games

| Idea | From | What it would be here |
|---|---|---|
| Large separate zones around a base | Pokemon Legends: Arceus, Monster Hunter World | The core structure: town, then zones, then back |
| Contract negotiation, repair bills, lasting damage | BattleTech (2018) | Choose money against salvage rights; a damaged mech costs money and time. PCGamesN's review singled out this management layer |
| **Named enemies who remember you** | Middle-earth: Shadow of Mordor (Nemesis) | **The idea most worth stealing.** An enemy commander who escapes returns promoted, in better mechs, with a taunt about the last fight. It gives generated contracts a story, and needs only a small save table |
| A branching route under pressure | FTL, Slay the Spire | Jump routes with visible risks and rewards; a faction war front moves as you delay |
| Conflict zones | MechWarrior 5: Mercenaries | Regions of the star map with a fixed tier; the survey below found they do not move |
| Faction standing that closes doors | Mount and Blade, Fallout: New Vegas | Working for Steiner raises prices on Davion worlds and later brings hit squads |
| "See it, go there" | Breath of the Wild, Elden Ring | Landmarks visible on a zone map; capturing a sensor tower reveals nearby sites and optional fights |
| Rest points with a price | Elden Ring sites of grace, Darkest Dungeon | A field repair camp saves and repairs, but brings the patrols back |
| Permanent loss with legacy | XCOM, Battle Brothers | Pilots can die; retired veterans train recruits |
| A base that visibly grows | XCOM, Darkest Dungeon | The dropship gains bays: more mechs carried, faster repairs, a bigger bar for better pilots |

Things to avoid: a map covered in identical icons, and generated missions with
nothing to tell them apart. That is why rivals and factions come before scale here.

## What is feasible: the code as it stands

### The existing pieces

| Feature | Exists today | Change by data alone | Needs code |
|---|---|---|---|
| Campaign flow | Groups, mandatory and hidden missions | New campaigns, order, flags | World graph, outcome branching |
| Choosing a campaign | New Campaign dialog lists `campaign*.fit` (`code/logisticsdialog.cpp:566-599`) | Add a file | Sandbox mode flag |
| Unlocks | Purchase files per mission (`code/logisticsdata.cpp:1582-1701`) | Lists | Per-shop stock, scripted unlocks |
| Screens | Mech bay, purchase, lab, pilots: FIT layouts using a singleton | Position, art | New widgets; fixed control indexes |
| Pilots | Skills, specialties, medals | Roster, stats | Hiring, wages, medal rules |
| Economy | Lasting C-Bills, per-mission resource points | Amounts, rewards | Repair bills, wages |
| Damage | **None saved:** survivors return fresh (`code/logisticsmech.cpp:50-64`) | | Per-mech damage in the save |
| Unit spawning | `objectcreate` wakes a pre-placed unit; `addmovertoplayer` transfers one; infantry spawn | Dormant units placed in the FIT | General spawning, if ever needed |
| Objectives | Conditions and actions in the FIT | Everything in the FIT | Script control; named outcomes |
| Carry-over | C-Bills and bonus files; `globalMissionValues` (50 floats, not saved, `code/mission.h:393`) | | Campaign globals in the save |
| Buildings | Capture, repair bay refit, resource points | Flags, values | Click menus, shops |
| Support | Repair truck, scout, minelayer, guard tower, recovery, airstrike, sensor probe | On or off per mission | Costs and names are hard-coded (`code/controlgui.cpp:84-112`) |

Content to work with: 24 campaign missions and 46 mission packets including extras
(most 120 vertices a side), 24 chassis, 52 pilots, 420 building and object rows in
`art/buildings.csv`, and four map sizes. Mods add far more for players who install
them: see "Mods as content".

### Bigger maps

A stock map is at most 120 vertices a side, or 15360 world units. The next step,
**240 vertices (2x side, 4x area)**, is where the design points:
`MAX_MAP_CELL_WIDTH` is 720 cells (`mclib/terrain.h:58`) and the ID ranges fit
that. Rendering only handles a 30-60 vertex window around the camera, so draw
geometry does not grow with the map, and textures unused for 2 seconds already
leave VRAM (`mclib/txmmgr.cpp:1766-1783`).

What has to change first:

1. **Allow the size.** 240 is not on the list in `mclib/terrain.cpp:299-305`.
2. **`MAX_GLOBAL_PATH` is 50.** `GlobalMap::calcPath` now treats a longer route as
   no route, so a bigger map cannot overrun the fixed `globalPath` array
   (`code/warrior.h:454`), but its units would refuse long moves. Raising it
   changes the saved `MechWarrior` data (`code/warrior.h:495,745`).
3. **Collision grid.** It is 24x24 at radius 200, covering 4800 units and clamping
   anything outside to the edge (`code/collsn.cpp:258-280,417-420`).
4. **Bounds checks** on the special building and control tables (`code/objmgr.h`).
5. **Pilot history.** `MAX_MISSIONS` is 50 and it indexes a fixed array by mission
   ID (`code/logisticspilot.h:21`, `code/logisticspilot.cpp:265-268`), so a big
   world cannot give each contract its own ID: an ID past the end is logged and not
   recorded. Medals are hard-coded to stock mission numbers.
6. **A map builder.** This is the real blocker. The move data is precomputed and
   nothing in this repo calls `MOVE_buildData`. `mc2-opengl-remastered/editor` has
   a Windows mission editor that reaches it, but whether it can produce this format
   has not been checked.

Costs: about 38 MB of colormap in RAM at 240 vertices by inference, 2 MB per path
table. The real cost should be objects and movers, not terrain. mc2_14 has 4668
objects, so a dense 4x map may reach 18000, and some updates run for every object.
That is unmeasured, and the Pi is the limit. **Sparse wins:** a wide zone with
towns and empty country is what open worlds look like anyway.

**A cheap source of big maps: stitch stock ones.** A data tool could join four
120-vertex maps into one 240-vertex zone, with a cliff or river along the seams,
then rebuild the move data. It reuses art and needs no editor, but it still needs
the builder from point 6.

### Why not streaming

Hardest first:

1. **Pathfinding** is precomputed for the whole map, and `calcPath` searches all
   of it.
2. **Object identity:** handles are contiguous, part IDs are absolute, and lists
   are sized at load. Scripts and saves depend on those IDs.
3. **Simulation:** every mover always runs. Streaming means deciding what happens
   to units nobody can see, and storing them.
4. **I/O** is synchronous, and mid-mission reads already spike 300-500 ms on the Pi
   (`planning/future-features/PI-RENDER-PERF.md:26-27`).
5. **Saves** use fixed records and single-instance globals.

Terrain and textures, which seem the obvious problem, are the easiest part. So
streaming is close to the rewrite this proposal avoids. Zones give most of the
feel. If 240-vertex zones ever feel small, revisit it then.

### Shops on the map

Clicking a building today gives orders, not menus, and no logistics screen can open
during a mission: entry assumes the mission is over (`code/mechcmd2.cpp:2202`,
`code/missionbegin.cpp:178-215`). So there are three levels, cheapest first:

| Level | How it plays | What it needs |
|---|---|---|
| A. Town screen | A painted town between missions with hot spots: mech shop, bar, repair, contracts, like BattleTech's dropship screens | A new logistics screen; existing screens reused |
| B. Town zone with a mech walking in | Your lance walks around a real town. Entering a building ends the zone and opens the shop | Named mission outcomes; slow if each visit reloads the map |
| C. Overlay | Mission pauses and the shop opens over it | The options screen pauses the mission in a similar way (`code/mechcmd2.cpp:2159-2233`), but this reading did not prove the 3D previews and resolution switch can coexist |

Recommendation: start with A. Then add a small **in-mission** pause dialog for what
needs no mech swap: hire a pilot, buy a repair, take a rumour. Keep the full mech
lab in town. Capturing a building already exists as a verb, so "capture this repair
bay, then use it" is close to free.

### Contracts from existing maps

Units, pilots and objectives live in plain mission FIT sections (`[PartN]`,
`[WarriorN]`, `[Team0ObjectiveN]`), separate from the terrain in the `.pak`. So a
generator can write a new FIT for a stock map, with a template (assault, defend,
extract, assassinate), enemies chosen by faction, era and difficulty, and a generic
mission script. That is BattleTech (2018)'s approach: one reviewer noted that
generating missions across a wide set of maps reduced the sense of repetition.

Stock missions are hand-tuned and contain story. The generator needs each map's
safe spawn points and landing zones, recorded once per map in a small sidecar file.
It also has to fit two rules: generated files go only in the user's config or save
directory, and mission loading has to be able to read them from there (not yet
checked).

### Mods as content

Fan mods could make this mode much bigger, and this port already runs the main one.
MechCommander Omnitech 6.28 defines 144 mechs, 82 vehicles, 166 buildings and 19
turrets, against 24 stock chassis (`planning/future-features/MOD-COMPAT.md`). Its
Clan Wars campaign (28 missions) and nine campaign packs (5 to 24 missions each)
pass a headless smoke run here, which shows they load and run, not that they play
well. MC2X is another source of content, but it has not been made to load on this
port and we found no published source for it.

What that gives this mode:

- **A real collection.** A collection log is thin at 24 mechs and much more
  rewarding at well over 100. Shops can then differ by world and rarity.
- **Eras become possible.** The chassis shortage in early eras may mostly go away
  once mods are installed, subject to the same lore pass.
- **Ready-made worlds.** Each installed campaign could be a star system with its
  own maps and story, and its maps could host generated contracts too.
- **More variety in enemies:** vehicles, turrets and buildings for faction contract
  tables.

What it asks of the design:

- **Never required, never bundled.** Omnitech's licence grants no redistribution
  (`planning/future-features/EASY-INSTALL.md`), so stock alone must be a complete
  game. Players install mods themselves, unless the mod's team gives permission.
- **Detect, do not assume.** Star map, shops and contract tables list only what is
  installed. A save that refers to a missing mech needs a defined behaviour; it must
  not `STOP`.
- **Our own tables, about their content.** Era dates and rarity for a mod's mechs
  live in our own data files, keyed by mech name, so nothing of the mod is copied.
  A new mod gets a new table, and a mech with no table entry appears in no era until
  someone adds it.
- **Mods that clash.** The two Carver V packs replace the stock-named missions, so
  each needs its own folder. They cannot be two worlds in one install without
  isolated mod folders, and there is no `-mod` option yet.
- **Balance.** Modded mechs were tuned for their own campaigns, so prices and contract
  difficulty need to come from each mech's stats and not by hand.

### Saves

The save is a FIT file, and adding optional keys looks safe, since missing keys are
already handled (`code/logisticspilot.cpp:213-215`). **Never bump the version:**
the check is an exact match on 10004 (`code/logisticsdata.cpp:41,1156`) and
bumping it would orphan every save. World state belongs in new keys only used by
the new mode. In-mission `.ims` saves are positional and strict, so anything added
there needs care.

## Eras

The setting's history gives each era a different feel. The MC2 story, on Carver V
in the Chaos March as the Federated Commonwealth splits, belongs to the FedCom
Civil War, so that is home. Era dates below follow the Sarna and Catalyst lists.

| Era | Years | Feel | Content today |
|---|---|---|---|
| Star League | before 2781 | Golden-age tech, the Amaris coup | Needs new art and factions; last |
| Late Succession Wars | around 3025 | Scarce parts, salvage is life, every mech is an heirloom | Good on mechanics; few suitable chassis |
| Clan Invasion | 3050-3061 | Terrifying new enemies, an underdog story | **Strong fit:** Clan and Inner Sphere chassis both in stock |
| FedCom Civil War | 3062-3067 | Friends turned enemies, the stock campaign's setting | **Home:** all content fits |
| Jihad | 3068-3080 | Grim, everything falling apart | Mostly a story and map change |
| Dark Age | 3081 onward | New order, unfamiliar powers | Needs new units; last |

An era is mostly **data**: a star map snapshot (who owns what), allowed factions,
tech and mech lists with dates, prices by scarcity, a contract table and story
hooks. It is a filter over shared systems, so eras are cheap once the sandbox
exists.

Gaps:

- **The data has no tech dates or tech base.** `objects/compbas.csv` and the
  logistics code have no Clan or date field, so a table is needed, with a lore pass.
- **The 24 chassis are thin for early eras.** From memory, seven or so (Atlas,
  Hunchback, Catapult, JagerMech, Highlander, Zeus, Wolfhound) suit 3025, and the
  Mad Cat, Shadow Cat, Uller, Vulture and Blood Asp are Clan. That needs checking.
  Installed mods may fill much of this (see "Mods as content"), but stock alone has
  to work, so older-looking variants of existing models can stretch the stock list.
  `data_tools` can import new models, but modelling them is new art.

Two ways to play eras, and they combine:

- **Separate starts:** New Game asks which era. Simple, and the place to begin.
- **Dynasty (later):** the company lives through history. At the end of an era the
  game jumps ahead: veterans retire and train heirs, an old mech is handed down, and
  a rival's successor holds the grudge. It fits the setting's long history, and few
  games do it.

Writing has to be our own: stories and characters written for this mode, with no
text from novels, sourcebooks or wikis.

## Home base: the jumpship, and the dropship that lands

Decided 2026-11-29 (see "Decisions"). The company lives on a jumpship between
missions, and a dropship carries the lance down to each world and back. Catalyst
Game Labs' latest BattleTech game uses the jumpship as its home base; the
metaphor is all that is copied. Our ship, names, writing and art are our own.

**The jumpship is the hub.** The star map, the contract board and the logistics
screens (mech bay, lab, pilots, purchasing) become decks of one ship, not separate
menus: level A in "Shops on the map", a painted screen with hot spots. It needs no
engine work, and jumping between worlds (already in the slice) is the jumpship's
one verb.

**Base building is upgrading the ship.** Modules bought with C-Bills, each mostly a
number in the pure rules of `code/merccontract.cpp`, so unit-testable:

| Module | Effect |
|---|---|
| Repair bay | Cheaper repair bills; later, faster repairs once damage carries over |
| Hangar | More mechs kept in reserve |
| Barracks | More pilots, better ones in the hiring pool |
| Med bay | Injured pilots recover sooner |
| Drive refit | Cheaper jumps |
| Dropship cradle | A bigger dropship (below) |

Each module has an upkeep per jump, so the economy has a reason to keep taking
contracts. Building inside a mission stays out: buildings and their pathing are
baked into each map's `.pak`, and nothing places one at runtime. Deployable
defences are the in-mission version, through support units that already exist
(the guard tower is an immobile unit, not a building).

**The dropship is the link to each mission.**

- **Capacity is the lance limit.** Missions already have a drop weight
  (`dropWeight`); the dropship sets it, along with the number of mech slots.
  Upgrading the dropship is how the company fields heavier lances.
- **Deploy** is the mission start, at the player's start point.
- **Pickup** is a new way to end a mission: reach the landing zone and hold it.
  That gives contracts a second shape (raid, then extract), and lets a retreat
  count as a partial result instead of a loss. It needs a named outcome for
  "extracted", which phase 4 needs anyway.

In VR the jumpship's bridge is the natural place for the holotable star map
(`planning/future-features/VR-TABLETOP.md`).

## Option: exploring a world, RPG style

Raised 2026-11-29, not decided. Instead of (or as well as) a contract board, the
dropship lands on a world and the lance explores it: sites to find, people to
meet, optional fights, and a reason to come back.

What works on stock 120-vertex maps today, with no engine risk:

- **An exploration contract.** One zone holds several optional sites (a cache, a
  downed dropship, a pirate camp, a sensor tower), each a trigger area or a
  building objective in the generated FIT. Capturing a sensor tower reveals the
  others on the map, the "see it, go there" idea from "From modern games".
- **Patrols and ambushes** from dormant units woken by trigger areas, tougher
  further from the landing zone.
- **Returning to the dropship** ends the visit with what was found: pickup
  above. A world remembers its found sites in the save.
- **People and choices between visits**, as text on the board (a contact offers a
  job, a rumour points at a site), the way contract text already carries the
  rival's news. No dialogue screen is needed for that.

What it would need beyond that:

- **A world bigger than one map** means phase 6 (240-vertex zones, a map
  builder), the high-risk part of this study.
- **Talking to people in a mission** needs the in-mission pause dialog from
  "Shops on the map", and a real dialogue system is new UI on top of that.
- **Content.** Exploration lives on hand-placed sites and writing far more than
  contracts do; it leans on the authoring work in
  `planning/future-features/MISSION-AUTHORING.md`.

It sits well with the jumpship: the jumpship is the hub, a world is a place the
dropship visits, and a visit is either a contract or an exploration. Sensible
order: exploration contracts on stock maps after phase 2, and a whole explorable
world only if phase 6 happens.

## Survey: what the best games in each category do

Done 2026-11-29, to copy proven loops instead of inventing them. Research was
by web search and page reads. Several big review sites and the game wikis refused
automated reads, so points marked *(summary)* rest on search-result summaries of
the page, not the page itself, and mechanics numbers from wikis need checking in
the game before anyone balances against them. No developer postmortem was found
for most of these games; the exceptions are linked.

"Needs here" says what our code would need, using the split in "The existing
pieces".

### Mercenary company management

| Game | What to copy | Needs here |
|---|---|---|
| HBS BattleTech (2018) | A choice before each contract between pay and salvage, with salvage as priority picks plus a random share. Contracts are built from hand-made maps, a few generic templates and written flavour, which is our generator's design already ([Game Developer Q&A](https://www.gamedeveloper.com/design/q-a-building-and-balancing-i-battletech-i-s-procedural-missions)). Attrition, not enemy scaling, keeps lucky loot from breaking balance (same). Retreat pays a part fee (same) | A slider on the board; salvage screen exists, its share is new. Retreat pay needs the pickup outcome |
| Battle Brothers | Contracts that branch and remember: fewer carts saved means less pay and fewer offers, a betrayed employer sets an ambush later ([dev blog 61](https://battlebrothersgame.com/?p=7430)). Haggling over an advance against payment on completion, where pushing too hard ends the talk ([dev blog 95](https://www.moddb.com/news/dev-blog-95-contract-changes)). Ambitions as medium-term goals ([RPGWatch](https://rpgwatch.com/articles/battle-brothers-review-411.html)) | Contract outcomes kept in the save (like the rival's); an advance is a rule in `merccontract.cpp` |
| Jagged Alliance 2 | Hire contracts that come up for renewal; an unhappy pilot asks for more or leaves ([Turn Based Lovers](https://turnbasedlovers.com/review/jagged-alliance-2-cult-classic-review/)). Personalities with rules: a pilot refuses to sign while you employ one they hate | Pilot wages and a renewal rule; hiring is phase 3 |
| MechWarrior 5 | Conflict zones are **fixed** regions along faction borders, each with a reputation level that sets difficulty, pay and tonnage. Repairs at the front cost more and take longer (from +20% cost at the easiest zone to +300% at the hardest), and front markets are thin, so the loop is front for money, hub for repairs ([Sarna](https://cfw.sarna.net/wiki/Conflict_Zones)). Faction standing moves prices by up to 25% *(summary)* | A tier and a repair markup per world in `merc.fit`; prices by standing in the shop |

Warnings from the same games: reputation that buys nothing concrete is ignored
(the BattleTech developers said so of their own *(summary)*), and MW5's career
mode was faulted for repetitive generated missions *(summary)*. So standing must
change prices or which contracts appear, and contracts need the branching above.

### The mobile home base

| Game | What to copy | Needs here |
|---|---|---|
| HBS BattleTech, the Argo | Every module gives a bonus **and** raises the monthly bill, shown in one monthly report with a spending level the player sets (Spartan to Extravagant) that trades cost against morale ([Gaming Trend](https://gamingtrend.com/reviews/mechs-mayhem-and-death-from-above-battletech-review/)). The ship is captured as a derelict in a story mission and restored for the rest of the game ([Sarna](https://www.sarna.net/wiki/BattleTech_(Video_Game)/Capture_the_Argo)). Its rooms are its menus. Mechs in storage cost no upkeep | Upkeep per jump (our unit of time) in the merc rules; a hub screen; a "capture the jumpship" contract could open the mode |
| XCOM 2, the Avenger | Wreckage to clear before a module can go in, which paces the building ([Worthplaying](https://worthplaying.com/article/2016/2/5/reviews/98362-pc-review-xcom-2/)). A few named staff assigned to jobs | Sealed decks as a state per deck; staff could be techs from the existing pilot pool, or left out |
| FTL | Each jump costs fuel and lets a threat advance, so routes are planned ([Game Rant](https://gamerant.com/ftl-faster-than-light-reviews/)). FTL's designers cut anything that did not serve the feeling of being a captain ([postmortem](https://www.gamedeveloper.com/design/designing-without-a-pitch---an-em-ftl-em-postmortem)) | Jump cost exists; the threat should be soft here (creditors, a faction's heat), not run-ending |
| Darkest Dungeon, the hamlet | Recovery takes a unit out of the next mission, so a bench is needed and the med bay matters ([Tampere Playlab](https://blogs.tuni.fi/playlab/game-reviews/darkest-dungeon-stress-disease-and-desperation/)). Each building upgrades with its own kind of loot ([wiki](https://darkestdungeon.wiki.gg/wiki/Hamlet)) | Injured pilots sitting out a contract: a rule, pilot screens exist. Module parts as salvage is possible later |

The Argo's documented weakness: the tree is short and finished early, top morale
modules do nothing once morale is capped, and extra mech bays felt pointless when
only four mechs deploy (Steam threads, player opinion). So every module needs a
reason all game, the hangar must matter because the dropship and the bench
matter, and the bigger dropship is the late sink.

### Exploring a world

| Game | What to copy | Needs here |
|---|---|---|
| Mount & Blade II: Bannerlord | Sites and parties appear within sight range, and a skill (Scouting) widens it and finds hidden camps ([fextralife](https://mountandblade2bannerlord.wiki.fextralife.com/Eye+For+Ambush)). Criticised: a big, plain map where travel is busywork ([TheSixthAxis](https://www.thesixthaxis.com/2022/11/22/mount-blade-2-bannerlord-review/)) | Sensor towers and a scout mech as the skill; fog of war exists |
| Wasteland 3 | Every encounter is named first, with choices: evade (a skill check), ambush first, fight, talk ([Gamepressure](https://www.gamepressure.com/wasteland-3/events-what-is-a-random-event/z8d95f)). Game Informer still found random encounters mostly annoying ([review](https://gameinformer.com/review/wasteland-3/wasteland-3-review-a-cold-day-in-hell)). Areas opened by upgrading the vehicle | A choice on the board before a patrol fight; some worlds closed until the dropship is upgraded |
| Kenshi | A few named, permanent world states (a pirate base destroyed, raids fall), told by rumour ([wiki](https://kenshi.wiki/w/World_States)). Criticised for little worth finding | A short list of world flags in the save, each tied to a site |
| Breath of the Wild | Important places are tall and seen from afar, and towers were placed where testers got bored ([Nintendo Life on the CEDEC 2017 talk](https://www.nintendolife.com/news/2017/10/zelda_breath_of_the_wilds_ingenious_design_is_all_about_triangles_apparently)) | Each site marked by something tall (a mast, smoke, a wreck), with small sites between |

### Rivals and story from systems

**Shadow of Mordor's Nemesis system.** Each enemy keeps a small record (rank, power,
strengths, weaknesses, scars), a lucky killer is promoted, and survivors taunt
the player about the last fight ([Digital Trends](https://www.digitaltrends.com/gaming/middle-earth-shadow-mordor-review/)).
The developers note that it works only while the player can lose: it fails when
the player steamrolls ([Game Developer](https://www.gamedeveloper.com/design/upgrading-the-nemesis-system-for-i-middle-earth-shadow-of-war-i-)),
and it was simplified once by cutting faction morale ratings
([Game Informer](https://www.gameinformer.com/b/news/archive/2015/01/20/shadow-of-mordor-s-nemesis-system-was-once-a-bit-more-complicated.aspx)).
What to copy: a log entry per fight, quoted in the next briefing, and a rival who
improves on a win. The slice's rival already does a version of this.

**Patent: a design note, not legal advice.** Warner Bros. holds US 10,926,179
on the Nemesis system, granted 23 February 2021
([Patent Arcade](https://www.patentarcade.com/2021/02/warner-brothers-granted-patent-for-nemesis-system-from-middle-earth-video-games.html)),
with expiry reported as 2035 or August 2036
([TechRadar](https://www.techradar.com/gaming/shadow-of-mordors-nemesis-system-will-remain-warner-bros-property-until-2036)).
As summarised there, the main claim concerns an interaction with one hostile
character changing the parameters of a second, with the player told what changed.
The slice's single rival, changed by fights with the player, looks further from
that than a roster where one enemy's fate promotes another. Before rivals grow
into a hierarchy, someone should read the actual claims. Nobody here has.

### Campaigns that span eras

| Game | What to copy | Needs here |
|---|---|---|
| Crusader Kings III | Two kinds of progress: what dies with a person (traits, skills) and what the dynasty keeps (legacy perks bought with renown) ([ACOUP](https://acoup.blog/2022/09/16/collections-teaching-paradox-crusader-kings-iii-part-i-making-it-personal/)) | Pilots mortal across an era jump; a company legacy kept in the save |
| Total War: Warhammer III | Late-game crises (invasions) to stop a won campaign turning into a slog, with timing the player can set *(summary, PC Gamer)*. GameSpot faulted campaigns won hours before they end *(summary)* | Era crises fit the timeline: the Clan invasion, a civil war. Contract tables per era |
| Massive Chalice | Veterans retire to found houses whose heirs inherit traits; a famous hero's weapon becomes a family relic. Reviewers named the bloodline its best feature ([Wikipedia](https://en.wikipedia.org/wiki/Massive_Chalice)); some found the middle a slog | A retired pilot trains a recruit; a named heirloom mech |
| Fire Emblem: Genealogy of the Holy War | An explicit inheritance rule with a fallback: a missing heir is replaced by a weaker substitute, never a lost campaign ([Fire Emblem Wiki](https://www.fireemblemwiki.org/wiki/Inheritance)) | The dynasty's handover needs a default heir |

### RTS campaigns with a strategic layer (closest to MC2)

| Game | What to copy | Needs here |
|---|---|---|
| Dawn of War II: Chaos Rising | Four named squads instead of an army, levelling and looting gear; a corruption meter per squad, fed by choices, picks the traitor ([VideoGamer](https://www.videogamer.com/reviews/warhammer-40000-dawn-of-war-ii-chaos-rising-review)). The base game was faulted for reused maps and repeated missions ([Wikipedia](https://en.wikipedia.org/wiki/Warhammer_40,000:_Dawn_of_War_II)) | A drift value per pilot (loyalty, greed) in the save, with a payoff such as desertion |
| Company of Heroes 2: Ardennes Assault | Company strength carries between battles; reinforcing costs veterancy; beaten enemies fall back and reinforce neighbours, so the order of attacks matters ([TheSixthAxis](https://www.thesixthaxis.com/2014/11/17/company-of-heroes-2-ardennes-assault-review/)). Criticised: permanent loss with no manual save felt unfair | Carried damage is phase 2; the gentle failure rule already answers the criticism |
| MechCommander (1998) | A bonus for dropping under the weight limit, and salvage at the heart of the economy ([Wikipedia](https://en.wikipedia.org/wiki/MechCommander)) | Drop weight exists; the bonus is one rule |

### What this changes in the plan

The surveyed games agree on a few things, and they reorder phases 2 and 3:

1. **Everything costs upkeep, and time is jumps.** Modules, mechs in service and
   pilots raise a bill paid per jump (the Argo, Battle Brothers). This is the
   spine of the jumpship and the reason to keep taking contracts.
2. **The contract choice is pay against salvage**, made on the board before the
   drop (BattleTech). MC2's salvage makes it cheap.
3. **Losses carry over, with a way back** (Ardennes Assault, Fire Emblem):
   damage and injured pilots sit out the next drop, the bench and the med bay
   matter, and the guild's stake stays the floor.
4. **Worlds have a tier and a repair markup** (MW5): money at the front, repairs
   at the hub, and standing that changes prices.
5. **Contracts remember** (Battle Brothers, Kenshi): outcomes change later offers
   and set world flags; the rival quotes the last fight (Nemesis).
6. **Cheap rules first:** the under-weight bonus (MechCommander) and the advance
   (Battle Brothers) are a few lines each in `merccontract.cpp`, unit-testable.

Left for later: exploration encounters with a choice (Wasteland 3), legacy and
heirs for the dynasty (CK3, Massive Chalice), late-game era crises (Total War),
and pilot drift (Chaos Rising).

## Approach: phases

Each phase can ship and be judged alone. Sizes: S is a few PRs, M is a feature of
weeks, L is a large one. They are rough and depend on the spikes.

| # | Phase | Delivers | Engine risk | Size |
|---|---|---|---|---|
| 0 | Spikes | Numbers and yes/no answers below | None | S |
| 1 | **Star map and contracts** | First playable: jump between worlds, take generated jobs on stock maps | Low | M |
| 2 | **Consequences** | Lasting damage, repair bills, wages, faction standing, the Nemesis-style rival | Low | M |
| 3 | Jumpship and shops | Jumpship hub screen and modules, dropship capacity, pickup, shop stock per world, hiring, arena ladder | Low | M |
| 4 | Authored story | Hand-written arcs on world graphs; branching on named outcomes | Medium | M |
| 5 | Eras | Era data, tech table, start selection | Low | M, plus writing |
| 6 | Big zones | 240 vertex support, map builder, stitched maps, zone travel | **High** | L |
| 7 | In-world extras | Walk-in buildings, pause dialog, patrols, moving fronts, dynasty | Medium | M each |

### Phase 0: spikes

1. **Load time.** It is unmeasured (`planning/QUALITY-ROADMAP.md:217`). Time mission
   to mission on desktop and on the Pi. This decides how often the player can bear a
   zone change, and so much of the design.
2. **Map builder.** Can `MOVE_buildData` run as a command-line tool in `data_tools/`,
   and does the remaster's editor save a format this tree loads?
4. **One stitched 240 map**, loaded and played with stock AI. Measure RAM and frame
   time on llvmpipe, then the Pi.
5. **Generated FIT.** Hand-write one stock map's alternate FIT, load it from the
   config directory, and see what breaks.

### Phase 1: the first playable slice

The smallest thing that answers "is this fun?":

- Star map screen with about three worlds, each using stock maps of its look, and
  each with a faction.
- Contract board with three generated contracts and two templates.
- Reuses the mech bay, lab, salvage and pilot screens, unchanged.
- Entry through the existing New Campaign dialog, using a `campaign*.fit` with a
  sandbox flag, so no new main menu art or button is needed.
- New code in new GL-free files (`world graph`, `contract generator`, `standing`),
  which are all unit-testable by the rules in `.claude/rules/testing-conventions.md`.

Data files, illustrative only:

```
[Planet3]
st Name = "Carver V"
f MapX = 412.0
f MapY = 88.0
st Faction = "Liao"
st Era = "3062"
st Maps = "mc2_03,mc2_11,mc2_17"
st ShopFile = "shop_carver"
l JumpCost = 15000
l RequiredLicence = 1
```

In VR, the star map could be a holotable, which fits the tabletop direction in
`planning/future-features/VR-TABLETOP.md`.

## Affected areas

- **Game (`code/`):** nearly all of it: new screens, world state, contracts, save
  keys. Narrow fixes to pilots and mission outcomes.
- **Engine (`mclib/`):** nothing until phase 6, except the path bound fix. Then map
  size, collision, object tables.
- **Renderer (GL and GLES):** no changes expected before phase 6. New screens go
  through existing UI code. Bigger maps need checking on both, and new star map art
  has to obey the shader and texture rules.
- **Platform (`GameOS/`):** none expected. Generated files use the existing config
  directory.
- **Data and tools:** new FIT and CSV files; the map builder and stitcher in
  `data_tools/`.
- **Build and CI:** new `.cpp` files on the strict warnings list; a smoke mission
  that plays a generated contract.

## Verification

- Unit tests (doctest) for the world graph, generator, economy, standing and save
  keys: same seed gives the same contracts, and old saves still load.
- Existing five-mission smoke stays green: the stock campaign must not change.
- New smoke: start sandbox, take a generated contract, finish, confirm the save.
  This depends on the UI smoke work in `planning/future-features/UI-SMOKE.md`.
- For big maps: ASan + UBSan on a long route across a 240 map, which also shows
  whether units refuse moves past `MAX_GLOBAL_PATH`; `scripts/bench.sh` on the Pi
  before anything ships, on request.
- "Is it fun" cannot be automated. Play the phase 1 slice before committing to
  later phases.

## Risks

- **Content, not code, is the real limit.** Writing, map tuning and balance are what
  make this good. A generator with no story is a chore; hence rivals early, and
  authored arcs in phase 4.
- **Balance.** The stock economy assumes a fixed path through 24 missions. Open play
  will break it, and that needs repeated tuning.
- **Pi.** Long loads and dense maps hurt most here. The mode has to stay playable on
  the project's first platform, which favours short zones and sparse maps.
- **Scope creep.** This could absorb the project. The phase 1 gate exists to stop it.
- **Rights.** BattleTech's names and universe belong to their holders, and the game
  data is under the Microsoft EULA's non-commercial terms. This stays a free fan
  project with a clear disclaimer, Omnitech stays out of the packages, and the
  Pokemon link is only inspiration. No formal fan-work policy turned up in a quick
  search, so this is a working assumption and not legal advice.

## What the first slice built and found

Built (2026-11-04): worlds in `merc/data/campaign/merc.fit`, pure rules in
`code/merccontract.cpp`, game glue in `code/mercmode.cpp` and small hooks in the
logistics code. It departs from the plan above in a few ways:

- **The star map is the mission selection screen**, with an operation file per world:
  worlds and contracts are its buttons, and Next on a world makes the jump. No new
  screen was needed.
- **Generated missions go in the save directory**, named `merc_c<slot>_<map>`, which
  also names the stock mission whose terrain they load.
- **`mc2_gencon.abl` already existed:** a generic script Microsoft shipped for this
  sort of mission. With the `dredattack01` brain, contracts need no new scripts.
- **No spawn sidecar is needed:** enemies start at the mission's own enemy start point
  farthest from the player, and `Mission::init` moves any the player could not walk to.
- **Damage is a repair bill, not carried damage**, to test the loop first. In phase 2.

Measured: a mission start took 2 to 8 s in total including game startup, on llvmpipe
in WSL, with other work running. That is noisy, and the Pi is still to be measured.

To try it, from a game directory with `merc/data` copied over its `data/`: New
Campaign, then "Mercenary Company (test)". Only 3 worlds and 1 job type (destroy the
lance) so far. To be judged by playing: pay and prices, lance sizes, and whether
contracts on the same maps get repetitive.

## Decisions

- **Tone: Pokemon-like first** (2026-11-04). Pilots get injured rather than die, and
  a lost mech can be bought back. Harsh rules can become a difficulty option later.
- **Progress: gated by licences** (2026-11-04). Three worlds in the first slice, with
  a champion fight unlocking the next.
- **Home base: a jumpship, with a dropship to deploy and pick up** (2026-11-29).
  Base building is upgrading the ship's modules between missions, not building
  inside missions. See "Home base: the jumpship, and the dropship that lands".

## Open questions

1. **How much story writing is wanted, and by whom?** It sets the size of phase 4.
   For now: minimal text drafted by the agent, for Nicholas to edit.
2. **Is Pi playability a hard requirement for big zones?** If only desktop has to
   run them, phase 6 gets a lot easier.
3. **Which era second?** I would pick the Clan Invasion, since the chassis exist.
4. **Fate of the stock campaign in this mode?** Carver V could appear as a world that
   starts the stock story, which is a nice touch but ties story state to the sandbox.
   For now: separate.

## Sources

- Era dates: [Sarna: BattleTech eras](https://www.sarna.net/wiki/Eras),
  [BattleTech Eras (Catalyst)](https://bg.battletech.com/?p=1354)
- MC2 setting: [Sarna: MechCommander 2](https://www.sarna.net/wiki/MechCommander_2)
- BattleTech (2018) reception: [PCGamesN](https://www.pcgamesn.com/battletech/battletech-pc-review),
  [GeekWire](https://www.geekwire.com/2018/review-harebraineds-battletech-old-school-license-suggests/)
- MechWarrior 5 design: [PC Gamer hands-on](https://pcgamer.com/mechwarrior-5-mercenaries-hands-on-the-series-goes-back-to-its-roots),
  [Sarna: Conflict Zones](https://www.sarna.net/wiki/Conflict_Zone)
- Rights: [Sarna copyright policy](https://cfw.sarna.net/wiki/Policy:Copyrights),
  [Catalyst statement on online communities](https://bg.battletech.com/news/statement-regarding-online-battletech-communities)
- Other games named above are from general knowledge, not checked for this study.
