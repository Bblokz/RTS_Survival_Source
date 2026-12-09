# Enemy item maps: handmade maps + spawned enemy start (plan, 2026-11-24)

Direction from the owner (2026-11-24): attacking an enemy item on the world map (airfield, factory, ...) no longer
opens a procedurally generated map. Instead:

- a set of **handmade maps** is used for enemy item operations;
- the list is **shuffled once per campaign** (campaign seed) and an operation picks the map at an index;
- each map has its own **hand-placed enemy base**; at load the **signature buildings of the item type** (for an
  airfield: hangars, strip, aircraft) are spawned into it at the enemy player's start location;
- the enemy is played by the **skirmish AI** (still to be built).

The procedural map system stays in the project untouched; it is only no longer the default source for enemy items.

Related: [WorldMapCampaignDesign.md](WorldMapCampaignDesign.md) (section 10 launch path),
[EnemyBaseBuilding_Plan.md](../EnemyAI/EnemyBaseBuilding_Plan.md), [EnemyHarvestEconomy.md](../EnemyAI/EnemyHarvestEconomy.md),
[50_SovietBases.md](../../RTS_Survival/SurvivalMode/Docs/50_SovietBases.md).

## 1. What already exists (read from code 2026-11-24, nothing run)

**The shuffled map pool is already built.** Only its contents and its meaning change.

| Part | Where | State |
|---|---|---|
| Map pool | `FWorldOperationMapSettings::EnemyObjectProceduralMaps` (`WorldPlayerController.h:58`), Blueprint default on the world controller | Exists. Contents not checked (editor bridge was down); the only map in `Maps/Campaign/EnemyObjProcedural/` is `EnemyObjProcedural_0`. |
| Shuffle | `AWorldPlayerController::InitializeOperationMapsForCampaignSeed` (`WorldPlayerController.cpp:1038`) | Exists: `DeterministicShuffle` with `FRandomStream(seed + 23017)`, recomputed on every world map load. |
| Index | `FWorldCampaignState::EnemyObjectProceduralMapIndex` (`FWorldCampaignState.h:154`), read in `TryGetEnemyMap` (`.cpp:1251`) | Exists, saved. **One global cursor**: it advances on every enemy launch (items and divisions) and wraps. |
| Item type to the level | `FWorldMissionContext::EnemyObjectType`, `OperationSeed`, `StrengthContributions` | Carried. Only the PCG node `PCGWorldMissionContextData` reads the type and the summed strength. No C++ reads `OperationSeed` or the per-entry fortifications. |
| Divisions and convoys | `LaunchOperationAgainstDivision` (`.cpp:918`) | Same pool and cursor; a proxy item type (convoy = SupplyDepo, infantry = Barracks, rest = Factory). |
| Result back to the map | `AMissionManager::TriggerVictory`, `UW_MissionEnd` WITHDRAW | Exists. `EnemyObjProcedural_0` holds a `BP_MissionManager`, so its objective is a Blueprint (not checked which). |
| Player start | `ACPPController::InitPlayerController(SpawnCenter)` | Works on any map at a fixed spawn centre. Start picking (`UPlayerStartLocationManager`) needs a `ARTSLandscapeDivider`, so it is procedural-only. |
| Enemy start | `AEnemyController::OverrideEnemyStartPosition` (aircraft only), `PresetRegion_EnemyStart` (procedural only) | **Missing** for handmade maps: no marker actor, no spawner. |
| Base presets | `USurvivalSovietBaseComponent::GenerateSovietBaseAt` + 7 archetypes (`SurvivalSovietBaseTypes.h:65`) | Exists, builds finished garrisoned bases as player 2, but is welded to the survival director and `ASurvivalStartLocation`. Layout input `FSurvivalSovietLayoutInput` is pure. |
| Enemy AI | `AEnemyController`, strategic AI (6 s think, Attack/Defend tree), training at Soviet buildings, waves, trenches, retreat, global abilities | Plays a **prebuilt** base: trains from standing buildings and attacks or defends. Without a decision tree it trains nothing. |
| Skirmish AI | `EnemyBaseBuilding_Plan.md` phases 0-3, `EnemyHarvestEconomy.md` | **Designed, no code.** Building points are collected but never spent; enemy drop-offs are not supported. |

## 2. Decisions (owner, 2026-11-24)

- **D1. Which map an item gets: next map per launch, same map on a retry.** The global cursor stays: attacking a
  new item takes the next map in the shuffled list. The map an item got is remembered, so attacking that same item
  again (after WITHDRAW or a defeat) opens the same map and does not move the cursor. (Restarting a lost mission
  from the end screen already reloads the same level.)
- **D2. Enemy start: hand-placed base per map.** Each handmade map has its own hand-placed enemy base. The item type
  only adds its **signature buildings** into that base (airfield: hangars, strip, aircraft; factory: halls).
- **D3. Divisions and convoys: separate field pool, army at the enemy start.** They get their own, smaller list of
  field-battle maps with no base. The division or convoy spawns as an army at the enemy start marker and the AI plays
  it.
- **D4. Victory: destroy the item's signature buildings.** The rest of the base may still stand.
- **D5. EnemyHQ and EnemyWall get their own story maps (picked 2026-11-24).** They never use the handmade pool. The
  world map routes them to fixed levels (built, section 5c); those levels (wall mission, Ural finale) do not exist
  yet.

## 3. What is missing

1. **Two pool switches.** On `FWorldOperationMapSettings`: a handmade **item pool** and a handmade **field pool**
   (D3), next to the procedural pool, plus a setting that says which source enemy operations use. The procedural pool,
   `EnemyObjectProceduralMapIndex` and its save field stay as they are (no rename). Each new pool gets its own
   shuffle offset and saved cursor.
2. **Remembered map per item (D1).** A saved map `anchor key -> map path` in the campaign state. The pick first
   looks up the item's anchor key; only when it has no entry does it take the cursor and advance it. The same
   applies to divisions with their own key in the field pool. (Built, section 5.)
3. **Enemy start marker.** Built as part of the site director (5b): the director's location is the enemy start. On
   field maps it will be where the division army spawns.
4. **Signature slots (D2).** Slot actors placed inside each hand-placed base. Each slot holds, per `EMapEnemyItem`,
   what to spawn there (a hangar, a strip section, a parked aircraft, a factory hall), or nothing. At load the item
   type fills the slots; slots that are not used stay empty or get a filler. Every item map must have slots that fit
   every item type in the pool (the strip is the long one), or a map is tagged with the item types it supports.
5. **Item site director.** One actor on each handmade map that, at load:
   - reads `FWorldMissionContext` (item type, `OperationSeed`, strength contributions, difficulty);
   - fills the signature slots (item maps) or spawns the division army (field maps);
   - turns the strength contributions into extras: Bunkers, Minefields and AABattery switch on optional hand-placed
     groups in the base; field divisions add garrison; AirSupport gives the enemy air abilities;
   - configures and starts the `AEnemyController` (decision tree, `FEnemyAIMissionSettings`, global abilities);
   - registers the spawned signature buildings with the objective (D4);
   - has a debug override (item type, division type, seed) so a map runs in PIE without the world map.
6. **Per item profile data.** Built as one `UEnemyItemSiteProfiles` asset (5b) with, per item type, a decision tree
   and training; slot content lives on the slots and content sets. Still to add: enemy global abilities (airfield:
   the Pe-2/Il-2 strafes while the hangars stand) and briefing text. EnemyHQ and EnemyWall are meant as story places,
   but the world map still sends them to the item pool.
7. **Division army data.** Per division type (tank, infantry, convoy): which units spawn, scaled by the division's
   strength, and the AI orders it starts with (defend, attack, or drive a route for a convoy).
8. **Generic objective (D4).** A mission on every item map that wins when every registered signature building is
   destroyed and reports through `AMissionManager::TriggerVictory`. Field maps win when the division army is
   destroyed. Both lose through the existing defeat and WITHDRAW path.
9. **Map authoring checklist.** Player spawn centre, hand-placed base with an `AEnemyItemSiteDirector` at its centre,
   `AEnemyItemSignatureSlot`s and optional `AEnemyItemStrengthSlot`s, navmesh, `BP_MissionManager` with the generic
   objective, an `AEnemyController` with a decision tree. A placement check (editor utility or map test) that every
   slot fits its content.
10. **Skirmish AI.** Not needed for the first playable version: the existing strategic AI already trains from the
    hand-placed Soviet buildings and attacks or defends. The full skirmish AI (base building, economy, expansion) is
    `EnemyBaseBuilding_Plan.md` phases 0-3 and `EnemyHarvestEconomy.md`, not re-planned here.
11. **Doc update.** `WorldMapCampaignDesign.md` says "a division or convoy is fought on the next enemy procedural
    map"; that changes to the field pool once step 1 lands. The division proxy item type
    (`GetEnemyItemProxyForDivision`) is then only used by the procedural source.

Not needed any more because of D2: extracting `GenerateSovietBaseAt` out of survival mode (it stays survival-only).

## 4. Build order

Each step is testable alone.

1. **Pools and remembered maps** (C++, small). **Built 2026-11-24, see section 5.** Item pool, field pool, source setting, per-anchor map memory, cursor
   per pool. Automation tests next to the existing `RTS.WorldCampaign` ones: same item twice gives the same map, a
   new item moves the cursor, divisions use the field pool.
2. **Enemy start marker, signature slots, site director, item profiles** (C++ + data assets), with the debug override.
   **C++ built 2026-11-24, see section 5b.** The director doubles as the enemy start marker.
3. **Generic objective** for item maps and field maps. **Built 2026-11-24, see sections 5c and 5d.**
4. **Division army spawning** on field maps. **C++ built 2026-11-24, see section 5d.** Supply convoys drive a
   placed route: **C++ built 2026-11-25, see section 5e.**
5. **First maps** (owner): two or three item maps and one or two field maps; each item map checked with every item
   type through the debug override.
6. **Airfield content**: parked aircraft, enemy air abilities.
7. **Skirmish AI** per `EnemyBaseBuilding_Plan.md` and `EnemyHarvestEconomy.md`.

## 5. Step 1 as built (2026-11-24)

- `WorldCampaign/WorldPlayer/OperationMaps/WorldOperationMapPool.h/.cpp`: `EWorldEnemyOperationMapSource`
  (ProceduralMaps, HandmadeMaps), `FWorldOperationMapPoolState` (saved cursor + `MapByTargetKey`, a map path per
  anchor or division key) and the pure pick `WorldOperationMapPool::TryPickMapForTarget`.
- `FWorldOperationMapSettings` (world controller Blueprint defaults, category World Campaign|Operations):
  `EnemyOperationMapSource` (default **ProceduralMaps**, so nothing changes until it is switched),
  `HandmadeEnemyItemMaps`, `HandmadeFieldMaps`.
- `FWorldCampaignState`: `HandmadeEnemyItemMapPool`, `HandmadeFieldMapPool`. A new campaign resets both. The
  procedural cursor `EnemyObjectProceduralMapIndex` is unchanged.
- `AWorldPlayerController`: each pool is shuffled from the campaign seed with its own offset.
  `LaunchEnemyMap` and `LaunchOperationAgainstDivision` both pick through `TryPickEnemyOperationMap`; a launch
  that fails after the pick restores every cursor. Each handmade pick logs `RTS_WORLDCAMPAIGN_OPERATION_MAP` with
  the pool, target, map and whether it was a retry.
- The memory stores the map path, not the index, so adding maps to a pool during a campaign keeps each attacked
  item on its map. A target whose map is taken out of the pool gets the next map.
- With HandmadeMaps selected and the field pool empty, a division attack reports an error and does not launch;
  there is no fallback to the item pool.
- Tests: `RTS.WorldCampaign.OperationMaps.*` (retry keeps the map, cursor wraps, unset and removed maps, a failed
  launch restores the cursors, the pools survive the save game serializer).
- Not run: a real launch from the world map, WITHDRAW and re-attack (no test switch launches an enemy item).
- Only the DebugGame editor target was built; the new Blueprint fields show in the Development editor after a
  rebuild.
- The mission context still carries the proxy item type for divisions (the procedural source uses it); field maps
  ignore it and read the roster instead (section 5d).

**To switch over in the editor:** on the world controller Blueprint, fill `HandmadeEnemyItemMaps` and
`HandmadeFieldMaps`, then set `EnemyOperationMapSource` to HandmadeMaps.

## 5b. Step 2 as built (2026-11-24)

C++ only, in `RTS_Survival/Enemy/ItemSites/`. No asset or map was made (the editor bridge was down).

| Class | Placed where | What it does |
|---|---|---|
| `AEnemyItemSiteDirector` | One per handmade item map, at the enemy base. **Its location is the enemy start**, so there is no separate start marker. | On the first tick it reads the world mission context (or its `TestContext` when the map is opened directly, default Airfield), fills every signature slot and switches on the strength slots. Once the enemy controller is up it applies the item's profile and starts the enemy AI (`bStartEnemyAIThinking`). For step 3: `GetIsSiteBuilt`, `GetSignatureTargets`, `GetSpawnedSignatureTargetCount`, `OnSiteBuilt`. |
| `AEnemyItemSignatureSlot` | On each spot of the hand-placed base where item content goes. | Per item type an actor class and "is a victory target". Order: the slot's own row, its `ContentSet`, the slot's `FillerContent`, the set's filler. Fillers are not victory targets by default. Spawned as the slot's enemy player. |
| `UEnemyItemSlotContentSet` | Data asset. | A reusable per-item table for one kind of spot (for example "large building spot"), so maps do not repeat classes. |
| `AEnemyItemStrengthSlot` | Optional extras in the base. | A dormant defence slot that switches on when its condition holds: a required fortification from the world map (bunkers, minefields, AA), a minimum total strength, and/or only for some item types. |
| `UEnemyItemSiteProfiles` | Data asset on the director (best on its Blueprint subclass). | Per item type: an optional decision tree and an optional training override. Without one the map's own enemy controller settings stay. |

- A division operation (the mission context has a division key) is recognised and spawns no base content; the
  division army is step 4.
- Errors reported in play: no victory target was spawned for the item type (the map has no signature slot with a
  target for it, which is also what happens for EnemyHQ or EnemyWall, see below), and an enemy controller with no
  decision tree (it would train nothing).
- Log line: `RTS_ENEMY_ITEM_SITE built item=... source=worldmap|test signatureTargets=... strengthSlots=...`.
- Tests: `RTS.EnemyItemSites.*` (slot content order, strength conditions, context source incl. division and story
  mission, a director filling slots in a test world).
- **EnemyHQ and EnemyWall can still be attacked as pool items.** `LaunchOperationForWorldObject` sends every enemy
  map object to the enemy item pool. If they should be story places, the world map must route them elsewhere.
- Enemy global abilities (the airfield's strafes) are not applied: the enemy controller only loads its ability
  loadout at BeginPlay. Left for step 6.

**To try it in the editor (after a Development rebuild):** on a test map, place one `AEnemyItemSiteDirector` at the
enemy base and set its `TestContext`. Place a few `AEnemyItemSignatureSlot`s with classes for that item. Then play
in PIE.

## 5c. Step 3 as built (2026-11-24)

- **`UDestroyEnemyItemSiteMission`** (`Missions/MissionClasses/DestroyEnemyItemSiteMission`): add it to the map's
  `BP_MissionManager` Missions. It finds the site director, waits until the site is built, shows the targets in the
  mission widget and on the minimap (`TrackActorsWithMiniMapProgress`, `TrackingPrefix`), and completes when every
  signature target is dead. Then, after `VictoryDelaySeconds` (3 s), it calls `TriggerVictory`, which reports the
  win to the world map in a campaign operation. Set `bTriggerVictoryOnComplete` off to call it from the Blueprint
  instead. Give it its title and description in `MissionWidgetState` as for any mission.
- **Dead means dying, not destroyed.** Targets count as dead through `RTSIsValid` (the engine's `bIsDying`), so a
  building that stays as a wreck counts at once. `SetUnitDying` is called by building expansions (the Soviet base
  buildings), tanks, aircraft, squads, team weapons, standalone turrets and destructible environment actors. Any
  other class only counts once its actor is destroyed, so a parked aircraft or strip piece must be one of these; a
  plain prop never counts.
- The minimap/widget count follows `OnDestroyed`, so it can lag a wreck by a moment; the win does not wait for it.
- A built site with no victory target never wins (error reported). Field maps: section 5d.
- **EnemyHQ / EnemyWall (D5):** `FWorldOperationMapSettings::StoryEnemyItemMaps` (world controller Blueprint) maps an
  item type to a fixed level. When set, the attack opens it and no pool cursor moves. With HandmadeMaps selected and
  no level set, attacking the HQ or wall is refused with an error. The procedural source keeps its old behaviour.
- Tests: `RTS.EnemyItemSites.ObjectiveState`, `RTS.WorldCampaign.OperationMaps.StoryItemRoute`. The mission class
  itself is not covered by a test (it needs a mission manager and a running level).

## 5d. Step 4 as built (2026-11-24)

The attacked division is spawned as it is on the world map: no data table, no scaling. A world division already
loses roster entries when it is damaged, and its strength is worked out from what is left, so scaling again would count
the losses twice.

- **Roster in the mission context.** `FWorldMissionEnemyArmy` (`Game/RTSGameInstance/WorldMissionContext/`): division
  type, one `ETankSubtype` per vehicle, one `ESquadSubtype` per squad, and a truck count for supply convoys.
  `PopulateWorldMissionContextForDivision` fills `FWorldMissionContext::EnemyArmy` from the division's save data. The
  stand-in `EnemyObjectType` stays (the procedural source and `GetIsValid` still use it).
- **Field maps use the same `AEnemyItemSiteDirector`**, placed where the army starts (the facing arrow is the army's
  yaw). With a division context it spawns the army through its `UEnemyDivisionArmySpawner` component, on rings around
  the director (`ArmySettings.UnitSpacingMultiplier`, default 2x the strongpoint spacing), projected to the navmesh,
  as the director's enemy player. Strength slots switch on as on item maps; signature slots stay empty.
- **`ArmySettings`** on the director: orders per division type (`OrdersByDivision`, else `DefaultOrders`):
  - **Enemy AI Control** (default): once every unit has spawned and the enemy AI is ready, the units are registered
    with the AI's direct control, so its decision tree attacks or defends with them.
  - **Hold At Start**: the units stay where they spawned and fight what comes in range. Default for supply
    convoys, so the AI does not send unarmed trucks into attacks.
  `ConvoyTruck` is what one convoy truck spawns as (default Rus Zil ammo truck).
- **Profiles:** `UEnemyItemSiteProfiles::ProfileByDivision` gives a decision tree and training per division type,
  as `ProfileByItem` does per item. The "no decision tree" error only shows when the army is on Enemy AI Control.
- **Victory:** `UDestroyEnemyItemSiteMission` works on both map kinds through `GetVictoryTargets` /
  `GetSpawnedVictoryTargetCount`: signature targets on item maps, the living army units on field maps. A unit counts
  as gone when it is dying or destroyed (a squad destroys itself with its last soldier), or when it is no longer
  hostile to the player (captured). Hostility, not an exact owner, because the first AI player's units keep the owner
  of their Blueprint. A won division operation removes the division on the world map
  (`RemoveEnemyPieceDefeatedByPlayer`).
- **Site built only when the whole army stands:** `GetIsSiteBuilt` stays false while spawn requests are open, so the
  first units cannot be the whole objective. A failed spawn counts down and is reported; requests still unanswered
  after 30 s are reported and the army goes on with what arrived. An army that spawned nothing is an error and never
  a win. An empty roster is reported.
- **PIE:** set `TestContext.bIsDivisionOperation` and fill `TestContext.Army` to run a field map without the world map.
- Log lines: `RTS_ENEMY_DIVISION_ARMY spawned owner=... units=... failed=... orders=...` and the site's
  `RTS_ENEMY_ITEM_SITE built ... victoryTargets=...`.
- Tests: `RTS.EnemyItemSites.ArmySpawnList` (roster to spawn list, None entries and unset truck skipped, orders),
  `RTS.EnemyItemSites.DivisionArmySite` (an empty army is built at once with no target; a pending army is not built),
  `SiteContextSource` (the roster is carried). Real spawning needs the async spawner of a running level and is not
  covered.
- **Not run in a level:** real spawning, the hand-off to direct control, what the decision tree does with an army on
  a map without a base, and the mission on a field map. Only the DebugGame editor was built; `ArmySettings` and
  `ProfileByDivision` show in the Development editor after a rebuild.

**Open (owner decisions):**
- **Convoys** park at the enemy start only when the director has no `ArmySettings.ConvoyRoute`.
  **Owner pick 2026-11-24: B, drive a placed route** (an `AEnemyConvoyRoute` on the field map, with the convoy
  system's escorts, stops and caches). **Escape rule (owner 2026-11-25): any escape = defeat** (one truck at the
  exit or one branch truck delivered loses the battle; win when every truck is destroyed or captured). C++ built
  2026-11-25, see 5e.
- **Supporting divisions** (other enemy divisions in range) only add strength percentage, which can switch on
  strength slots. Their units do not spawn.
- **A lost or withdrawn field battle** leaves the world division at full roster; the units the player killed are not
  taken off it.

## 5e. Convoy route battles as built (2026-11-25)

Owner picks: convoys drive a placed `AEnemyConvoyRoute` (B), and **any escape = defeat**.

- **Setup on a field map:** place an `AEnemyConvoyRoute` (route points, definition, escort tiers, optional stop,
  branch, ambush zones, hunters) with **Start On Begin Play off**, and set it as the director's
  `ArmySettings.ConvoyRoute`. Tank and infantry battles on the same map leave the route idle. Without a route a convoy
  battle is reported and the trucks park at the start (step 4 behaviour).
- **The convoy:** `AEnemyConvoyRoute::StartSingleConvoy(TruckCount)` runs exactly one convoy, whatever the route's
  repeat settings, after the route's `FirstConvoyDelay` and once the enemy AI is ready. The truck count is the world
  map convoy's remaining trucks: `FConvoyStartParams::TruckCountOverride` cuts the definition's column from the back
  or repeats it in order (`UConvoyDefinition::ResizeTruckColumn`). Escorts are the route's guard tier for the
  difficulty. Cargo per truck stays the definition's share. The convoy drives and fights by its definition; it needs
  no decision tree.
- **Win and loss** (`EnemyItemSiteRules::GetConvoyBattleObjectiveState`, from truck fates, not living units, because
  escaped trucks are removed too):
  - one truck escaped at the exit or delivered on a branch: `EnemyEscaped`, checked first, also while the convoy
    still drives;
  - the convoy finished as `TrucksDestroyed` or `TrucksStopped` (captured trucks count as stopped) with at least one
    spawned truck: win;
  - aborted, no truck spawned, or the route started no convoy (bad drive path, broken definition, route already
    running): never a win, reported;
  - before the column formed: waiting, so zero trucks during spawning is not a win.
- **Mission:** `UDestroyEnemyItemSiteMission` asks the director (`GetObjectiveState`). On `EnemyEscaped` it fails and
  calls `TriggerDefeat(LostMainObjective)` (turn `bTriggerDefeatOnEnemyEscape` off to react in Blueprint). The defeat
  screen offers retry (same map, same convoy) or withdraw, which reports the defeat to the world map. The victory
  targets shown are the living convoy trucks.
- **Code:** `UEnemyConvoyBattleTracker` (component on the director) starts the route and records the convoy's
  outcome; the route's `OnConvoyCargoOutcome` gives the final truck fates. Log line
  `RTS_ENEMY_CONVOY_BATTLE finished owner= outcome= trucks= escaped= branchDelivered=`.
- **Tests:** `RTS.EnemyItemSites.ConvoyBattleRules`, `RTS.EnemyItemSites.ConvoyTruckColumn`,
  `RTS.EnemyItemSites.ConvoyRouteSite` (no route: reported and parked; idle route: running and waiting; running
  route: failed, never a win).
- **Not run in a level:** a real convoy on a field map, the escape defeat screen, and a win by capture. No field map
  has a route yet.

## 6. Not checked

- The contents of `EnemyObjectProceduralMaps` in the world controller Blueprint.
- Which PCG graph reads the world mission context nodes, and which objective `BP_MissionManager` runs on
  `EnemyObjProcedural_0`.

## 5f. First item map: EnemyItem_WismutPlateau (2026-11-25)

- **Map:** `/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/EnemyItem_WismutPlateau`, copied from `ToCopy/RTS_ToCopyMap`.
  Ore Mountains area, 510 x 510 m (same as `Ger_MarderStugMission`), landscape 11 x 11 components, the Ore landscape
  instance `MI_RTS_Landscape_DryCastle_OreMountains` (same shader and tuning as `Ger_2ndOreMountains`).
- **Design source:** `MapDesigner/EnemyItemMaps/item_ore_01.layout.json` (owner approved), generator
  `MapDesigner/EnemyItemMaps/gen_item_ore01.py`.
- **Build tools:** `Source/Tools/EnemyItemMaps/`: `wismut_terrain_gen.py` (heights + 11 layer weights from the drawing,
  faces sharpened past the 44 degree nav slope, reach checks in `Saved/EnemyItemMaps/WismutPlateau/terrain/check.txt`),
  `wismut_map_build.py` (editor steps), `item_editor_server.py` + `item_cmd.py` (throwaway editor command loop,
  folder `Saved/EnemyItemMaps/cmd`). Request scripts used: `Saved/EnemyItemMaps/WismutPlateau/run/r1..r5`.
- **In the map:** start SW below the crest; Soviet base on an 8 m plateau NE with three ramps (A 14 m main haul road,
  B 10 m rail incline, C 8 m forester track); a 6 m open pit with two haul roads and an infantry stair; 17 Ore metal
  nodes (about 21k) + 4 radixite crystals; 477 crushable dead spruces; haul road + three two-track splines.
  Base (owner 2, labels `WP_Base_*`): barracks, assembly yard, admin bunker, fuel store, three MG towers, megaphone.
  `WP_Site_Director` (AEnemyItemSiteDirector, the enemy start); signature slots `WP_Slot_LongSlot` (130 x 20 m),
  `L1-L3`, `S1-S3`, `G1` with **no content yet**; strength slots `WP_Strength_*` (bunkers x2, minefield, AA x2,
  garrison at 50 % strength); `UDestroyEnemyItemSiteMission` in the mission manager.
- **Checked:** navmesh paths from the start to the base, pit, slots and all 22 resource points; a `-game` run with
  0 material errors; the director builds the site once the game is unpaused (`RTS_ENEMY_ITEM_SITE built
  item=Airfield ... victoryTargets=0`: expected until the slots have content).
- **Still open for this map:** slot content per item type, the profiles asset (decision tree: the enemy controller
  reports "No stochastic decision tree"), cliff kit / mineral flora / buried armour dressing, an in-game look pass.

### Trench line and detail pass (2026-12-07, uncommitted)

Owner request: a Soviet-defended trench line below the hill base and a more detailed landscape, in five rounds with
adversarial critics. Round log, critiques, shots and the findings not acted on (with reasons):
`Saved/EnemyItemMaps/WismutPlateau/polish/ROUNDS.md`.

**In the map (labels `WP_D_*`, folder `WismutPlateau/Detail`):**
- Two fire trenches (`BP_SovFieldTrenchSpline`) at the foot of the south face, each anchored at both ends to a gun pit:
  Gate (53K pit at ramp A, yaw -110, to a DShK pit aimed at the ramp B throat) and Incline (DShK pit west of ramp B to a
  53K pit by the woods track). A 120 mm mortar pit and a DShK pit stand on the plateau (10200, 8200) and (8600, 19800).
- Garrison: `AEnemyStrongpoint` `WismutTrenchLine`, 5 posts (Mosin, Okhotnik, Mosin/Dyakonov on the Gate trench; Mosin,
  Okhotnik on the Incline trench), take nearby cover. All posts spawn on every difficulty (the difficulty enum is not
  reachable from editor Python).
- Two double-row wire belts 24 m and 33 m in front of each trench with lanes, cut where a shell hole crosses them.
  Nothing stands between the trenches and the cliff (owner).
- Knocked-out German tanks (`BP_Env_DestroyedPzII/PzIII/Pz38T`, environment wrecks, not scavenge objects) in the
  shelled ground in front of the outer belt.
- Terrain detail (`wismut_terrain_gen.py build_detail`): swells, jagged faces with talus, lip berm, 16 spoil tips,
  shell craters in barrages, road ditches along the built road, track ruts, rills, pit floor levels and sump, with
  matching paint. Nothing that stands on the ground moved (0 cm in the keep zones); all generator reach checks pass.
- Cliff kit on the plateau faces and pit walls (`wismut_cliffs.py`), map-local rock material
  `Maps/Campaign/EnemyMapObjects/EnemyItem_WismutPlateau/MI_WismutCliff`; ground stones and tufts (instanced, no
  collision), rock and bush clusters, sandbag nests at the ramp heads, three store yards, prop groups at the start.

**Rebuild:** `python wismut_terrain_gen.py`, `python wismut_cliffs.py`, then in the editor `wismut_polish.begin()`,
`rebuild(dress=False)` and each name in `DRESS_STEPS` (stones and clusters in their own call: UECP stops a script after
40 asset loads unless `uecp.allow_bulk_loads()` is called). Every dressing step clears its own actors first.

**Checked:** editor nav paths from the player start to the base, each ramp top and foot, every resource and the front
of each pit; headless `-game -nullrhi` probe (`Saved/EnemyItemMaps/WismutPlateau/gamecheck/run_line_probe.sh`): trench
pieces survive the save, 5 squads spawn, all 30 Soviet infantry stand within 4 m of a trench piece.
**Not checked:** a real-RHI game run (landscape material limit, look in game), weapon arcs and the mortar's ranges in
play, how the AI and harvesters behave around the wire.

## 5g. First field map: Field_OreViadukt (2026-11-25)

Supply-convoy field map in the Ore Mountains; the owner picked concept **B "Viadukt"** from three
(`MapDesigner/ConvoyMaps/Ore/README.md`, contact sheet `ore_convoy_ABC.png`) and asked to build it.

- **Map:** `/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_OreViadukt`, copied from `ToCopy/RTS_ToCopyMap`.
  640 x 640 m play area, landscape 13 x 13 components (819 m), the Ore landscape instance
  `MI_RTS_Landscape_DryCastle_OreMountains` with Wismut's 11 layers. Data assets in the folder named like the map:
  `Field_OreViadukt/DA_Convoy_Field_OreViadukt`.
- **Design source:** `MapDesigner/ConvoyMaps/Ore/convoy_ore_B.layout.json` (generator `gen_convoy_ore.py`, timings
  `convoy_timing.py`). **Build tools:** `Source/Tools/FieldMaps/`: `ovk_terrain_gen.py` (heights + layers + reach checks,
  `Saved/FieldMaps/OreViadukt/terrain/check.txt`), `ovk_cliffs.py` (Ore cliff kit C on the gorge walls, reusing the kit's
  own placer), `ovk_map_build.py` (editor steps; reuses `wismut_map_build` by retargeting its globals), `ovk_nav_check.py`
  (paths per nav agent), `field_editor_server.py` + `field_cmd.py` (throwaway editor command loop, folder `Saved/FieldMaps/cmd`).
- **Terrain:** the Floeha gorge runs NW-SE through the map and on through the camera margin: rim 50 m from the axis,
  walls sharpened to 54-63 deg (no agent climbs them), floor -14 m, a 3 m deep river channel that only the ford crosses
  (shallow bed for 20 m). Crossings: the **viaduct** (road), the **ford** in the SE (two 12 m tracks down and up the walls,
  every class), the **old rail trestle** in the NW (3 m clear: infantry and light tanks only, checked on the navmesh:
  134 m across for Character/LightTank, 882 m detour for Medium/HeavyTank).
- **Viaduct + trestle meshes** (Blender, `CustomMapItems/Environment/GorgeViaduct`, A4 kit language and `MI_A4_*`
  materials): `/Game/RTS_Survival/Blueprints/Environment/OreMountains/GorgeViaduct/SM_GorgeViaduct_Deck|_Structure`,
  `SM_GorgeTrestle_Deck|_Structure`. The **Deck** meshes use the `GroundNoBuilding` profile (blocks the Landscape trace
  channel that tracked vehicles drive on) and are placed 3 cm proud of the upland; the **Structure** meshes are
  BlockAll. Viaduct 132 m, 21.7 m between the parapets, 7 arches, open bays (10.3 m between piers) over the floor.
- **Convoy:** `OVK_Convoy_Route` (AEnemyConvoyRoute, RouteId `OVK_Convoy`, 49 route points from 15 m inside the W edge
  to 15 m inside the E edge, Start On Begin Play off, FirstConvoyDelay 60 s, Repeat Once, owner 2):
  - **stop** 60 s at the Wismut fuel depot on the W leg (boom barrier + destructible fuel tanks);
  - **branch:** Fuel trucks turn off right after the viaduct to shaft 7 (destination `OVK_Marker_BranchDest` in front of
    the headframe mesh `SM_OreHF_Headframe`);
  - **ambush zones** at the viaduct, the rim road and the trestle bend, radio post = `OVK_Radio_Funkbude`
    (`BP_OreRadio_Funkbude`, owner 2) on the SW knoll;
  - **hunters:** one Mosin squad per truck dismounts 60 m past the viaduct and attack-moves to `OVK_Marker_HQ`.
  - **Definition** `DA_Convoy_Field_OreViadukt` = `DA_Convoy_VehicleParts` with the column [ZilAmmo, ZilFuel (cargo Fuel),
    ZilAmmo, ZilAmmo]; `ResizeTruckColumn` repeats it, so 3-8 trucks carry 1-2 fuel trucks. The Zil fuel truck's
    calibrated cruise (1006 cm/s) sets the pace: **503 cm/s**.
- **Director** `OVK_Site_Director` at the enemy start (SW): `ArmySettings.ConvoyRoute` = the route; **TestContext** =
  division operation, SovietSupplyConvoy, 6 trucks, so pressing Play on the map runs a convoy battle. Five strength slots
  (`OVK_Strength_*`: MG bunker at the SW viaduct head [Bunkers], Bofors at the depot [AA], light AT minefield at the NE
  abutment [Minefields], dome bunker garrison at shaft 7 [strength 50 %], DShK pit at the trestle bend [strength 25 %]),
  `UDestroyEnemyItemSiteMission` in the mission manager.
- **Dressing:** 962 cliff-kit instances on the gorge walls (no collision), river water planes (`MI_Water_Shore`), 463 dead
  spruce (`BP_OreDeadSpruce_*`, crushable), 133 crushable Ore rocks, 4 Ore metal nodes, buried Flak-Luchs, road splines
  (main road in two parts, the viaduct deck is the road over the gorge) and two-track paths.
- **Checked (build editor, 2026-11-25):** route drive path reached, 1269 m for 1273 m of control points, 17 path points
  on the viaduct deck; fuel branch 215 m to shaft 7; every agent reaches the depot over the viaduct (427 m from the HQ)
  and crosses the ford (231 m rim to rim). Infantry/light-tank queries from the SW corner to the far NE come back
  partial (Recast search-node budget on a long tree-dense query), medium/heavy complete. Map saved after a blocking
  nav rebuild (32 MB).
- **Fix pass (same day, after a review):** woods and rocks cleared 14 m from the main road centre line (the flank
  escorts drive 9 m off it), the MG bunker slot moved from 10 m to 22 m off the road and the minefield to 30 m, the boom
  barrier to 15 m, the landscape under both ends of each crossing (wing walls included) flattened to -5 cm (deck top
  +3 cm), the farm track rerouted around shaft 7. A reload of the saved map confirmed the route, branch destination,
  radio post, hunter target, director route + TestContext, deck collision profiles and the mission survive on disk.
- **Not run:** a play test (owner tests). **Trucks crossing the deck in game are unverified** (the navmesh drive path
  crosses it; the deck blocks the Landscape trace channel like other driveable meshes). Units under the arches are
  unverified too; the two end bays have only about 4.2 m of floor between the outer pier and the wall.
- **Hunters** spawn from enemy wave supply; the default is 20 (`FEnemyResources::WaveSupply`), not raised on this map.
- **Field battles:** the director has no `Profiles` (no `UEnemyItemSiteProfiles` asset exists in the project yet), so a
  tank or infantry division on Enemy AI Control reports "no decision tree" here, as on Wismut. Convoy battles do not
  need one.
- **Owner step:** the map is **not yet in the world controller's `HandmadeFieldMaps`** (world controller Blueprint
  defaults, World Campaign|Operations).
- **Polish rounds (2026-11-26/27, 3 rounds + adversarial Opus reviews, `MapDesigner/ConvoyMaps/POLISH_ROUNDS.md`):**
  tools `Source/Tools/FieldMaps/ovk_polish.py` (all `OVK_P_` actors, folder `Polish/`), `ovk_shots.py` (same cameras
  every round, HDR capture + tonemap), `ovk_before_after.py`; shots, critiques and `before_after*.png` in
  `Saved/FieldMaps/OreViadukt/polish/`. Round 1: relief, wind-blown painter, POIs (T-34 wreck at the abutment, Pz III
  in the rim woods, old roadblock, buried StuG/Wespe, mineral flora, ravens). Round 2: ~10k scatter stones + tufts,
  rock clusters, depot yard, exit crag, trestle track, neutral decals only (CliffStone/face decals look square on the
  ground). Round 3: map-local `MI_OVK_Cliff` / `MI_OVK_Water` / `MI_OVK_DeckConcrete` in the map's data folder, cliff
  gaps + sunk faces, rock behind the lip, heap +8 m, river boulders, rim woods 481 trees, depot pad. Final: cliff dust
  down, ford wet band + staggered caps, depot two-track, start footpath, the wreck Blueprints' own crater decals hidden
  on these two instances (they render as hard rectangles here). Rejected: a continuous river (a lower ford bed made the
  deep channel walkable). Nav unchanged after every round.
- **Open after polish:** straight gorge and the NE wall still reads as one row; stone scatter is even (no slab
  clusters); the heap is a dome; the depot's Soviet fuel tanks read purple and the drums blue; two logs stand on end
  (BP_Cover_Log on slopes); the player-start and strength-slot quads in the editor shots are editor-only (hidden in game).

- **Round 4 (2026-12-08, owner: "more sculpting; probable expansion areas with radixite craters and the oxide and yellow
  oxide layers with their metal; a few more small paths that lead to POIs; it is still too empty"):** data
  `Source/Tools/FieldMaps/ovk_r4_data.py`, sculpt + paint `ovk_r4_terrain.py` (hooked into `ovk_terrain_gen.py`, flag
  `R4`), editor step `ovk_r4.py` (labels `OVK_R4_`, folder `OreViadukt/R4/`), launcher `ovk_editor.sh` (own GPU editor,
  command folder `Saved/FieldMaps/cmd`). Pre-round terrain + actor dump + umap backup in `Saved/FieldMaps/OreViadukt/r4/`
  (`terrain_pre_r4/`, `dump_pre.json`, `backup/`); removed dressing in `r4/removed.json` (47 actors, 65 stones/tufts).
  - **Sites** (from a free-space scan of the layout and the real actors): **A Rotkessel** (-5500, -14800), contested basin
    on the SW plain: 52 m floor 1.5 m under the plain, a ring ridge +3.8 m with three gaps (to the main road, the
    trestle track and Erzrolle; HeavyTank drives each one straight, 36 m test path, no detour) and two steep rock ribs (NE, W; not walkable). **B Haldenterrasse** (20950, 16850), the
    player's natural 100 m N of the start: terrace +4.5 m with ramps N and S, a knob +7.5 m ESE with the
    `BP_OreLookoutTower` (yaw 0; a capturable lookout: fog reveal + convoy warning, no mission setup needed). **C Ostmulde** (-4350, 25150): bowl -2.5 m under a rounded ridge (+5..8 m) on its E side,
    `BP_OreHeapStation` (capturable forward drop-off) on a level pad at the ridge foot. **D Steinbruch** (-13750, -27050), the enemy's natural 120 m N of the director:
    bench under an arc of quarry face (4.8 m, steep) with the hill behind, `BP_OreBaseA_NissenShed` on a level pad. **E Erzrolle**
    (4950, -16550): spoil knoll +3.5 m with `BP_OreHeapStation_Erzrolle` and a little ore. Rockworks on ridges, knob,
    hill, quarry top and knoll; crushable rocks along the rib feet and the quarry face.
  - **Resources** (stock Blueprints): a `Resource_Radixite_Crater0` in a dug 1.7 m bowl at A-D (its `MainMesh` rim is
    hidden but keeps its query collision: it rendered as a beige donut over the bowl) with Crystal/Crystal_Large/LargePoint round it; red ore
    (Glaskopf, Blutbarren, the _Small/_Smaller Glaskopf) on IronOxide, yellow ore (Katzengold, Gelbguss and their small
    versions) on Ochre, an ochre wash over each floor, rust streaks on the steep parts. Amounts (Crater0 is fixed at 1,600;
    the others re-roll on every load), one typical roll read from the reloaded map: Radixite / metal A 4,580 / 6,775,
    B 2,250 / 4,195, C 4,775 / 3,845, D 2,300 / 3,560, E 0 / 1,645; map total about 13,000-14,000 Radixite and
    20,000 metal added.
  - **Paths** (generator bed + ruts, spline `BP_GroundPathSpline_TwoTrack`; the Footpath tile read as a flat pale strip):
    main road -> A, trestle track -> A, A -> E, trestle track -> E, main road -> B, start -> B, B -> lookout, NE track -> C
    (enters from the W, no hairpin),
    trestle track -> D, main road -> buried Luchs, main road -> buried StuG, main road -> Wespe.
  - **Guards:** no round-4 height change within 14 m of the main road or 7 m of the round-3 tracks/ramps (0 cm on every
    route point); gorge walls, deck pads, ford and deep-river checks unchanged (`terrain/check.txt`, r4 lines added).
  - **Checked (own editor):** convoy drive path 1269 m with 17 deck points, branch 218 m, route problems none, the round-3
    nav table unchanged; `ovk_r4.nav_sites()`: every new ore/crater reachable by Character, MediumTank and HeavyTank
    from the HQ or the director (cross-map queries partial as before: Recast node budget). Saved 42.5 -> 45.0 MB, reload
    kept 104 `OVK_R4_` actors and the hidden crater rims. Re-seat matches instances by position (dump indices shift
    after the site clearing); QA: all 6 actors and 95 instances on changed ground within 5 cm of their new height.
    Shots `polish/r4/` (`sheet_r4_sites.png`), close looks `polish/r4e/` (`r4c_*`), `polish/before_after_r4_top.png`.
    One capture taken right after a save showed square stair steps on the landscape; traced heights matched the
    raster, and a re-shoot and the reloaded map were smooth: re-shoot before suspecting the terrain.
  - **Reload check (fresh editor, no apply):** 104 `OVK_R4_` actors, Crater0 rims hidden with query collision, lookout
    yaw 0; after RebuildNavigation, Character and MediumTank reach the lookout knob, the shed, and the drop-off points of
    the C and E heap stations (from the HQ or the director).
  - **Not run:** a play test (owner tests); harvesters on the new fields in game.
- **Round 4b (2026-12-09, owner: "make sure the paths connect" at the E chute and the viaduct NE end; "a few more small
  groups of crushable red and yellow trees with the oxide below them"):**
  - **Joins** (`ovk_r4.fix_joins()`, part of `apply()`): `OVK_Road_Main_E` turned ~93 deg within 25 m of the deck end, so
    its 16 m tiles pinched into a square patch and the branch track only touched the outer gravel edge. It now leaves
    the deck along its axis and bends on a wide Bezier inside the flat road bed (re-sampled at 12 m like the rest);
    `OVK_Road_branch_track` starts on that centreline. Both E paths meet 10 m in front of `BP_OreHeapStation_Erzrolle`
    and the A path runs on to 2.5 m short of its drop-off point; new spur `C_station` across the bowl floor to the C heap
    station's drop-off; the D track turns at its 25 m point to the Nissen shed (its old end sat 3 m from a crystal);
    `B_hq` stops 6 m short of the south-ramp crystal.
  - **Trees** (`R.TREE_GROUPS`, `ovk_r4.place_trees()`): 8 groups (4 red, 4 yellow) of 4 trees on open ground from a
    free-space scan; red = RustSpruce 8 m, Survivor 9 m, RustLog 7 m (+ RedBroadleaf 15 m / RustSpruce 16 m), yellow =
    OchreLarch 7 m, OchreBirch 8 m, OchreSnag 5 m (+ OchreLarch 15 m); 15-16 m trees (heavy-tank crush only) in half the
    groups. Each group stands on a 13.5 m IronOxide or Ochre patch with a thin rim of the other colour.
  - **Checks (-nullrhi editor):** convoy drive path 1269 m / 17 deck points, route problems none; every new deposit and
    every POI (lookout knob, shed, C and E drop-offs) reachable from the HQ or the director; seating QA clean; saved
    45.2 MB with 137 `OVK_R4_` actors. Live spline geometry over the painted layers:
    `Saved/FieldMaps/OreViadukt/polish/r4g/joins.png`. In-engine shots not taken (GPU memory held by other editors).
  - **Tooling:** `ovk_editor.sh` defaults to `-nullrhi` (`gpu` argument for captures); `ovk_r4.safe_spawns()` routes
    spawns through `MissionMapTestLibrary.map_test_spawn_actor` (EditorActorSubsystem spawns crash -nullrhi editors).

## 5h. Second field map: Field_BerlinKanal (2026-11-25)

Supply-convoy field map in ruined Berlin; the owner picked concept **B "Kanalufer"** from three
(`MapDesigner/ConvoyMaps/Berlin/README.md`, contact sheet `berlin_convoy_ABC.png`) and asked to implement it.

- **Map:** `/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_BerlinKanal`, copied from `ToCopy/RTS_ToCopyMap`.
  680 x 680 m play area, landscape 14 x 14 components (882 m), the Ger_Berlin landscape instance
  `MI_RTS_Landscape_Berlin` (BerlinRubble / Ash / Cobble / Glass / Scrub / Mud), Ger_Berlin's ash-grey light (no
  height fog). Data asset in the folder named like the map: `Field_BerlinKanal/DA_Convoy_Field_BerlinKanal`.
- **Design source:** `MapDesigner/ConvoyMaps/Berlin/convoy_berlin_B.layout.json` (generator `gen_berlin_convoy.py`,
  timings `convoy_timing.py`). **Build tools** in `Source/Tools/FieldMaps/`: `bku_terrain_gen.py` (heights, layers and
  the whole dressing list; reach checks in `Saved/FieldMaps/BerlinKanal/terrain/check.txt`), `bku_map_build.py`
  (editor steps; reuses `wismut_map_build` by retargeting its globals, as `ovk_map_build` does), `bku_nav_check.py`,
  `bku_editor_server.py` + `bku_cmd.py` (own command folder `Saved/FieldMaps/cmd_bku`). Request scripts used:
  `Saved/FieldMaps/BerlinKanal/r1..r5`.
- **Terrain:** a 24 m canal runs W-E through the middle in a 4.2 m deep channel; the quay walls are 63-65 deg (no agent
  walks in), DBK concrete quay-wall modules on both banks, water planes at -1.5 m. The three crossings are **earth dams
  flush with the banks** (plain landscape navmesh, no drivable mesh): the **road bridge** (20 m, the main road), the
  **freight-line bridge** (11 m, W), the **lock footbridge** (5 m, E) with `BP_NavBlocker_VolumeBlockTanks`.
  Concrete deck tiles (no collision) and 84 cm parapets (block) sit on the dams, concrete facings on the dam sides; the
  road bridge crosses the canal at about 50 deg, so its deck, parapets and facings are sized per strip from where the dam
  meets each bank (up to 24 m from the bridge centre), and the quay walls stop at the dam on both banks.
  A +4 m freight-line embankment NW, the +10 m Truemmerberg with the flak battery NE, rubble mounds and craters.
- **Dressing:** 368 destructible Ger_Berlin ruin-kit actors (`BP_BerlinRuin_E1/E2/E4-E7/B5`, tint + soot per actor) on the
  drawing's blocks, facing their streets, kept 14.5 m from the main-road centre line (flank escorts drive 9 m off it);
  478 backdrop ruins as instanced meshes in the camera margin (none on the road's run-out past either edge); footprint skirts under every ruin; rubble heap cover
  and dead trees (`BP_BerlinCoverHeap_*`, `BP_Scorch_Dest_Dead*`, willows on the canal banks); three Berlin cover pieces
  at every ambush spot; freight-line rail panels; crater and debris decals; freight-yard and battery props.
- **Convoy:** `BKU_Convoy_Route` (AEnemyConvoyRoute, RouteId `BKU_Convoy`, 39 route points from 5 m inside the N edge to
  5 m inside the S edge, both road-bridge ends forced, Start On Begin Play off, FirstConvoyDelay 60 s, Repeat Once,
  owner 2). No stop and no hunters (concept B).
  - **Branch:** Ammo trucks turn off at the north bridgehead, 272 m along the north quay to the flak battery's ammo
    bunker at the hill foot (`BKU_Marker_BranchDest`).
  - **Ambush zones:** two (north-bank straight and the south-bank road), radio post `BKU_Radio_Funkbude`
    (`BP_OreRadio_Funkbude`, owner 2) at the north bridgehead.
  - **Definition** `DA_Convoy_Field_BerlinKanal` = `DA_Convoy_VehicleParts` with the column [ZilAmmo, ZilAmmo (cargo
    Ammo), ZilAmmo, ZilAmmo] (the definition's own cargo stays VehicleParts, so only the Ammo trucks branch); every truck
    is calibrated 1372 cm/s, so the pace is **686 cm/s**, the design pace.
- **Director** `BKU_Site_Director` in the freight yard (N): `ArmySettings.ConvoyRoute` = the route; **TestContext** =
  division operation, SovietSupplyConvoy, 6 trucks. Five strength slots (`BKU_Strength_*`): MG bunker at the north
  bridgehead [Bunkers], Bofors on the flak hill [AA], light AT minefield on the south quay [Minefields], dome bunker
  garrison in the warehouse [strength 50 %], ZiS gun bunker by the rail bridge [strength 25 %; moved 12.5 m off the
  freight line, where the drawing had it].
  `UDestroyEnemyItemSiteMission` in the mission manager.
- **Checked (build editor, 2026-11-25):** route drive path reached, 911 m for 912 m of control points, 4 path points on
  the road bridge; ammo branch reached, 272 m. Every nav agent reaches all five ambush spots from the HQ (77-300 m),
  the battery (321 m) and the director (540 m). With the project's nav filters the lock footbridge is infantry only
  (Character 42 m across; every tank filter detours 274-280 m over the road bridge). A reload of the saved map confirmed
  the route, branch, radio post, director route + TestContext, slots and mission (28 MB, nav rebuilt before the save).
- **Not run / not seen:** a play test (owner tests) and any render: ruin facing, quay-wall and parapet orientation, the
  water and the ground in `-game` (landscape SRV cap) rest on the kit conventions only, no screenshot was taken (VRAM was
  too full with two editors open). Flank escorts on the road bridge (9 m off centre, parapets at 9.9 m; flank squads at
  14 m are off the dam) are a play-test item: the drive path only proves the trucks cross.
- **Field battles:** no `UEnemyItemSiteProfiles` yet (same as Wismut and Field_OreViadukt).
- **Owner step:** add the map to the world controller's `HandmadeFieldMaps` (world controller Blueprint defaults,
  World Campaign|Operations).

### Polish rounds (2026-11-26/27, per `MapDesigner/ConvoyMaps/POLISH_ROUNDS.md`; uncommitted)

Three rounds with an adversarial Opus (high) review after each, then a final quick-fix pass. Everything is under
`Saved/FieldMaps/BerlinKanal/polish/`:
- shots `r0`, `r1`, `r1b` (r1 re-shot with the full renderer), `r2`, `r3`, `final`;
- reviews `critique_r1..r3.md`;
- runners `apply_r1..r3.py`, `apply_final.py`;
- `berlin_kanal_polish_before_after.png`.

**Tools:**
- `bku_polish_gen.py <round>` writes the decal/POI data `BKU_polish_r<N>.json`. It fails the round if any named scene
  places fewer pieces than its minimum.
- `bku_polish.py` (`apply(rnd)`) spawns the data, plus Ger_Berlin post/sun via `step_post`.
- `bku_shots.py` takes the far views and the `g_` set (50 m arm, as the game camera). The top view is an EXR scene
  capture, converted by `bku_tonemap.py`.
- `bku_contact_sheet.py` builds the before/after sheet.

**Look:** Ger_Berlin's light and post (sun 3.4, smoke-pall light function, 70 m shadow distance, exposure 0.7-1.0,
saturation 0.86, no fog). Real shadows only show inside 70 m, which is why the `g_` set exists.

**Round 1:** about 1,500 decals (Ger_Berlin rubble atlas, cracks, craters, puddles) and 220 props. Quay coping. The
review found the props unreadable from the RTS camera and that the coping and deck edits had made the canal worse.

**Round 2:**
- Block plateaus, a 30 cm road sink, shelling lines and a smoothed Truemmerberg.
- Ruin plots and a warehouse court.
- Rubble fans at the ruin feet, furniture debris, road-edge poles, ruts, puddles.
- Named POIs with the minimum gate.
- Layers repainted: cobble road with gutters, ash yards, scrub.

**Round 3:**
- Deeper craters; berg crown.
- Tram depot (fenced yard, rails, sheds, wrecks); quay Flak 88 nest (abandoned gun); battery ring.
- Bridgeheads (Soviet U-nests, hedgehogs, a car pile-up); lock hedgehogs.
- Ruts across the road bridge; Ger_Berlin smoulder and smoke-pall FX.
- Darker one-piece bridge deck; quay walls re-seated; water lightened.

**Final pass (critique_r3 quick fixes):**
- Depot flattened (kept out of the block plateaus), rails stop 3 m short of the firewalls, vehicles parallel to the
  fence, fences with one gate per side, shed facades.
- Canal water about 2x lighter with the material's own contact foam off (the north-wall "foam" ribbon).
- Bridge deck in 4 strips, each over its own span.
- Quay nest pieces pushed clear of the gun's bounds.
- Two closed battery pits held 6.5 m clear of the branch road.
- South-bridgehead heaps, debris bed and a half-house.
- Rubble heaps at the lock mouth.
- Feathered road edge, broken gutter, cobble branch road with its own gutter, main-road paint to the map edges,
  ballast under the sidings.
- Yard barrels off the carriageway.
- New cameras on slot_2, battery_dest, amb_bend, amb_bridgehead and amb_weir.

**Checks after the final pass:**
- Drive path main 911 m over the road bridge (11 points on it), branch 272 m, route problems none.
- Every agent reaches all ambush spots, the battery and the director.
- Lock with the tank filters: tanks detour 303-308 m, Character crosses in 42 m.
- director -> exit is PARTIAL for every agent (Recast search budget; the split legs are complete, unchanged since the
  build).

**Left open (owner):**
- The depot is 75-116 m from the HQ: relabel the start, or accept it outside the 60 m radius.
- Should the battery's ammo bunker be a real pit mesh (Flak 88 bunker)? The battery pits still read untidy.
- Steeper street shoulders; the crater on the freight line.
- Warehouse court rework and the exit-bend block remix.
- Coping texture.
- The rail bridge stays a dam; the lock has no gates.
- The NW/SW quadrants are open field against Ger_Berlin's continuous grid.
- The map edge and horizon skirt were never shot.
- `POI_BridgeN_Sandbags_-1_0` sits 8.7 m from the branch centre (the drive path still passes).

### Round 5 (2026-12-07): church, graveyard, lanes, rubble hill, decals

Owner asked for: more decals; a floating-object QA; a church and graveyard where the ring of half-house ruins stood
(picture 1, view `P1_y90`); small roads on new spline lanes whose textures contrast with this map's pale ash ground,
connecting properly to the roads; a realistic hill in the open ground (picture 2, view `C_y0`); three improvement
rounds with an adversarial critic. Work ran in a throwaway editor (own bku server), never the shared one.

**Tools** (all in `Source/Tools/FieldMaps/`):
- `bku_r5_gen.py`: offline terrain patch and data. Church pad (crater dents, ash drifts on all four walls, gate mud
  fans, a yard paint edge that leaks 1-3 m past the walls), the rubble hill, the lane definitions (`LANES`) and lane
  beds. It calls `bku_r5_place.py` for every actor, decal and lane, and writes `Saved/FieldMaps/BerlinKanal/r5/BKU_r5.json`.
- `bku_r5.py` (in the editor): `apply()` runs clear_own, clear_site, terrain, reseat, push_clear, place_actors,
  place_decals and place_lanes. `qa_final(tag)` box-tests every actor and confirms floaters by the lowest vertex
  over 50 cm cells (> 12 cm). `cap(tag, game=True)` takes scene captures (`take_high_res_screenshot` stopped saving),
  tonemapped by `bku_tonemap.py`. Never use `fix_rims`: it sank good props.
- `bku_lane_build.py` + `D:/Blender/BlenderProjects/BlenderTanks/GroundPath/gen_berlin_lanes.py`: textures, MIs and
  `BP_GroundPathSpline_BerlinSett` (7 m basalt setts, granite kerbs) and `_BerlinTrack` (5 m mud track) in
  `Blueprints/Environment/Splines/GroundPath/BerlinLane/`. After any reimport set `never_stream` on the six textures,
  or the shots come out blurry.

**What is in the map:**
- Church (`Blueprints/Environment/Berlin/Church/`, scale 0.85): roofless nave, tower with its north door facing the
  street gate, debris beds wedged in the shaft at ~45% height and fitted inside the walls. Two pier rows with three
  broken (stump, fallen shaft, drum), rubble collars, spire and nave rubble, wall heaps. Pier and gravestone meshes have
  no vertex colour (M_BerlinRuin reads them as fully dusted), so they use `MI_Church_PierBrick` and
  `MI_Church_GraveStone` (dust/soot down; stones on the plaster branch, grey-ochre).
- Graveyard: walls with four gates, 200 stones in rows (20% leaning, 10% toppled, craters blown through the rows), a
  family-plot row, dead trees off the walls, crater decals.
- Lanes: Kirchgasse, SideN (runs on to the branch road), SideN2 (service track along the embankment to a level
  crossing), QuayN (to the quay rail's ballast toe), SideS (level crossing), SideS2, SideS3 (split by a trench).
  Parents are drawn above branches; ends are
  fitted to the painted road edge or the parent centreline. A mud spill across each mouth breaks the parent's kerb,
  tracks carry mud onto setts, and free ends get a mud fan. One shell hole (crater, soot, brick spill) per ~60 m of
  setts. No manhole or torn-sett stickers (they read as pale polygons). The texture's tar trench band is off: the
  ribbon resets V on each 14 m spline segment, so it showed as a dark bar every 14 m.
- Rubble hill (reworked after round 3, when the 6.5 m version still read flat from the 50 m game camera): lopsided,
  peak 9.8 m, a 35-40 degree scarp facing the back road and a 1:6 tail, second knoll, gullies, three dug craters. Paint
  is an olive weed/scrub cover (Truemmerberge greened over) with rubble patches, plus a hillshade baked against
  Ger_Berlin's sun (yaw -120, pitch -48). The level's strong sky light flattens real shading, so the shaded scarp is
  painted mud/rubble and the lit side lighter. Nine earth-tinted brick heaps lie tilted with the slope
  (`Placer.slope_tilt`). Three masonry blocks sit in the scarp face, five dead trees stand off the crater lips, and a
  foot trail with one switchback leads to a sandbag post on the crest.
- Decals: ~640 placed in round 5 (church, hill, lanes, clustered spills from ~45% of the ruins).

**Critique rounds** (`Saved/FieldMaps/BerlinKanal/r5/critique_r5_1..3.md`, shots `r5/shots/a0..a4`, junction sheets
`a*j_sheet.png`):
- Round 1 -> 2: hill rebuilt asymmetric (was paint rings), straight brick pier rows, craters dug, stones darkened and
  knocked about, footpath removed, branch lane extended into the curve.
- Round 2 -> 3: tower fill moved inside the shaft, piers brick, hill paint confined to the scarp, graveyard drifts /
  gate mud / crater rims, stain decals removed, transverse bars removed, junction mud, lane ends run to rail/quay.
- Round 3 (scores church 6, lanes 6, hill 5, decals 5, floating 6) -> final: the freight-line embankment no longer
  stops dead (it dropped 4 m in 10 m with rail piece 28 hanging over the cliff, a pre-round-5 fault). A fill wedge
  (`bku_r5_gen.rail_ramp`) now carries it down, and `bku_r5.rail_ramp()` pitches the rail pieces onto it. `bku_r5.clear_lane_decals()` removed 25 older pale paving/plaster/crack decals that projected onto the new
  lanes (the "octagon stains"). QuayN stops 5 m short of the quay coping with a dirt apron. The wrecked wagon (WreckTrain_0)
  is excluded from the lane push.
  New dead trees keep 10 m from other trees and 5.6 m inside the churchyard walls. Old dress trees pushed off lanes
  (`bku_r5.separate_trees()`) keep 8 m from trees and 5 m from buildings. The hill rubble is 9 earth-tinted brick
  heaps instead of 18 loose blocks. Stones are less regular, the spire cone is sunk and the pier collars are bigger.
- Final critique (`critique_r5_final.md`: church 7, lanes 6, hill 7, decals 6, floating 7) -> f5. Its four must-fixes:
  (1) the raised freight line showed a seam strip where the track's ballast overhung the side slope; the whole raised
  crest is now widened to 4.7 m each side of the track centre (fill only). Each cell takes the height of its *nearest*
  rail sample: taking the maximum let uphill samples on the ramp bury the lower track by up to 70 cm. (2) SideS now
  crosses the freight line at grade 2.6 m past the track centre (the wagon is clear of it). (3) Hill heaps stand only
  where the slope is under 15 degrees and are sunk 30-45 cm, so the scarp no longer slices them. (4) Ramp: piece 28 stays flat
  (the old crest runs on ~5.5 m past its pivot) and pieces 29-32 carry the line down 4 m over 39 m.
- Critique f5 (`critique_r5_f5.md`: church 7, lanes 5, hill 6, decals 6, floating 6) -> f7:
  - Ramp ties were buried: the rail pieces are rigid 9.8 m chords, so on a smooth curve they dipped 14 cm into the
    convex top and floated over the concave foot. The ramp ground is now piecewise linear between the piece pivots
    (`RAMP_KNOTS`, read by both scripts). The "two overlapping track pieces" were these half-buried ties: there is
    only one track instance set.
  - Level crossings hid their rails: the rail head is 24 cm over the ground (mesh top +59, pivot -35) and the sett
    ribbon floats 26 cm. `bku_r5.rail_crossings()` lifts each flat piece a lane crosses to 5 cm over that lane's
    ribbon (absolute, re-runnable). SideS's crossing ends 2 m past the centre (just past the far sleepers), with the
    mud fan beyond the rails.
  - SideN2 met the line on the 4 m embankment. It now turns along the embankment foot as a service track (17 m off
    the centre) and crosses where the line is at grade past the ramp foot. A lane end must approach the rail
    steeply: `_fit_end` extends the end along its tangent, so a shallow approach crept 15 m along the line.
  - QuayN cannot cross: the quay rail runs ~2 m off the water. It runs to the ballast toe with a fan over the cut.
  - Hill heaps: the brick heap blueprint has a thin base apron (~3.8 m radius) that lifts out as crescents where the
    ground falls away from its plane. A spot is used only where the ground stays within 35 cm of that plane at the
    rim (heaps sink 45-55 cm), shrinking the heap to 0.6 of its size where needed. Six heaps pass. The scarp masonry
    blocks are earth-tinted and sunk 75 cm.

**Checks (final):** `qa_final` confirms no floating actors (the box test's candidates are all on-ground by vertex).
Drive paths main 911 m / branch 272 m, route problems none, all nav targets reached (director -> exit PARTIAL as
before). Map saved from the throwaway editor. Final shots `r5/shots/f7` (56 views, `g_` = game camera).

**Left open:** the tower's string courses
read pale/cyan, its merlons are regular, and the pier tops are flat. The sandbag post is still orange. The SideS3
trench ends stop at the barricade heaps. The QuayN track texture's verge tufts repeat per spline segment.

### Round 6+ (2026-12-08/09): grounded ruins, row houses with walled gardens, a hill, POIs (uncommitted)

Owner goal: (1) many ruins float (screenshot), (2) place the ruins like lived-in row houses with walled back gardens,
(3) one more area with height, (4) swap small ruin areas for POIs such as a radio tower; 8 rounds. All work was done in a
throwaway `-nullrhi` editor (`bku_editor_nullrhi.sh` + `bku_cmd.py`), and checked by CPU Blender renders
(`bku_r6_render.py`, scenes from `bku_r6.export_scene`) because there was no VRAM for UE captures. Scripts:
`Source/Tools/FieldMaps/bku_r6*.py`; data and renders: `Saved/FieldMaps/BerlinKanal/r6/`.

- **R1, floating ruins** (`bku_r6_gen.py`): the kit's footprint skirts rise 30-40 cm at their edge, so ruins read as
  sitting on trays. The landscape now grows into them. Inside a skirt's coverage the ground comes up to 10 cm under the
  skirt top. From the edge, and from every ruin rim that hangs over bare ground, a 1:2 rubble slope runs down. Roads,
  lanes, rails, the canal and the dams are never raised. The terrain is always rebuilt from the pre-round-6 baseline
  (`r6/pre_r6_*.raw`), so the step is idempotent. Ruins and skirts are *anchored* (labels BKU_Ruin_, BKU_Foot_,
  BKU_R6_Row, BKU_R6_Foot) and keep their z. Every other actor is reseated by the terrain delta (`bku_r6.apply_terrain`).
- **R2-3, row houses** (`bku_r6_rows.py` -> `bku_r6.apply_rows`; preview `bku_r6_rowsplan.py`): each block is now a
  terrace. Houses stand on the street line with party walls, and back gardens are walled with BP_BerlinGarden_*
  (dividers on the party lines, a street wall with a gate every 4-5 plots, breaches). Deep blocks get two terraces back
  to back with a spine wall. The result: 26 double and 19 single blocks, 360 ruins, 768 wall pieces, 104 garden props
  (dead trees with CharOnly nav blockers, heaps). Walls are pitched along the slope (max 12 degrees) and seated so their
  base is inside the 28 cm skirt (`wall_float_qa`).
- **R4, hill** (`bku_r6_features.py`, `bku_r6_dress.py`): a rubble hill SE of the depot, up to 8.1 m, three blobs, with
  a median slope of 18 degrees (max 34). It touches no protected cell. The crest carries a sandbag post facing the
  road, plus LongArc sandbags, heaps, masonry blocks, dead trees and a T-34 wreck.
- **R5, POIs:** the Funkstelle (blk_38, beside the ambush radio post) is the Leitturm relay bunker on a pad, with a
  generator, drums, a guyed lattice mast (SteelTower_007, debris lying north) and a phone-pole line to the Funkbude.
  The Hochbunker (blk_1) is the Zoo radio bunker with heaps, a fallen chimney and sandbags.
- **R6, POIs:** the Tanklager (blk_16) is a fenced fuel yard with two pairs of upright oil tanks (OilTank2 x1.3;
  the PostApo silo read as an open hopper), a barrel rack, a small tank and a container. Its concrete fence has a gate to the street and two panels shot out. The Werkhof (blk_56) has a 17 m
  chimney stump, a water tower, a hall shell with a machine, rubble and a gated fence. `bku_r6_poi.py <tag>` writes
  `poi_<tag>.json`; `apply_pois(tag, "remove")` clears the block. `bku_r6_gen.py all --features r10` builds the pads
  from every poi file (`same_as` shares a pad's z). Then `apply_terrain`, `apply_pois(tag, "place")` and
  `place_poi_decals(tag)` (tracks from the gates, fuel/soot stains, cracks, scrap; the house-rubble decals inside the
  fuel yard are removed).
- **R7, seating and nav:** `seat_props()` vertex-seats every heap, sandbag, masonry block, wreck and debris bed on the
  map. It fits a least-squares ground plane under the mesh's bottom vertices, tilts the prop to it and sinks it. Props
  that stand on a mesh (church collars, battery sandbags) are left alone. Never re-seat the church tower-shaft fills or
  the bridge/lock heaps, which stand on meshes. Dead trees only sink (90th percentile). Two on 33-35 degree slopes are
  tilted 12 degrees. `garden_access()` checks every walled garden: all 104 reach the road on the Character navmesh.
- **R8, floating (second pass):** the first R8 sweep still flagged 42 actors, so the float test and the terrain were
  redone.
  - Metric: `under_float` / `_cell_gaps` measures the true underside. That is the lowest vertex per 25 cm ground
    cell, counted only where that vertex is within 40 cm of the mesh's own bottom, so overhang undersides (wall caps,
    breach notches, drum hoops) do not count. Ruins are also checked offline against the landscape OR their skirt
    surface (`bku_r6_support.py <scene>`), because skirts have no collision and an engine trace cannot see them.
  - Fixes:
    - The terrain export now covers the whole landscape. The old crop of +-400 m left the border skirts without
      mounds (83 skirts hung up to 1.9 m).
    - A slope-limit pass round every skirt fills the 1-cell pits between overlapping or ring-shaped skirts.
    - `rim_tips` lifts the landscape vertices under ruin-apron tips that reach past their skirt (63 B5_CornerL
      corners, one 25 cm cell 30-45 cm up).
    - A debris bed and its skirt were moved 1.5 m off a road edge. One backdrop debris bed over the border road was
      removed.
    - The broken _B garden walls were turned 180 degrees where that puts their fallen chunk on the uphill side.
    - Dead trees: BP_Scorch_Dest_DeadTree / DeadWillow re-roll mesh yaw and scale (0.8-1.2) in their construction
      script (unseeded), so `seat_trees_worst()` grounds each tree for its worst variant.
  - Result, from a fresh load (twice, so the trees re-rolled):
    - 420 ruins: worst base gap 13.5 cm, none over 15 cm (offline support check: worst 10.5 cm).
    - 814 skirts: worst edge 18 cm, at single corner vertices.
    - 1133 props, walls and trees: none with base cells over 25 cm. The worst are garden walls at 24.6 cm, inside
      their 28 cm skirt.
  - Backdrop ruins are now in the rim-tip lift too. Backdrop courtyard E2 #0 (with its skirt) moved 6.4 m north,
    off the border road. Per instance, all 567 backdrop ruin instances have no base cells over 25 cm.
    (`base_float`/`under_float` on a whole HISM actor applies only the component transform, so the 4.2 m
    "Backdrop_E1_CornerTower" reading was an artifact.)
  - `base_float`/`under_float` now place instanced meshes per instance (`_comp_tfs`). The 16 garden walls and piers
    that the band metric still flagged were sunk 1-16 cm. Two border backdrop skirts (StubHeap_0 #44 with StubRing_A
    #6, and the courtyard) moved a further 1.5 m off the border road.
  - Final gate (fresh load, 2026-12-09):
    - original band metric: 0 of 1584 flagged;
    - 440 ruins incl. backdrop: worst 13.5 cm;
    - 1173 props, walls and skirts: no base cell over 25 cm (worst 24.7);
    - tree worst-variant sink needed: 0;
    - routes pass; all gardens open.
  - director -> exit is PARTIAL at the project's DefaultMaxSearchNodes = 2048 (DefaultEngine.ini). The same full
    `bku_nav_check.run()` in an editor launched with
    `-ini:Engine:[/Script/NavigationSystem.RecastNavMesh]:DefaultMaxSearchNodes=16384` gives complete paths for all
    four agents (824-832 m). So it is the A* node budget, not the map. Owner picked 4096 (DefaultEngine.ini, 2026-12-09):
    the three tank agents then complete (824-832 m); Character is still PARTIAL (754 m). 6144 and 8192 complete all four.
    Owner then chose to keep 4096 and path in steps instead: `FRTSNavigationHelpers::ContinueSearchLimitedPath`
    continues a path the node budget cut short with further searches from its end (max 6, each must gain 1 m), in
    `AAISquadUnit` / `AVehicleAIController` (tanks via Super) `FindPathForMoveRequest` and the squad group path
    (`ASquadController::GeneratePaths_ExeQuery`); a path observer redoes it after navmesh re-plans. Checked on the map
    with `URTSStagedPathTestLibrary::DescribeStagedPath`: Character director -> exit 754 m partial -> 825 m complete,
    2 searches, no jump between stages. `bku_nav_check.run()` now reports staged paths: all routes complete at 4096.
    `bku_editor_nullrhi.sh` passes `$BKU_EXTRA_ARGS` for such runs.
  - Final renders: `r6/cpu_fin_{o,r,h}.png`, `cpu_poi6c_a.png`, `cpu_cl_a.png`, `cpu_cl2_{c,d}.png`.

**Checks (fresh load):** drive paths main 911 m / branch 272 m, route problems none. Every `bku_nav_check` target is
reached; director -> exit is PARTIAL as before. All four agents reach the Funkstelle, the Hochbunker, inside the
Tanklager, the Werkhof's south yard, the hill crest and its west shoulder. The hill summit blob is infantry-only (tanks
PARTIAL or no navmesh there). The Werkhof's north half is the hall shell and a heap, nav-blocked like every ruin.

**Trap:** `bku_r6.save()` used `save_packages(only_dirty=True)`. Transform-only Python edits (seating) did not always
dirty the level, so they were silently not saved. It now forces the save. Verify a save by reloading the map.

**Trap:** never judge floating by vertices within a band of the mesh bottom: thin parts' top faces read as
floating. Never seat a randomising blueprint (dead trees) against its current variant.

**Trap:** do not test reachability with long HQ -> target `find_path` queries. Past about 400 m, Recast runs out of
search nodes and returns PARTIAL even when the target is open. A first pass removed 25 garden walls because of this,
and they were restored by reloading the map. Test with short paths to the nearest road point instead
(`garden_access`).

**Left open (owner):** play test of the garden walls (they block light vehicles by design, so infantry gets cover lanes),
decal orientation (tracks) and the gate leaves (3.4 m in a ~9.5 m fence slot) are unchecked in-engine because
there are no lit shots yet (CPU renders only).

### Round 7 (2026-12-09): spacious row houses, garden archways, burning ruins, footprint decals (uncommitted)

Owner, two screenshots: make the ruins more spacious so infantry can move inside, add archways into the gardens, make
the gardens bigger (both areas), add more fires with the Berlin fire sound, and add ruin footprint decals.

- **Generator** `bku_r7_rows.py pre_r7 r7b --seed 7 --blocks_from r3` (offline, writes `r6/rows_r7b.json`; r7a was the first pass). Changes
  from round 6:
  - each block has its own RNG;
  - a 4-6 m alley between neighbouring houses;
  - B plots are 15 m deep, and two thirds of them have an open floor (skirt plus a small heap instead of the
    nav-blocking B8 debris bed);
  - E5/E7/E4 shells are scaled up to 1.15 in plan, and E5 is weighted up over E7/B7;
  - half the B5_CornerL corners become gutted E5 shells (`CORNER_SHELL_P`). B5 is a solid rubble mass with one
    63 m2 nav box, and r7a (corners unchanged) left house interiors no roomier than r3;
  - mostly one terrace per block, so the gardens run from the house backs to the far street;
  - a divider on every other party line only.

  Plan check: `bku_r6_rowsplan.py`, where arches show as blue bars.
- **Archway** `SM/BP_BerlinRuin_G1_GardenArch` (RuinKit; Blender `BerlinRuinKit/Model/GardenArch/gen_garden_arch.py`,
  builder entry `G1_GardenArch` in `ruin_blueprints_build.py`):
  - 4 m wide with a 2.4 m passage: infantry only (all 68 pass on the Character navmesh, 0 on LightTank);
  - only the two piers carry nav boxes;
  - its death sinks it 90 % (stubs 42 cm).

  There are 68 archways, on alley mouths (60 %) and garden-street gates (about 50 %). They are seated level (no pitch;
  base at most 20 cm over the lowest ground). Two with more than 55 cm of rubble in the passage were taken out
  (open gaps). That edit and the r7a east-edge arch swap are not in the rows JSON, so a re-apply brings them back.
- **Decals** `bku_r7.place_decals`:
  - 323 footprint decals (map-local `Field_BerlinKanal/Footprint/MI_BKU_Foot_*`: slab under solid houses,
    floor-plan trace under open shells, wall-base soot, grit apron);
  - 586 rubble decals (MI_BerlinRubbleDecal);
  - the old rubble decals inside the rebuilt blocks were removed, and the skirts take no decals.
- **Fires** `bku_r7.place_fires`: 18 NS_BerlinAtmo_Fire_Ruin with a flicker light. 13 of them have an S_BerlinSpot_BusFire
  loop (Att_BerlinSpot, silent at 70 m).
- **Terrain:** `bku_r6_gen.py` rebuilds from the pre-round-6 baseline, and the 10:45 map's hill/feature state could not
  be reproduced (a full regen lowered the hill by up to 4.7 m). So `bku_r7_terrain.py` blends:
  - the saved map's landscape (exported with `RTSShortsLandscapeLibrary.ExportLandscapeRegion` into `r7/old_*.raw`)
    everywhere;
  - the regenerated mounds and paint only inside the rebuilt blocks, plus 4 m, eased over 8 m;
  - `r6/applied_height.raw` set to the old raster before `apply_terrain`.

  Map-wide against `dump_pre_r7`: 0 protected pieces moved (TowerShaft, bridge, lock, wedge, quay, weir, church);
  the 240 other moved actors moved exactly by the ground change. 14 furniture props on new slopes beside the blocks
  were sunk (`fix_under`).
- **Checked (throwaway editor, after a reload of the saved map):**
  - House interiors (`interior_access`, Character navmesh): mean walkable 0.144 -> 0.298; houses with at least 25 %
    walkable 84 -> 124, with at least 50 % 31 -> 43. Free floor inside houses (geometric) 6150 -> 8010 m2.
  - Character navmesh covers 73 % of the rebuilt block area (geometric ruin-box estimate 58 % r3 -> 66 % r7b).
  - 68/68 archways pass in a short path; 0 gardens sealed.
  - `bku_nav_check` reaches every target for all agents.
  - 0 garden walls over the skirt; 0 row ruins with floating base cells.

  The 58 remaining B5 corners stay solid by design. E5 shells and open B plots are about 50 % walkable inside.
- **Shots:** CPU clay renders only (`r7/cmp2_a.png`, `r7/cmp2_b.png`: r3 left, r7b right); the shared GPU was at 9.8/12 GB.

**Left open (owner):**
- in-engine look of the footprint decal tone, the fires and the archways;
- blk_35 and blk_40 have only a street wall (too shallow for a terrace).

## 5i. Third field map: Field_DesertFelsentor (2026-11-26)

Supply-convoy field map in the orange desert. The owner picked concept **C "Felsentor"** from three
(`MapDesigner/ConvoyMaps/Desert/README.md`, contact sheet `desert_convoy_ABC.png`). It was worked out in
`MapDesigner/ConvoyMaps/Desert/MapC/MapC_Design.md`, and the owner then asked for it to be built.

### Map and sources

- **Map:** `/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_DesertFelsentor`, copied from `ToCopy/RTS_ToCopyMap`.
  - 700 x 700 m play area.
  - Landscape 14 x 14 components (882 m) on Ger_FirstMission's `MI_RTS_Landscape_DesertPaintable`, with six layers:
    Sand, DesertGravel, DesertRockDark, ScorchSandyStone, Weedy, ScorchConcrete.
  - Data asset in the folder named like the map: `Field_DesertFelsentor/DA_Convoy_Field_DesertFelsentor`.
- **Design source:** `MapDesigner/ConvoyMaps/Desert/MapC/convoy_desert_C_final.layout.json` (`gen_mapc.py`).
  - Timings and checks come from `convoy_timing.py` and `mapc_checks.py`.
  - The terrain comes from `mapc_terrain_gen.py`, written to `Saved/FieldMaps/DesertFelsentor/terrain`, with the
    nav-slope checks in `check.txt`.
- **Build tools** in `Source/Tools/FieldMaps/`:
  - `dfs_dress_gen.py`: the dressing list.
  - `dfs_map_build.py`: the editor steps. Like `ovk_`/`bku_map_build` it reuses `wismut_map_build`.
  - `dfs_nav_check.py`: queries each nav agent with the project's `RTS_NavFilter_*Tanks` filters.
  - `dfs_editor_server.py` + `dfs_cmd.py`: the command folder `Saved/FieldMaps/cmd_dfs`.
  - Requests are in `Saved/FieldMaps/DesertFelsentor/r0..r6`.

### Terrain

- The Felsriegel ridge crosses the map W-E: 12 m, 50 deg faces, and a jagged 16 m crest that is never walkable.
- Three gaps cut it to 0 m:
  - the **Felsentor canyon**, 24 m, the road;
  - the **east pass**, 14 m;
  - the **goat slot**, 7 m. `BP_NavBlocker_VolumeBlockTanks` makes it infantry only.
- The **Adlerhorst** is a 12 m pad set 4 m below the crest, reached only by a 12% ramp from the south.
- Other ground: dunes north, a dry-lake salt pan SW, a dead oasis SE, and a gravel start flat.
- The road band is levelled for 13 m either side (max 0.9 deg).

### Dressing

- **Main road:** `BP_RoadSpline` with Ger_FirstMission's `SM_Road_2_Spline` and `MI_ScorchRunWay_Center_HeavySandStorm`.
  The asphalt is 10 m wide; the gravel shoulders make up the 16 m road.
  - 34 points, every 35 m.
  - No collision: units drive on the landscape.
- **Tracks:** three two-track paths.
- **Rock instances:** 436 desert rock kit instances, with no collision, on the crest, the faces and the cut linings.
- **Blueprint actors:** 275 in all.
  - 68 destructible cover rocks: the pass-mouth rock garden, scree and outcrops.
  - Ambush cover: rocks and sandbags.
  - 150 `BP_Desert_Dest_Cactus`, plus oasis bushes.
  - 6 buried-armour and Zil wrecks.
  - The checkpoint: the Ore weighbridge kit and `BP_SandedHouse_Wehe`.
  - The oasis ruins: Kakteenhaus and Mauergarten.
  - The yard props.
  - The radio hut `BP_OreRadio_Funkbude` (owner 2) on the Adlerhorst.
- **Light:** Ger_FirstMission's sun (6, 5500 K, its rotation) with the daylight sky light the other field maps use.
  FirstMission's own dim sunset sky light rendered near black in editor captures.

### Convoy

- **Route:** `DFS_Convoy_Route`, RouteId `DFS_Convoy`.
  - 46 route points, from 15 m inside the N edge to 2 m inside the S edge, with the canyon's ends and centre forced.
  - Start On Begin Play off, Repeat Once, owner 2.
  - **FirstConvoyDelay 70 s.**
  - **Stop:** 40 s at the checkpoint weighbridge.
  - **Ambush zones:** three (east pass mouth, canyon, checkpoint). The radio post is the Adlerhorst hut.
  - **Hunters:** one Mosin squad per truck dismounts 75 m before the canyon. They walk through the canyon and past the
    Adlerhorst ramp foot to `DFS_Marker_HQ`.
  - **No branch.**
- **Definition:** `DA_Convoy_VehicleParts` unchanged: Zil ammo trucks calibrated at 1372 cm/s, so the pace is
  **686 cm/s**.
- **Director:** `DFS_Site_Director` at the enemy start next to the N entry.
  - `ArmySettings.ConvoyRoute` = the route.
  - TestContext = division operation, SovietSupplyConvoy, 6 trucks.
- **Five strength slots:**
  - MG bunker at the canyon's north mouth [Bunkers];
  - Bofors on the Adlerhorst [AA];
  - dome-bunker garrison at the checkpoint [strength 50 %];
  - light AT minefield at the south mouth [Minefields];
  - ZiS bunker at the exit [strength 25 %].
- `UDestroyEnemyItemSiteMission` is in the mission manager.

### Checked in the build editor (2026-11-26)

- The route's drive path is reached: 1144 m for 1146 m of control points, 8 path points in the canyon.
- Every nav agent reaches all five ambush spots from the HQ: 103-273 m.
- Every agent also reaches the director (499-509 m) and the exit (246 m).
- The canyon and the east pass are 84 m across for every agent.
- The goat slot is crossable by Character only. Every tank filter's query comes back partial there.
- The heavy-tank navmesh stops about 5 m short of the edge blockers, so the route start sits 15 m inside the N edge.
- A reload of the saved map confirmed the route, stop, hunters, radio post, director route + TestContext, slots,
  mission, landscape and dressing. 29 MB, navmesh rebuilt before the save.

### Not run, not seen

- A play test (owner tests).
- A usable render. The editor captures came out near black: first with the FirstMission sky light, then not retaken
  after the sky-light change, because a second editor filled VRAM. The look in the editor and in `-game` is
  unverified, including the landscape SRV cap.
- Flank escorts in the 24 m canyon (9 m off the centre line) are a play-test item.
- Hunters spawn from enemy wave supply (default 20).

### Not possible without code or Blueprint

The route has no per-difficulty switch for hunters, so "no hunters on NewToRTS" is not set. Hunters run on every
difficulty.

### Owner steps

- Add the map to the world controller's `HandmadeFieldMaps`.
- Commit.

### Polish rounds (2026-11-27)

The owner asked for three polish rounds, each followed by an adversarial Opus review
(`MapDesigner/ConvoyMaps/POLISH_ROUNDS.md`).

- **Where the files are:** `Saved/FieldMaps/DesertFelsentor/polish/`. Each round's shots are in `r0` (before), `r1`,
  `r2`, `r3` and `final`. The critiques are `critique_r1..r3.md`, with round 3's changes and rejections in
  `changes_r3.md`. The before/after sheet is `Field_DesertFelsentor_before_after.png`.
- **Review grades:** 3/10 after round 1, 5/10 after round 2, 6/10 after round 3, then quick fixes.
- **Captures:** shots are HDR editor captures (`SCS_FINAL_COLOR_HDR` to EXR), tonemapped by `dfs_tonemap.py` with
  geometric-mean exposure and -0.5 EV. Plain editor captures have no eye adaptation and came out near black.
- **Light:** Ger_FirstMission's sun and its sunset sky light (0.4), with no height fog.

What changed:

- **Road**
  - Dual carriageway of two `SM_Road_2_Spline` ribbons, no collision.
  - Points every 20 m, the measured mesh length.
  - Lane offset 6.5 m on the flats (a 3 m sand median) and 4.5 m in the canyon.
  - The terrain has a graded road bed: one long-wave profile, flat across ±13.5 m, blended out to 23 m, never on the
    ridge walls.
  - The gravel GroundPath band is gone. It hid the asphalt.
- **Ridge**
  - Rock-kit instances 35% smaller, in three sizes.
  - Per-map tint `Field_DesertFelsentor/MI_DFS_DesertRock_Ridge`: the RockTint, DustColor and GroundColor of
    `MI_DesertRock` pulled redder and darker. Only the ridge instances use it.
  - The canyon has a rock-free strip along the kerbs.
  - Asymmetric anchor blocks and scree at the gap mouths, kept 17 m+ off the road.
  - The gap walls are painted DesertRockDark.
- **Lake:** a 1.9 m rim step, a dark damp band, a plain-sand bed, a sunk Zil, and dead trees at the shoreline.
- **Checkpoint**
  - The half-timbered house and the grid ground are gone.
  - The boom is lowered across the far carriageway, with no collision and no nav effect.
  - A two-sided gravel yard with tyre-track decals.
  - `Camonet_2`, containers and sandbags.
  - One continuous wire line.
- **POIs and dressing**
  - Burnt T-34s and an IS-3 at the lake shore, a T-34 and a KV as landmarks, tilted wrecks.
  - A pole line on the north leg.
  - A continuous pipeline chain (`RusPipes2` run along its local -Y, one break) with a barrel and container source.
  - 7 cactus groves, oasis tree clumps, crater decals.
  - A Zil wreck at the east pass.
  - 16 Brushify horizon mountains.
- **Terrain:** swells, wind streaks, macro gravel, soft outcrop flanks, a ridge-foot talus apron.
- **Nav after every round:** unchanged. All agents reach every ambush spot. The goat slot is infantry only. The drive
  path is 1144 m.

Still open:

- **The dry lake still does not read from above.** The bed measures the same as the flats. No DesertPaintable layer
  is paler than Sand. A pale or salt layer or decal would need an owner or material decision.
- **The column drives the sand median, not a carriageway,** so the boom is beside its lane. Moving the route onto the
  outbound carriageway is the owner's call: it changes route data and needs a canyon nav run.
- **The road ends just past the borders.** The ends are visible only from low cameras. An 80 m extension sank under
  the edge dunes, which needs a terrain corridor.
- **Terrain at the canyon south mouth** laps over the west ribbon's outer edge.
- **Gap walls** still show stretched texture between the rocks.
- **Buried-armour domes** keep their own ripple direction; they are part of the Blueprint.
- **Road asphalt** is soft and warm in the captures. A PIE or `-game` capture is needed to tell whether that is
  texture streaming.

### Round 6: villages, scorched city, POIs, cacti, hills (2026-12-09)

The owner asked for:
- a few ruined sand villages from the sanded German houses;
- a scorched destroyed city in one corner;
- more POIs, cacti and hill areas;
- four improvement rounds.

Five passes were run: the build, then four improvement passes. Each pass was:
1. generate offline;
2. apply in a throwaway editor;
3. vertex float QA;
4. nav check against a pre-round baseline;
5. save;
6. HDR captures;
7. a written critique that drives the next pass.

- **Files:** everything is in `Saved/FieldMaps/DesertFelsentor/r6/`.
  - Critiques: `critique_r1..r5.md`.
  - Shots: `shots/r1..r5/`, with contact sheets.
  - Checks: `nav_pre.txt` and `nav_r1..r5.txt`, `qa_r*.json`, and `qa_old_r5_*.json` for old actors on changed
    terrain.
  - Before/after top sheet: `Field_DesertFelsentor_r6_top_before_after.png`.
  - Backups of the map, raws and dress files from before round 6: `pre_r6/`.
- **Tools:** in `Source/Tools/FieldMaps/`.
  - `dfs_r6_zones.py`: every zone (hills, drifts, city frame and streets, village houses, POIs, pads, tracks,
    craters).
  - `dfs_r6_terrain.py`: always rebuilds from `pre_r6` (hills, drifts, city plane, pads, craters, paint).
  - `dfs_r6_dress.py`: writes `r6/DFS_r6.json`.
  - `dfs_r6.py` (editor side): clear, terrain reimport, height-delta reseat of old actors, place, decals, qa, nav,
    save.
  - `dfs_r6_shots.py`: captures. `dfs_r6_plan.py`: offline plan render.
  - `dfs_editor_nullrhi.sh`: throwaway editor launcher, `gpu` for captures.
- **Built:** 735 `DFS_R6_` actors and 49 decals in outliner folders `R6/*`.
  - **Brandstadt:** the burnt city in the NW corner, with the Tanklager at its south end and barricades at both
    avenue ends.
  - **Four sand villages** (21 sanded houses): Duenendorf, Oasenweiler, Westweiler, Sandhof.
  - **Five hills.** North: Ostkuppe, Schleifenhuegel, Torhuegel. South: Suedkamm, Oasenkamm. Peaks are 8.8-13.4 m and
    no hill vertex is over 40 degrees.
  - **Ten POIs:** Beobachtungsposten, Feldlager, Panzerfriedhof, Friedhof, Wasserturm, Wrackkolonne, Stromleitung,
    Ziegelei, Funkstation, Tankstelle.
  - **Cactus groves** and cacti across the open sand.
  - The full list is in `critique_r4.md`. Pass 5 is in `critique_r5.md`.
- **Other checks (pass 5):**
  - Old actors on changed terrain were float-checked with `dfs_r6.qa_old()`. 10 were lowered.
  - Against `pre_r6`, the terrain is unchanged in every hard region, and the steepest slope next to a hard-zone edge
    rose by at most 1.7 degrees.
  - The silo's QA flag is its own mesh frame: the ground under it varies by only 16 cm.
- **Fenced gardens (pass 6, owner request):**
  - Every house except the 3 Mauergarten ruins has a back garden fenced with the crushable
    `BP_DestSpline_FarmFence`. The fence starts at the house wall and has a gate between stone piers.
  - Fences ride over the sand skirts and pieces under deep drift are left out.
  - Each garden holds a dead tree or saguaro, cactus bushes, and sometimes barrels or a cart.
  - The generator is `garden()` in `dfs_r6_dress.py` and the spline placement is `place_spline()` in `dfs_r6.py`.
    See `critique_r6.md`.
- **City footprints and fenced lots (pass 7, owner request):**
  - Every scorch building and shell stands on a stretched Berlin footprint skirt (`SM_BerlinFoot_*`,
    `MI_BerlinRuin_Rubble_Foot`, sooty grey CPD tint, no collision).
  - 18 of 20 buildings have a fenced lot: concrete panels with a gate, wire mesh, or low garden walls. The silo yard
    has industrial wire.
  - Street fronts stay open.
  - Generator: `city_feet_and_lots()` in `dfs_r6_dress.py`. See `critique_r7.md`.
- **Footprint decals (pass 8, owner request):**
  - Two new 1024 atlases with 4 decals each (`M_RTS_FootprintDecal`, see `Docs/Environment/FootprintDecals.md`).
  - Every ruin stands on a plot slab with a kerb lip, with soot along its wall bases and grit at its corners.
  - The fenced lots get kerb outlines with corners and paved yards. Gutted shells and 3 empty plots show floor-plan
    traces.
  - 430 decals. The rubble skirts take no decals. Generator: `city_footprint_decals()`.
- **Gameplay is untouched.** Every addition keeps out of:
  - the road ±24 m;
  - the tracks;
  - 25 m around gameplay points;
  - the ridge, canyon, Adlerhorst, start pan, checkpoint, scree, dry lake and rock regions;
  - the outer 15 m.
  Nav after every pass matches the baseline:
  - the drive path is 1144 m through the canyon;
  - all agents reach every ambush spot;
  - the goat slot is infantry only.
- **Traps learned:**
  - Under `-nullrhi`, `EditorActorSubsystem.spawn_actor_from_class` crashes (viewport hit proxy). Spawn with
    `MissionMapTestLibrary.map_test_spawn_actor`, then set the transform.
  - Seat by the lowest vertex per 50 cm cell of the bottom band (min(45 cm, 20% height)). A footprint over all
    vertices sinks low-poly walls by their top corners.
  - **In a freshly started GPU editor, the first capture of a view can draw decals as black squares, even after
    `FinishAllShaderCompilation`.** Throwaway captures in the same request do not help. Run one full shot pass as its own request
    (`shots("_warm")`), then the real pass in a second request after the editor has ticked. This is probably also what the earlier "crack decals render as dark squares" note
    saw.
  - The BP_Scorch_building Blueprints spawn their wall stacks as child StaticMeshActors (up to 160 per building).
    Skip actors that have a parent actor in any float check.
  - `BP_Scorch_Ground*` and `BP_ScorchDesert_Ground*` render as beige domes and discs. They are not rubble
    carpets.
  - `BP_Desert_Dest_Cactus` meshes are about 2 m x 25 cm: a pole at game zoom unless scaled about 2.4x.
- **Not done:**
  - Only editor captures; no `-game` or PIE look.
  - Only 6 of the 12 planned city shells fit.
  - The village tyre-track decals (curved swirls) were dropped in pass 5.
  - Commit is the owner's call.
