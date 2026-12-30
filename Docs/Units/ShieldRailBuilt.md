# Shield (Rails): what is built and how it fits together

The HQ is the Rotunda with places for a repair bay and a medical bay: [ShieldRailRotunda.md](ShieldRailRotunda.md). It took the place of
the Keyhole Shed, whose hall, door and stores it keeps. Both were picked in [ShieldRailHQ.md](ShieldRailHQ.md).

The code behind the design in [SovietShieldRailBase.md](SovietShieldRailBase.md). Track pieces and plates are in
[ShieldRailTrackKit.md](ShieldRailTrackKit.md), the menu designs in [ShieldRailUI.md](../UI/ShieldRailUI.md).

## Try it

| What | How |
|---|---|
| Play against it | Skirmish or co-op lobby, faction *Shield (Rails)*. *Random* never picks it. |
| Play as it | Skirmish lobby, your own side *Shield (Rails)*: [ShieldRailDepot.md](../UI/ShieldRailDepot.md). |
| Try the track freely | Console `RTS.ShieldRail.Build` in a running match; the keys are on the screen. Costs are shown, not taken. |
| See a whole base | Console `RTS.ShieldRail.Demo` where the camera looks, or `RTS.ShieldRail.Demo X Y`. |
| Change numbers | Project Settings > Game > RTS Shield Rails. None of them is reviewed. |

## Parts

All of it is in `RTS_Survival/Buildings/ShieldRail/`, without a word about the AI.

| Part | Does |
|---|---|
| `FShieldRailBaseState` | The rules as plain data: buying a region, laying, cuts, repairs, supply. Knows no world, AI or price. |
| `AShieldRailBase` | One per player, for the AI and a player alike: plan, commit, repair, show. |
| `ShieldRailBuildings`, `ShieldRailSites` | The nine buildings with their footprints, and the places where each fits. |
| `UShieldRailSupplyComponent` | On each building: whether it still has a route to the HQ. |
| `ShieldRailTravel`, `AShieldRailCar`, `UShieldRailTrafficComponent` | Routes, cranes and gun cars. |
| `DropOff/` | Drop-off cart and crane yard: [ShieldRailDropOff.md](ShieldRailDropOff.md). Player only. |
| `HarvestCart/` | Bucket wheel cart that digs radixite beside the track: [ShieldRailHarvestCart.md](ShieldRailHarvestCart.md). Player only. |
| `ShieldRailExit`, `AShieldRailShed` | The HQ: its track out of the hall, and its doors, signals and light. |
| `ShieldRailWire`, `AShieldRailNetPart` | Sends each platform and stretch of track to a co-op guest. |
| `AShieldRailBuildTool` | The two console commands. |

The enemy is `Enemy/Skirmish/ShieldRail/USkirmishShieldRailComponent`: it picks sites, pays, repairs and buys gun cars.
The build order, defense lines and attacks stay those of the Soviet AI.

A search for a place stops after about 50 ms and goes on at the next think, two seconds later. After ten places without a
way for the track it gives up for 30 seconds. Planning one link is limited by counted work and not by time, so that the
same map gives the same track. A link that took over 100 ms is logged as `SHIELD_RAIL_SLOW_LINK`; the slowest seen in
DebugGame was 0.5 s.

## The HQ

- `AShieldRailShed` gives the HQ vehicle `SM_ShieldRail_RotundaHQ` as its building. The vehicle keeps its health, training,
  build radius and selection. The building rises out of the ground instead of the baked unfolding of the old one.
- The roof Bofors, a roof guard and the door guards move along; the old deck, camouflage nets and yard props go.
- `ShieldRailExit` lays the exit with the first loop: straight from the hall to the middle of the front side. It is free
  and is laid and cut like other track. Nothing can be built in front of the door.
- Before the HQ deploys, it takes the side toward the enemy, or the first other side whose front is free and level.
- Cranes and gun cars start in the hall, one at a time. The doors take 2.2 s, the signals turn green, and the car drives out
  with its gun off and its boom in line until it is clear of the door.
- When the exit is cut, new gun cars wait. A lost crane then comes back on the loop, or nothing could be built up again.
- Where no exit could be laid, cars start on the loop near the HQ. When the HQ is lost, no new cars come.
- **HQ destroyed:** the exit and all track within 10 m of the plate of the HQ (`LostHQTrackMetres`) are destroyed with it, and
  cars still in the hall are lost. Nothing can be repaired or joined any more, and all rail buildings stop. A car on
  destroyed track stands still. A new HQ starts a new base.
- The doors open for any car near them, so a co-op guest works them out without extra messages.
- Model: `_AssetSource/ShieldRail/build_rotunda.py`, import `ue_import_rotunda.py`. Doors, lamps and lights are still those of `build_shed.py`.

## Rules as built

- A building is bought with its plate. Its track adds 4 building points (30 Radixite and 60 metal for a player) per 100 m; the first 60 m
  are free. Building prices are unchanged.
- An explosion of 60 damage or more hurts track. A section has 700 health and forgets damage after 45 s.
- A building without a route to the HQ stops: no training, refining, air drops, fuel or mortar fire. It keeps its health.
  `OutageRule` in the settings switches between *no route to the HQ*, *any cut at the region* and *never*.
- A repair costs 40 metal (3 points for the AI) and takes 6 s, but not within 4 s after a hit. The AI waits 25 s.
- Cars see each other coming: one waits on a passing bay, a siding or other track until the other one has gone by. See
  [ShieldRailPassing](ShieldRailPassing.md).
- The HQ gives one crane for free, once it stands and the exit is laid. It drives to what is being built and makes it 1.6 times as fast. A lost one comes back
  after 60 s.
- One gun car for every 160 m of track, four at most, 14 points each. Idle guns spread out and go to the side where an
  enemy is.
- A gun car is an ordinary standalone turret on a chassis, so health, aiming, veterancy and orders are those of the turret.
- When a building finds no place on rails, the AI builds it the usual way, so that a narrow map never stops it.
- The Rails enemy builds no ring walls.
- A purchase is refused when it would need a junction that the track kit cannot build.
- Plates, track and cars do not take decals: maps paint roads and floors with those, and they covered the concrete.
- In the build tool, F repairs the whole route of the plate under the mouse and Delete removes an empty plate.
- Gun cars cost 90 / 110 / 150 Radixite on top of their metal (`GunCarRadixite`). Repairs still cost metal only.
- **Nothing can be built on track**, by anybody: `FShieldRailTrackMask` makes the tiles under it red in the building grid, and
  the host refuses them too. It also holds for field defenses, barbed wire, hedgehogs and trenches, and for track that is
  planned or cut. The panel then says "Rails are in the way". Empty plates stay free to build on.
- **Paths:** the owner sees a dotted line with arrows on the track ahead of each car that drives: blue for guns, amber for
  the crane (`UShieldRailPathLinesComponent`).

## Where it touches shared code

Each of these does nothing for a side without rails.

| File | Why |
|---|---|
| `SkirmishSetupTypes`, `SkirmishMatchSubsystem`, `SkirmishEnemyController` | The lobby option and its flag. The director stays `DirectorOfShield`. |
| `SkirmishConstructionComponent` | Asks for a rail site first, adds the cost of track, crane speed, keeps defenses off the track. |
| `SkirmishWallComponent` | No walls. |
| `EnemyBuildingTrainerComponent`, `SovietRefineryComponent`, `FuelDeliveryDepotComponent`, `AirDropFieldComponent`, `SkirmishColdMortarComponent`, `GameUnitManager` | Stop while cut off. |
| `FRTS_AOE` | Tells track about explosions. |
| `RTSNetRuntimeActorKinds` and records, `RTSStartupAssets`, `WorldBuilderCoopDirector` | Co-op. Protocol 29. |

## Look (2026-12-29)

- Gun cars, crane car and crane boom: master `M_ShieldRail_CarDeck` with the set `T_ShieldRail_CarSteel_BC/_N/_ORM/_Wear` (6 x 6 m, 2048; in
  `Roundhouse/Materials`). Shield camouflage with the blots of the wagons on riveted plates. The deck is worn to bare steel where the crew walks and round
  the turret; where that is, is set in the instances (`RingX`, `RingR`, `WalkX`, `WalkY` in cm of the car): `MI_ShieldRail_GunCarDeck`,
  `MI_ShieldRail_CraneCarDeck`; `MI_ShieldRail_CarSteel` (boom) has no worn deck. The text of the node is `_AssetSource/ShieldRail/Look/units/decks.hlsl`.
  Slot names are still those of the kit; to go back, put `MI_ShieldRail_Steel` in the slot of that name.
- Turrets: `BP_ShieldRail_Turret_Ball50`, `_Auto`, `_Ball100` in `ShieldRail/Turrets`, children of the ordinary Soviet standalone turrets
  (`BP_StandaloneTurret_RusBall_50MM`, `_RusAuto`, `_RusBall`): weapon, stats and logic are inherited, only mesh and materials are their own. Also on the
  crane car, the drop-off cart and the wheel cart. Never paint the shared turrets for this faction: the ordinary Soviet walls use them.
- Their meshes `SK_ShieldRail_BallTurret` and `SK_ShieldRail_AutoTurret` are copies of the shared ones with a first UV set of their own (the shared one overlaps,
  nothing can be baked on it). Skeleton, physics and animation are the shared assets. If a shared mesh changes its shape, make the copy again.
- Hazard edges, wood, lamps and team colour are those of the track kit: see `ShieldRailTrackKit.md`, section Look.
- Build again (`_AssetSource/ShieldRail/Look/units/`, Unreal through `run_locked.py ue`): `carsteel.py`, then `STEPS=decks apply_guns.sh`, also after
  `ue_import_kit.py` has made the cars again. Turrets: `bake.py -- do=unfold names=BallTurret,AutoTurret`, the same with `do=bake size=2048`, then
  `STEPS=again,meshes apply_guns.sh` (new pictures, new UVs, new deck text; it checks every triangle against the shared mesh). Writing a skeletal mesh needs a
  whole editor (`ue_edit.sh`): in a commandlet the engine stops.
- `WorldVariation` stays off: the cars move, and the pattern would swim over them.

## Known limits

- The refinery often finds no place on rails (SK_Domruine, SK_Greenhouse, SK_Wrack): the ore is too far from the HQ for
  the Soviet AI, or the ground round it is full. On SK_Domruine the ordinary Shield AI builds none either.
- Track and plates of the enemy are not hidden by the fog of war.
- A co-op guest sees the track and plates, but is not told that a building is cut off.
- *Random* never picks this faction.

## Tests

- Everything together: see "The whole base in one match" in [ShieldRailPassing](ShieldRailPassing.md).
- Rules and geometry: `Tools/ShieldRail/run_shield_rail_tests.ps1` (`RTS.ShieldRail`).
- A match: `Tools/SkirmishAI/run_skirmish_ai.ps1 -Suite ShieldRails -RailMap SK_Domruine -RailLeast 6`. It waits for the
  base to grow, cuts track, checks that the building stops, and waits for the repair.
