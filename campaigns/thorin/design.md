# "Robin Hood of Thorin": campaign design

Stage 3 of the campaign pipeline. Built on `bible.md`; a draft for review
before any mission is built. Open questions for the user are at the end.

## Premise

December 3062. Thorin's garrison commander has answered bombings with mass
arrests, and a journalist is dead. Leftenant-Colonel Archer Christifori
resigns and takes the planetary militia into revolt for Victor. The player
commands one militia lance (Flash, Chopper, Hacksaw and the player) inside
his understrength battalion: outgunned by the Fifteenth Arcturan Guards,
with the population on its side, fighting by raid and deception.

**Stakes:** the militia must hurt the garrison enough, and look good enough
doing it, that Thorin rises with it; one stand-up fight with the Guards
battalion and it dies. Under that, Christifori's own reason: Luther Fisk,
who murdered his sister and walked free.

## The arc

| Beat | Mission | Date | What it does to the story |
|---|---|---|---|
| Setup | 1. **Payday** | Dec 3062 | The first strike: take the garrison's payroll convoy. The money pays the militia, and the legend begins |
| Turn | 2. **The Ruins** | Jan 3063 | Blucher springs his trap in the university ruins. The hunters become the hunted; the lance has to hold, then break out |
| Climax | 3. **False Colours** | late Jan to 2 Feb 3063 | Sherwood's intelligence, the Muphrid ambush (told, not played) and the return under the enemy's own colours: a strike on Blucher's command post in Ecol City. Fisk is there |

Ending: Blucher surrenders (2 Feb 3063, canon); Fisk's fate is the
player's, through a secondary objective. Closing narration: the militia
becomes Archer's Avengers, and the next stop is Odessa (a hook for a sequel
campaign; the bible's research has it).

## Missions

### 1. Payday (raid)

- **Map:** an Olympus industrial valley near Kendal. Candidates: mc2_04 or
  mc2_22 (temperate, a road along a river).
- **Player:** a light-to-medium lance bought with the starting cash.
- **Objectives:**
  1. Reach the ambush point on the Kendal road (reach).
  2. Destroy the convoy escort (destroy units: two light mechs and armour).
  3. Secondary: the payroll trucks survive (the payroll is the reward; destroy
     them and you lose it). Needs a "units must survive" objective; see gaps.
  4. Reach the extraction point before the quick-reaction lance arrives
     (reach; a wave released by objective 2).
- **Enemy:** Guards convoy escort, 2 Wolfhound and 4 armour (Harasser,
  ArmoredCar), green; quick-reaction lance, Hollander and 2 Hunchback,
  regular, released when the escort dies.
- **Beats:** contact at the road, the convoy scatters, the twist (a
  quick-reaction lance on the radio), a run for the hills.
- **Voice:** Christifori briefs; Chaffee on the radio; Blucher heard once
  on an intercepted channel, ordering the pursuit.

### 2. The Ruins (defend, then withdraw)

- **Map:** the overgrown University of Thorin in the Remmington Forest:
  a dark forest map (mc2_19, mc2_21 or mc2_23) or the ruin grid of mc2_16.
- **Player:** the lance, reinforced from the payroll money.
- **Objectives:**
  1. Hold the ruins until the battalion's trucks get clear (defend: a
     building or area must survive for N minutes). Needs a timed objective;
     see gaps.
  2. Destroy the first assault wave (destroy units).
  3. Break out to the forest edge (reach), with a second, heavier wave
     cutting across.
  4. Secondary: destroy the Guards' mobile HQ that coordinates the trap
     (destroy a vehicle), worth salvage and money.
- **Enemy:** a Guards company in two waves: 2 Bushwacker, Enfield,
  Starslayer (regular), then a Zeus, a Catapult and armour (regular),
  plus Blucher on the radio.
- **Beats:** quiet ruins, the trap closes, holding, the order to run, a
  fighting withdrawal through trees.

### 3. False Colours (base assault)

- **Map:** Ecol City and the Guards' command post: a city or base map
  (mc2_08, mc2_11 or mc2_24).
- **Player:** the strongest lance the player can field; the drop weight
  allows one heavy.
- **Objectives:**
  1. Reach the command post's perimeter unchallenged (reach; the militia is
     painted as the Muphrid battalion, so the defences hold fire until it
     shoots first). Needs a "neutral until provoked" trigger; see gaps.
  2. Destroy the command post (destroy building).
  3. Destroy Blucher's command lance (destroy units): Cyclops (Blucher),
     2 Bushwacker, veteran.
  4. Secondary: stop Luther Fisk (destroy unit: his Zeus, elite) before he
     escapes along the river road.
- **Enemy:** base turrets, a town garrison of UrbanMechs and armour (green),
  the command lance (veteran), Fisk (elite).
- **Beats:** the quiet approach in enemy paint, the first shot, the base
  wakes up, Blucher's last stand, Fisk running.
- **Ending:** Blucher on the radio, surrendering; Christifori's closing
  lines.

## Branching (optional)

The spec asks for at least one branching group. Canon is linear here; one
choice fits without breaking it:

- **Before mission 3:** play **Muphrid Ambush** (hit the reinforcements on
  the neighbouring world; harder, pays salvage) or skip it and go straight to
  False Colours (fewer C-Bills, and a fourth enemy lance in Ecol City). The
  engine carries money and mechs between missions, not world state, so the
  "fewer enemies" consequence has to be two variants of mission 3, chosen by
  which group the player completed. Worth it only if the campaign file can
  express that; otherwise skip the branch for this first campaign.

## Cast and voices

| Character | Voice (Kokoro) | Where heard |
|---|---|---|
| Narrator | bm_george (as the testbed) | Intro, ending |
| Archer Christifori | bm_lewis (new) | Briefings |
| Katya Chaffee | bf_isabella (new) | Intelligence, radio |
| Thomas Sherwood | am_michael (new) | Mission 3 briefing |
| Colonel Felix Blucher | bm_daniel (new) | Intercepted channels; the surrender |
| Luther Fisk | am_onyx (new) | Mission 3, taunting |
| Flash, Chopper, Hacksaw | af_bella, am_fenrir, new for Hacksaw | Lance radio |

Look sheets: Flash, Chopper and Hacksaw exist (testbed). New sheets:
Christifori, Chaffee, Blucher, Fisk, and the Guards' paint scheme (a Zeus
and a Bushwacker in Fifteenth Arcturan Guards colours) next to the militia's.

## Economy

Prices from the game data (bible). The testbed lesson: size the starting
cash from the lance the first mission is balanced for.

| | Mission 1 | Mission 2 | Mission 3 |
|---|---|---|---|
| Expected player lance | three of Wolfhound, Hunchback, Bushwacker, UrbanMech (see below) | add an Enfield or JagerMech | add a Zeus or Catapult (salvage or purchase) |
| Starting / available C-Bills | 160,000 at the start | + mission 1 rewards (about 90,000, plus 60,000 if the payroll survives) | + mission 2 rewards (about 110,000) |
| On sale | UrbanMech, Flea, Werewolf, Wolfhound, Hunchback, Bushwacker | + Enfield, JagerMech, Starslayer | + Zeus, Catapult |
| Drop weight | 160 t | 200 t | 240 t |

Mission 1's lance: Wolfhound 39,350 + Hunchback 35,750 + Bushwacker 54,550
+ UrbanMech 26,600 = 156,250 for 170 t; with a 160 t drop weight the player
picks three of the four, or swaps the UrbanMech for a Flea (150 t). The
starting cash buys about four light-medium mechs, and the drop weight
makes the choice.

## Difficulty budget (tonnage, until BV is recorded)

| | Player (drop weight) | Enemy, total | Enemy skill | Ratio |
|---|---|---|---|---|
| Mission 1 | 160 t | escort 70 t mechs + 4 armour; reaction lance 135 t | green, then regular | about 1.3 : 1 in the player's favour at any one time (the reaction lance arrives after the escort dies) |
| Mission 2 | 200 t | wave 1 210 t; wave 2 145 t + armour | regular | even, wave by wave; the ruins give cover |
| Mission 3 | 240 t | garrison 90 t + armour + turrets; command lance 200 t; Fisk 80 t | green, veteran, elite | below even overall; the false-colours approach lets the player choose the first fight |

First mission easiest, as the spec asks; each one adds a new kind of
objective (raid, defend and withdraw, assault).

## What the build needs (gaps, for stage 5)

1. **Several missions in one `campaign.fit`**, installed under its own name
   (`thorin.fit`), with purchase lists per mission.
2. **New objective kinds:**
   - units that must survive (the payroll trucks)
   - hold for a time (the ruins)
   - a "neutral until provoked" approach (false colours): the stock data
     may have a pattern for it (to check in the stock missions' conditions)
   - destroy one named unit (Fisk)
3. **A reused map's own turrets** removed or set to the right team (from
   tb_02).
4. **The starting cash computed** from the lance a mission is balanced for.

## Decisions

- **The player's lance is the stock pilots recast** (the user, 2026-12-01):
  Flash, Chopper and Hacksaw as Thorin militia, keeping their stock
  portraits and videos, their Kokoro voices and their reference sheets
  (`campaigns/testbed/media/`). The purchase lists offer them and other
  stock pilots; the briefings treat them as militia volunteers, and their
  backstories stay unspoken (none is canon for Thorin).

## Open questions for the user

1. ~~The player's lance~~: decided, see above.
2. Christifori off the battlefield (radio only), as here, or in the finale
   in a stand-in mech?
3. The optional Muphrid branch: build it, or keep this first campaign
   linear?
4. Do you have *The FedCom Civil War* sourcebook as a PDF? The bible is
   from Sarna's summary of it.
