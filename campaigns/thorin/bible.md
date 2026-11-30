# Thorin, 3062 to 3063: setting bible

Stage 2 of the campaign pipeline (`planning/future-features/MISSION-AUTHORING.md`).
Facts are paraphrased from Sarna (links at the end), which in turn
summarises the sourcebook *The FedCom Civil War*; nothing here is copied
text. Where Sarna is thin or disagrees with itself, this file says so, and
anything invented for the game is marked **(invented)**.

## The war in one paragraph

The FedCom Civil War (3062 to 3067) split the Federated Commonwealth:
Katherine Steiner-Davion's Lyran Alliance against her brother Victor's
supporters in the Federated Suns and among Lyran worlds that would not
follow her. On many Lyran worlds it was fought as garrisons against their
own militias. Thorin is one of those.

## Place: Thorin

- **The planet:** Terran-like, about 74% water, heavy woodland, strong winds
  in the lower atmosphere, hot at the equator (about 40 C).
- **Olympus**, the northern continent: heavy industry and the cities.
  - **Ecol City**, the capital.
  - **Kendal** and **Opal City**, industrial towns.
  - **Lake Gauley**, a reservoir.
  - **Remmington Forest**, which holds the overgrown ruins of the
    **University of Thorin**.
- **Freda**, the southern continent: farmland.
- **Muphrid**, the neighbouring system, garrisoned by the rest of the same
  Lyran regiment.

**Stock maps that fit** (from the map textures in `campaigns/maps.md`):
- Olympus forest and towns: temperate maps mc2_04, mc2_07, mc2_12, mc2_22.
- The ruins in the forest: dark forest maps mc2_19, mc2_21, mc2_23, or the
  rocky ruin grid of mc2_16.
- Ecol City and the industrial towns: the base and city maps mc2_08,
  mc2_11, mc2_24.
- Thorin has no snow or desert on the record, so the campaign avoids
  mc2_01, mc2_06, mc2_09 and mc2_18.

## Time

| Date | Event |
|---|---|
| Nov 3062 | Bombings on Thorin; Colonel Blucher's garrison makes mass arrests, and Guards personnel kill a journalist |
| 8 Dec 3062 | Leftenant-Colonel Archer Christifori resigns his commission and takes the Thorin Militia into revolt |
| Dec 3062 | The militia's first strike: a raid on the garrison's payroll, which the local media make into a Robin Hood story |
| Jan 3063 | Blucher nearly traps the militia in the University of Thorin ruins; it escapes |
| Jan 3063 | Thomas Sherwood learns that the Muphrid battalion is coming to reinforce Blucher; the militia ambushes it on Muphrid |
| Late Jan 3063 | The militia returns to Thorin posing as that battalion, and springs an ambush on Blucher |
| 2 Feb 3063 | After a chase through Ecol City, Blucher surrenders |
| After | Victor recognises the militia as the First Thorin Regiment, "Archer's Avengers"; it fights on (Odessa, April 3063) |

## Factions

### The Thorin Militia (the player's side, for Victor)

- An understrength battalion, fighting as an insurgency: raids, ambushes,
  deception, the local population and media on its side.
- Equipment **(invented, from era plausibility)**: whatever a Lyran
  planetary militia had. Light and medium mechs, older designs, armour.
- Company commanders later in 3063 include Harry Hogan, Alice Getts, John
  Kraff (the Muphrid Rangers) and Thomas Sherwood (the Sherwood Foresters).

### The Fifteenth Arcturan Guards (the enemy, for Katherine)

- A Lyran front-line regiment.
- One battalion on Thorin under **Colonel Felix Blucher**; the other two on
  Muphrid. Sarna does not agree which battalion reinforced Blucher (one page
  says the Second, the planet page only "the Muphrid garrison").
- Better equipped than the militia: Lyran heavies and the newest Lyran
  lights.

## People

| Person | Side | Role in the campaign | Facts (Sarna) | Invented |
|---|---|---|---|---|
| Archer Christifori | Militia | The player's commander; the voice of most briefings | Leftenant-Colonel; resigned 8 Dec 3062; his sister Andrea was murdered by Luther Fisk, whose sentence was commuted; pilots a modified Penetrator named *Katya* | His exact words; he stays off the battlefield in this campaign (no Penetrator in the game) |
| Katya Chaffee | Militia | Christifori's confidant; intelligence voice | Freed from jail by Christifori | Her voice and briefings |
| Anton Gramash | Militia | Intelligence | Intelligence officer | |
| Thomas Sherwood | Militia | The spy whose report sets up the finale | Spy; later commands the Sherwood Foresters | |
| Darius Hopkins | Militia | Christifori's officer | Killed on Odessa, April 3063 (after this campaign) | |
| Colonel Felix Blucher | Guards | The rival: hunts the militia all campaign, heard on intercepted channels, surrenders at the end | Commands the Guards battalion on Thorin; surrenders 2 Feb 3063 | His voice, his command mech (Cyclops), his lines |
| Luther Fisk | Guards side | The personal villain: Andrea Christifori's murderer, met in the finale | Murdered Andrea Christifori; sentence commuted; pilots a Salamander | That he fights in Ecol City; his Zeus (no Salamander in the game) |
| The player's lance | Militia | Flash, Chopper, Hacksaw and the player | | **Invented**: stock MC2 pilots, recast as Thorin militia; their looks are fixed in `campaigns/testbed/media/looks.txt` |

## Units mapped to the game

The game has 30 mechs and about 30 vehicles (`scripts/build_mission.py`'s
unit table, from the stock missions). Era and faction fit, from Sarna where
it says, otherwise from general knowledge (marked *gk*):

| Game unit | Tons | Price | Fits | Use here |
|---|---|---|---|---|
| UrbanMech | 30 | 26,600 | Garrison and militia everywhere | Militia, early; Guards town garrison |
| Flea | 30 | 19,400 | Old design, militia and mercenaries | Militia scouts |
| Werewolf | 30 | 29,450 | Rare, no named users | Militia (one, as in the testbed) |
| Wolfhound | 35 | 39,350 | Lyran (TharHes); both FedCom halves had them | Both sides |
| Hollander | 35 | 36,800 | Lyran (Coventry), Gauss sniper | Guards |
| Hunchback | 50 | 35,750 | Everywhere | Both sides |
| Enfield | 50 | 45,900 | Mostly Lyran (Blackstone licence) | Guards; militia salvage |
| Starslayer | 50 | 48,450 | Lyran mainstay | Guards |
| Bushwacker | 55 | 54,550 | Lyran (TharHes, 3053); almost every front-line unit of both halves | Both sides |
| JagerMech | 65 | 48,400 | Davion classic, also in ex-FedCom Lyran units (*gk*) | Militia fire support |
| Catapult | 65 | 121,050 | Widespread (*gk*) | Guards fire support |
| Zeus | 80 | 83,600 | Lyran signature (Defiance) | Guards; Fisk's mech |
| Cyclops | 90 | 92,900 | Traditional Lyran command mech (*gk*) | Blucher's command mech |
| Highlander | 90 | 163,150 | Lyran FedCom units before and during the war | Guards heavy, finale |
| Atlas | 100 | 280,200 | Both sides, commanders (*gk*) | Not used (too big for a raid campaign) |
| Raven, Sha Yu, Lao Hu, Menshen, Shootist, Anubis | | | Capellan, Combine, Com Guard or new FedSuns designs | Not used |
| Clan OmniMechs (Mad Cat, Ryoken, Thor, Vulture, Shadow Cat, Blood Asp) | | | Rare salvage only | Not used |
| Harasser, ArmoredCar, APC, Hetzer, Partisan, Hunter, LRMC | | | Generic armour | Guards and militia armour |
| CargoTruck, Truck, FuelTruck, Jeep | | | Generic | The payroll convoy; civilians |

Gaps: no Penetrator (Christifori) or Salamander (Fisk) in the game; the
stand-ins are named above. Battle Value per variant is not yet recorded
(stage 2's last checklist item); the design uses tonnage and price for now.

## Tone and themes

- An insurgency with public support: hit and run, not stand-up fights,
  until the end.
- Personal stakes under the political ones: Christifori's sister, and Fisk.
- Deception as a weapon: the payroll raid made into a legend, and the
  false-colours return.
- The enemy is not monstrous: Blucher is a professional doing an ugly job,
  and he surrenders rather than burn the capital.

## Sources

- https://www.sarna.net/wiki/Thorin
- https://www.sarna.net/wiki/Archer_Christifori
- https://www.sarna.net/wiki/Archer%27s_Avengers
- https://www.sarna.net/wiki/FedCom_Civil_War
- Per-mech pages for the fit column: Wolfhound, Bushwacker, Enfield, Flea,
  Hollander, Highlander, Cyclops, Starslayer, Werewolf (BattleMech), on
  https://www.sarna.net/wiki/
- Behind Sarna: *The FedCom Civil War* (Catalyst / FanPro sourcebook), not
  read directly. If the user has it as a PDF, the dates and orders of battle
  above should be checked against it.
