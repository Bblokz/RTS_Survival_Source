# Runtime spawns and removals: class loading, world messages, removed map actors (phase 2 step 4 slice 4, multiplayer)

Status: sections 1 to 15 were built and run (`Saved/Multiplayer/s4_slice4`: build clean, unit tests 122 of 122, 20 of 21 state checks; the one failure was the smoke test's own, section 16). Sections 16 and 17 changed code after that run and are NOT compiled and NOT run in Unreal; their Python parts were run on copies of saved runs. Section 17 changes the world message format (2) and corrects sections 3, 5 and 7 where it says so.

Open defects found in review of earlier work and NOT fixed here (section 14): F1, a soldier hidden and shown again without a roster change freezes on the client; F2, a roster generation mismatch stalls without a repair request.

First run to make (nothing below was run in Unreal): `run_net_smoke.ps1 -Label s4_slice4 -Seconds 90 -DriveVehicles -DriveSquads -DriveRemovals`. `state_removed_actors_gone` is only judged with `-DriveRemovals`. `state_client_longest_frame_ms` is now required for EVERY run, so the standard command (`-Seconds 90 -DriveVehicles -DriveSquads`) can fail on it where it passed before.

Goal of the slice: what appears or disappears on the host during a match appears or disappears on the client, without a hitch. Single player must behave and perform exactly as before.

## 1. Inventory

Read from C++ only; no search over Content. "Gate" is `FRTSNetRole::GetIsConnectedClient`. Paths are relative to `Source/RTS_Survival/`. Line numbers in files of other sessions (Enemy/, Buildings/BuildingExpansion/, GlobalAbilitySystem/, TeamWeaponController.cpp, AAircraftMaster.cpp) are from the working tree and may move. No game class sets a replication flag itself; the only setters are in `Game/Net/State`.

| Kind | Spawned at | Replicates today | Client shows today | Needed | Removal on the host | After this slice |
|---|---|---|---|---|---|---|
| Vehicles, nomadic trucks, trains (`ATankMaster` family) | `ARTSAsyncSpawner::AttemptSpawnTrainedAsset` RTSAsyncSpawner.cpp:986 (gate :967); `SpawnOptionAtLocationForOwner` :610 (gate :588); `FRTSUnitOwnerSpawning::SpawnUnitForPlayer` RTSUnitOwnerSpawning.cpp:129 (gate :123); ungated direct sites: TrainMission.cpp:304, VTOLDropshipDeliveryComponent.cpp:206 | Yes: engine default for pawns, set up by `FRTSNetHostPawnRegistry` (always relevant, movement by keyframes) | The actor, moved by keyframes | Class in memory before the actor arrives | `ATankMaster::UnitDies` TankMaster.cpp:641, then Blueprint `DestroyAndSpawnActors` -> `FRTS_Collapse` (the engine closes the channel, the client's actor is destroyed) | Arrives without a blocking load (section 3); judged by `state_runtime_actors_arrive` and `state_removed_actors_gone` |
| Aircraft (`AAircraftMaster`) | GlobalAbilityHelpers.cpp:61, GA_StripFlight:109, SovietAirSupplyPad.cpp:364 (all through `SpawnUnitForPlayer`) | Yes, as above | The actor | Same | `UnitDies` AAircraftMaster.cpp:226 -> `UAircraftDeathComponent`; many `Destroy()` on retreat (:1007, :1216, :3305...) | Same as vehicles |
| Squad controllers (`ASquadController`, `ATeamWeaponController`) | Trainer / async spawner; reman SquadController.cpp:1417 | Yes when spawned at runtime (`FRTSNetHostSquads`, A2); map-placed ones not | Runtime: the actor plus puppets from the roster. Map: its own copy | Class in memory | `UnitInSquadDied` :929; map squads: roster record 0x04 | Class told ahead; unchanged otherwise |
| Soldiers (`ASquadUnit`) | `LoadSquadUnitsAsync` from the controller's BeginPlay (gate SquadController.cpp:1549); reinforcement SquadReinforcementComponent:665 | No (`SetReplicates(false)`), by design | Puppets from the roster; class loaded in the background (RTSNetClientSquads.cpp:313-345) | Nothing | Roster | Unchanged |
| Team weapon gun (`ATeamWeapon`) | `ATeamWeaponController::SpawnTeamWeapon` TeamWeaponController.cpp:1107 | Only with `-RTSNetTeamWeaponGuns` (A10) | Nothing by default | Client gates in files of another session | Blueprint via `FRTS_Collapse` | GAP (A10 stands) |
| Building expansions (`ABuildingExpansion`, an `AHPActorObjectsMaster`) | RTSAsyncSpawner.cpp:439 (gate :426), always at the spawner's own place, hidden, placed later (BuildingExpansionOwner.cpp:289-332); batch :1164 (gate :1157); GA_BuildingParachuteDrop.cpp:254 (no gate at the site) | No | Runtime: nothing. Map-placed: its own copy, which never changes | Actor, place, status (`EBuildingExpansionStatus`), owner, attachments, construction look | Pack BuildingExpansion.cpp:605, refund :371, sell RTSSellRules.cpp:511, owner BuildingExpansionOwner.cpp:348, death `UnitDies` :871 | Map-placed: removal told (section 5). Runtime: only behind `-RTSNetPlainActors`, see section 4. GAP by default |
| Standalone turrets (`AStandaloneTurret`, an `AHPActorObjectsMaster`) | SkirmishWallTurrets.cpp:277 (`SpawnUnitForPlayer`); BXP attachments BuildingExpansion.cpp:1857 (class unknown, Blueprint) | No | Runtime: nothing. Map: own copy, whose BeginPlay starts target search (StandaloneTurret.cpp:138-158, no gate) | Actor + turret aim + fire events | `UnitDies` :293, destroy in Blueprint; Soviet variants `Destroy()` themselves | Map-placed: removal told. Runtime: switch only. GAP by default |
| Turrets on vehicles and BXPs | Child actor components (Blueprint); runtime mounts `UEmbeddedTurretMountComponent` :261/:273, scheduled from BeginPlay :29 without gate, class picked with `FMath::RandRange` :176 | With their parent (child actors are created on each side) | A turret, possibly ANOTHER class than the host's | Seeded or told pick | With the parent | GAP, proposal P4 |
| Nomadic deploy (truck <-> building) | Same actor; mesh and collision change NomadicVehicle.cpp:793-923; attachments spawned without gate :2362/:2397 | The pawn yes, its state no | The truck stays a truck (commands are gated :724/:1116) | Deploy state as an event or replicated state | `UnitDies` :231, `SellBuilding` :296 | GAP (event step) |
| Field constructions (`AFieldConstruction`, `AFieldMine`: `ADestructableEnvActor`) | FieldConstructionAbilityComponent.cpp:430; RTSBarbedWireLine.cpp:853; AirDroppedMine.cpp:103 | No | Nothing | Actor + place; a mine must NOT be shown to the enemy | `HandleMineDetonation` FieldMine.cpp:231; `TriggerDestroyActor` (gated) | GAP (event step, D12) |
| Trenches, wire, hedgehogs (`ARTSFieldTrench`, `ARTSBarbedWireLine`, `ARTSHedgehogLine`: `AActor`) | The placement PREVIEW becomes the real actor (FieldTrenchPlacementComponent.cpp:113-121, BarbedWirePlacementComponent.cpp:95-102); enemy trenches EnemyBaseTrenchComponent:808 (gate :50) | No | Only on the machine that placed it | Host must spawn its own from the order's data | `EndPlay` | GAP, proposal P6 |
| Dig-in walls (`ADigInWall`, an `AHPActorObjectsMaster`), team weapon dig-in wall (`ATeamWeaponDigInWall`, `AActor`) | DigInComponent.cpp:221; TeamWeaponDigInComponent.cpp:215 | No | Nothing | Actor + place | `UnitDies` DigInWall.cpp:91 | `ADigInWall`: switch only. GAP by default |
| Vehicle wrecks | `FRTS_Collapse::OnDestroySpawnActors` FRTS_Collapse.cpp:444 (gate :416), class is a Blueprint `TSoftClassPtr` (unknown) | No | The vehicle just vanishes (channel close) | Wreck as an event (class + transform), spawned locally | Lifespan / scavenging | GAP (event step). Problem: `Owner->Destroy()` at :354/:387 is outside the gate, proposal P2 |
| Aircraft wrecks (`AAircraftWreckActor`) | AircraftDeathComponent.cpp:882/1077, no gate | No | Unknown: the client may spawn its own if the death path runs there | Event | Lifespan :1352 | GAP, proposal P5 |
| Soldier corpses, thrown crew bodies | Ragdoll on the same actor, then ISM corpse (RTSCorpseSubsystem.cpp:482); pooled ragdolls RTSRagdollSubsystem:106 | No | Puppet vanishes (A10) | Death event | - | GAP (event step) |
| Pickups (`AItemsMaster`: `AResourcePickup`, `ASupplyCratePickup`, `AWeaponPickup`) | ParachutedResourcePayload.cpp:296; weapon pickups Blueprint or map | No | Runtime: nothing. Map: own copy that is never taken | Actor; removal | ResourcePickup.cpp:134 (overlap gated :88); SquadUnit.cpp:4239 | Map-placed: removal told. Runtime: GAP |
| Drops (`AParachutedResourcePayload`, `AParachuteJumperProxy`, `AGliderTankDelivery`, `AEnemyAirDrop`) | GA_ResourceDrop.cpp:176, ParachuteJumperProxy.cpp:42, GliderTankDelivery via GA_GliderTankDrop.cpp:95; entry gated GlobalAbilitiesManager.cpp:1332 | No (their units and aircraft yes) | The aircraft and the landed units, not the parachutes and payloads | Presentation event | Self-destroy on landing | GAP (event step) |
| Projectiles, bombs, grenades, flares (`AProjectile` pooled, `ABombActor`, `AGrenadeActor`...) | Pools: SoA_TankProjectilesPool.cpp:38; GrenadeComponent:1148 (pool from BeginPlay, no gate) | No | Nothing fired by the host | Fire events (D14) | Pool | Listed only (D14) |
| Scavengeables (`AScavengeableObject`: `ADestructableEnvActor`) | ScavObjectAsyncLoader.cpp:63, load started in BeginPlay :19 without gate; ConvoyCargo.cpp:354 (gate :332); ParachutedResourcePayload.cpp:243 | No | The loader's objects: the client's OWN copy (not the host's) | Seeded/told spawn; removal | `TriggerDestroyActor` :282 (gated) | GAP, proposal P3 |
| Destructibles (`ADestructableEnvActor` family, walls, trees, bridges, apartments, spline pieces) | Map | No | Own copy that never breaks (destroy paths gated) | D12 event stream | `TriggerDestroyActor` DestructableEnvActor.cpp:67 | Left to D12 on purpose (section 5) |
| Supply points (`ASupplyPoint`) | Map | No | Initial owner for ever | Owner as event/state: minimap icon :508, flag material :520, holder parts :541, flag height :562 | - | GAP, section 6 |
| Capture actors (`ACaptureActor`) | Map; Blueprint spawns the replacement and destroys the actor (CaptureActor.cpp:205-224) | No | The uncaptured actor for ever | Replacement class + removal | Blueprint | GAP, section 6 |
| Resource nodes, Radixite crystals (`ACPPResourceMaster`: `ADestructableEnvActor`) | RadixitePoolCrystalsComponent.cpp:175 (component BeginPlay :56, no gate); Harvester.cpp:1753 | No | Own copies, own growth timers | Seeded or told | Depletion | GAP (economy step) |
| Vision bubbles, nuke, beam, rally point, previews | GA_ReconFlight:34, GA_RadixiteNuke:39/61, TrainerComponent.cpp:2017 | No | Nothing | Presentation events; rally point is local UI | Lifespan | Listed only |

Owner and team changes are in section 6.

## 2. What was built

1. **Class loading without a hitch** (section 3): the engine's own background loading of the classes of arriving actors, switched on per net driver on host and client of a networked match; plus a reliable "class in use" record so the client starts loading early and keeps the class in memory.
2. **World messages**: a new reliable client RPC on the state channel, `ClientReceiveWorld`, with two record kinds: class in use, map actor removed.
3. **Removed map actors** (section 5): the host notes the destroyed map-placed, non-replicated building expansions, turrets, dig-in walls and pickups by actor name; every client destroys its copy. Late join safe.
4. **Plain replicated actors** (section 4): the mechanism, behind the host switch `-RTSNetPlainActors`, off by default.
5. **Tests**: unit tests `RTS.Net.State.WorldRecords.*` with known bytes from an independent Python model; three new smoke checks; a removal drive for the smoke test.
6. **Item 8**: the rule of `state_soldier_position_cm` for soldiers in no view allows a correction that was lost once (section 8).

## 3. Class loading

### Measured before

Run s4_slice3f, client.log: client frame 803 lasted 1.33 s. It began with `FlushAsyncLoading(479)`. In it seven vehicles and their squads arrived; each first actor of a class stopped the frame for 100 to 400 ms; the second Panzer II Luchs, whose class was in memory by then, took 5 ms. All five saved runs have one such frame (0.7 to 1.4 s, from the gaps between the client's TRACK lines).

### Engine facts (UE 5.5, `Engine/Source/Runtime/Engine/`)

- The class is loaded where the client reads the export part of the bunch: `FNetGUIDCache::GetObjectFromNetGUID`, Private/PackageMapClient.cpp:3665-3950. Async off: `LoadPackage` on the spot (:3815-3821), in a cooked build an async load plus `FlushAsyncLoading` of it.
- Async on: `StartAsyncLoadingPackage` and return null (:3800-3813). The host marks the object "must be mapped" only when ITS mode is on (:884-890); the client reads that list only when ITS mode is on (Private/DataChannel.cpp:3069-3073), holds the actor's bunches in that actor channel (`PendingGuidResolves`, `QueuedBunches`, :3084-3170) and drains them when the class is there (:2852-2966). The queue is per actor channel: other actors and the state channel's byte-array RPCs keep flowing.
- Client on and host off: no must-be-mapped list, the archetype is unresolved, the bunch breaks the channel (PMC:628-640, :780; DC:3233-3243). So: both sides or neither.
- A package that someone else is already loading in the background is listened to, not flushed, when the mode is on (PMC:3864-3871); with the mode off it is a blocking `LoadPackage` (:3873-3878). So a preload by a streamable handle alone does not remove the hitch when the actor arrives before the load ends; with the mode on the two go together.
- The mode can be set per driver: `FNetGUIDCache::SetAsyncLoadMode(EAsyncLoadMode::ForceEnable)` (Classes/Engine/PackageMapClient.h:196-201, :230), `UNetDriver::GuidCache` is public (Classes/Engine/NetDriver.h:985). The engine does the same for replays (DemoNetDriver.cpp:974).
- In `UEngine::LoadMap` the pending net driver is moved to the world (UnrealEngine.cpp:15894) and a listen host starts to listen (:15918) before `InitializeActorsForPlay` (:15972), which fires `FWorldDelegates::OnWorldInitializedActors`. So at that delegate the net driver is there on both sides and nothing was sent or received yet.
- Spawn, initial properties and BeginPlay of an arriving actor still run inside one `ProcessBunch` (DC:3432-3437): background loading removes the load, not the BeginPlay cost (measured 5 ms for a vehicle).
- With the mode on, no timeout forces a load: after 30 s there is only a warning (DC:2985-3004). A package that fails to load marks the GUID broken and the bunch is processed without it (PMC:3609-3613).

### Design

- `URTSNetMatchBootstrap` binds `FWorldDelegates::OnWorldInitializedActors`; for a world of its own game instance that has a net driver it calls `SetLoadsNetClassesInBackground`, which sets `ForceEnable` on that driver's GUID cache. Called again from `OnGameModePostLogin` (host) and from the client channel's BeginPlay, both idempotent, for a world that got its driver after its actors were initialized.
- Off switch for the control run: `-RTSNetNoAsyncClassLoad`, which must be given to BOTH processes (`run_net_smoke.ps1 -NoAsyncClassLoad` does). It leaves the engine mode alone AND makes the client ignore the class records (counted as `loads_switched_off` in its WORLD line), so the run behaves as before this slice; with only the engine mode off, the client's early load could win the race against the actor and hide the hitch.
- "Class in use" records (`FRTSNetHostWorldRecords`, one list per client channel): at the channel's BeginPlay the Blueprint classes of all living runtime unit pawns and squad controllers; from then on every spawned one (`OnWorldActorSpawned`); and, earlier than any spawn, the class the async spawner starts to load (`FRTSNetClassUse::NoteClassAboutToBeUsed` from the two "start a new async loading request" branches of RTSAsyncSpawner.cpp: a trained unit's class is told about 2 s before it spawns, `TimeRemainingStartAsyncLoading`). Each class once per client.
- Client (`FRTSNetClientWorld`): `UAssetManager::GetStreamableManager().RequestAsyncLoad` per path, handle held for the life of the channel (at most 2048), so a class is loaded once per match and a second actor of it costs no load.
- What each part is for: the engine mode is the cure (no frame is ever stopped for a class). The records only shorten the time an actor waits in its channel and keep classes from being unloaded between two uses. Without the records the result is still correct.

### Consequences to know

- The mode is on from world init on the client, so it also covers the actors of the join (player controller, game state, player state, units already there). Classes the map references are in memory when the map is open and do not wait; a class that is not (a unit spawned before the join, a controller class only the host's game mode names) now waits in its own channel instead of stopping the frame, so those actors can arrive in another order than before. The client code of the state channel does not assume a controller or game state (the view code null-checks it). Not narrowed to "client on only after its channel began play" because then units present at the join would still stop the frame. This is the top unverified risk; its test is a run with `-JoinerGameController`.

- An actor whose class is still loading appears later on the client (as long as the load takes). Its keyframes arrive meanwhile; the client's unit table keeps a unit without an actor until the actor binds.
- With the mode on, ANY replicated reference to a loadable asset that is not in memory on the client (a mesh or material in a replicated property or RPC parameter) is also loaded in the background and holds that actor's bunches until it is there. The game replicates almost nothing of that kind today.
- A dedicated memory cost on the client: every unit class the match used stays loaded until the match ends. The host holds the same classes anyway.

## 4. Plain replicated actors (default off)

`FRTSNetHostPlainActors`, host switch `-RTSNetPlainActors`. With it every `AHPActorObjectsMaster` spawned during the match (building expansions, standalone turrets, dig-in walls) is made a replicated actor once it is initialized: always relevant, movement replication on (a BXP is spawned at the spawner and set down later; without movement the client would keep it there), short rotation format, 1 update a second, no dormancy.

Why off by default: a replicated actor runs its class's BeginPlay on the client, and for these classes that is not known to be safe.
- `ABuildingExpansion`: BeginPlay is only veterancy (BuildingExpansion.cpp:774), but `PostInitializeComponents` (:781) sets up cargo, deploy animation, crane, abilities; status, owner, attachments and construction look are not replicated, so the client would see a finished-looking or hidden building at the right place with the wrong state. The file belongs to another session.
- `AStandaloneTurret`: BeginPlay starts target search (:158) without a gate.
- `ADigInWall`: no BeginPlay of note; probably safe (unverified, Blueprint).

Why no dormancy: a dormant actor does not send `bHidden`, owner or place changes until `FlushNetDormancy` is called (NetDriver.cpp:5244, :5355-5360; DataChannel.cpp:4472-4525), and the calls would have to go into `BuildingExpansion.cpp` at every status change. At 1 Hz an awake, unchanged actor costs one property comparison per second per client. When the BXP session adds the status replication it can add the flush calls and switch dormancy on (late join is handled by the engine: NetworkObjectList.cpp:465-476; destroy of a dormant actor: NetDriver.cpp:4007-4017).

Safe today (always replicated): unit pawns, squad controllers. Unsafe or unknown: everything else in the inventory.

## 5. Removed map actors

A map-placed actor that does not replicate exists on the client as its own copy (role `ROLE_None`, remote role `ROLE_Authority`, Level.cpp:3325-3350). When the host destroys its actor nothing tells the client.

- Which actors (`FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold`): net-startup, not replicated, and an `AHPActorObjectsMaster` (building expansions, standalone turrets, dig-in walls) or an `AItemsMaster` (pickups). Squads have their own record (0x04 of the roster). The `ADestructableEnvActor` family is left out on purpose: walls, trees and buildings break with debris, holes and remnants, which is the event stream of D12; a bare removal would be a wrong picture (a wall that vanishes) and there are thousands of them.
- Host: `URTSNetMatchBootstrap::OnWorldActorDestroyed` (the handler that already watches map squads) adds the actor's name to `M_RemovedMapActorNames`; each channel feeds new names to its `FRTSNetHostWorldRecords` once per movement pass (`FeedRemovedMapActors`, an integer comparison when nothing is new). A channel that starts later feeds the whole list: late join safe, like record 0x04.
- Client (`FRTSNetClientWorld::RemoveMapActor`): finds the actor by name in the world's levels (`FName` with `FNAME_Find`, so a name off the network cannot grow the name table), asks the same rule again (a message cannot remove anything else), and calls `Destroy()`. Allowed on a client for a role-none actor (LevelActor.cpp:836-848). No death gameplay runs: not `UnitDies`, no wreck, no drop. `EndPlay(Destroyed)` does run, which is wanted: it deregisters from the unit manager, deselects, removes the BXP from its owner's list (BuildingExpansion.cpp:804-834).
- Client switch `-RTSNetRetireRemovedMapActors`: hide, no collision, no tick instead of destroy. For telling apart, in a test, what the removal does from what the class's end of play does. A retired copy stays in the unit manager and in selection, so it is not the default.
- A removed actor is never told "back": map actors are not respawned under their old name.

## 6. Owner and team changes (listed, not built)

| Change | Where | What the client would have to show |
|---|---|---|
| Supply point captured | `ASupplyPoint::SetOwningPlayer` SupplyPoint.cpp:441 (from :391, :432) | Minimap icon, flag material and height, holder parts, `BP_OnOwnerChanged` |
| Capture actor captured | `ACaptureActor::OnCaptureProgressComplete` CaptureActor.cpp:205; Blueprint replaces the actor | Replacement actor (class unknown, Blueprint), removal of the old |
| Unit changes owner (surrendering trucks, captured team weapons, reman) | `URTSComponent::ChangeOwningPlayer` RTSComponent.cpp:391 | Team colour, collision side, unit manager lists, selection rights |
| Abandoned team weapon | TeamWeapon.cpp:135 | State of the gun |

Not built: none is cheap and safe. Each runs gameplay on the client when applied through the existing function (collision side, game state lists, Blueprint events), and the owning player of a unit is part of player identity (D-series "PlayerIdentity_Orders_Economy"). They belong in the reliable event stream; a fourth world record kind "owner of actor X is now N" is the natural carrier once the client-side apply functions exist.

## 7. Wire format of a world message

Reliable RPC `ARTSNetStateChannel::ClientReceiveWorld(TArray<uint8>)`, at most 900 bytes, at most one message per frame, sent when the channel has room by the same test as a roster message, paid from the send budget as class Events.

```
byte 0        format version, 0x02
then records until the end:
  byte        kind: 0x01 class in use, 0x02 map actor removed
  kind 0x02 only:
    varuint   length of the level's package name in bytes; 0 = the persistent level
    bytes     UTF-8 text: the level's package name without the editor's play prefix (at most 400 bytes)
  varuint     length of the text in bytes (7 bits per byte, lowest first, top bit = more)
  bytes       UTF-8 text: the class path (at most 400 bytes) or the actor name (at most 255)
```

Format 2 added the level (section 17, C2). The known bytes below are those of format 1; the current ones are printed by `world_records_model.py` and held by the test file.

The reader refuses the whole message for another version, an unknown kind, an empty or too long text or bytes that end inside a record.

Known bytes (from `Tools/Multiplayer/world_records_model.py`; `--check` says the test file holds exactly these bytes, which only shows the test and the model agree: the C++ writer is checked against them when the tests first run):

- Three records, class `/Game/Units/Tank.Tank_C`, removed `Rus_BXP_Pit_C_4`, class `/Game/Units/Squad.Squad_C` (70 bytes): `01 | 01 17 2F47616D652F556E6974732F54616E6B2E54616E6B5F43 | 02 0F 5275735F4258505F5069745F435F34 | 01 19 2F47616D652F556E6974732F53717561642E53717561645F43`
- A path of 200 bytes: `01 01 C8 01` then the path (length in two bytes).
- Name `Träger_2`: `01 02 09 54 72 C3 A4 67 65 72 5F 32` (length counts UTF-8 bytes).

## 8. Item 8: the unseen soldier 5 m off in the loss run

Run s4_s3_loss (2% loss on the host's sends), read only. The failing rows are soldier 4 of squad 7 at drawn host time 56.895 (498.3 cm) and 57.095 (357.7 cm). The soldier was in no view, stepping every 0.5 s at 500 cm/s, and turned about at one step. The batch with the correction was lost. The host sent it again 0.26 to 0.27 s after the step (`ResendAfterSeconds` 0.25 s or 1.5 round trips, RTSKeyframeSendDecision.h:78), with the right state. So this is the expected cost of one lost batch, not a defect: until the resend the client walks on along the old course. Soldiers in a view stayed within 14.6 cm, vehicles within 55.5 cm.

Rule change, for rows in no view only (`compare_net_smoke_squads.py`): rows further off than 200 cm that are drawn within 0.30 s (resend wait 0.25 + frame and line 0.05 - render delay 0.1 + blend 0.1) of the end of a course change step are one "late repair" per step. The check passes only when there are no more late repairs than the host sent entries of moving soldiers again (`sent_resend_moving` of SOLDIERWHY) and each row is within 2 x speed x (step + 0.25 + 0.05 - 0.1) + 30 cm (727 cm here). Verified with the changed script on copies of the saved runs: s4_s3_loss now passes with `late_repairs=1 their_rows=2 their_max=498.3cm their_bound=727cm`; s4_s3_air, s4_slice3h, s4_slice3f, s4_slice3g have 0 late repairs and every other STATE_CHECK line is byte-identical to the output of the script before the change.

Weakness: the host resends without loss too when an answer is late (19 in s4_slice3f, whose client hung for 1.3 s), so a clean run with resends would be allowed that many late repairs. They still have to be within the bound and right after a course change step.

## 9. Tests

- Unit tests (`Game/Net/State/Tests/RTSNetWorldRecordsTests.cpp`): `RTS.Net.State.WorldRecords.Wire` (known bytes, round trip, two-byte length, UTF-8), `.WireRefusals` (every cut of the known message: only the three cuts between records are read; other version, unknown kind, empty text, too long name, endless length, record over the limit), `.HostList` (each record once, order, several messages for 200 names, a refused text does not block, a small limit loses nothing). The cut positions were checked with a second, independent Python reader.
- Smoke, both sides, every second (`Smoke/RTSNetSmokeRuntimeDrive.cpp`, inside `RTS_WITH_MAP_TESTS`): `FRAME side= lt= run_s= longest_ms= frames=` and `WORLD ...` (the channel's counts). Host with `-NetSmokeDriveRemovals` (`run_net_smoke.ps1 -DriveVehicles -DriveRemovals`): 30 s into the run it destroys the vehicle drive's spare vehicle (lane `spare`, `RTSNetSmoke::FindSpareDriveVehicle`; section 16) and the map-placed building expansion of a told kind whose name sorts last (only expansions: both sides write UNIT lines of those), and logs `REMOVAL removed lt= what= key= class=`.
- New checks (`Tools/Multiplayer/compare_net_smoke_runtime.py`):
  - `state_client_longest_frame_ms`: no client frame over 250 ms from 3 s into its run. Why 250: a frame with arrivals whose classes are loaded is tens of ms (5 ms per vehicle measured); 250 ms is what the clock check already calls a long frame (A11). If it fails in a first run, the count of blocking-load lines in client.log (printed in the check's line) tells the cause apart: zero such lines and a long frame means BeginPlay or uncooked Blueprint load work that the loader could not slice (the smoke runs uncooked with `-game`), not a blocking class load; then the limit, not the loading, is what to look at. A run without FRAME lines is judged from the gaps of the client's TRACK lines: all five saved runs FAIL (>= 608 to 1278 ms), which is today's behaviour. Required for every run.
  - `state_runtime_actors_arrive`: every actor the host spawned during the match and replicates (UNIT lines, origin=local repl=1, by net id) is in the client's UNIT lines as the same class within 5 s. Saved runs: 10 to 14 actors, all arrived, slowest 0.7 s. What the host spawned and does not replicate is listed in the line. Required with a drive.
  - `state_removed_actors_gone`: both removals happened; the client had UNIT lines of each key before and none from 4 s after; the client's channel removed exactly as many map actors as told, found each, refused none; no other unit of the map that the host still has is missing on the client. Required with `-DriveRemovals`. Tried on synthetic lines: passes for the good case and fails for each of: vehicle stays, map actor stays, only the count wrong, another map unit lost, removal drive failed.
- Controls that must fail: `-NoAsyncClassLoad` -> `state_client_longest_frame_ms`; `-ExtraClientFlags RTSNetRetireRemovedMapActors` -> `state_removed_actors_gone` (the copy keeps its UNIT lines, hidden).
- The clock check's allowance of 2 skipped samples (A11) was left in. Once a run shows no long frame it can go to 0.

## 10. Edits to existing files and why standalone is unchanged

| File | Edit | Standalone |
|---|---|---|
| `Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.cpp` (gameplay; BOM and CRLF kept; 5 lines added, none changed) | include; `FRTSNetClassUse::NoteClassAboutToBeUsed(this, path)` in the two branches that start a new async class load | The call resolves the world and returns at `World->GetNetDriver() == nullptr`. It runs once per class load request, not per frame or per spawn of a loaded class. No state of the spawner is read or written |
| `Game/Net/State/RTSNetMatchBootstrap.h/.cpp` | world-initialized handler, `SetLoadsNetClassesInBackground`, removed map actor names | The new handler returns at the same net driver test for every world. `OnWorldActorDestroyed` is only bound by `WatchMapSquadsOf`, which only a networked host's PostLogin calls |
| `Game/Net/State/RTSNetStateChannel.h/.cpp` | members, the world RPC, five one-line calls; view functions and shared constants moved to `RTSNetStateChannel_View.cpp` / `RTSNetStateChannelPrivate.h` (verbatim) | The channel is only spawned for a client of a networked match |
| `Game/Net/Smoke/RTSNetSmokeVehicleDrive.h/.cpp` | lane `spare` and `FindSpareDriveVehicle` (708 lines now; section 16) | Inside `RTS_WITH_MAP_TESTS` |
| `Game/Net/Smoke/RTSNetSmokeSubsystem.cpp` | include and one call in `TickRunning` | Inside `RTS_WITH_MAP_TESTS`; the smoke subsystem only runs with its command line |
| `Tools/Multiplayer/compare_net_smoke.py`, `compare_net_smoke_squads.py`, `run_net_smoke.ps1` | new checks, the item 8 rule, switches `-DriveRemovals`, `-NoAsyncClassLoad` | Tools |

New files: `Game/Net/State/RTSNetWorldRecords.h/.cpp`, `RTSNetHostWorld.h/.cpp`, `RTSNetClientWorld.h/.cpp`, `RTSNetStateChannelPrivate.h`, `RTSNetStateChannel_View.cpp`, `RTSNetStateChannel_World.cpp`, `Tests/RTSNetWorldRecordsTests.cpp`, `Game/Net/Smoke/RTSNetSmokeRuntimeDrive.h/.cpp`, `Tools/Multiplayer/compare_net_smoke_runtime.py`, `world_records_model.py`. No new UCLASS, no `RTS_SURVIVAL_API`.

## 11. Choices for the decision log

| Decision | Why | Not taken |
|---|---|---|
| The classes of arriving actors are loaded by the engine in the background (per net driver, host and client, networked matches only); the actor appears when its class is there | Only this removes the blocking load in every case, also for a class nobody announced; costs nothing per frame | `net.AllowAsyncLoading` cvar (process-wide, would also be on in a standalone process's replay drivers); preload by streamable handle alone (still blocks when the actor comes first); loading all training options of the match at map start (memory and load time for classes never used) |
| The host tells each client which unit classes are in use, at the start of the async load on the host; the client loads them and holds them for the match | Shortens the wait of the first actor of a class by the host's own load time (about 2 s for trained units); a class is loaded once per match | No message (correct, but every first actor waits its full load); letting handles go after a while (reload hitches of the loader, more code) |
| World messages are their own reliable RPC with their own format, not roster records | The roster has generations and a reset that rebuilds all puppets; classes and removed actors must not be replayed by it; no roster format bump | Records 0x06/0x07 in the roster |
| Removal of map actors is told for building expansions, turrets, dig-in walls and pickups; the client destroys its copy without death gameplay | These just have to be gone; `EndPlay` cleans the client's lists | Retire (hide) only: stays in unit manager and selection (kept as a test switch). Destructibles: left to D12, a vanishing wall is a wrong picture |
| Runtime building expansions, turrets and walls stay unreplicated by default; the mechanism is behind `-RTSNetPlainActors` | Their client BeginPlay and unreplicated state would show a wrong building; files belong to another session | Switch it on now (wrong state on screen, turrets searching targets on the client) |
| Plain actors, when on: awake at 1 Hz, no dormancy | Dormancy freezes hidden/owner/place until flushed, and the flush calls belong in another session's file | Dormant with flushes |
| `state_soldier_position_cm`: a lost correction for a soldier nobody sees is allowed, bounded and counted against the host's resends | It is the designed cost of loss (resend after 0.25 s) | Raising the 200 cm limit for all unseen rows; resending faster (bytes for everyone) |
| The engine's background loading is on for the client from world init, so also for the actors of the join | Units present at the join do not stop the frame either | Client on only after its channel began play (join-time units still block); see "Consequences" in section 3, test with `-JoinerGameController` |
| `state_client_longest_frame_ms` limit 250 ms, from 3 s into the client's run | Section 9 | 100 ms (no measurement of BeginPlay bursts yet), judging the join seconds too (the map open is not this slice) |

## 12. Gaps

- Runtime BXPs, turrets, dig-in walls, field constructions, trenches, wire, pickups, wrecks, drops, scavengeables, projectiles: not on the client (table in section 1).
- Destructibles: D12.
- Owner changes: section 6.
- A map actor of a told kind that the host destroyed before the host's own player logged in is not in the list (the list starts there, as for squads).
- The join itself (first 3 s of the client's run) is not judged by the frame check.
- BeginPlay cost of many actors arriving in one frame is not spread out.

## 13. Proposals for files of other sessions

- P1 `Buildings/BuildingExpansion/BuildingExpansion.cpp/.h`: replicate status, owner and placed transform (or send them as events), gate `PostInitializeComponents` gameplay on the client, call `FlushNetDormancy` at status changes; then `-RTSNetPlainActors` can become the default for BXPs. GA_BuildingParachuteDrop.cpp:254 needs a client gate at the spawn.
- P2 `Collapse/FRTS_Collapse/FRTS_Collapse.cpp:354/:387`: `Owner->Destroy()` is outside the client gate of :416; a client that runs this path destroys its replicated copy. Move it inside the gate.
- P3 `ScavObjectAsyncLoader.cpp:19`: BeginPlay starts the load without a gate, so the client spawns its own scavengeable. Gate it; the host's object needs the plain-actor path or a seeded spawn.
- P4 `EmbeddedTurretMountComponent.cpp:29/:176`: the turret class is picked with `FMath::RandRange` on each machine. Use the seeded map roll (SeededMapRolls note) or let the host tell.
- P5 `AircraftDeathComponent.cpp:882/1077`: wreck spawn without a gate.
- P6 Trench, wire and hedgehog placement: the preview actor of the issuing machine becomes the real actor (FieldTrenchPlacementComponent.cpp:113-121, BarbedWirePlacementComponent.cpp:95-102). The order must carry the data (points, class) and the host must spawn its own actor.
- P7 `StandaloneTurret.cpp:138-158`, `ATrackedTankMaster::BeginPlay` :244, `AAircraftMaster::BeginPlay` :188: target acquisition starts on the client too (it finds nothing there because the async target processor is null, GameUnitManager.cpp:800; not verified at runtime).
- P8 TeamWeaponController.cpp: A10 stands.

## 14. Review of the slice 3 round 10 diff (item 7)

Checked and found right: matching of acks by row serial, the roster generation byte in soldier batches. Findings, none fixed here (they are in the move sender and the roster, outside this slice's files):

- F1 (wrong picture, older than round 10): a soldier that is hidden and shown again with no roster message in between gets a new sender record with epoch 0 and sequence 0 (`AddUnit`, RTSNetMoveSender.cpp:77-81; RTSNetHostSquads.cpp:248-265, :362-365). The client's timeline takes the entries as old and acks them: the puppet stands still. Fix: `AddUnit(UnitId, RoundTripSeconds, uint8 FirstEpoch = 0)` with the old record's epoch + 1 kept in the member when it is taken out of the sender.
- F2 (stall without repair): on a roster generation mismatch RTSNetClientSoldierTable.cpp:79-83 returns before the entries are read, so the roster request never fires. Fix: note "ahead of roster" in `FRTSNetRosterResyncRule` and let the reset record carry the generation.
- F3: a batch that is ahead of its roster is dropped, not held (shows as a short freeze under loss).
- F4 (small): stats not counted for a tiny batch; only the last unknown squad is noted; a redundant serial bump in `ResetUnit`; no check for trailing bytes.
- Tests missing: hide-then-show without roster change, generation mismatch then repair, batch ahead of roster, serial wrap, two resets in a row, ack of a serial after a reset, tiny batch stats, trailing bytes, unknown squad list.

## 15. Unverified, and compile risks

- Nothing was compiled. Risks: the engine symbols used were looked up in the 5.5 source (`FActorsInitializedParams` is a global struct, World.h:541; `GetReplicatedMovement_Mutable`, Actor.h:4491; `ERotatorQuantization`, ReplicatedState.h:23; `FString::ConstructFromPtrSize`; `TestEqual` with `int64`), their use was not compiled; the UFUNCTION `ClientReceiveWorld` needs the header tool to run; unity builds: the shared constants are in one private header, each new .cpp has its own private namespace.
- That `ForceEnable` set at `OnWorldInitializedActors` comes before the first bunch on both sides is read from `UEngine::LoadMap`, not run.
- That the engine's background mode has no side effect on this game's existing replicated references (section 3, consequences).
- That a client's `Destroy()` of a map BXP copy runs no harmful Blueprint `EndPlay`/`Destroyed` event (Blueprints not read).
- That the spare drive vehicle (section 16) has a net id at 30 s, and that the smoke map has a map BXP of a told kind (it has map `bxp` UNIT rows; that they are `AHPActorObjectsMaster` is from the class chain).
- The 250 ms limit against real frames with arrivals: only the 5 ms figure and the old runs' gaps support it.
- First run to make: `run_net_smoke.ps1 -Label s4_slice4 -Seconds 90 -DriveVehicles -DriveSquads -DriveRemovals`, then the same with `-NoAsyncClassLoad` (frame check must fail).

## 16. After the first run (`s4_slice4`): two smoke fixes

The run: build clean, unit tests 122 of 122, 20 of 21 checks pass, `state_client_longest_frame_ms` 66.8 ms (600 to 1300 ms before), the map expansion's removal reached the client (`map_actors_removed=1`, `not_found=0`). Two things were wrong in the test, none in the game code.

- **The removal drive had no vehicle** (`REMOVAL failed what=runtime_vehicle reason=no_parked_drive_vehicle`): the parked_far vehicle is only planned when the far lane exists and has room, and this run had none. The vehicle drive now plans one vehicle of its own for the removal, only with `-NetSmokeDriveRemovals`: a Luchs (a class the drive already spawns, so no new class load) in the new lane `spare`, standing two lane spacings beside the anchor, next to the last near lane. `RTSNetSmoke::FindSpareDriveVehicle` hands it to the removal drive; the reason on failure is `no_spare_drive_vehicle`. Without the switch nothing is planned, so every other run keeps its lines. With it: one more `DRIVE spawned` line with `lane=spare`; the lane is neither near nor far, so it is in no row of the lane checks and gets no drive order; it stands, so it adds rows to `state_no_engine_movement`, one vehicle to `state_runtime_vehicles_arrive` and `state_runtime_actors_arrive` and one entry (lane `spare`, no minimum of samples asked) to `state_vehicle_position_cm` until it is destroyed. Checked with a copy of the run's `results.txt` that got such a vehicle's lines added: no other check line changes. The map actor of the removal drive is the last-named `ABuildingExpansion` that `FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold` accepts (reason on failure `no_map_building_expansion_of_a_told_kind`).
- **`gate5_no_gameplay_actor_removed_on_client_by_itself` counted the removal the host told** (`Rus_BXP_ML20Pit_C:1`). `FRTSNetClientWorld` now says while it destroys a map actor for a world record (`GetIsRemovingMapActor`, true only around its `Destroy()` call, as `FRTSNetClientSquads::GetIsRemovingMapSquad` does for squads). The probe leaves out what is destroyed in that moment, which is the actor and anything it takes along, and prints the number: `removed_on_host_world_record_not_counted=`. Any other removal is counted as before. A flag over the call instead of a list of removed names: a name list would not cover actors the expansion destroys with it, and a later actor of the same name would be left out wrongly.
- The WORLD line of the client also prints `loads_switched_off=` (class loads not started because `-RTSNetNoAsyncClassLoad` is set).
- **Late repairs (section 8), changed by the coordinator**: the number allowed is now the smaller of the host's `sent_resend_moving` and the host batches lost (`settled_sent - settled_acked` of the last host STATE line that has `settled_sent`). A clean run allows none, which closes the weakness named in section 8.

Not compiled. `RTSNetSmokeVehicleDrive.cpp` is at 708 lines, `RTSNetSmokeSpawnProbes.cpp` at 684.

## 17. After the review of the slice (C1 to C8)

Not compiled, not run in Unreal. `world_records_model.py --check` says the test file holds the model's bytes for all four known messages; the comparator was run on a copy of `s4_slice4` with made-up lines of the new kinds.

### C1. The two halves of class loading can be switched off apart

The passing run proved the class records, not the engine's background loading: the client had loaded every class about a second before the actors came. Two more switches, each for BOTH processes:

| Switch (`run_net_smoke.ps1` parameter) | Class records acted on by the client | Engine loads in the background |
|---|---|---|
| none | yes | yes |
| `-RTSNetNoClassRecords` (`-NoClassRecords`) | no | yes |
| `-RTSNetNoEngineAsyncLoad` (`-NoEngineAsyncLoad`) | yes | no |
| `-RTSNetNoAsyncClassLoad` (`-NoAsyncClassLoad`) | no | no |

`URTSNetMatchBootstrap::GetLoadsNetClassesAhead` (records) and `GetUsesEngineBackgroundLoad` (engine mode) read them. The host still sends its records with `-RTSNetNoClassRecords`; the client counts them in `loads_switched_off`.

The engine writes its background loads to `LogNetPackageMap` at verbosity Log (PackageMapClient.cpp:3805 "GetObjectFromNetGUID: Async loading package", :3868 "Listening to existing async load", :3876 "Blocking load of"); the category's default is Warning (CoreGlobals.h:34), so the runner now passes `-LogCmds="LogNetPackageMap Log"` to both processes. The frame check's detail line counts them: `engine_async_load_lines=` beside the blocking-load lines and the client's `classes_loaded` / `loads_requested` / `loads_switched_off`. With `-NoClassRecords` a passing frame check and `engine_async_load_lines` above zero is the proof of the engine half.

### C2. A map actor is named by its level and its name

A bare actor name names nothing when two levels of a world each hold an actor of that name. `FRTSNetMapActorKey` (level package, actor name): the level's package name with the editor's play prefix taken off (`UWorld::RemovePIEPrefix`, as the engine does for a destroyed startup actor), empty for the persistent level, so a map without sublevels sends one extra zero byte per record.

- Host: `FRTSNetWorldRules::MakeMapActorKey`; the bootstrap keeps keys (`GetRemovedMapActorKeys`), the host list's set is keyed on level and name.
- Client: looks up the level (`FindLevelOfMap`), then the actor in that level only (`FindObjectFast` with an `FNAME_Find` name).
- A record whose level is not there is kept (at most 256, `FRTSNetWaitingMapActors::MaxWaiting`; more are counted in `MapActorsWaitingDropped`; a record whose level is there and whose actor is not is dropped, see section 19, M3) and tried again from `FWorldDelegates::LevelAddedToWorld` (`MapActorsFoundLater`). The handler is only registered once something waits.
- Unit test "the same name in two levels is two actors" in `RTS.Net.State.WorldRecords.HostList` (known bytes `KnownTwoLevelsMessage`).

Known limit, NOT fixed: the roster's record for a removed map squad (0x04) carries the bare actor name and `FindSquadOfMap` (RTSNetClientSquads.cpp) takes the first match over all levels. Carrying the level needs a change of that record, so a roster format change (the roster went to format 3 in the F1-F4 work, which is kept apart from this slice). A second limit of the same kind: a level instance loaded twice gives two levels of different package names only when the engine names them so; that was not tested.

### C3. Mission code does not answer a removal on a client

One early return at the top of each handler, `FRTSNetRole::GetIsConnectedClient`, which is false without a net driver (one pointer test in a standalone game): `UMissionBase::Tracking_OnTrackedActorDestroyed` (after its null test), `AMissionManager::OnTrackedEnemyActorDestroyed`, `USurvivalSovietBaseComponent::OnTrackedStructureDestroyed`. `git status` showed none of the three files changed by another session.

### C4. Turrets and mortar batteries leave the unit manager

`AStandaloneTurret` and `AColdMortarBattery` deregister only in `UnitDies`. Before `Destroy()` the client now calls the same public function their death code calls (`URTSComponent::DeregisterFromGameState`, only when the component was added) and nothing else of that code. A building expansion needs nothing: it deregisters in its end of play.

What a stale entry would have done (read in GameUnitManager.cpp, not seen in a run): `FGameUnitsOfPlayer::Actors` is read by the health bar visibility passes (:699, :752), the unit count and the detailed state list (:897, :918), the closest-target search (:1960), `FindGenericActorUnitForPlayer` (:2007, skips invalid entries) and the target snapshot (:2088). The manager drops invalid entries itself on a repeating timer (`CleanupInvalidActorReferences`, :2038, every `UnitMngrCleanUpInterval`). So the entry of a destroyed copy would have stayed for at most one such interval: a count one too high and a destroyed actor in the list for that long. Only :2007 was checked for a validity test; the other readers were not read line by line, and whether each runs on a client was not traced.

### C5. The apartment selectable is not a told kind

`FRTSNetWorldRules::GetIsClassWhoseMapRemovalIsTold(const UClass&)` is the class part of the rule, used by host and client alike: not an `AApartmentGarrisonSelectable`, else an `AHPActorObjectsMaster` or an `AItemsMaster`. Unit test `RTS.Net.State.WorldRecords.ClassesWhoseRemovalIsTold`. `ATestTurretOwner` (a test class) still matches; left alone.

### C6. World records cannot starve

`SendWorldRecordsIfDue` now says whether a message went. When it found no room, the next movement pass sends world records first, and when the budget is still short of one message (916 bytes) movement waits that frame (`MovePassesHeldForWorld`), the same rule the roster has. The roster keeps its place before world records. A frame that tried before movement does not try again after it: one try, at most one world message per frame. The budget always holds one message when full (its capacity is at least 916 bytes, RTSNetSendBudget.h:62), so the wait ends. The host WORLD line prints `moves_held_for_world=`; the removed check prints the host's `sends_held`, `moves_held_for_world` and fails when the host ends with a record unsent.

### C7. Small ones

- `MapActorsRemoved` counts what `Destroy()` reports; a refusal counts in `MapActorsNotDestroyed` (the check fails on it).
- The engine mode is also set from `FWorldDelegates::OnNetDriverCreated`, on the game net driver only: a host that starts to listen after its world began play is covered. A standalone game creates no game net driver.
- A class record's path is only loaded when it starts with `/Game/` and ends with `_C` (`FRTSNetWorldRecordWire::GetIsLoadableClassPath`, unit test in `WireRefusals`); others count in `ClassLoadsRefused`.
- Classes are named ahead only for kinds of unit the engine brings to a client: `FRTSNetClassUse::NoteClassAboutToBeUsed` takes the training option's unit type and leaves for a building expansion, a standalone turret and a garrison building (`FRTSNetWorldRules::GetIsUnitTypeAClientReceives`, unit test). The spawner's two calls pass `TrainingOption.UnitType`; they stay behind the same standalone exit.

### C8. Smoke test and comparator

- Map keys are `M:<name>` in the persistent level and `M:<level package>|<name>` elsewhere, in UNIT and REMOVAL lines alike (`RTSNetSmoke::GetKeyOfMapActor`). A map without sublevels keeps its keys.
- New REMOVAL lines: the host writes `told key=` the frame its list of removed map actors gets one, the client `client_removed key=` the frame its channel takes one out. The check compares the two by key (`told_not_removed`, `removed_not_told`); it no longer compares counts.
- The removal drive kills the map's building expansion with a fatal hit (`TakeDamage`, 100 times its full health; the kill order only when that left it alive, with a `note` line), so its own death code runs. For that actor the check counts from the `told` line, the end of the host's death sequence, and prints `host_death_sequence=<s>`: for that long the client's copy stands intact. A pit without a Blueprint death sinks for `FRTSVerticalCollapseSettings::CollapseTime` (default 1.0 s; the value each Blueprint sets was not looked up) before it is destroyed, so about a second is expected; a Blueprint death takes what its graph takes. The run reports the real time. During it the host's rows of that actor say dead and the client's say alive: the sampled-units table of `compare.txt` (health and alive shares, reported, not a check) shows that difference.
- A removed actor of a kind neither side writes UNIT lines of (a pickup: no owner, no health) is judged on its `told` and `client_removed` lines alone (within 4 s).
- The drive also destroys one standalone turret and one pickup of the map of a told kind when the map has them (`what=map_turret`, `what=map_pickup`), else it writes `REMOVAL none`. Whether the smoke map has any was not looked up (no search over Content).
- Arrival check: prints `fastest=` too and says in its detail that both sides write once a second at their own moment, so a delay is known to within 1 s and a negative one is not an early arrival.

### Edits to existing gameplay files and why standalone is unchanged

| File | Edit | Standalone |
|---|---|---|
| `Missions/MissionClasses/MissionBase/MissionBase.cpp`, `Missions/MissionManager/MissionManager.cpp`, `SurvivalMode/SovietBases/SurvivalSovietBaseComponent.cpp` | one include, one early return (C3) | `GetIsConnectedClient` is false without a net driver |
| `Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.cpp` | the two calls of slice 4 pass the unit type | the callee still leaves at `GetIsNetworkedMatch` |

### Compile risks

`FWorldDelegates::OnNetDriverCreated` taken as `(UWorld*, UNetDriver*)` (World.h:4218) and `LevelAddedToWorld` as `(ULevel*, UWorld*)`; `NAME_GameNetDriver`; `FindObjectFast<AActor>(ULevel*, FName)`; `AddRaw` on a plain class that the channel owns (removed in the destructor); the test file now includes actor headers of the game.

### Measured (four runs, `-DriveVehicles -DriveSquads -DriveRemovals`, built and run by the coordinator)

| Run | Longest client frame | Notes |
|---|---|---|
| both halves on | 112 ms | pass |
| `-NoClassRecords` (engine half alone) | 46 ms | pass, `engine_async_load_lines=9` |
| `-NoEngineAsyncLoad` (class records alone) | 43 ms | pass |
| `-NoAsyncClassLoad` (neither) | 699 ms | FAIL, as it must |

Each half alone keeps the client under the 250 ms limit; without both it does not. Build clean, unit tests 131 of 131, 21 of 21 state checks in the two-process run. Removals: the vehicle, the map pit through its real death (host death sequence 1.19 to 1.39 s, during which the client's copy stands), a map pickup; from the host's `told` line to the client's removal 0.01 to 0.04 s. The smoke map has no map-placed standalone turret.

## 18. Smoke lines and checks added after those runs

Not compiled, not run in Unreal; the comparator was run on a copy of `s4_slice4` with made-up fields and lines.

- **Repair counters (F1-F4) in the lines.** Client SOLDIERS line: `held_batches_read`, `held_now`, `held_total`, `held_expired`, `held_pushed_out`, `held_refused`, `batches_too_short`, `batches_trailing_bytes`, `unknown_squads_of_last_batch` (beside `batches_ahead_of_roster`, `roster_requests`, `batches_unknown_slot`, which it had). Host SQUADS line: `carried_epoch_adds` (new host counter `FRTSNetHostSquadsStats::SoldiersAddedWithCarriedEpoch`, one addition where the soldier is given back to the sender). `state_soldiers_match_roster` prints them as `repair_counters=[...]`; it fails when `batches_too_short` or `batches_trailing_bytes` is above 0, the rest is not judged. There is no counter of roster requests by reason: `roster_requests` counts every request.
- **Clock check.** The allowance of 2 skipped samples (decision A11) now only holds for a run that loads classes on the spot: the client's last WORLD line has `loads_switched_off` above 0 and `engine_background_load=0` (new field), which is `-NoAsyncClassLoad`; also for a run without a client WORLD line. Every other run may skip none. A WORLD line from before the new field counts as 0, so the earlier `-NoClassRecords` run keeps the allowance when compared again.
- **Hide and show (`run_net_smoke.ps1 -DriveHideShow`, host switch `-NetSmokeDriveHideShow`, off by default).** 12 s after the client was told of it, the host takes the last soldier of its standing squad out of sight for 2 s (hidden and without collision, the two things `FRTSNetHostSquadSetup::GetIsSoldierHiddenFromClient` reads; set by the test on the actor, not through the cargo code) and brings it back. New check `state_soldier_shown_again`: the client drew no un-hidden puppet of that slot during the hiding, and from 3 s after the show draws it from keyframes within 60 cm of the host's soldier, with a timeline epoch it did not have before (client TRACK lines now print `epoch=` and `hidden=`), and the host's `carried_epoch_adds` is 1 or more. With the F1 defect the new sender record would start at epoch 0 again and the epoch test fails.
- What that step does not reach: in a run without loss the host's roster message goes out in the frame the host sees the hiding, so the client IS told (hidden, then shown). The F1 case proper, a soldier back before any roster message went out, needs the roster held for want of send budget or reliable room in exactly those frames; a test cannot force that without a seam in the channel. The unit test `RTS.Net.State.MoveSender.EpochCarriedOver` covers that case.
- The step is opt-in because the hidden soldier's rows may touch the two host-view presentation checks for those 2 s; that was not tried.

## 19. Second review of the fixes: M2, M3, M4, L4, L8

Not compiled, not run in Unreal. No byte of a batch, a roster message or a world message changed: protocol version 5, roster format 3 and world format 2 stay, both python models still agree with their known bytes. One new RPC (`ServerReportWireMismatch`).

### M2. A host of another protocol version is refused, and told so

Before, `BeginPlay_InitClientSide` threw away what `SetWireSetup` returned: a client that could not read the host's batches read none, acknowledged none, and the host sent everything again for ever.

- `ERTSNetWireVerdict` and `FRTSNetWireSetup::GetVerdict()` (RTSNetMoveEntry.h, pure): `Usable`, `OtherProtocol` (judged first), `NoGrid`. Unit test `RTS.Net.State.Wire.Verdict`.
- Client (`ARTSNetStateChannel::BeginPlay_CheckWire`): on any verdict but `Usable` it sets `bM_HasWireMismatch` and logs one error with the host's version, its own and the verdict. From then on `ClientReceiveState`, `ClientReceiveRoster` and `ClientReceiveWorld` return before reading (counted in `ReceivedUnderWireMismatch`), nothing is acknowledged, the tick draws nothing, sends no view and asks for no roster; its first tick sends `ServerReportWireMismatch(own version, verdict)` once (reliable; no existing client-to-host call fits: the acknowledgement and the view report are unreliable and carry other things).
- Host (`ServerReportWireMismatch_Implementation`): sets the same flag on that client's channel, logs one error, and its tick returns before the move pass and the heartbeat: no batch, no roster message, no world message goes to that client any more. Other clients are not touched. The connection itself stays; whether such a client should be dropped from the match is not decided here.
- `FRTSNetWireSetup::CurrentProtocolVersion` is now, by its comment, also counted up when the layout of a roster message or a world message changes: it is the one number a client checks before it reads anything. The roster and world format bytes stay as the readers' own check.
- Smoke: `wire_mismatch=` in the STATE lines of both sides, `unread_for_wire=` on the client's. New state check `state_wire_matches` in `compare_net_smoke.py` (fails when any line of either side says 1; passes with a remark for logs without the field), so a full run now has one check more than before.
- The engine's own version handshake normally keeps two different builds from connecting at all; this is what happens when it does not.

### M3. Only a record whose level is missing waits

`FRTSNetClientWorld` kept every record that found no copy, also when the level was loaded and the actor simply not there (this client destroyed its copy itself, or never had one). Those can never be carried out; 256 of them filled the list and a later record for a streaming level that had not loaded yet was dropped.

- `ERTSNetMapActorLookup` (`LevelNotLoaded`, `ActorNotFound`, `Found`) is what `TryRemoveMapActor` returns now.
- `FRTSNetWaitingMapActors` (RTSNetWorldRecords.h, pure): `KeepIfLevelMissing(Key, Lookup)` keeps only `LevelNotLoaded`, each key once, at most `MaxWaiting` = 256.
- `ActorNotFound` is counted in `MapActorsNotFound` and dropped; `LevelNotLoaded` is counted in the new `MapActorsLevelNotLoaded`. When a level is added, a waiting record whose level is now there leaves the list whether its actor was found (`MapActorsFoundLater`) or not (`MapActorsNotFound`).
- Client WORLD line: `map_actors_level_not_loaded=`, `map_actors_waiting_dropped=`.
- Unit test `RTS.Net.State.WorldRecords.WaitingMapActors`: a persistent-level record without an actor is not kept; 257 such records fill nothing; a record of a level that is not loaded is then kept, once; the 257th waiting record is dropped and counted.

### M4. Levels that each machine names for itself

Read, not run:

- `Procedural/CustomNodes/SpawnLevelInstance/PCGSpawnLevelInstance.cpp`: `FPCGSpawnLevelInstanceElement::ExecuteInternal` is not inside `WITH_EDITOR` (only `EnsureLoadedForEditorPreview` is). It spawns `ALevelInstance` actors with `SpawnActor` (deferred, no name given), sets the world asset and finishes the spawn. So it runs in a game.
- The survival mode generates PCG during play: `GenerationTrigger = GenerateOnDemand` in `SurvivalMode/MapContent/SurvivalMapContentVolume.cpp`, `SurvivalMode/PointsOfInterest/SurvivalPOIPCGNodes.cpp` and `SurvivalMode/SovietBases/PCG/SurvivalSovietBasePCGNodes.cpp`.
- The project calls `ULevelStreamingDynamic::LoadLevelInstance` nowhere itself; the only user of level-instance code is the PCG node above.
- Engine: a level instance's level is loaded under the package name `<source>_LevelInstance_<id>_<n>` (LevelInstanceLevelStreaming.cpp). The id (`FLevelInstanceID`, LevelInstanceSubsystem.cpp) is hashed from the actor's name and its world only when the actor's name is stable for networking (an actor saved in a map), and from the actor's level-instance GUID. An actor spawned during play has a name and a GUID each machine makes up (`FLevelInstanceActorGuid::AssignIfInvalid`, a new GUID), unless the level-instance actor replicates: then the client takes the host's GUID (`ALevelInstance::LevelInstanceSpawnGuid`, replicated). `ALevelInstance` does not replicate by default and the PCG node does not switch it on.
- `ULevel::InitializeNetworkActors` marks every actor a level brings along as a net startup actor (`bNetLoadOnClient`), also in a level that was loaded during play. So actors inside such a level instance did pass the old rule and were told.
- None of the three survival generation sites asks whether it runs on a host or a client: as the code stands, each machine would generate for itself.

So: a level instance placed in a map has the same package name on host and client, and the level key of C2 works for it. A level instance spawned during play (the survival maps' generated content) has a different package name on every machine; a removal record for an actor inside it would name a level the client does not have, and wait in the list for ever.

What was done (the cheap and safe half): the host does not tell such removals.

- `FRTSNetWorldRules::GetIsInLevelNamedAlikeOnBothSides(Actor)`: walks from the actor's level outwards through its owning level-instance actors (`ULevelInstanceSubsystem::GetOwningLevelInstance`, at most 8 deep); true for the persistent level, for a sublevel and for a partition cell that no level instance owns; false as soon as an owning level-instance actor is neither `IsNameStableForNetworking()` (placed in a map) nor replicated (the client has the host's GUID).
- `GetIsMapActorWhoseRemovalIsTold` = `GetIsMapActorOfToldKind` (what it was) and that. The bootstrap's destroy watcher asks the kind first, so the level walk only runs for a destroyed map actor of a told kind; it counts the refused ones (`URTSNetMatchBootstrap::GetNumRemovalsNotToldForLevel`), host WORLD line `removals_not_told_for_level=`.
- Known limit: in a networked match on a map with level instances spawned during play, a map actor inside such a level that dies on the host stays standing on the client. Whether those actors even are the same on both machines is a question of the generation being seeded alike on both, which is outside this slice (`SeededMapRolls_ActorProxy_Multiplayer.md`); if it is, the stable key to use is the owning level-instance actor's place in the generation (source level package plus spawn index or transform), carried in the record instead of the package name. That needs the PCG node to give its actors a deterministic name, a gameplay file, and a world format change; not done.
- Not verified: that a replicated level-instance actor really gives both sides the same package name (read from the GUID code only; nothing in the project spawns one), and what the editor does in a play session (`AssignIfInvalid` is compiled out of editor builds).

### L4. The messages that the movement waits for fit the bucket

`RTSNetStateChannel.cpp` has two `static_assert`s: `FRTSNetRosterWire::MaxMessageBytes` and `FRTSNetWorldRecordWire::MaxMessageBytes` are not larger than `FRTSNetMoveBatch::MaxBatchBytes`. The send budget's bucket holds at least one movement batch plus the assumed RPC overhead, and the C6 wait asks for a message's size plus that same overhead, so the wait always ends.

### L8. Class paths outside /Game/

The rule stays: only a class path under `/Game/` that ends in `_C` is loaded ahead; any other is counted (`ClassLoadsRefused`). Known limit: a unit class that lives in a plugin's content (mounted under another root than `/Game/`) is not loaded ahead on the client; the engine loads it when its actor arrives, with the long frame the class records exist to avoid. Whether the project has such a class was not looked up (no search over Content/).

### Accepted, not done

L1, L3, L5 and L7 of the second review are accepted as they stand and were not changed in this round.

### Edits to existing gameplay files

None. Everything is in `Game/Net/`, `Tools/Multiplayer/` and these notes. Single player: the channel actor does not exist outside a networked match, and the level walk runs only for a destroyed map actor of a told kind (the bootstrap's destroy watcher) and in the client's removal.

### Compile risks

- `RTSNetHostWorld.cpp` includes `LevelInstance/LevelInstanceInterface.h` and `LevelInstance/LevelInstanceSubsystem.h` and casts the `ILevelInstanceInterface*` to `AActor` with `Cast` (the engine does the same in LevelInstanceSubsystem.cpp).
- `RTSNetRosterResync.h` now includes `Keyframes/RTSKeyframeSendDecision.h` for the `static_assert`.
- The test helpers of `RTSNetRosterRepairTests.cpp` moved to `Tests/RTSNetRosterRepairTestBench.h` (free functions made `inline`), shared with the new `Tests/RTSNetRosterRepairTimingTests.cpp`.
- New `UFUNCTION(Server, Reliable) ServerReportWireMismatch(uint8, uint8)` on `ARTSNetStateChannel`.
