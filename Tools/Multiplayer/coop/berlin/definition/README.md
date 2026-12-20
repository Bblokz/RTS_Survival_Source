# Berlin definition handoff

From Source run `python -B Tools/Multiplayer/coop/berlin/definition/make_definition.py`.
The main agent can run `python -B Tools/Multiplayer/coop/berlin/definition/test_make_definition.py`.
Use the reviewed local UE 5.5 export, layout and unmodified package files. The generator reads
the UE 5.5 tagged fallback payload and deliberately stops on a changed serialization or values.
Import each `Map[property].value` into UCoopBerlinMap and each `Arrival[property].value` into
UCoopBerlinArrival. Each source is documentation. JSON decoding removes the outer escapes.
Other map properties come from layout, story and encounter generation.

## Merge before saving

* Use exactly one link per Rules element, in layout order. Add each key as an actor tag, preserving
  existing tags including Coop.Mount, Coop.Post, Coop.Guard and Coop.Trained where applicable
  (Contracts/CoopEnemyBridge.cpp:95-116). Rename the layout link and key tag RailYard → RY_Strongpoint,
  Church → CHU_Strongpoint, Harbour → HBR_Strongpoint, Boulevard → BLV_Strongpoint.
  Keep the original StrongpointId for source conversion. Avoid duplicate links to one actor.
  ForgeStation binds FORGE_Strongpoint as CoopConvert.cpp:421-431 requires. Coop.Forge.Site
  names FORGE_Station. Check the centre used by CoopBerlinInputs.cpp:40-48 against the desired trigger.
* Dependencies contains existing additional soft targets. **Append exactly one saved asset of each type**
  UCoopBerlinArrival, UCoopFilmCatalogue, UCoopCueCatalogue before validation. They were absent during
  generation. Regenerate after creation to discover DA_CoopBerlin_Arrival, DA_CoopBerlin_Films and
  DA_CoopBerlin_Cues under the co-op root, or pass repeated `--catalogue /Game/.../Name.Name`
  for other saved names. Deduplicate. An entry in Cues alone cannot satisfy CoopBerlin.cpp:19-33,88-96
  or Editor/Map/CoopBerlinServices.cpp:34-109.
* CoopBerlinGate.cpp:10-74,125-141 follows the definition, link targets, encountered soft properties,
  class defaults and encounter dependency strings. Unresolved paths, redirects, solo mission packages
  and subobjects fail. CoopConvert.cpp:207-235,514-550 must supply the co-op train class and cargo,
  escorts, boss and unit/aircraft overrides in the generated manifest. Check that the copied train
  exists before conversion. RTSMapInventory.cpp:119-145,161-190 includes supply trucks, training
  classes via RTS_BP_RTSAsyncSpawner (including PanzerIII_AA), game state and startup components.
  RTSStartupAssets.cpp:67-76,87-112 includes the global ability asset, Soviet HQ, personality and
  Pe-8 transport. CoopBerlinRewards.cpp:21-60,131-134 uses training options except the two AA overrides.
  FlakLuchs is absent from the spawner. CoopHudObjectives.cpp:113-114 loads the timer by literal path.
  Cook both extras and the entire reachable set. Discard legacy SupplyPoint T26 and detection BP references.

## Start checklist

Paths below are relative to RTS_Survival, Game/Net or Game/Coop as indicated by directory.

* Start/RTSMatchGameMode.cpp:19-49 and Start/RTSMatchStart.cpp:170-179,213-225,491-553.
  Travel with the verified lobby reservation and RTSCoop option. Preserve the level game mode defaults
  for pawn, controller, HUD, player state and ACPPGameState-derived balance data. Travel selects
  ARTSMatchGameMode. No construction-time gameplay, pre-release ticks or level auto-starts.
  Both peers must remain paused before BeginPlay at time zero with matching balance and channel.
* Start/RTSMapInventory.cpp:147-181,229-267,304-315. Exact frozen Berlin package on both machines,
  matching loaded streams, readable identical cooked packages, stable unique map IDs and resolvable
  startup classes. Landscape divider seed is read if present. No divider required by this path.
* Map/CoopBerlinBindings.cpp:65-110,180-303,305-350,353-438,455-529. One persistent Coop.Bindings
  pointing to DA_CoopBerlin_Map and one BP_CoopMissionManager_C. Finite positive 3D Bounds enclosing
  links, required cooked markers and routes. Unique actors, IDs and tags. Match each spawner ID to
  the key, disable automatic sources, remove solo manager, placed enemy controllers, supply response,
  SPR_ classes and owner-2 RTS placements. Set all enemy placements to 3. Ground waves need spawn
  points matching recipes. RT_AttackWaves and muster reference factory 1. Muster needs spawn points.
  Air patrol needs four landing and at least two patrol points. Sortie needs climb-out and exit points.
  Retained air drops require manual timing and landing points. Megaphone needs PlaySiren.
* Map/CoopBerlinBindings.cpp:353-405,455-489, Missions/Host/CoopMissionManager.cpp:96-119,
  Contracts/CoopBerlin.cpp:70-104,162-186 and CoopEncounterBridge.cpp:216-249. Supply the reviewed
  source inventory, current stage count with unique generated classes, positive unique cue IDs,
  valid stage graphs, validated presentation assets, matching encounter digest and complete recipes
  including rail, source, factory and route bindings. Each route needs at least two finite points.
  Include Centre, North, South, Truck and Rail each suffixed 1 and 2, plus recipe routes.
  Keep a neutral supply-running crane with no existing bay and a non-running supply relay
  (Players/Supply/CoopSupplyCoordinator.cpp:85-94). Forge, hospital and forecourt must resolve.
  Rail sabotage and Forge/factory targets must support salvage or death delegates
  (Berlin/Effects/CoopBerlinInputs.cpp:40-103).
* Lobby/RTSCoopMatchSetup.cpp:120-124, Players/RTSControllerBinding.cpp:29-66,79-94 and
  Players/RTSSeatAuthority.cpp:81-97 under Game/Net. Exactly one APlayerStart per human with
  PlayerStartTag 1 or 2 at the corresponding Camera. Forward +X gives South, -X North, +Y West,
  -Y East on the minimap. No third human start. Soviet StartId 0 uses Home. The solo RTS_PLayerStart
  marker is unused by this resolver. Disable the old index-zero Blueprint startup and resource grants.
* Preserve BP_FogOfWar_Manager at (0,0,100) and the original square MapExtent covering both axes
  (Tools/BerlinMap/berlin_map_build.py:219-224). Net/Vision/RTSVisionView.cpp:19-44 needs finite centre
  and positive extent. RTSVisionTransport.cpp:267-270 needs the manager for restore.
  FOWSystem/FowManager/FowManager.cpp:525-551 supplies camera bounds. GameUI/MiniMap/W_MiniMap.cpp:217-221,
  819-829 uses the same centre and twice the extent. Preserve terrain texture, UI bindings and perimeter
  blockers. No separate camera or minimap bounds actor is checked. No placed deformation manager appears
  in actors.json. Player/CPPController.cpp:1855-1871,4498-4508 and Utils/RTS_Statics/RTS_Statics.cpp:457-471
  allow a null lookup. Neither start gate nor Berlin bindings demand one. Verify deformation effects in play.
* Contracts/CoopBerlin.cpp:54-66,109-123,149-159 and Players/Arrival/CoopStartArea.cpp:8-50.
  Each distinct Coop.Start.1/2 needs exactly one cooked scene marker per Camera, HQ, Alternate,
  Centre, North, South, CentreLine, NorthLine, SouthLine. HQ and Alternate must differ. Each distinct
  Coop.Field.1/2 needs Resource plus Harvest1 and Harvest2 child actor components spawning four distinct
  live Radixite ACPPResourceMaster actors in the same world. Remove duplicate placed members.
  Editor/Map/CoopBerlinMapTests.cpp:33-160 checks nonempty fields, terrain within 100 cm, 15 m clear
  HQ and alternate squares, 80 m minimum HQ separation, truck endpoints within 25 m of own HQ and
  crane, clear Soviet HQ in volume and at least two distinct Soviet fields inside. Rebuild navigation
  for all four agents and verify spawn, deploy, harvest, truck and glider corridors.
* Players/CoopPlayers.cpp:45-73 and Players/Arrival/CoopArrivalDirector.cpp:59-80,85-123,150-165,
  234-314,338-345,389-395. Both viewers focus their own marker. Host deploys both columns once.
  Ready requires every enum class loaded, both exact ordered arrays and the literal Siege class.
  Spawn checks exact class, owner, RTS subtype and harvester component. HQ must register as the
  owner's ANomadicVehicle. Each wallet must start empty with a ready HQ drop-off and capacity for
  all three resources. ClaimGrant grants once via custom bonuses and verifies balances and storage
  of 600 Radixite, 200 Metal, 100 vehicle parts (CoopArrivalDirector.h:76-82). No resource stockpile
  actor or profile bonus required. Harvest orders wait for both grants or HQ destruction.

## Soviet start and alarm

* FourPlayerSkirmishSubsystem.cpp:911-916 uses a quiet AEnemyController registration probe.
  RTS_BP_EnemyController has EnemyController as parent. SK_Domruine places BP_DOM_SkirmishAI,
  also used by Contracts/CoopLoadDrive.cpp:327. The other four SK maps use their own children.
  Enemy/EnemyController/EnemyController.cpp:97-110 supplies strategy, formation, navigation,
  retreat and global abilities. Enemy/Skirmish/SkirmishEnemyController.cpp:46-73 adds construction,
  scouting, defence, capture, walls, mortar, escorts, bonus, perception and ability loadout.
  DA_SkirmishAIPersonalities exists. DA_SkirmishAbilityLoadouts is absent, so the component uses
  native tuning and filters unavailable templates (SkirmishAbilityLoadoutComponent.cpp:99-138).
  No required component omission identified from source. Verify loaded defaults and usable templates.
* Contracts/CoopEnemyBridge.cpp:39-55,121-180 and Enemy/Policy/CoopEnemySeats.cpp:73-78.
  Host needs both ability managers. Coop.SovietHome requires a single axis-aligned Volume box,
  HQ scene transform and Building, Metal, Radixite, TrainerExit, Defence markers. Enclose HQ, fields,
  paths and exits. Link actual Metal and Radixite actors under Coop.SovietField.* and owner-3
  building expansions, including working factory and barracks trainers. Keep power, refinery and
  construction space. No preplaced Soviet HQ or second Soviet controller.
* Enemy/Policy/CoopEnemyPolicy.cpp:75-151,154-224 configures owner 3, Soviet Shield, Normal build
  focus and frozen personality before FinishSpawning. It spawns HQ and only the T34 harvesters free.
  Other opening units queue in order through paid trainers. SkirmishEnemyController.cpp:455-472,
  496-515,628-655 needs a 1200 cm HQ drive-in and forward formation space. NewToRTS gets one
  harvester, T34/76 and Mosin. Normal adds a Mosin, Hard adds T70, Brutal and Ironman add a second
  harvester. Enemy/TrainingAndUnitCreation/EnemyAITechLevel/EnemyAITechLevel.h:73-80 and .cpp:7-61
  give 10 base training points, barracks infantry, factory/cooling light tanks and research Tier 2.
  Skirmish sets 14 points/min before modifiers. Check T34 training eligibility first since it heads
  the queue. Do not copy Reichstag mission training or give the AI human starting resources.
* Missions/Berlin/Alarm/Mission_BerlinStayUndetected.h:159-167,221-245 and .cpp:43-49,92-111,
  637-642. The BP creates legacy radius triggers, but ordinary unit-zone and relay overlaps are
  disabled natively. No active difficulty enlargement was found. The aircraft circle is enlarged
  by union with the entire Y <= -3000 half-plane. The order target counts, including sampled strips,
  excluding ingress and egress. Enemy/Alarm/CoopBerlinAlarm.cpp:10-53 samples at most 1000 cm apart
  including endpoints. Empty overrides select GA_ReconFlight, GA_AircraftStrafing, GA_AircraftBombing,
  GA_IncendiaryAirStrike and children. Nonempty overrides replace this list. Ironman falls back to
  Brutal forces (BerlinMissionForcesData.cpp:9-14). Keep the runner forecourt separate at (2600,-15994),
  radius 2000 without a box (Berlin/Effects/CoopBerlinInputs.cpp:15-24). Survival timeout is 150 s.

## Strike pricing caveat

SkirmishAbilityLoadoutSettings.cpp:88-120 supplies 15 candidate IDs. EnemyStrategicAIComponent.cpp:2604
passes the short UClass FName, without U or package prefix, preserving _C only for Blueprint classes.
CoopPatrolHandoff.cpp:330-342 and CoopEnemyBridge.cpp:232-235 use FindRef. Missing keys yield zero
and CoopPressureLedger.cpp:67,162 rejects zero. ColdMortar is literal (SkirmishColdMortarComponent.cpp:192).
The global ability asset contains native classes. Confirm the effective templates in editor, especially
the Soviet barrage IDs which are absent as literal names from the asset name table.

Coop_Numbers_Proposal_Multiplayer.md:30,62-65 prices units. Two Yak or MiG cost 24, two Pe-2, Il-2
or Su-2 cost 40, four Pe-2 cost 80. Tools/RusStrike/rs_abilities.py copies the Il-2 strafe class even
for Su-2 bombing. Use 80 for the shared class to avoid undercharging the largest attack. Pe-8 uses
40 per bombing pass. Recon uses the 12 light aircraft analogy, barrage and ColdMortar use the 12
heavy mortar analogy, and nuke uses the 40 heavy pass analogy. These four are provisional.
For exact per-loadout pricing the main agent would need to pass the ability enum name instead of
the class name at the co-op reservation call and change the map keys together.
