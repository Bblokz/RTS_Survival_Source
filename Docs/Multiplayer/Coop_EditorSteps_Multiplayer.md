# Co-op Berlin editor and distribution checklist

Use one map writer and a verified integration build. Work from the Source directory for commands. Record the original package hashes and dirty list first. Never save Ger_Berlin, any GerCampaign mission asset or shared encounter data. Decline prompts to update originals. Use Save Selected and inspect the package list before each save. Never use Save All.

## A. Set up lobby and menu

1. Create an empty level at /Game/RTS_Survival/Maps/COOP/Coop_Lobby. Set World Settings GameMode Override to RTSCoopLobbyGameMode. Place two ordinary PlayerStart actors. Leave out gameplay pawns, managers, level scripts and mission actors. Save and distribute identical copies to both machines. Maps/COOP is ignored.
2. Open /Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGameUI. Verify ButtonSkirmish calls OpenSkirmishSetup. Duplicate its appearance in the same menu group beside SKIRMISH. Name the new button ButtonCoop and label it COOP. Bind its own OnClicked to RTSCoopLauncher.OpenCoop(GetOwningPlayer()). Keep the original menu behind the overlay for Back. Preserve the skirmish graph. Compile and save. No widget Blueprint subclass is required.
3. Reserve /Game/RTS_Survival/Maps/COOP/Coop_Berlin and /Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/T_CoopPreview. Leave Ger_Berlin untouched. Start stays disabled while Berlin is missing. Verify all three German faction choices, twelve commanders, both training presets and Pz 38(t) Base, A and B against Berlin data. Create the preview from the final layout in section F.
4. Keep the match map's authored game mode defaults, including its ACPPGameState-derived Blueprint with balance data. Travel selects RTSMatchGameMode. Do not reparent the game state. Keep construction scripts inert. Place no gameplay start logic before BeginPlay. Verify both processes load the same level instances and class dependencies.

## B. Copy the level and convert missions

1. From a neutral map copy /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin via Copy Here into
   /Game/RTS_Survival/Maps/COOP and rename Coop_Berlin. Open only the copy. Never save the source
   or Save All. Verify World Settings, sublevels, external actors, lighting and Level Blueprint.
   Disable inherited profile/solo starts, victory, travel, enemy training and old automatic mission logic.
2. Before deleting the copied solo manager, record its 17 instance classes, order, trigger values,
   delay chains, visibility, all actor and class references, overrides, timers, dialogue, reward
   amounts and terminal edges in a reviewed manifest. Check Tools/BerlinMap/mission/wire_berlin_stages.py
   against live instances. Later authored values win over the documented numbers below.
3. In /Game/RTS_Survival/Blueprints/Missions create COOP/Coop_Berlin/{Stages,DataAssets,Films}.
   In GerCampaign/Berlin verify all 17 Mission_Berlin_ names. Exclude SupplyPoint and its 140 s trigger.
   Copy Here the other 16 to Stages. Rename each Mission_CoopBerlin_ plus the exact suffix below.
   Record specialized defaults before File > Reparent Blueprint. Reparent directly to CoopMissionStage
   except KeepHQ to CoopKeepHQ, StayUndetected to CoopStayUndetected, Counterattack to CoopCounterattack,
   ForgeStation to CoopForgeStation. Never create children of solo Blueprint classes.
4. Remove all legacy graph calls, inherited start/complete/fail/manager, trigger, scheduler, widget,
   portrait, camera, tracking, spawn and win helpers. Delete old parent calls, Arrival's ReichstagTraining,
   both patrol attack branches, SupplyPoint links and all solo stage classes in pins, variables, comparisons,
   arrays, maps, macros and soft references. Clear inherited runtime fields and trigger references.
   Replace map effects with Event Coop Effect and Switch on ECoopStageEvent. Do not start latent work
   or complete missions from these graphs. Compile, fix broken pins and check Reference Viewer.
5. Create BP_CoopMissionManager from CoopMissionManager in COOP/Coop_Berlin. Leave tick and replication
   disabled. Replace the old manager with exactly one placed instance. Add fresh instanced M_Stages
   entries of the copies with CoopId below. Set CoopTitle, CoopDescription, bCoopHidden, Centre,
   RadiusCm and CompletionMs from the manifest. Positions are XY centimetres and delays milliseconds.
   Native wiring uses IDs independent of array order.

| ID and suffix | Settings and graph work |
|---|---|
| 1 Arrival | Root. P4 owns both deployments and one opening. No campaign or training grants. |
| 2 KeepHQ | After Arrival. Supply two HomeLabels. Bind the HUD to both Match HQ states. |
| 3 Patrols | Root. Set manager PatrolDelayMs from Berlin, documented 3000. Preserve hidden plate if authored. |
| 4 StayUndetected | After Arrival. Set PatrolFormat. P2 handles the watch, alarm, handoff and 480 s check. |
| 5 StopRunners | First flee, living count and authorized marker icon key 1, hidden at zero. |
| 6 ReachLeitturm | (-13542,-40556), 4500. On RoofGuns retain Occurrence tagged BerlinRelayRoofGun actors in binding order, remove excess on host. |
| 7 HoldRelay | (-10500,-43000), 1500. LowerFlag and RaiseFlag change BP_Berlin_RelayFlag through shared state to neutral then allied. Set manager TransferMs=150000 and FinishMs=4000. |
| 8 ResponseForce | Trigger on stealth failure. Set manager HoldMs=8000 and SabotageMs=90000 after checking authored settings. |
| 9 Counterattack | After ResponseForce. Set bCoopVictoryOnClear only after confirming the actual Berlin edge. ReliefDelayMs=1500. Verify prep, wave counts, gaps, train path, unload and exit against the selected asset. |
| 10 RailYard | (-2500,18300), 9000. Bind RY_Target_Ramp and RY_Target_SwitchTower. CompletionMs=3000. |
| 11 RaidReichstag | (8112,-15994), 9000. Bind every BerlinReichstagFactory except the new HQ and set the verified completion wait. |
| 12 ForgeStation | Either seat's sight. Bind drill, cooling plant, command bunker and crew. IntelDelayMs=1000, ReliefDelayMs=8000. Lore records crater intel in-match. P2 owns hostile posts. |
| 13 CellarPeople | (-8939,35946), 3000. RevealPatrols publishes authored zone and route markers. Grant one Burrowers squad at (-7600,36400). CompletionMs=4000. |
| 14 DemeterPod | (-20042,1667), 2500. Lore displays Project Demeter locally from discovery. CompletionMs=10000. |
| 15 Ju52Crash | (-16800,3200), 2800. Grant one Jaeger Kar98k squad at navigable rim (-17350,2750) yaw -60, move to (-16900,1700). CompletionMs=10000. |
| 16 FieldHospital | (-16500,-5800), 2500. Use BerlinFieldHospital frame, door offset (640,210), rallies (1150,40) and (1150,380). Set manager SecondSquadMs=4000, CompletionMs=6000. Preserve authored weapon handling. |

6. For Grant switch on Occurrence using EBerlinGrant (1 cellar, 2 crash, 3/4 hospital first/second,
   5 Forge, 6 train). Submit once through an authority-only owner-aware spawn graph using Owner and match/grant
   key. Give each hospital event one medic squad. Resolve faction-specific Forge composition at the
   station and train relief at the recipient's current HQ. Verify Strike E-50 and two Pz III AA,
   other King Tiger 105 and three Flak Luchs, cargo offset (-1200,0), glider (0,-2500) yaw -90
   and clearance for both HQs against the actual settings. Use team/paint at spawn and preserve quantities.
7. Create a Data Asset of CoopCueCatalogue. Add Entries for every EBerlinCue in declaration order
   starting at 1. Fill Subtitle, Portrait, Audio, MapAnchor and Icon from manifest, retain explicit
   silent slots where lines are unrecorded. Bind siren to BerlinReichstagAlarm and pings to the three
   authored delivery points. Set ambience and music as local persistent loops. Register the catalogue in the map dependencies.
   P4 sets Opening, Reichstag and Sturmovik film keys 1, 2 and 3. Verify intro wait 37 s, 7+11 s tour,
   6.5+5 s alarm, 9 s sortie, skip masks, hold and subtitle intervals on both screens.

Use the existing owner-aware game spawn functions in the copied graph. Where a spawn helper requires the local player, implement the owner-specific operation before accepting the grant. Confirm the economic owner and quantity on the host. A journal grant alone cannot spawn a unit.

Wire the following in the copied level and BP_CoopMissionManager. Keep the manager present on both machines with replication off.

* On authority, route trigger 2 begin overlaps to ForecourtEntered(Unit). Feed ForgeObserved(bHostSight, bGuestSight, bEngaged) from both players' actual vision and combat changes including loss of sight. Send the initial sample on release.
* Route accepted salvage to SalvageAccepted(Target, EconomicOwner). On confirmed deaths call TargetDestroyed(Target) before invalidation. Do not treat unload or EndPlay as destruction.
* Implement PresentCoop(Stamp, Persistent, Live) on each local viewer. Diff persistent rows by (Kind, Id), remove absent rows and update clocks from Stamp in simulation milliseconds. Use Fields in FCoopRow field order in Game/Coop/Missions/Journal/CoopMissionJournal.h. Kind 1 is match, 2 stage, 3 objective, 4 timer, 5 filtered marker, 6 film, 7 loop, 8 grant and 9 live cue. Show the debrief once on Match.Result. Reconcile loops, HUD, flag and subtitle state even after return. Play each live portrait, audio or ping once. Never start a mission, grant, spawn, issue orders or vote in this event.
* Keep guest construction scripts inert. Verify local camera and fog setup on both seats, including alliance visibility, mines and the pause/return overlay. Keep S7 input available during holds. No game-world ticks or timer-based completion on the guest.

## C. Lay out the copy and prepare authored sources

1. Only open /Game/RTS_Survival/Maps/COOP/Coop_Berlin after the map writer duplicates the level. Keep reviewed co-op overrides in /Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/DataAssets/. Assign generated assets only after section E. Remove placed enemy controllers, solo manager, Soviet HQ, autonomous source starts, attack redirects, ReichstagTraining, ApplyMissionTraining, SPR_Crane and both legacy patrol convergence branches from the copy. Leave the standalone maps and their assets unchanged.
2. On Coop.Bindings set Coop.SovietHome beside the Reichstag with facing, level axis-aligned box containing harvest routes, exits, defences and fields, clear HQ footprint, Soviet trainer/production, power, refinery and building references. Bind both Coop.Start.1 and Coop.Start.2. Set all Soviet owners, drops, posts, vehicles, trainers, pads and sources to 3, Soviet StartId 0. Use the actual Soviet skirmish controller child with its personality asset. Retain the frozen palette including Camo.
3. For BerlinPatrol_Central, BerlinPatrol_North, BerlinPatrol_South bind Ground, one wave each, original delay (verify 3000 ms), escort loss flag and patrol movement settings. Bind both HQ routes. Bind AirPatrol_South as Air with four real LandingPoints, approach and patrol points, authored first delay (check 90000 against native 60000) and 240000 ms interval. Keep AIRPAD_Pad_1 through 4 visual only.
4. Bind BerlinReichstagAlarm sirens and Coop.Forecourt at the rally, check trigger 2 radius 2000 cm near (2600,-15994). Copy actual watch and aircraft overrides per difficulty. Check defaults 20 s, 50%, two soldiers, 4000 cm rally exclusion. Disable both optional alarm switches.
5. For RT_AttackWaves use Repeat, link RT_Base_Rus_Building_Factory_1, 120000 ms first delay and interval. For RT_HeavyTankBattalion use Muster, link its factory, slots and exits, 20000 ms initial, 6/8/10/13 tanks and 110000/90000/70000/60000 ms tank gap by difficulty. Bind BLV_SturmovikSorties as Sortie with runway, lift-off, climb and exit points, loaded aircraft, 120000 ms initial, 360000/300000/240000/180000 ms interval from flight end. Verify Ironman and muster repeat interval from the copied settings. The integration repeats air, muster, sorties and attack sources until stopped. For wave spawners set Timing.bAddsOwnWaveSupply only where authored. Preserve separate AI supply.
6. Bind Rail to RY_Rail_Main, station stop, exit, RY_Target_Ramp and RY_Target_SwitchTower, loaded BP_SovietCargoTrain, Berlin wave count, interval, cargo, unload and departure timings. Preserve final Hard IS-1 and Brutal/Ironman IS-2 and Forge overrides. Validate routes, capacity, scale and boss references on all five difficulties. Save only co-op copies, rebuild navigation, schedule validation in section G and compare placed owners and bindings before release.

## D. Author arrivals, supply and films

1. Work only in the copied Coop_Berlin and /Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin. Never save an original, run the solo arrival writer or Save All. Under DataAssets/Arrival create Data Asset of class CoopBerlinArrival named DA_CoopBerlin_Arrival. Keep the native ordered Strike and Other defaults. In Classes set all eleven keys from the existing German training classes. HQ = Nomadic_GerHq, IIIJ = Tank_PzIII_J, IIICommander = Tank_PzIII_J_Commander, Wespe = Tank_Wespe, IVF1 = Tank_PzIV_F1, IVCommander = Tank_PzIV_F1_Commander, Harvester = Tank_PzI_Harvester, Scavengers = Squad_Ger_Scavengers, PaK38 = Squad_Ger_PaK38, Mortar = Tank_Sdkfz251_Mortar. Pick squad controllers for both squads. Siege must be /Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70_Siege.Ger_Vehicle_JagdPanzerIV70_Siege_C. Confirm HQ drop-off supports all three resources. Remove profile grants, startup units and resources in the copy. Do not call MissionOnHqSpawned.
2. Place the two tagged start roots Coop.Start.1 and Coop.Start.2. Give each exactly one cooked scene component per tag Camera, HQ, Alternate, Centre, North, South, CentreLine, NorthLine, SouthLine. Set a matching APlayerStart with PlayerStartTag 1 or 2 at Camera. Give the entry arrows the direction toward their own lines. Use first HQ (13542,44444), yaw -90, crater (17300,47300), entry XY (17300,49600), (19400,49500), (15200,49500), line XY (13542,41494), (16242,41494), (10842,41494), facing -90. Use actual terrain Z. Clear a second independent set on camera left. Check both HQ footprints, alternate positions, entries offset ±350 cm, 900 cm formation pitch, two columns per row, spawn and deploy collision, all four nav agents, truck access, moved flank bunkers, metal and glider paths. Set each Coop.Field.1 and Coop.Field.2 root's Resource tag and one cooked ChildActorComponent each tagged Harvest1 and Harvest2, pointing at distinct live ACPPResourceMaster Radixite members of that crater. Avoid duplicate placed resource actors. Verify stable map keys in both processes. Check both harvesters from each seat reach only their own field.
3. Bind only the neutral SupplyPoint_Crane to P4. Verify BP_SupplyPoint_TowerCrane, flag, crane component, cargo slot names, preparation, loading and dispatch delays, bRunsSupplies on, bRepeatSupplyRuns on, full SuppliesPerTrip, approach, park, exit and paths to both HQs. Set bRunsSupplies off on the relay and remove SPR_Crane. Check Project Settings RTS Supply Points truck classes for all three choices, incl. duplicate factions. Preload truck meshes, flags, icons and announcement assets. No second Blueprint polling, timers or cargo rewards.
4. In Films create DA_CoopBerlin_Films of class CoopFilmCatalogue. Copy the existing hold widget there as W_CoopHold, retaining UW_HoldToSkip parent, M_ProgressBar and M_HoldPromptText. Set HoldStartDelay = 0 and HoldDuration = 1. Assign Hold. Create W_CoopFilmOverlay with parent CoopFilmOverlay. Add non-hit-testable cinema bars and subtitle and vote text. Implement Present with text Votes/2 and Subtitle, retaining 1/2 after release. Implement TakeScreen to save the current HUD, menus, cursor, selection/aim state, voice and portrait queue, close incompatible menus without pausing, hide gameplay HUD and suppress ordinary voice. Implement ReleaseScreen to restore saved state once and resume queued lower-priority cues. Keep S7 overlay and controls above Z 8. No Escape skip, media completion, time dilation or gameplay nodes. Assign Overlay. P4 owns Z 7 bars and Z 8 hold.
5. Copy the Sturmovik level sequence into Films. Remove solo mission, player and map bindings, event tracks, automatic camera cuts and gameplay triggers. Assign Camera.Sequence. Set the sequence range to 9 s. Copy runway route, lift-off, climb points, backdrop, FOV, drift and reveal values from P2. Set Trajectory to equally spaced world positions from the actual host route sampled from the 6000 cm remaining crossing through +9 s inclusive, for example 91 samples every 100 ms. Verify the first point within 100 cm. Use one Sturmovik shot DurationMs 9000. Test before and after the aircraft replica appears and on aircraft death.
6. In Opening.Shots author the entire continuous intro. Transcribe the location title, crater briefing, 37000 ms wait, Zoo and Leitturm 7000 and 11000 ms shots, and closing briefing from the copied settings. In Reichstag.Shots transcribe the tagged alarm siren and Shield focus, documented 6500 and 5000 ms. Verify actual authored values. Each shot uses world From and To camera transforms, Fov, DurationMs, Subtitle, LineMs (within the segment), seekable Audio and optional RevealCentre and RevealRadius in cm. Split at cue boundaries and use equal transforms for holds. Keep a single siren source through P1. Disable duplicate BP sequences, timers, pauses, portrait playback and fog grants. Inspect both viewers, clipping and HUD restoration at late seek and after vote. Register P1 cues 1/2/3 and retained P5 dependencies, validate both digests, cook all soft assets and distribute the identical saved copy.

## E. Generate the 1.4x data

3. Create /Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/DataAssets/Generated and Overrides. Run the following in a fresh editor commandlet process per command from Source. First Check without a reviewed ledger should refuse and print BerlinReview entries. The worksheet reads only its text log.
```powershell
$Editor = 'D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$Project = 'D:/UE5Projects/RTS_Survival/RTS_Survival.uproject'
& $Editor $Project -run=CoopBerlinData -Map=Coop_Berlin -Check -unattended -nullrhi -nop4 -abslog=D:/UE5Projects/RTS_Survival/Saved/P3Inventory.log
python -B Tools/Multiplayer/coop/P3/review.py ../Saved/P3Inventory.log | Set-Content -Encoding utf8 ../Saved/P3Worksheet.json
```
4. Review the worksheet against the solo map and graphs read-only. Save the approved UTF-8 ledger as Content/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/DataAssets/Overrides/Berlin.json. Retain the exact inventory revision per entry. Every row needs a reason. Keep Native for the known source assets. Verify all five difficulties, Ironman fallback, boss subtype by exact class, every spawn point count, route and factory. Fill schedule.firstMs for the authored ground patrol start and other graph timing. Set points, capacity and perSeat to actual smaller physical constraints. Each Forge slot uses options with post and adjacent keys for same-role approved overflow posts. Create the corresponding posts in the copy. Source ID ForgeStation identifies the station composition.
5. For each placed wave, strongpoint and drop use Placed plus one recipe per active difficulty. Exclude preview lists superseded by Native, fixed actors, unspawned posts, AI production, rewards and non-spawning graph references with a reason. For graph-only or nested overrides use Literal plus origin graph path, nodeId GUID and revision. Record all additional literals by exact graph and node even if their localized titles do not match the inventory filter. Use the same disposition for a reviewed custom placement without a typed converter. Set settings to the authored nonempty timing/role/route description and schedule to actual numeric timing. Give each composition a separate stable source binding. slots preserve original order. count and maximum must both be set for repeated units. from is the cumulative minimum difficulty. Repeat options for weights. Write type as the base subtype, classPath as the cooked class object path, spawnIndex as the original index or -1, rank and bUnique as authored. Include ordinary escorts on unique-only groups. Supply dependencies as full common or co-op object paths for nested assets, soft unit and ability classes, train, rewards, audio and effects. Verify fallback owner 3. Re-review on every revision change.
6. Close the editor. Run twice then Check in separate processes, inspecting exit codes and changed counts. Never edit generated rows. Recover a partial write from the reviewed inputs, or restore a rejected edited package from source control. Review obsolete packages manually.
```powershell
foreach ($Mode in '-Generate','-Generate','-Check') {
    & $Editor $Project -run=CoopBerlinData -Map=Coop_Berlin $Mode -unattended -nullrhi -nop4
    if ($LASTEXITCODE) { throw 'Berlin data validation failed' }
}
```
Require zero changes on the second and third runs, same digest, and no source writes. Independently test unknown type, missing class path and edited generated row in disposable copies. Restore and Check before proceeding.

## F. Fill map definition and bind actors

7. Create a Data Asset of class CoopBerlinMap named DA_CoopBerlin_Map under Blueprints/Missions/COOP/Coop_Berlin. Set finite world Bounds covering all routes. Set Encounters to all 13 generated packages including Values and Manifest. Set ManifestDigest from Check. Stages are the 16 P1 IDs with each generated BP class path ending _C. Cues are positive unique P1/P4 IDs. Supply explicit dependencies including all soft paths and nested classes. Add the map, co-op root, Generated, P4 assets and every soft target to cook rules. Keep the level folder ignored and the co-op asset folder tracked.
8. Place one CoopBerlinBindings in the persistent copy. Set Definition. For every rule set a specific ActorClass, required component classes, tag where applicable and ExpectedOwner (-1 for a non-owner). Set matching Links key and actual actor reference. Link Coop.Bindings to self. All Coop.* keys require an identical unique actor tag. Use the existing placement IDs exactly. Add every extra source and POI. Give duplicate sirens or group members distinct secondary keys and the shared original actor tag. Bind every key from FCoopMapValidator::Required in Map/CoopBerlinBindings.cpp. Do not rely on labels. Complete these physical checks.
   * Coop.Start.1 and .2 each need cooked scene components tagged Camera, HQ, Alternate, Centre, North, South, CentreLine, NorthLine and SouthLine. First HQ reference (13542,44444), yaw -90. First crater near (17300,47300). Clear only blocking ruins and collision on camera left. Move Flak 88 and Flakvierling bunkers to the widened edge. Keep depot access. Coop.Field.1 and .2 are distinct crater roots each with Resource, Harvest1 and Harvest2 component tags and usable resource members.
   * Coop.SovietHome beside the Reichstag needs Volume, HQ, Building, Metal, Radixite, TrainerExit and Defence component tags. Register buildings, trainer exits and defence sites. Clear the runway, rally, muster and exit routes. S3 Soviet StartId stays 0. Set all Soviet placements' serialized EnemyPlayer, buildings, aircraft, fallback and spawns to 3. Preserve human and neutral overrides. Disable every autonomous start including nested Timing. Clear solo data references after recording them.
   * Bind BerlinPatrol_Central, BerlinPatrol_North, BerlinPatrol_South with authored waypoints and access to both HQs. AirPatrol_South requires four operational LandingPoints, approach and patrol loop. AIRPAD_Pad_1..4 are visual. Verify first flight delay. Bind RT_AttackWaves ownership and RT_HeavyTankBattalion MusterOnlyWhileAlive to RT_Base_Rus_Building_Factory_1. Verify BerlinReichstagFactory targets and factory death. Preserve muster approach and formation, BLV_SturmovikSorties roll, lift-off, climb and exit points.
   * Bind BerlinReichstagAlarm actors with PlaySiren and Coop.Forecourt trigger 2, 20 m around (2600,-15994). Verify ForgeStation posts, targets, sight centre, relief landing zone, BerlinFieldHospital door and rallies, BerlinRelayRoofGun difficulty group, Zoo approach and infantry bunker. BP_Berlin_RelayFlag is capture only. Verify RY_Rail_Main path, unloading, exit and salvage targets RY_Target_Ramp and RY_Target_SwitchTower. Keep one SupplyPoint_Crane with tower crane, flag, approach, bay and exit. Remove SPR_Crane redirect. Bind Coop.POI.CellarPeople, Coop.POI.DemeterPod, Coop.POI.Ju52Crash and every retained proximity or reward site.
   * Set Routes IDs Centre1, North1, South1, Centre2, North2, South2, Truck1, Truck2, Rail1, Rail2 and additional recipe routes. Route suffixes identify physical starts even when the lobby swaps seats. Begin Rail1 and Rail2 after the common train approach. For other branching routes append 1 and 2 to the shared recipe route name. Give each at least two finite world points and split long legs. Rebuild navigation and required level data for this copy only. Validate four nav agents, six formations, both 70 m relief runs, building sockets, concrete, walls, fog bounds, minimap, painted and Camo parts, and both truck journeys through one parking spot. Prepare the top-down layout preview showing all lanes, build areas, glider runs and truck routes. Select and save only co-op packages, close and reload.

The complete base key list follows. For each key create both the definition rule and the placed Links entry.

`Coop.Bindings`, `Coop.Manager`, `Coop.Start.1`, `Coop.Start.2`, `Coop.Field.1`, `Coop.Field.2`, `Coop.SovietHome`, `BerlinPatrol_Central`, `BerlinPatrol_North`, `BerlinPatrol_South`, `AirPatrol_South`, `RT_AttackWaves`, `RT_Base_Rus_Building_Factory_1`, `RT_HeavyTankBattalion`, `BLV_SturmovikSorties`, `BerlinReichstagAlarm`, `Coop.Forecourt`, `ForgeStation`, `BerlinFieldHospital`, `BerlinRelayRoofGun`, `BP_Berlin_RelayFlag`, `RY_Rail_Main`, `RY_Target_Ramp`, `RY_Target_SwitchTower`, `SupplyPoint_Crane`, `Coop.POI.CellarPeople`, `Coop.POI.DemeterPod`, `Coop.POI.Ju52Crash`.

Additional required setup

* ReviewedSources contains the exact 17 original Mission_Berlin_* asset names including SupplyPoint as plain strings, without path or _C. Keep the generated class suffix _C in Stages. Add exactly one CoopCueCatalogue, CoopBerlinArrival and CoopFilmCatalogue to Dependencies. Include all loaded unit classes, crane truck classes, aircraft and train, sequences and HUD dependencies. Set SovietController to the real Soviet skirmish Blueprint class. Set AlarmAreas for each difficulty using Centre, Radius, North and the reviewed Aircraft overrides (leave empty for native recon, strafing, bombing and incendiary classes). Enter Fallback, RoofGuns by all five difficulties and positive StrikeValues for each ability class name and ColdMortar.
* Use a level, axis-aligned UBoxComponent tagged Volume at SovietHome. HQ is a scene marker. Add one unique Coop.SovietField.* rule, link and actor tag per Soviet harvest field. Link every Soviet expansion, every RT_Base_Rus_Building_Factory_* and Coop.Forge.Drill, Coop.Forge.Cooling and Coop.Forge.Bunker individually. Never count the new Soviet HQ as a factory.
* Bind each placed fighter with its unique key and actor role tag Coop.Post for a fixed post, Coop.Guard for army or Coop.Trained for scripted patrol. Add Coop.Mount to mounts. Avoid also spawning a generated guard for a placed one. Check each recipe Source and Factory against exact link names. Set each recipe Route, the spawner's SpawnPoints and Waypoints and, where needed without a spawner, a Spawn.<Source> route.
* Produce T_CoopPreview at the path reserved in A. Confirm all copied instances have co-op references and both controllers use the frozen faction, training and colour selections. Check both players receive 600 radixite, 200 metal and 100 vehicle parts each, plus two harvesters each.

## G. Validate, cook and distribute

9. Run before cook, failing on any nonzero code or test failure. Negative map fixtures separately remove a tag, duplicate a spawner and set a Soviet placement to 2. Require named failures before T. Inspect Level Blueprint and Reference Viewer for old mission calls, stale overrides and uncooked soft links.
```powershell
& $Editor $Project -run=CoopBerlinMap -unattended -nullrhi -nop4
& $Editor $Project -unattended -nullrhi -nop4 '-ExecCmds=Automation RunTests RTS.Coop' '-TestExit=Automation Test Queue Empty'
```

Include the StartGame, Coop_Lobby and available Coop_Berlin maps in the multiplayer cook. Exclude the development fixture from shipping. Include the dynamically loaded UI and content directories and assets below.

- /Game/RTS_Survival/Skirmish/UI
- /Game/RTS_Survival/Textures/Resources
- /Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin
- /Game/RTS_Survival/Blueprints/CardSystem/ProfileCardUI/Cards/DT_RTSCards
- /Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_UnitVariants

On a selection tile with tactical plates, verify the glass light follows the owner on selection, tile reuse and transfer. Include /Game/RTS_Survival/Textures/GameUI/UnitIcons/Tactical/Glass/M_UI_TacticalIconGlass in the packaged content. A tile using UW_TacticalUnitIconCorners or UW_TacticalUnitIcon binds automatically during SetupSelectedUnitWidget. The smoke check reads material inputs. Check the visible hull, child turret, soldier and glass masks in a rendered match.

Check the glass layout, focus, Back, cancel and T_EnergyBlueprint_Icon beside the host. Verify this exact tooltip.

> The host does most of the game simulation and should be the person with the most powerful PC.

10. Hand-copy the exact saved ignored level and all external, streaming and build companions to the second development install. Compare Get-FileHash -Algorithm SHA256 for each file on both PCs. Ship the same cooked build to both. Check the cooked list against the dependency manifest. Confirm solo package hashes, references and git state unchanged before LAN tests.

Run with both human starts swapped and all difficulties. Check stealth, forecourt alarm, actual patrol adoption, home defence, pressure accounting and per-HQ waves, one then both HQ losses, all POI grants, victory, simultaneous capture, repeated truck delivery and stolen cargo. Verify individual and joint skip, loss of a filmed aircraft, disconnect during a film and return mid-load. Compare balances, vote mask, phase, timer and bay state across peers before resuming input. Confirm untouched solo content by hash and run standalone slot 2 regressions.
