# Tram city mission (design draft, working title "Linie 4")

Status: **started 2026-12-03; the eight first decisions and six stage details are picked, plus the Forge response force** ([Picks 2026-12-03](#picks-2026-12-03)). Layout
B (Bahnhofsberg) picked from three MapDesigner sketches; no Unreal map, no scripting, no assets. This doc collects the idea of a smaller ruined city than Berlin, built round a
tram line. Every item marked **(open)** is undecided. The picks override the proposal text below.

## Picks 2026-12-03

The owner picked the recommended option in every decision except the map shape:

| Decision | Pick |
|---|---|
| D1 Role | **Story mission**, pinned on the world map between Berlin and the Oder-Warthe line. |
| D2 Town | **Frankfurt (Oder)**. |
| D3 Tram line in play | **Armoured tram**: the garrison runs it along the line as a moving gun and supply carrier; the player cuts the line, then captures it. |
| D4 Goal | **Take the Oder bridge intact** for the march east. |
| D5 Start | **Small base** with a Radixite and a metal field at the edge (as Berlin). |
| D6 Map shape | **One long line**: enter in the west, the tram line runs east through the town and ends on the bridge. Size: **2/3 of Berlin's area, about 816 x 425 m** (see [Map size](#map-size-owner-2026-12-03)). |
| D7 Enemy | **Town garrison + Shield response force** that crosses the bridge from the east. |
| D8 Length | **25-35 minutes, three stages.** |

## Map size (owner, 2026-12-03)

The owner wants the map **2/3 the size of Berlin**. Ger_Berlin's play area is **1000 m (east-west) x 520 m
(north-south)**, 520,000 m² (BerlinMap.md). **Picked 2026-12-03: the area reading, about 816 x 425 m** (east-west x
north-south). The other reading, for the record:

| Reading | Play area | Area | Share of Berlin's area |
|---|---|---|---|
| **[PICKED]** 2/3 of the **area** (each side x 0.816) | **about 816 x 425 m** | about 346,700 m² | 2/3 |
| 2/3 of each **side** | about 667 x 347 m | about 231,100 m² | 4/9 |

Both keep Berlin's long east-west shape, which suits the one-line map (west entry, bridge on the east edge). The earlier
"about 700 x 450 m" in D6 is replaced by this. The landscape is larger than the play area (camera margin), as on
Ger_Berlin.

## Layout sketches (2026-12-03; owner picked B)

Three MapDesigner layouts at 816 x 425 m, in `MapDesigner/FrankfurtOder/` (main repo): specs
`tram_city_A/B/C.layout.json` (generator `gen_tram_city.py`), Berlin-look renders `tram_city_<v>_look.png`
(`render_tram.py`), sheet `tram_city_ABC.png`, notes `README.md`. All pass the MapDesigner checks (B keeps one accepted
warning: enemy ground routes all use the tram street down the hill).

| Variant | Tram line | Forge landing field |
|---|---|---|
| **A Hauptstrasse** | almost straight along one boulevard; bridge in the middle of the east edge | Lennepark on the north edge, on the line's flank halfway along |
| **B Bahnhofsberg** | base on an 18 m station hill; the line winds down a 13.5% graded street to the depot, then to the bridge at the north-east; vehicles leave the hill only by that street or a narrow lane | Oder meadows in the south-east, close to the bridge |
| **C Uferbahn** | crosses the town, then turns north along the open Oder quay to the bridge at the north-east, in view of the far bank | sports ground in the south-east, behind the garrison |

The Oder is drawn 56 m wide (the real river is 150-200 m) so the town keeps most of the map.

**Picked 2026-12-03: B Bahnhofsberg.**

Drive time on B: the main street from the base on the station hill to the east edge over the bridge is **811 m** (the
tram line alone, depot ramp to the bridge end, is 722 m). On flat, straight ground a Pz III takes:

- Pz III J (`VehicleMaxSpeedKmh` 25 = 694 cm/s): **about 1 min 57 s**. Add a few seconds for acceleration and the
  53-degree bend at the top of the hill street, so **about 2 minutes**.
- Pz III M (22 km/h): about 2 min 13 s.

Speed is the same in Arcade and Realistic, which change health and damage only. The street runs downhill west to east
(133 m at 13.5%).

## Stage picks 2026-12-03 (second round)

| Decision | Pick |
|---|---|
| Stage 1: what the depot gives | **Line reveal**: fog reveal along the rails and a camera tour of the line; from then on the armoured tram shows on the minimap. |
| Stage 2: how the tram is stopped | **Brute force**: heavy armour knocks it out directly. It is heavily armoured, with weak spots only at its ends. |
| The captured tram | **Rail gun platform**: once knocked out it is captured, and the player drives it forward and back on the rails; its guns fire. Key support for the bridge push. |
| Stage 3: stopping the demolition | **Defuse the charges**: infantry stand at 3-4 charge points on the bridge to cut the wires, under fire. |
| Shield force timing | **On stage 3 start**: Shield is called the moment the player reaches the bridgehead and arrives after a delay per difficulty, so defusing is a race. |
| Loss | **Bridge blown or HQ lost.** |

Still open (asked, not answered): **what makes the garrison blow the bridge** while the player defuses (fuse timer,
detonator crew, retreat trigger, charge health, ...), and **the bonus objective** (Marienkirche Burrowers, tram captured
intact, supply train, Oder-bank flak battery, town hall archive, or none).

How "knocked out" and "captured" fit together **(open detail)**: at zero health the tram does not explode; it stops
dead, its crew bails, and a player infantry squad next to it captures it (repair to a set health). If it can also be
destroyed outright, the player loses the rail gun.

## Pacing: constant action that builds up (owner, 2026-12-03)

Owner's words: "I want in this mission that there is constant action that builds up. So already early on infantry tries
to take out your base etc."

- **Rule:** no quiet build-up phase. Enemy infantry attack the base in the first minutes, and the pressure rises
  through the mission until the Shield and Forge forces arrive in stage 3.
- **Why B suits this:** the base sits on the +18 m station hill. Vehicles can come up only by the tram street or the
  narrow lane, but infantry can climb the steep face anywhere, so early raids are infantry and arrive from several sides.
- **Proposed ladder (open, the owner picks the details):**
  1. Opening, before the depot: small infantry raids on the base (sappers, riflemen), first one after a few minutes.
  2. Stage 1, the depot: raids grow (more squads, MG and AT teams, first light vehicles up the tram street).
  3. Stage 2, the tram: the armoured tram shells the hill foot and the streets; the garrison counterattacks; knocking
     the tram out brings the Forge force in by air.
  4. Stage 3, the bridge: Shield crosses the bridge while the garrison and the Forge force press the player.
- **Tools that exist:** `AEnemyWaveSpawner` (placed attack waves, repeat count, linked to strongpoints as their
  reinforcements), `AEnemyStrongpoint`, `AEnemyAirDrop`, `AEnemyConvoyRoute`.
- **Picked 2026-12-03:**
  - **Build-up = clock + stage steps.** Attack waves come on a timer and each is a bit bigger than the last; every
    stage start (depot, tram, bridge) steps the waves up a tier. **(open: the numbers.)**
  - **Early raids = sappers up the hill face.** Small squads with satchel charges and AT grenades climb the steep
    infantry-only face of the station hill and go for buildings. The first raid comes a few minutes in.
- **Waves data asset (owner, 2026-12-03):** the waves get **their own data asset**, separate from the forces asset
  (garrison, Shield, Forge), stored next to this map's mission objects:
  `/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Frankfurt/DataAssets/DA_Frankfurt_Waves`, beside the stage
  Blueprints (`Mission_Frankfurt_*`) in `.../GerCampaign/Frankfurt/`, as Berlin keeps `DA_Berlin_ReichstagWaves` in
  `.../GerCampaign/Berlin/DataAssets/`. Model the class on `UBerlinReichstagWaveData`
  (`Missions/Berlin/Reichstag/BerlinReichstagWaveData.h`: unit lists per difficulty, first-wave delay, interval,
  variance), extended with one tier per stage (opening, depot, tram, bridge) and a growth per wave, and the sapper raid
  as its own unit list.

## Forge response force (owner, 2026-12-03)

Owner's words: a Forge response force "that is flown in at a place with airpads as soon as the tram is destroyed",
with KV-1 L-11 Forge, T-34/76 Forge, Forge Mosin and PTRS squads; the amount depends on difficulty and is set in a data
asset.

- **Trigger:** the moment the armoured tram is knocked out (end of stage 2). With the capture rule above, "destroyed"
  means knocked out.
- **Where:** a Forge landing field with air pads on the map, away from the line, **(open)** where: on the far (east) bank,
  on the town's north edge, or behind the garrison. The field is placed in the layout sketches.
- **Units:** KV-1 L-11, T-34/76, Mosin squads and PTRS squads, all in their Forge versions. Forge versions are made
  through the Director of Forge class overrides in `DA_Directoriate_UnitOverrides`
  (`UEnemyDirectorUnitOverridesDataAsset`). **Not checked:** which of these four already have a Forge entry there; the
  KV-1 L-11 has a Forge launcher behaviour (`BP_Beh_Permanent_ForgeLaunch_KV1L11_Grom`) and Forge hull kits.
- **Per difficulty:** a mission forces data asset per difficulty, like Berlin's `UBerlinMissionForcesData`
  (`TMap<ERTSGameDifficulty, TSoftObjectPtr<...>>`), with the Forge force as one list of unit entries and counts. The
  same asset can hold the town garrison, the Shield force and the tram's settings.
- **How it flies in (proposal):** transport planes land vertically on the pads and the units roll out, as the
  `ASovietAirSupplyPad` cargo plane does (Pe-8 transport, vertical landing, targetable, so it can be shot down on
  approach). That pad unloads crates, not units, so landing **units** needs new code (or the VTOL dropship delivery
  component, which spawns actors round a landing socket). The existing `AEnemyAirDrop` (cargo plane drop, link rule
  StartWhenDestroyed on any actor) is the fallback: it drops at a landing zone without using the pads.
- **What it does after landing (open):** retake the tram, attack the player's base, or go to the bridge and join the
  defence of the charges, so stage 3 meets Forge from the field and Shield from across the bridge.

## Mission outline (proposal from the picks, not yet agreed)

- **Place in the campaign:** after Berlin, before Oder-Warthe (Intro, Ore Mountains, Berlin, **Frankfurt**,
  Oder-Warthe, ...). Berlin gives the relay data; Frankfurt opens the Oder crossing; Oder-Warthe is on the far bank.
  World pin: new `EMapMission` value appended at the end of the enum (name **(open)**, for example `FrankfurtOderBridge`)
  and a `+PinnedPlaces` line in DefaultGame.ini. Location about X 3520, Y -14610, **estimated** by interpolating between
  the Berlin pin (X 3174) and the Oder-Warthe pin (X 3836) by longitude; check it on the world map.
- **Map:** about 816 x 425 m (2/3 of Berlin's area), long side east-west. West edge = the player's start district (suburb, rail yard edge, base ground with the Radixite and metal
  fields on its rim). The tram line runs east along the main street, past the tram depot and the market square / town
  hall, down to the river and onto the Oder bridge on the east edge. The far bank (Dammvorstadt) is only a thin strip:
  the Shield force's entry. Side streets are rubble-choked; the line is the main vehicle road.
- **Stage 1, the depot:** build up, push east, take the tram depot. Taking it reveals the line (fog reveal along the
  rails, camera tour) and puts the armoured tram on the minimap from then on.
- **Stage 2, the armoured tram:** the tram shuttles between the town hall and the bridgehead, firing on the move and
  resupplying the garrison's strongpoints at its stops. Heavy armour knocks it out (weak spots at its ends only); a
  player squad then captures it, and it becomes the player's rail gun platform. Knocking it out also calls the **Forge
  response force** (section above).
- **Stage 3, the bridge:** the garrison has the bridge wired. Reaching the bridgehead calls the Shield force from the east
  (delay per difficulty). Infantry cut the wires at 3-4 charge points under fire, with the captured tram's guns in
  support. The mission is lost if the bridge blows or the HQ is lost. **(open)** what blows the bridge.
- **New code and assets this needs:**
  - A **targetable armoured tram** on a rail path: `ASovietCargoTrain` is set dressing (no collision, not a unit), so the
    tram is a new actor or a vehicle unit locked to a spline, with weapons, health with weak spots at the ends, a
    knocked-out state, capture by a player squad, and player control (forward/back on the rails) after capture.
  - Forge units landing from transport planes on air pads (see the Forge response force section).
  - Charge points on the bridge that infantry defuse; a mission forces data asset per difficulty.
  - Tram mesh (Blender) in an armoured wartime look, overhead-wire masts and wire, substations, switch points, a depot
    hall, a bridge with demolition charges.
  - Ruins: the Berlin ruin kit and landscape (Glass layer off). Frankfurt's brick-Gothic (Marienkirche, town hall) can be
    one or two landmark ruins **(open)**.

## Next steps

1. Owner picks the remaining open details: what blows the bridge, the bonus objective, where the Forge landing field
   is and what the Forge force does after landing. EMapMission name proposal: `FrankfurtOderBridge`.
2. ~~Owner picks a layout sketch~~: **B Bahnhofsberg** picked 2026-12-03.
3. Concept sheet for the armoured tram (in-game look, not flat outlines).
4. Build order after that: map from the picked layout, tram actor + Blueprint, mission stages (`Missions[]`, one
   Blueprint per stage, flow in the event graph), voice lines.

Lore reference: `Source/DesignTexts/Lore.txt`. Related docs: [BerlinMission.md](BerlinMission.md) (the big ruined city),
[EnemyItemMaps_Plan.md](EnemyItemMaps_Plan.md) section 5h (Field_BerlinKanal, the canal convoy map that already reuses
the Berlin kit), [WorldMapCampaignDesign.md](WorldMapCampaignDesign.md) (pins and story missions).

## One-line pitch (proposal)

A street fight through a ruined German town that still has its tram tracks: the line is the only clear road through
the rubble, and whoever controls the line controls the town.

## Why a second ruined city

- Berlin is the campaign's one **nuked** city (January 1945): glass, crater, flak towers. A second city must not compete
  with that. This town was **never nuked**. It was wrecked in the unrecorded 1946-47 war across Europe and then left for
  thirty years, so it reads as broken brick streets, not glass.
- Berlin is large (about 1000 x 520 m) and slow, built on stealth and an alarm. A smaller map (about 600-700 m) can be
  faster and louder.
- The tram line gives the map a spine that Berlin does not have: rails in the streets, overhead wire masts, a depot,
  switch points and substations. These are readable from the RTS camera and give natural objectives.

## What already exists (reuse)

| Piece | Where | Use here |
|---|---|---|
| Berlin ruin kit | `BP_BerlinRuin_E1/E2/E4-E7/B5`, cover heaps, rubble decal atlas (`MI_BerlinRubbleDecal`) | Destructible ruins, street walls, rubble. Field_BerlinKanal already placed 368 of them with tint and soot per actor. |
| Berlin landscape | `MI_RTS_Landscape_Berlin` (BerlinRubble, Ash, Cobble, Glass, Scrub, Mud) | Ground. The Glass layer should stay off: this town was not nuked. |
| Tram depot set piece | Field_BerlinKanal polish round 3 (fenced yard, rails, sheds, wrecks) | Start point for the depot. There is **no tram Blueprint or tram mesh** yet (BerlinMap.md). |
| Rail mover | `ASovietCargoTrain` (Missions/SovietCargoTrain.md) | A plain actor that rolls cars along a rail path and stops at a station. It is not a unit (no collision, not targetable), so a tram that can be shot or ridden needs new code. |
| Convoy routes | `AEnemyConvoyRoute`, convoy behaviours, pressure director | Trucks along streets, ambush zones, branch routes. |
| Ruin wall breaches | Berlin B1-B6 heavy-only breaches, cemetery `AnyVehicle` breach walls | Opening side streets with tanks. |
| Mission pieces | arrival force, camera tour, fog reveal, supply points, megaphone, alarm/runners (Berlin) | Opening, objective reveals, enemy life. |
| Ambience | `URTSAmbienceSubsystem`, type `RuinedCity` exists, data asset from 2026-12-02 | Sound bed; the Berlin soundscape spots (`SND_`) as a model. |

## Decisions

All open. Asked in this order (each answer can change the options of the next):

1. **D1. Role in the campaign:** story mission (pinned place), enemy item map, field map, or side mission.
2. **D2. Which town.**
3. **D3. What the tram line does in play** (the core mechanic).
4. **D4. Mission goal** (why the resistance goes there).
5. **D5. Player start:** base or fixed force.
6. **D6. Map shape.**
7. **D7. Enemy.**
8. **D8. Length and pace.**

After D6 the layout is drawn as MapDesigner sketches (three variants, owner picks one), as for Berlin and the convoy maps.

### D1. Role in the campaign (open)

- **[PICKED]** A. **Story mission** pinned on the world map between Berlin and the Oder-Warthe line (new `EMapMission` entry,
  appended at the end of the enum).
- B. Story mission on the western flank (Saxony), early, before or beside the Ore Mountains.
- C. **Enemy item map**: a handmade city map in the item pool, with a hand-placed Soviet base; the item's signature
  buildings spawn into it.
- D. **Field map** for divisions and convoys (no base), a second Berlin-style field map next to Field_BerlinKanal.
- E. Side mission reusing an old `EMapMission` value (for example `HetzerMission` or `PanzerIV_IIIM_Mission`), so it
  unlocks a vehicle.
- F. Survival map (`SM_*`), not campaign.

### D2. Which town (open)

All had trams before the war.

- **[PICKED]** A. **Frankfurt (Oder)**: on the Oder between Berlin and the Oder-Warthe line, with the river bridge. Fits the route
  east.
- B. **Görlitz**: on the Neisse, old town on a slope, small. Fits the Saxon flank.
- C. **Breslau**: the 1945 fortress city; large, would need a cut-out district.
- D. **Posen**: a fortress ring city in west Poland, near the Oder-Warthe line.
- E. **Stettin**: harbour town at the Oder mouth, cranes and docks.
- F. Fictional town (no real map to follow).

### D3. What the tram line does in play (open)

- **[PICKED]** A. **Armoured tram**: the garrison runs an armoured tram round the line as a moving gun and supply carrier. The player
  cuts the line (switch points, substations, a bridge) to stop it, then captures it. Needs a targetable tram actor.
- B. **The player's tram**: capture the depot, repair a tram, and use it to carry infantry along the line under fire
  (escort).
- C. **Power grid**: the overhead wire feeds Soviet defences (searchlights, electrified wire, turret drives). Each
  substation the player takes shuts down one district.
- D. **Line as lanes**: the tram streets are the only vehicle routes through the rubble; side streets are infantry-only
  until breached. Switch points open and close routes (map puzzle, no moving tram).
- E. **Rolling bomb**: load a captured tram with explosives and send it down the line into the main strongpoint (a
  one-shot payoff at the end).
- F. Dressing only: rails, masts and wrecked trams, no mechanic.

### D4. Mission goal (open)

- A. **Burrowers**: make contact with the Burrower cell in the tram tunnels and cellars (the Berlin Burrowers squad is
  built), and get them out.
- B. **Forge transfer station**: Forge ships Radixite samples through the town; seize the station (follows the Berlin
  survey story).
- **[PICKED]** C. **The bridge**: take the river bridge intact for the march east.
- D. **Shield garrison**: break the Shield command post in the town hall.
- E. **Power station**: capture the plant that feeds the line and the Soviet outposts round it.
- F. **Archive**: recover an old Reich or city archive (records of the 1946-47 war).

### D5. Player start (open)

- **[PICKED]** A. Small base with a Radixite and metal field at the edge (as Berlin).
- B. Fixed force, reinforcements arrive along the line.
- C. Fixed force first; a base unlocks once the depot is taken.
- D. Base, but only on a tight start district; expansion districts are freed one by one.
- E. Fixed force only, no base at all.
- F. Two groups starting on opposite edges that must link up.

### D6. Map shape (open)

- A. **Ring line**: the tram runs a loop round the old town; the fight moves round the ring. About 600 x 600 m.
- **[PICKED]** B. **One long line**: the player enters in the west; one tram line runs east through the town and ends on the Oder
  bridge. About 700 x 450 m, superseded by 2/3 of Berlin (Map size section). (As asked on 2026-12-03; an earlier draft line put the river in the middle.)
- C. **Two banks**: river through the middle, two bridges (one tram bridge), as Field_BerlinKanal but with streets.
- D. **Old town on a hill**: the line climbs from the station in the low new town up to the market square.
- E. **Figure eight**: two lines crossing at a central square with the switch tower.
- F. **Depot outward**: start in the depot yard, lines fan out in three directions.

### D7. Enemy (open)

- A. Soviet outpost garrison only (light, scattered, as early missions).
- **[PICKED]** B. Garrison plus a Shield response force that crosses the bridge from the east when the alarm or a stage triggers it.
- C. Forge troops (cryo-suits, Radixite weapons) guarding something they want.
- D. Garrison plus Burrowers as a third side (neutral until contacted).
- E. Shield heavy armour in the streets (tanks in narrow streets, ambush play).
- F. Mixed, changing by stage: garrison first, then Shield, then Forge at the end.

### D8. Length and pace (open)

- **[PICKED]** A. 25-35 minutes, three stages.
- B. 15-20 minutes, one push.
- C. 40-60 minutes, base building and several districts.
- D. Timed: the line must be held until a clock runs out.
- E. Stealth opening, loud finish (as Berlin, but shorter).
- F. Defence first (hold the depot), then the push.

## Not covered yet

- Voice lines (briefing, advisor) and whether the mission gets a camera tour or cinematic.
- Campaign reward (unlock, map ability, intel).
- Tram assets: a tram mesh (Blender) and Blueprint, masts, overhead wire, switch tower, substation.
- Difficulty scaling (data asset per difficulty, as Berlin).
