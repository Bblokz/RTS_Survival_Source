# ASquadController, FRTSUnitOwnerSpawning, AEnemyPlacementActor, overlap handlers: client gates 5 and 6 (multiplayer, phase 2 step 3)

Status: written 2026-12-17, revised the same day after the first build, the smoke run `step3_first` and a review.
The first version was built and run (section 7); **the revision is not built and not run.** Paths relative to `Source/RTS_Survival/` unless they start with
`Tools/` or `Docs/`. Design context: `HostModel_Design_Multiplayer.md` sections 4 to 6. Earlier steps:
`NetSmokeHarness_ClientGates_Phase2Step1_Multiplayer.md` (gates 1, 2),
`ClientGates3And4_Damage_Timers_Phase2Step2_Multiplayer.md` (gates 3, 4).

## 1. What this step adds

1. **Gate 5:** a connected client spawns and removes no gameplay actor by itself.
2. **Gate 6:** overlap handlers that change game state do nothing on a connected client.
3. Four client checks in the net smoke test, and a corrected "where did this actor come from" in its world reader.

Every gate is the one test `FRTSNetRole::GetIsConnectedClient` (`Game/Net/RTSNetRole.h`): false in a standalone
game (one pointer test) and on the listen-server host. 45 gates in 30 files; no signature changed; before-copies of
every edited file are in the scratchpad folder `p2s3_before/` of the session that wrote this. Line numbers of gated
rows are the gate itself after this step's edits; lines in the other tables come from the read-only inventory.

## 2. Three engine facts the inventory rests on (read in the engine source)

| Fact | Where | Consequence |
| --- | --- | --- |
| No C++ class of the game sets `bReplicates`. Pawns and characters replicate by engine default (`Pawn.cpp:84`); plain actors do not | grep over the module | Replicate: `ATankMaster`, `ANomadicVehicle`, `AAircraftMaster`, `ASquadUnit`. Do **not** replicate: `ASquadController`, `ATeamWeaponController`, `ATeamWeapon`, `ABuildingExpansion`, `AStandaloneTurret`, enemy controllers, placement actors, trenches, mines, pickups, props. Blueprints can override this; they are unread |
| A map actor that does not replicate has role `ROLE_None` on a client: `ULevel::InitializeNetworkActors` calls `ExchangeNetRoles(true)`, which swaps Authority with the remote role None (`Level.cpp:3338-3350`, `Actor.cpp:4230`). An actor the client spawns itself keeps Authority | engine | (a) `HasAuthority()` is **false** on a client for every map-placed actor, so the existing `HasAuthority` tests of the skirmish components do stop map-placed owners, but pass for anything the client spawned itself. (b) The smoke test's world reader took "no authority" for "driven by the host": the 16 "replicated" client units of `step2_final` included the client's own copies of squad controllers and expansions. Fixed in this step (section 7) |
| `UWorld::DestroyActor` refuses when the local role is a proxy (`LevelActor.cpp:844`); it allows Authority and None | engine | A client's `Destroy()` of an actor the host replicates is refused. What a client can really remove: actors it spawned itself and its own copies of non-replicated map actors |

Two facts of the game: `FRTS_Statics::GetAsyncSpawner` answers null on a spectator client (no `ACPPController`, and
no `ARTSAsyncSpawner` actor exists: `step2_final` shows host 1, client 0), and missions and the survival director
never start there (both wait for an `ACPPController`).

## 3. The rule that tells gameplay from looks

**Gated (gameplay):** an actor that has health or an owner, can be selected, targeted, harvested, scavenged,
captured or picked up, blocks units or navigation, deals damage, changes resources, or gives vision; and any actor
whose class replicates (a replicated class spawned on a client is a local duplicate the host knows nothing of).

**Not gated (looks):** Niagara and effect holders, decals, sounds and their pooled owners, widgets and widget pool
actors, preview meshes, instanced mesh pools, cameras, the client's own HUD, controller and spectator pawn; and
**dormant pools**: parked ragdolls, dormant projectiles, the bomb and grenade pools, the fire manager. A pooled
object does nothing until a shot or a death wakes it, and a client decides neither (gates 2 and 3).

**Spawned at map start, one rule (design decision D13):** a spawn at BeginPlay that is **fully determined by map
data** (a fixed class at a fixed place, no random roll, no game state) stays **local on both sides** and is not
gated; the host and the client build the same actors and address them by matching ids (spline name plus index) once
host events need to name a piece. A spawn that uses **randomness or game state** is **host-only** and gated.

| Spawn at map start | The same on host and client? | State |
| --- | --- | --- |
| `ARTSActorSpline` (`RTSActorSpline.cpp`, `BuildRuntimeActors`) | **Only under conditions**, see below | Local, not gated; **one exception, gated** (4.1 row 26): a class that replicates is not placed on a client |
| `UProceduralDestructibleSplineSpawner` (`:414`) and the `ADestructibleSplineActor` pieces it builds | **Only under conditions**, see below | Local, not gated |
| `AScavObjectAsyncLoader` (one class set on the loader, at the loader's place, 2 s after BeginPlay) | Yes; but the spawned object has **no stable id** (the loader removes itself and leaves no trace on the object) | Local, **not gated** (the gate of the first version was taken out again). The scavenge objects exist on a client; scavenging itself is an order and a timer, gated in steps 1 and 2. What the object holds when it is scavenged is decided on the host. For a host event to name such an object, the loader's map name has to be carried onto the object it spawns (not done) |
| `ARTSActorProxy` (picks one class of a list with the map's seed manager or a random stream, spawns it, removes itself) | No: a random roll | **Host-only, gated** (4.1 row 22). These actors are missing on a client until the host's actors replicate or are announced |
| `ARTSLandscapeDivider` (`RTSLandscapeDivider.cpp:43,706`: regions from `Seed`, then `PcgComponent->Generate(true)`) | **Not known** | **Open, not gated**: what the PCG graph makes is in the graph asset, which this step may not read. Question for the owner: does the graph spawn gameplay actors (things with health, an owner, collision, navigation), and is `Seed` the same number on the host and on a client (a value saved in the map, or one rolled per run)? Saved and without gameplay actors: local by this rule. Rolled per run or with gameplay actors: host-only |
| Squad soldiers, enemy placement, item sites, refinery rig, repair crews, trenches | No: async loads that end in game state, AI decisions | Host-only, gated (4.1) |

**Conditions for the rule to hold** (no code was changed for these; they are what "the same on both sides" rests on):

| Builder | The result is the same on host and client only when | Why |
| --- | --- | --- |
| `ARTSActorSpline` | (a) the class to place does not replicate (enforced: row 26); (b) nothing stands at a spline point at BeginPlay | (b): it spawns with `AdjustIfPossibleButAlwaysSpawn`, so the final place depends on what blocks the spot. On the host soldiers, rolled proxy actors and enemy placements can already stand there; on a client they never do, and BeginPlay order differs. The same actor can end up at different places. Fix when it matters: `AlwaysSpawn` (a change of the single-player result, so not done here) |
| `UProceduralDestructibleSplineSpawner` and its manager | every spawner owner that takes part is **placed in the map** and alive on both sides | No randomness, but the result follows game state: the set of registered spawners (they sit on props and base pieces; an owner the host spawns at runtime, an expansion or a fence post, does not exist on a client, so the host's map posts connect to partners the client lacks and use up their sockets differently), the greedy order of evaluation, and owner deaths that collapse connections |
| `AScavObjectAsyncLoader` | always (one class, one place) | - |

**What matching ids can be built on:**

| Builder | Id of one built actor or piece | Not usable |
| --- | --- | --- |
| `UProceduralDestructibleSplineSpawner` | (map name of the source owner, source socket, map name of the target owner, target socket) plus the segment index; **only between map-placed owners** | Actor names of the spawned spline actors |
| `ARTSActorSpline` | (map name of the spline actor, `PointIdx`) | The index in `M_SpawnedActors` (a failed spawn is skipped, so indices shift); the spawned actor's name |
| `AScavObjectAsyncLoader` | The loader's map name, once it is carried onto the object | The object's own name |

**Part of its owner, not gated:** child actors a map-placed or replicated actor creates for itself (embedded turret
mounts, infantry weapons, building attachments). They follow their owner: when the owner comes from the host the
client must still build them.

**Leftovers of a death** (wrecks, remnants, crew that escapes, corpses, cargo caches): gameplay actors today. They
may become client-side looks only when a host death event triggers them; that event does not exist yet, so the
spawn is gated now and listed in section 4.4 for the event step.

## 4. Gate 5: spawning and removing

### 4.1 Gated

| # | File:line | Function | Who reaches it | What a client does instead | Why nothing downstream misses it |
| --- | --- | --- | --- | --- | --- |
| 1 | `Units/SquadController.cpp:1549` | `ASquadController::BeginPlay`, after the existing "skip initial load" test, before `LoadSquadUnitsAsync()` | Every squad at BeginPlay: map-placed, and any squad spawned later. Placed in BeginPlay and not inside `LoadSquadUnitsAsync`, because `AGuardController` overrides that function | Returns: no soldier class is loaded, no soldier, no guard unit, and (team weapons) no gun is spawned | Also switches the squad's tick off (the one extra statement, client only): see 4.2. The squad stays exactly in the state every squad is in between BeginPlay and the end of its async load: `M_SquadLoadingStatus` at its defaults (`bM_HasFinishedLoading` false), `M_TSquadUnits` empty. See 4.2 |
| 2 | `Utils/UnitSpawning/RTSUnitOwnerSpawning.cpp:123` | `FRTSUnitOwnerSpawning::SpawnUnitForPlayer`, after the existing "class not valid" test, before the Blueprint templates are touched | The one synchronous "spawn a unit for a player" function. 20 callers: skirmish construction, walls, platforms, wall turrets, strike division, skirmish HQ (other sessions' files), repair post crew, air supply plane, dormant defence, item site slots and cold mortar, air-dropped mine, AI aircraft of global abilities, strip flight, supply truck, recovery crew, crew escape squad, buried vehicle, the async spawner's "for owner" path | Returns null | Null is what the function already answers for a class that is not valid. Every caller was read: each tests the result (`IsValid` / `Cast` then test) before use; the skirmish callers give their building points back. Some report an error line (dormant defence, signature slot, cold mortar, HQ, supply truck, recovery crew, buried vehicle): reachable ones are also gated at their root (rows 7, 9, 11) |
| 3 | `Enemy/MissionPlacement/EnemyPlacementActor.cpp:175` | `AEnemyPlacementActor::WaitForEnemyAI`, first statement | Base of every enemy placement actor: air patrol, enemy air drop, runway sortie, battalion muster, convoy route, wave spawner, strongpoint, supply point response, the profile part of the item site director, direction finding. These all start through this wait; `AEnemyArtilleryBattery` is a placement actor that does **not** (it starts on its own timer: row 23) | Returns: no ready check is scheduled, so `OnEnemyAIReady` and `OnEnemyAINeverReady` never run | Void. `GetIsWaitingForEnemyAI` answers false (unset handle); `CancelWaitForEnemyAI` clears an unset handle. Run flags the subclasses set before the call (`bM_IsRunning` of an air drop) stay set: the actor idles, and `AEnemyAirDrop` never reaches `TryFinishAirDrop`, so it does not remove itself either (`EnemyAirDrop.cpp:532`) |
| 4 | `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:1332` | `UGlobalAbilitiesManager::TryExecuteAbilityAtLocation`, first statement | Enemy strategic AI think step (`EnemyStrategicAIComponent.cpp:2614`), survival waves | Returns false: nothing paid, no ability executed, no air warning | False is the answer for an ability on cooldown; the strategic AI then neither pays nor starts a cooldown. Scope: this is the manager's "pay and execute" entry only. Direct calls of `UGlobalAbility::ExecuteAbilityAtLocation` exist: `EnemyAirDrop.cpp:467` (its only two ways in are `OnEnemyAIReady` and the next-drop timer that a launched drop sets, both behind row 3), the ability preview (menu world) and `Missions/*` and the player air drop subsystem (missions do not start on a client). The file was unmodified by other sessions at the time (only its header was); it now carries this gate |
| 5 | `Collapse/FRTS_Collapse/FRTS_Collapse.cpp:416` | `FRTS_Collapse::SpawnActorsFromContext`, after the owner and world tests, before the spawn loop | The sink of "destroy and spawn actors" (`DestroyAndSpawnActors` of tanks, pawns, health actors, team weapons, expansions, pits, props). Not the only place a death leaves an actor: a prop that sinks spawns its remnant itself in `VerticalDestruction` (`DestructableEnvActor.cpp:546`), and `CollapseMesh` / `CollapseMeshWithSwapping` remove the prop; these are open on a client and are reached only through a death, which a client no longer decides (5.1 rows 14, 15) | Plays the collapse effect and sound (the two statements that follow the loop) and returns: no wreck or remnant, no `OnActorSpawned` callback | The callers still destroy the owner (not gated: `OnDestroySpawnActors`). A caller's callback is simply never called, which is what happens with an empty spawn list; crew escape and turret toss start from that callback, so they do not start |
| 6 | - | (was `AScavObjectAsyncLoader::BeginPlay`) | - | **Gate taken out again** by the rule of section 3: the loader spawns one fixed class at its own place. The file is back to its committed text | - |
| 7 | `Enemy/AirSupply/SovietAirSupplyPad.cpp:204` | `ASovietAirSupplyPad::SetDeliveriesEnabled`, first statement, before the flag | Pad BeginPlay with `Settings.bEnabled` | Returns: the pad stays `Disabled`, no plane is scheduled, spawned or timed out | `bM_DeliveriesEnabled` stays false, the state `Disabled`: the pair the pad has when deliveries are off |
| 8 | `Buildings/BuildingExpansion/RepairPostComponent.cpp:39` | `URepairPostComponent::StartService`, first statement | BeginPlay of a standing post; the "constructed" and "pack-up cancelled" events | Returns: no service timer, so no crew is spawned or sent | Unset handle. `DisbandCrew` walks empty slots |
| 9 | `Enemy/ItemSites/EnemyItemSiteDirector.cpp:110` | `AEnemyItemSiteDirector::BuildSiteFromMissionContext`, first statement | Next tick after BeginPlay (does not wait for the enemy AI), and `:479` | Returns: `BuildSite` is not called | `bM_HasStartedSite` stays false |
| 10 | `Enemy/SovietRefinery/SovietRefineryComponent.cpp:131` | `USovietRefineryComponent::TryActivate`, first statement, before `bM_IsActive` | BeginPlay, and its own retry timer | Returns: no drop-off component, no unload station actor, no conversion timer, no harvester think (which trains harvesters) | `bM_IsActive` stays false; `EndPlay` handles a missing station. **The refinery's unload rig and stock piles are not shown on a client** until the building step |
| 11 | `Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.cpp:50` | `UEnemyBaseTrenchComponent::StartBaseTrenchDigging`, after the existing test, before `bM_IsDigging` | Strategic AI, strongpoint, skirmish defense line, strike division | Returns | Flag stays false; `StopBaseTrenchDigging` clears an unset handle. Covers the trench, its modifications and their gun child actor |
| 12 | `Enemy/FreezeStrike/FreezeStrikeSubsystem.cpp:555` | `UFreezeStrikeSubsystem::FireStrikeAt`, first statement, before the log line | Mission schedule, cold mortar battery, skirmish cold mortar | Returns false | False is "the strike could not start"; `TickSchedule` (`:382`) and `SkirmishColdMortarComponent.cpp:182` handle it. On a client with a schedule the poll asks again every poll interval and gets false each time |
| 13 | `Enemy/EnemyController/EnemyRetreatController/EnemyRetreatController.cpp:89` | `UEnemyRetreatController::StartRetreat`, first statement | Enemy controller AI (`EnemyController.cpp:755,819`) | Returns: no retreat data, no check timer, no `DestroyRetreatElements` | Void; the callers keep their own lists |
| 14, 15 | `Utils/RTSBlueprintFunctionLibrary.cpp:1156`, `:1196` | `DestroyAllTankMastersInRange`, `DestroyAllBxpsInRange`, after the world test | Blueprint only (level and mission graphs, unread) | Return | Void |

| 16-19 | `Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.cpp:426`, `:588`, `:967`, `:1157` | The four places where the async spawner makes an actor: `OnAsyncBxpLoadComplete` (after the world test), `SpawnOptionAtLocationForOwner` (first statement; covers the path without an owner, which row 2 does not), `AttemptSpawnTrainedAsset` (after the world test), `BatchBxp_SpawnExpansionActor` (after the world test; also the field defense path) | A client that has its own `ACPPController` and so a spawner (the smoke test's `-NetSmokeJoinerGameController`; not the spectator client) | The asset is still loaded; then the request ends **as one whose spawn failed, with its callback**: `OnBuildingExpansionSpawned(nullptr, ...)` (the statement of the "world not valid" branch above it), or null to the caller | Gated at the spawn and not at the entries on purpose: an entry that answers false calls no callback, and at least 8 callers ignore the answer and wait for the callback (`MissionBase.cpp:2975,2998`, `DecoyRadioTruck.cpp:162,170`, `GliderTankDelivery.cpp:441,445`, `SecureBaseMission.cpp:406`). A null spawn is a path every request already has: `InvokeSpawnCallback(..., nullptr, ID)`, `OnTrainingOptionSpawned(nullptr, ...)` -> `UTrainerComponent::OnOptionSpawned(nullptr)`, a null entry in the batch array, `OnSpawnedCallback(nullptr)`. Three of them write an error line first (`:545`, `:895`, `:1177` before this step's lines). What the controller and the trainer do with null was not re-read |
| 20 | `Enemy/Convoy/SurrenderingCargoTruck/SurrenderingTruckSubsystem.cpp:165` | `USurrenderingTruckSubsystem::SpawnSealedCacheWithSettings`, after the world test, before the record is added | A case truck that is removed (`ASurrenderingCaseTruck::EndPlay`, `:154`), Blueprint `SpawnSealedCache`, a destroyed cache that comes back (`:315`) | Returns null: no record, no timer, no cache | Null is the answer for a missing class and for a delayed spawn; two callers ignore the result, the two Blueprint ones pass it on |
| 21 | `Enemy/Convoy/ConvoyCargo.cpp:332` | `AConvoy::SpawnCacheFromClass`, first statement | A destroyed convoy truck that leaves a cache. No convoy exists on a client today (row 3) | Returns: the cache record stays "waiting for its spawn" | Void. A convoy with such a record does not count it as failed; no convoy runs on a client |
| 22 | `Procedural/RTSActorProxy/RTSActorProxy.cpp:25` | `ARTSActorProxy::BeginPlay`, after `Super::BeginPlay` | Every proxy placed in a map | Returns: no seed manager is asked, no class is rolled or loaded, nothing is spawned, the proxy does not remove itself | Void. The proxy stays as an inert map actor; `EndPlay` resets a handle that was never set. **The rolled actors are missing on a client** until they replicate or are announced |
| 23 | `Enemy/ArtilleryBattery/EnemyArtilleryBattery.cpp:239` | `AEnemyArtilleryBattery::StartBattery`, after the existing "started / no world" test, before `bM_HasStarted` | Its own start timer from BeginPlay | Returns: no pits are collected, no update timer (destroyed check, truck detection, range boosts, barrages) | `bM_HasStarted` stays false; `StartSupply` then skips its pit refresh; `StopBatteryTimers` clears an unset handle. The battery's three Blueprint entries are gated too (rows 27-29): without them `AddSuppliedSeconds` would mark the battery supplied for ever (no update timer ends the supply) and `AddPitActor` would boost turret ranges without the started flag. State more than spawning, listed here because it is an enemy placement actor |
| 24 | - | (was `ADestructableEnvActor::VerticalDestruction`) | - | **Gate taken out again.** It sat on a sink: the function is called from the prop's Blueprint death graph, so the host's death event will have to pass through it on a client, and nothing in a Blueprint call can say "this is the host's death". It also did not close the hole: a prop that lost its health on a client still ran the rest of its death (turret on it ended, wire and spline connections collapsed) and then stood half dead. A prop's death is now stopped where it is decided: `TriggerDestroyActor` and `TakeDamage` (5.1 rows 14-17) | - |
| 25 | `Units/SquadController.cpp:1635` | `ASquadController::SetSquadStartGameAction` (Blueprint-callable), first statement | Squad Blueprints and level graphs that give a squad its first order | Returns: the 1.33 s polling timer is not started | Without this the timer polls forever for a squad that never finishes loading. Gated at the start and not cleared in the BeginPlay branch, because a Blueprint may call it before or after that branch runs. `OnUnitDies` clears an unset handle |
| 26 | `Environment/Splines/RTSActorSplineSystem/RTSActorSpline.cpp:183` | `ARTSActorSpline::BuildRuntimeActors`, after the two existing validity tests: client **and** the class to place replicates (`ActorClassToPlace.GetDefaultObject()->GetIsReplicated()`) | A spline that places pawns (vehicles, soldiers) | Returns: the row is not built; the host's actors of that row arrive by replication | Void; `M_SpawnedActors` stays empty, `ClearRuntimeActors` walks an empty array. A row of a class that does not replicate is built as before |
| 27-29 | `Enemy/ArtilleryBattery/EnemyArtilleryBattery.cpp:58`, `:80`, `:104` | `AddSuppliedSeconds`, `NotifyAmmoTruckArrived`, `AddPitActor` (Blueprint-callable; no C++ caller outside the battery), first statement each | Blueprint graphs | Return (`NotifyAmmoTruckArrived`: false, the answer for a truck that was credited before) | No supply state, no credited truck, no pit, no range boost |
| 30 | `Units/Tanks/TankMaster.cpp:438` | `ATankMaster::SetTankStartGameAction` (Blueprint-callable), first statement | Vehicle Blueprints and level graphs that give a vehicle its first order | Returns: the start action is not stored and its one try is not scheduled | The twin of row 25. Without it a client's vehicle would give itself its start order once |

### 4.2 The squad on a client after this step

A client's squad controller has **no soldiers and nothing visible**: an actor with its components (health bar
widget, RTS component, cargo, experience) at the place it was put in the map. A team weapon controller has no gun
either: `SpawnTeamWeapon` is called from `OnAllSquadUnitsLoaded` (`TeamWeaponController.cpp:152`, in `OnAllSquadUnitsLoaded`), which no longer
runs. This is intended until the squad replication step fills the soldier array from the host (design section 5).

**The gate also switches the squad's tick off on a client** (`SetActorTickEnabled(false)` inside the client branch).
Reason: `ATeamWeaponController::UpdateControllerPositionToAverage` (`TeamWeaponController.cpp:222`, another session's
file) is called from the squad tick and asks `GetIsValidTeamWeapon`, which writes an error line when there is no gun:
every frame, for every team weapon, for as long as the client runs. On the host this lasts the few frames of the
load. With the tick off nothing of the list below runs per frame; the squad replication step must switch it on again
when soldiers arrive. `ATeamWeaponController::EndPlay` (`:179`) may still write one such line per team weapon when
the map ends (`GetIsValidTeamWeaponMover`; not verified).

Why the empty array is safe: it is not a new state. Every squad is in it from BeginPlay until its soldier classes
are loaded, and the code already waits there:

| Reader | What it does with a squad that has not finished loading |
| --- | --- |
| `ASquadController::Tick`: `UpdateControllerPositionToAverage` (`:4299`) | Returns at `not GetIsSquadFullyLoaded()` |
| `UpdateHealthBarAnchor` (`:4339`) | Releases the anchor and returns at the same test |
| `UpdateSquadUnitAnimationStates` (`:1614`) | Loops over an empty array |
| `GetSquadLocation` (`:1029`) | Returns the actor location for zero soldiers |
| `OnSquadSubtypeSet` (`:1752`), `InitSquadData` (`:4470`) | Wait for `bM_HasFinishedLoading`; squad data, abilities and the squad health sum are not set up |
| `TrySpawnFieldKitSoldier` (`:4104`) | Retries every second while not loaded (only after a field kit technology; research is gated) |
| `EndPlay_DestroyRemainingSquadUnits`, `BeginDestroy` | Copy an empty array |
| `ATeamWeaponController::Tick` (`:202`): rotation, pushed crew, carry lift, tow sway, crew animation, guard placement | Read: each returns on its own state test (state stays `Spawning`, no rotation request, no pushed formation, `IsValid(M_TeamWeapon)`). Not run on a client (tick off) |
| `AGuardController` | No tick; its guard units come from its own `LoadSquadUnitsAsync`, which is not called |
| Indexed reads of `GetSquadUnits...()[0]` / `.Last()` outside the squad | None found by grep outside tests |

**Team weapons set up in the map** (`M_MapSetupSquadUnits`, `M_MapSetupTeamWeapon`, `TeamWeaponController.h:610-614`):
such a controller spawns nothing, it adopts soldiers and a gun that are placed in the map
(`ATeamWeaponController::TrySetupSquadUnitsAndTeamWeaponFromMapSetup`, `TeamWeaponController.cpp:1135`, reached
through `LoadSquadUnitsAsync`). The gate skips this too, so on a client the placed soldiers (replicated characters,
driven by the host) and the placed gun (the client's own copy) stand there without a controller that knows them. The
adoption code is in another session's file and does more than adopt: after the two adoption calls it marks the squad
as loaded and calls `OnAllSquadUnitsLoaded()` (`TeamWeaponController.cpp:1164-1168`), which sets up squad data,
health and target acquisition and, through `SpawnTeamWeapon` (`:1068-1072`), assigns the crew and starts deploying
the gun. Calling `TryLoadSquadUnitsFromMapSetup()` before the client return would therefore start the whole squad
on a client, so it was not done. **Proposal, not done:** in the squad replication
step let a client run only the adoption part (`TrySetupSquadUnitsFromMapSetup` and
`TrySetupTeamWeaponFromMapSetup`: soldiers get their controller, the controller its array and gun) before the client
return, and nothing of the start-up after it. Whether any map uses the map setup was not checked.

Not checked: Blueprint graphs of squads that read soldiers in their own BeginPlay; the selection and command UI
(a spectator client has no `ACPPController`, so nothing selects or orders a squad there today); the squad's health
value, which stays at the component default because `InitSquadData_SetupSquadHealthAggregation` never runs, so
`compare.txt` will show squad health and "alive" differing from the host.

Other soldier spawns, not gated because they cannot be reached with an unloaded squad: `SpawnFieldKitSoldier`
(`:4145`, needs a loaded squad with soldiers), reinforcement (`SquadReinforcementComponent.cpp:665`, `Reinforce`
gated in step 2), re-manning a team weapon (`:1417`, an executed order by a squad that has soldiers).

### 4.3 Found, not gated, and why

| Where | What | Why not |
| --- | --- | --- |
| `RTSAsyncSpawner.cpp` entries (`AsyncSpawnOptionAtLocation`, `AsyncSpawnClassAtLocation`, `AsyncSpawnTrainingOption`, `AsyncSpawnBuildingExpansion`, `AsyncSpawnFieldDefenseExpansion`, `AsyncBatchLoadInstantPlaceExpansions`) | The entries of the central async spawner | Gated at the spawn instead (rows 16-19), so every request still gets its callback. Cost: a client loads the asset and the queue bookkeeping runs. A gate at the entries ("answer false, start nothing") is the cheaper form once each caller that ignores the answer is handled |
| `Units/Aircraft/AircraftDeath/AircraftDeathComponent.cpp:882,1077` | The falling and broken pieces of a shot-down aircraft (`AAircraftWreckActor`) | **Deliberately not gated, against "gate wrecks today"**: the actor is only the look of the crash (pieces that fall, rest and clear themselves away after `WreckLifeSeconds`; no health, owner or scavenging), spawned by the death itself, and it is what a client must show when the host's death arrives. Only after an aircraft death, which a client does not decide |
| Pools and looks: `CPPGameState.cpp:11597` (projectile manager and dormant projectiles), `BombComponent.cpp:498`, `GrenadeComponent.cpp:1148`, `RTSRagdollSubsystem.cpp:106`, `RTSFireSubsystem.cpp:33`, `RTSRadiusPoolSubsystem.cpp:181`, audio and widget pool owners, `LandscapeImpactDecalSubsystem.cpp:534`, `RTSCorpseSubsystem.cpp:482`, `CrowRoost.cpp:278`, `DestructibleSplineActor.cpp:587`, `SkirmishColdMortarComponent.cpp:118,232`, `TrainerComponent.cpp:2017` (rally point marker) | See the rule | Looks and dormant pools. The bomb pool must not be gated without a null test at `BombComponent.cpp:463-464` |
| `EmbeddedTurretMountComponent.cpp:266` (BeginPlay), `RTSTrenchModification.cpp:415`, `BuildingExpansion.cpp:1857`, `NomadicVehicle.cpp:2362,2397` | Child actors and attachments of an actor | Part of their owner (rule). The nomadic ones are only reached from the gated deploy |
| Unit abilities: `DigInComponent.cpp:221`, `FieldConstructionAbilityComponent.cpp:430`, `FlareAimAbilityComponent.cpp:276`, `RifleGrenadeVolleyAimAbilityComponent.cpp:299`, `AirburstFragComponent.cpp:209`, `TurretSwapComp.cpp:236`, `GrenadeComponent.cpp:1946`, `ICBMLaunchComponent.cpp:217` | Spawn on an executed order | A client executes no order of its own today (step 2, section 3.4); they move with the command step. `ICBMLaunchComponent` must be gated at `InitICBMComp`, not at the spawn: a null rocket makes its reload timer loop |
| Global ability bodies (`GlobalAbilityHelpers.cpp:68`, `GA_*`), `AAirDroppedMine::PlaceMine`, `ParachutedResourcePayload.cpp:243,270,296`, vision bubbles | Aircraft, drops, mines, crates, bubbles | Only reached through row 3 or row 4, or the player command router (not on a client). `AEnemyAirDrop::ExecuteDropAbilities` (`EnemyAirDrop.cpp:467`) calls abilities directly, behind row 3 |
| Player sale, pack-up, wire line and trench building (`RTSSellRules.cpp`, `NomadicVehicle.cpp:296,334`, `RTSFieldTrench.cpp:570`, `RTSBarbedWireLine.cpp:853`) | Remove or spawn on a routed player command | No command router input on a spectator client; command step |
| Resources: `RadixiteGrowthComponent.cpp:498` | Growth nodes | BeginPlay returns without a navigation system (gate 1); it reports an error line on a client |
| `RadixitePoolCrystalsComponent.cpp:175`, skirmish components with `HasAuthority` | Crystals; skirmish AI | `HasAuthority` is false for a map-placed owner on a client (section 2) |
| `ProceduralDestructibleSplineSpawner.cpp:414`, `RTSActorSpline.cpp:213` (`:332` is the editor bake inside `#if WITH_EDITOR`, no runtime spawn), `AScavObjectAsyncLoader` | Walls, actor rows and scavenge objects built at BeginPlay | **Decided (D13): local on both sides, not gated**, under the conditions of section 3; a replicating row is gated (row 26) |
| `Procedural/LandscapeDivider/RTSLandscapeDivider.cpp:43,706` | PCG generation at BeginPlay | **Open**, not gated; question in section 3 |
| `Resources/Harvester/Harvester.cpp:1738` `SpawnCargoPack` | A harvester leaves its cargo on the ground as a resource pack | Behind step 2: its only caller `TryDumpCargoForPendingResourceSwitch` is called from `CheckHasOtherCargo` (`:339`, an executed harvest order) and from `AsyncOnReceivedDropOffs` (`:1394`, the answer to the `AsyncFindDropOff` action), and the action dispatcher `HarvestAIExecuteAction` returns on a client for every action but the end of the command (`Harvester.cpp:930`, step 2 section 3.1). A client's harvester never asks for drop-offs and gets no harvest order |
| `ApartmentDestructibleActor.cpp:292-323` | Garrison selectable spawned and removed from a timer | Needs soldiers inside the building; a client garrisons nobody. For the garrison step |
| Convoy members (`ConvoySpawning.cpp:224,226`) | Async spawner found by iterating actors | No spawner on a client; and the convoy route starts behind row 3 |
| Death follow-ups: `SquadUnit.cpp:4924-5151`, `SquadController.cpp:929,1572,1592`, `AircraftDeathComponent.cpp:786-1352`, `FRTS_Collapse.cpp:353,386,456` (the owner's own removal) | The end of a death | They must run when the host's death event arrives; no death starts on a client (gate 3) |

### 4.4 Leftovers of a death: gated or unreachable now, to be decided in the event step

| Leftover | Where | State today |
| --- | --- | --- |
| Wrecks and remnants of every unit and prop | `FRTS_Collapse.cpp` (row 5) | Gated; effects still play |
| Aircraft crash pieces | `AircraftDeathComponent.cpp:882,1077` | Not gated: a look with a life span (4.3) |
| Crew that escapes a wreck | `VehicleCrewEscapeSubsystem.cpp:794` | Squad spawn ends in row 2; proxies (`CrewEscapeProxy.cpp:38`) are looks |
| Convoy cargo cache, sealed case cache | `ConvoyCargo.cpp:332`, `SurrenderingTruckSubsystem.cpp:165` | Gated (rows 20, 21) |
| Buried vehicle recovered | `BuriedVehicleSite.cpp:226` | Row 2 |
| Corpses and ragdolls | `RTSCorpseSubsystem`, `RTSRagdollSubsystem` | Looks, not gated |
| Vehicle death blast: damage and squads knocked down | `VehicleDeathBlast.cpp:87` | Gated (5.1 row 10) |

### 4.5 In other sessions' files (not edited), with the proposed edit

| File | What | Proposed edit |
| --- | --- | --- |
| `Enemy/EnemyController/EnemyController.cpp` | The enemy AI as a whole runs on a client when a controller is placed in the map. Also: `RetreatAllFormations` calls `RemoveActiveFormationsByID` (`:753`) **before** the gated `StartRetreat` (`:755`), so on a client the formations would be dropped from the bookkeeping while the retreat never starts. Only reachable when the controller thinks on a client | `BeginPlay` (`:1054`), after `Super`: return when client; its components start in their own BeginPlay and need the same. And the client test in `RetreatAllFormations` before the removal at `:753` |
| `Enemy/StrategicAI/Component/EnemyStrategicAIComponent.cpp` | Think timer (`:83,86`), trains and builds through the async spawner (null) and abilities (row 4) | `InitStrategicAIComponent` (`:63`): return when client |
| `Enemy/Skirmish/*` (`SkirmishConstructionComponent.cpp:1769`, `Walls/SkirmishWallComponent.cpp:724`, `SkirmishDefenseLineComponent.cpp:270`, `StrikeDivisionSkirmishComponent.cpp:264`, `SkirmishColdMortarComponent.cpp:33`) | Build, sell and remove their own buildings, walls and trucks (`:2057,2095,2150,2432,2439`, wall `:1681,1867,1929`). Their spawns end in row 2 now, so they hold nothing to remove; `USkirmishWallComponent::BeginPlay` and the cold mortar have no authority test at all | First statement of each `BeginPlay`: return when client (beside or instead of `HasAuthority`) |
| `Skirmish/SkirmishMatchSubsystem.cpp:93` (not another session's, not edited) | `ReplaceAIControllers` spawns the skirmish controllers locally; only with a skirmish setup in the game instance, which a joined client does not have | `OnWorldBeginPlay`: return when client, once a client can carry a setup |
| `Units/TeamWeapons/TeamWeaponController.cpp` | (a) Gun spawn `:1107`: not reached (4.2), no edit. (b) `UpdateControllerPositionToAverage` `:222` asks for the gun every frame: worked around by the tick-off. (c) `EndPlay` `:179` asks `GetIsValidTeamWeaponMover` / the gun validator (`:2818`): **one error line per team weapon when the map ends on a client**, unless the shutdown flag is already set. (d) Map-setup adoption `:1135`: see 4.2 | (c): return early in `EndPlay`'s gun part when the squad never finished loading; no edit needed for correctness. (d): proposal in 4.2 |
| `Missions/MissionProps/FuelDelivery/FuelDeliveryDepotComponent.cpp` | A depot on a client map spawns its crane (`BeginPlay_SpawnCrane` `:246`, an `AMissionFuelCrane`, a destructible env actor) and schedules trucks (`StartDeliveries` `:154`). `SpawnTruck` (`:409`) finds no async spawner on a spectator client, waits, writes "cannot spawn a truck ... trying again later" and reschedules: **one error line per respawn interval for the whole session** | First statement of `StartDeliveries`: return when client (no truck schedule, no error loop). The crane: by the rule of section 3 it is a fixed class at a fixed place, so it may stay local **if** nothing random or stateful decides it; otherwise the same client return before `BeginPlay_SpawnCrane`. Owner of that file to decide |
| `Units/Aircraft/AircraftMaster/AAircraftMaster.cpp:1216,3305,3388,3448,3550` | An aircraft that leaves the map removes itself | Refused by the engine for the host's aircraft; a client spawns none now. No edit |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:371,605` | Expansion removed after pack-up | As step 2 section 3.3 |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:1857` | A building attachment is spawned and attached without an owner, so nothing but the attachment says whose it is | Set `Owner` in the spawn parameters (the smoke test follows the attachment chain until then) |
| Clean files, not edited (outside what was asked) | `ABellTower::TakeDamage`, `AInstancedDestrucablesEnvActor::TakeDamage`, `AOreHeapStation::TakeDamage`: own damage code; `ARTSActorSpline` spawns with `AdjustIfPossibleButAlwaysSpawn` (section 3) | First-statement client return in the three `TakeDamage`; `AlwaysSpawn` for the spline once host and client must agree on places |
| `Missions/*`, `ScriptedTriggers/ScriptedTriggerActor.cpp:124` | Mission spawns; a placed scripted trigger actor creates its trigger areas on a client too | Missions do not start on a client. The areas are inert there now: their overlap is gated (5.1 row 13) |
| `GlobalAbilitySystem/GlobalAbilities/*` | Ability bodies | Behind rows 3 and 4 |

### 4.6 The raw `Destroy()` / `SetLifeSpan` sites step 2 left unclassified

247 raw sites outside tests were read. Corrections to the step 2 list: `EnemyWorkCircuitRunner` and
`GameUnitManager` have none (only `BeginDestroy`); `GA_Paratroopers`, `GA_AircraftDrop` and `MissionBase` have 3
each; `DigInWall.cpp:39,58` are `UnitDies` calls.

| Group | Sites | Reachable on a client today | State |
| --- | --- | --- | --- |
| Skirmish AI | `SkirmishConstructionComponent` (6), wall component, platforms, turrets, defense line, strike division | Only for a controller the client spawned itself | Spawns end in row 2; proposal in 4.5 |
| Enemy placement | `EnemyAirDrop.cpp:532`, `EnemyAirPatrolBase.cpp:319`, `EnemyRunwaySortieBase.cpp:369`, convoy (`ConvoyCargo.cpp:482-585`, `Convoy.cpp:67`) | Were reachable | Behind row 3 |
| Air supply | `SovietAirSupplyPad.cpp:366,518` | Was reachable | Row 7 |
| Retreat | `EnemyRetreatController.cpp:355` | Was reachable with enemy AI | Row 13 |
| Aircraft and transports | `GA_AircraftDrop.cpp:237,256,287`, `GA_Paratroopers.cpp:231,851,903`, `GliderTankDelivery.cpp:144,281,458`, `VTOLDropshipAircraft.cpp:92,106,339` | Abilities: behind rows 3, 4. Dropship: only when a Blueprint starts its delivery component | Dropship: propose `UVTOLDropshipDeliveryComponent::StartDeliveryRun` (`:145`) |
| Survival | `SurvivalSovietBaseComponent` (7), `SurvivalWaveDirectorAirlift` (5), `SurvivalDeploymentComponent` | No: the director never starts. `ClearBasesForPreview` (`:2114`) would remove every soldier of the world; only the preview runner calls it | Not gated |
| Missions | `SovietCounterattackMission` (9 + 2), `MissionBase` (3), `TrainMission`, `MissionManager`, cargo train, air delivery | No | Not editable |
| Recovery crew | `RecoveryCrewComponent.cpp:232,320,325` | Only when the kit technology is applied on a client | Spawn ends in row 2 |
| Repair post | `RepairPostComponent.cpp:72` | Follow-up of the post's removal | No crew on a client (row 8) |
| Match end | `SkirmishOutcomeSubsystem.cpp:351` | No (no skirmish setup on a client) | Propose `StartWatching` (`:147`) |
| Order-driven | `SquadController.cpp:1321,1513,1525` (re-man), `SquadUnit.cpp:4219,4299` (weapon pickup, row G6-3 below, and weapon swap), `DigInWall.cpp`, `TeamWeaponDigInComponent.cpp:85`, `FieldConstructionAbilityComponent.cpp:896` | Only when an order runs on the client | Command step |
| Looks, previews, pools, tools | about 90 sites | - | Not gated |

One finding that matters for every later step: **any removal of a soldier on a client also removes its squad
controller**, because `ASquadUnit::EndPlay` (`SquadUnit.cpp:3119,3148`) reports a death to the squad for any
removal.

## 5. Gate 6: overlap, hit and scan handlers

There are 10 C++ files with overlap or hit bindings outside tests (apartment, destructible env actor, wall breach
component, destructible spline, trigger area, resource pickup, field mine, auto-scavenge trigger, overlap evasion,
wreck part flight) and no `NotifyHit` / `OnActorHit` overrides. On a client today the host's pawns do not move (in
`step2_final` the host's aircraft flies while the client's copy keeps one position for all 18 samples) and the
client moves nothing itself, so a handler fires there only for something that stands or is spawned inside it. They
all become live the day movement replicates, which is why the state-changing ones are gated now.

### 5.1 Gated

| # | File:line | Handler | What a client does instead | Why nothing downstream misses it |
| --- | --- | --- | --- | --- |
| 1 | `RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.cpp:152` | `AFieldMine::OnMineTriggerOverlap`, first statement, before `bM_HasTriggered` | Returns: the mine stays armed, plays nothing, deals nothing, does not remove itself | Void; the flag, the trigger sphere and the detonation timer are untouched |
| 2 | `PickupItems/Items/ResourcePickup/ResourcePickup.cpp:88` | `AResourcePickup::OnTriggerBeginOverlap` (also `ASupplyCratePickup`), first statement | Returns: no resources granted, the crate stays | Void; `bM_HasBeenCollected` is set after the gate |
| 3 | `Units/SquadController.cpp:3631` | `ASquadController::StartPickupWeapon`, first statement. The one function behind the weapon pickup overlap (`AWeaponPickup::OnStartOverlap`, bound in Blueprint) and the instant pickup of the pickup order | Returns: no weapon swap, the pickup is not removed | Void. The instant-pickup caller (`OnItemCloseEnoughInstantPickup`, `:2916`) ends the order itself right after the call, as before. It also broadcasts `OnWeaponPickup` before the call: a pre-gate side effect on a Blueprint event, left as it is |
| 4 | `Scavenging/AutoScavengeTrigger/AutoScavengeTriggerComponent.cpp:84` | `UAutoScavengeTriggerComponent::OnTriggerBeginOverlap`, first statement | Returns: no scavenge order is given (it would clear the squad's queue) | Void |
| 5-7 | `Environment/DestructableEnvActor/DestructableEnvActor.cpp:691`, `:731`, `:772` | `HandleBeginOverlap_HeavyTank`, `_MediumOrHeavy`, `_AnyTank`, after the "other actor valid" test and before the `GetIsOverLap...` helper, **which is what kills the prop** | Returns: the prop stands, no impulse or collapse | Void. Gated although it is environment, because the prop's death changes units and spawns: it ends the turret that stands on it (`StandaloneTurret.cpp:377`), spawns what its death graph spawns, and recovers a vehicle for a buried vehicle site (`BuriedVehicleSite.cpp:142`) |
| 8 | `Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.cpp:237` | `UWallTankBreachComponent::OnWallBeginOverlap`, first statement | Returns: no crossing starts, so no hole, no rubble, no slowed tank, no wall health taken | Void. `OnWallEndOverlap` finds no crossing and returns. Gated because a crossing restricts the tank's mobility (`SetMobilityRestriction`) and takes the wall's health (`ApplyCrushBreachDamage`, which can end the wall and what stands on it). Wire fences use the same component |
| 9 | `RTSComponents/AOEBehaviourComponent/AOEBehaviourComponent.cpp:164` | `UAOEBehaviourComponent::BeginPlay_StartAoeTimer`, first statement (the timer scan that adds and removes behaviours on units in a radius; step 2 left it open) | Returns | Unset handle; the stop path clears it |
| 10 | `Units/Tanks/DeathBlast/VehicleDeathBlast.cpp:87` | `FVehicleDeathBlast::Explode`, after the existing "disabled / no world / no owner" test (the overlap query around a dying vehicle that hurts soldiers and knocks squads down) | Returns the empty result: nobody is found, hurt or knocked down, no log line | The only caller (`TankMaster.cpp:1788`) ignores the result. Only after a vehicle death; listed for the event step |
| 11 | `Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.cpp:627` | `AApartmentDestructibleActor::OnCrushSensorBeginOverlap`, first statement | Returns: the vehicle is not added to the crushing list and the crush timer is not started, so no slot loses health and nothing breaks | Void; the list stays empty and the timer handle unset. Design decision D12: a break of a building is a host event that the client plays |
| 12 | `Environment/Splines/DestructibleSpline/DestructibleSplineActor.cpp:247` | `ADestructibleSplineActor::HandlePieceBeginOverlap`, after the "other actor valid" test, before the segment lookup | Returns: no `DestroySegment`, so the piece keeps its mesh, collision and navigation block | Void. D12, as row 11 |
| 13 | `Missions/TriggerAreas/TriggerArea.cpp:115` | `ATriggerArea::OnCollisionBeginOverlap`, after the "other actor valid" test, before `OnTriggerAreaOverlap` is broadcast | Returns: no listener hears of the overlap (`MissionTriggerVolumesManager.cpp:233`, `ScriptedTriggerActor.cpp:337`, Blueprint `OnTriggerAreaCallback`) | Void; one place for all listeners. The file is under `Missions/`; it was clean in git and the edit was asked for |
| 14 | `Environment/DestructableEnvActor/DestructableEnvActor.cpp:67` | `ADestructableEnvActor::TriggerDestroyActor`, first statement (the only one of the four `TriggerDestroyActor` definitions that step 2 had left open) | Returns: `OnUnitDies` is not called | Void. A decision gate: the host's death event calls `OnUnitDies` below it. Callers (crush helpers, scavenging, Blueprint) get no death |
| 15 | same, `:403` | `ADestructableEnvActor::TakeDamage`, first statement, before the damage reduction and the health change | Returns `DamageAmount`: no health lost, no wall chunk knocked out, no shell hole, no death | **Not `0.f`:** weapons read 0 as a kill (`UWeaponState::FluxDamageHitActor_DidActorDie`, `WeaponData.cpp:1721`) and would count one. `DamageAmount` is what a prop answers that took the hit and stands. Subclasses that call `Super::TakeDamage` are covered (`AWallActor`, `ABuriedVehicleSite`, `AWanderer`; the wanderer still flees from the hit, a look) |
| 16 | `Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.cpp:736` | `AApartmentDestructibleActor::TakeDamage`, after the existing first line that computes the value to report | Returns that value (never 0): no part is damaged or broken | The same value the function answers when it has nothing to damage |
| 17 | `Environment/Splines/DestructibleSpline/DestructibleSplineActor.cpp:274` | `ADestructibleSplineActor::TakeDamage`, first statement | Returns `1.f`: no segment is damaged | The value the function answers for damage it cannot attribute to a piece (never 0) |

Rows 14 to 17 replace the gate on `VerticalDestruction` (4.1 row 24) and close most of the step 2 open item "prop
health by damage". **Not closed:** three props keep their own damage code that does not pass the base function:
`ABellTower::TakeDamage` (`BellTower.cpp:384`: own health with a floor, holes, damage stages; it never dies),
`AInstancedDestrucablesEnvActor::TakeDamage` (`:101`: health per instance) and `AOreHeapStation::TakeDamage`
(`OreHeapStation.cpp:215`: a held station loses its own health and is knocked out at zero; it never dies). Proposed:
the same first-statement client return in each (answer: the damage amount, or `1.f` where the function answers
that). `ADestructableActorHealth` and `AGarrisonableBuilding` take damage through their health component, which
step 2 gated; their shell holes are sized by the health actually lost, which is zero on a client, and the hole
component does nothing for zero damage (`WallHoleDamageComponent.cpp:235`), so no hole is cut either.
`ACrowHitProxy::TakeDamage` and `ACrushableCropFieldActor::TakeDamage` are looks (D11) and stay local.
`ADestructableEnvActor::ApplyCrushBreachDamage` (`:125`, own health and death) is reached only from the wall
breach overlap, gated in row 8.

### 5.2 Found, not gated, and why

| Where | What | Why not |
| --- | --- | --- |
| `ASupplyPoint::FindPlayersInCaptureRadius`, capture actors, lookout tower, ore heap | Capture | No overlap part left; their timers are gated (step 2) |
| Garrison and cargo entry | Command-driven (`Commands.cpp:3531`, boarding on move-completed) | No overlap; needs a controller (gate 1) |
| Projectile, bomb, grenade, ICBM, flare, flashbang, breach charge, beam hits | Trace or timer after a shot or an ability | Not reached (gates 2, 5); their damage ends at gate 3 |
| `URTSVehicleCrushSubsystem` scan | Dodge bookkeeping; `TryDodgeVehicle` needs an AI controller | Kill gated in step 2; the rest changes nothing |
| `RTSOverlapEvasionComponent.cpp:103` | Evasion orders | Every path needs a controller or navigation (gate 1) |
| `AStandaloneTurret::HandleMutualDestructionActorDied` (`:377`) | Turret ends with its prop | Step 2 decided it must run when the host's death ends the prop. A client no longer ends such a prop itself: not by overlap (rows 5 to 8) and not by damage or a kill request (rows 14, 15) |
| `WreckPartFlightComponent.cpp:233`, `CrowRoost` polling | Landing effect; crows flee | Looks |
| Landing of drops (`AAirDroppedMine::Land`, `AParachutedResourcePayload::Land`, glider, air drop) | Tick or timer, no overlap | Spawning; behind gate 5 rows 3 and 4 |

### 5.3 Decided by the owner (D10 to D13), and what is still open

| Handler | Changes | Decision | State in the code |
| --- | --- | --- | --- |
| `AWallGate::OnDetectionTimer` (`:349`) | Gate opens for allied units near it: collision and passability | **D10: the client computes it locally** from the unit positions it is shown; no host event | **Not gated, stays so.** Reachable today |
| `ACrushableCropFieldActor::ScanForVehicles` (`:573`) and purely visual crush props | Crops crushed, navigation area | **D11: client local**, no network traffic | **Not gated, stays so** |
| `AApartmentDestructibleActor::OnCrushSensorBeginOverlap` | Slot health, Chaos break, cover re-registered | **D12: host event, the client plays the same break** (debris may differ) | Gated (5.1 row 11); the event does not exist yet |
| `ADestructibleSplineActor::HandlePieceBeginOverlap` | Segment removed: collision, navigation | **D12** | Gated (row 12) |
| `ADestructableEnvActor` crush handlers, kill request and damage, `UWallTankBreachComponent` | Prop death, remnant, turret on the prop, buried vehicle; breach hole, tank mobility, wall health | **D12** for props that block or give cover | Gated at the decision (rows 5-8, 14, 15); the death graph below (`VerticalDestruction`, `CollapseMesh`, `DestroyAndSpawnActors`) is open for the host event. **Open:** which crush props are "purely visual" (D11) cannot be told in C++: all of them share the three handlers and a death graph in Blueprint. Until a prop can say so itself, every one waits for the host event, and a purely visual one loses its local crush on a client |
| Spline-built walls and actor rows at BeginPlay | - | **D13: local on both sides with matching ids** | Not gated (section 3) |
| Prop health by damage (step 2 section 2.2) | Prop damage and death | D12: host event | **Gated** for the base prop, walls, apartments and spline pieces (rows 15-17). Bell tower, instanced destructibles and ore heap station: proposal under row 17 |
| `AWanderer` | Animals wander with local randomness | Not asked | Not gated; already differs between host and client |

## 6. What a client looks like after this step

- Squads and team weapons: controllers without soldiers and guns; nothing to see (4.2).
- Vehicles, aircraft, buildings, expansions, turrets placed in the map: as before (its own copies or the host's
  pawns), standing still.
- No enemy waves, convoys, drops, sorties, supply planes, repair crews, trenches, item sites, refinery rigs,
  artillery batteries: none of them is started.
- Scavenge objects of loaders, spline-built walls and actor rows: built locally, as on the host. Actors that a
  random proxy (`ARTSActorProxy`) rolls: missing; the proxy stays.
- Props, walls, apartments and spline pieces take no damage and do not die on a client by themselves; they stand
  until the host's event ends them. Any death graph that does run on a client plays in full, except that "destroy
  and spawn actors" leaves no wreck (collapse effect only).
- Mines, pickups, crushable props, breachable walls, apartments, destructible spline pieces and trigger areas ignore
  what overlaps them. Wall gates and crop fields react locally.

## 7. The smoke test: four new checks and a corrected actor origin

Code: `Game/Net/Smoke/RTSNetSmokeSpawnProbes.h/.cpp` (new, inside `#if RTS_WITH_MAP_TESTS`), called from
`RTSNetSmokeGateProbes.cpp`; the subsystem file is unchanged (850 lines) and needs no new Shipping stub.

**Run `step3_first`** (first version of this step, `Saved/Multiplayer/step3_first`): compiled, host and client
PASS. Client: `spawned_by_itself=0 local_by_design=113`, `squads=5 soldiers_spawned_by_itself=0
soldiers_held_by_squads=0`, `expansions_asked_to_remove=1 of_those_removed=0`, gate 6 VACUOUS; client errors 109 ->
57; `units=16 units_map=14 units_replicated=2 units_local=0` (5 squads and 9 expansions are the client's own map
copies, the 2 aircraft come from the host). The changes of the revision below have **not** been run.

**The origin of an actor** (`RTSNetSmokeWorldReader.cpp`, `GetOriginOfActor`), as the reader now tells it:

| Process | Local role | Origin |
| --- | --- | --- |
| Client | Simulated or autonomous proxy | replicated: the host drives it |
| Client | None | map: the client's own copy of a map actor that does not replicate |
| Client | Authority | local: the client spawned it itself, **also when that happened while the map loaded** and the actor carries the startup mark (it was spawned before `ULevel::InitializeNetworkActors`, which marks it but cannot swap its roles a second time) |
| Host, standalone | any | map when it carries the startup mark, else local |

History: before this step every actor without authority counted as "replicated", so `step2_final` showed
`units_replicated=16 units_map=0`. The first version of this step counted every non-proxy with the startup mark as
"map", which hid actors the client spawns early from the spawn check. With the rule above these classes move from
"map" to "local" on the test map (taken from the `step2_final` class list, where "map" meant authority plus startup
mark): `AnimatedTextPoolActor` 2, `PooledRadiusActor` 4, `RTSFireManager` 1, `RTSTimedProgressBarPoolActor` 1 (all
four on the allow-list), plain `Actor` 1 and `DefaultPhysicsVolume` 1 (engine classes), and 9 `RTS_BP_EmbTurret_*`
(child actors of expansions: they follow their carrier in the check, which is a map copy). So
`spawned_by_itself` is expected to stay 0 and `local_by_design` to rise by about 10 (a prediction from that class
list, not a run). The unit numbers do not move:
the embedded turrets are not units of the digest. **Client numbers of runs before `step3_first` are not comparable.**
A "map" unit on a client is now always the client's own copy of a map actor.

| Check | What the client reads and does | Fails on the committed code | Vacuous when |
| --- | --- | --- | --- |
| `gate5_no_gameplay_actor_spawned_on_client_by_itself` | At the end of the run, before the client's own tries: every actor of "local" origin (a child actor follows the actor that carries it) that is neither local by design nor spawned by a map rule. **Local by design:** the name list in `RTSNetSmokeSpawnProbes.cpp`, matched against the class and its parents (sound and widget pools, radius and zone display, rally marker; helpers of the client's own controller: navigator, UI controller, aim ability, async spawner, camera pawn, build radius helper, grid overlay, construction and faction previews, and by exact name the four Blueprints that stand directly on an engine class: marquee selection, aim cursor, rotation arrow, formation position effect; parked ragdolls, projectiles, bombs, grenades, projectile and fire manager; stand-ins that only play a look: crow, spline collapse, crew escape and parachute proxies, aircraft crash pieces, nuke debris rain), and any engine class **without a Blueprint on top** (HUD, camera manager, spectator pawn, plain effect holder). A Blueprint on an engine class is not allowed by this rule: collapse remnants and wrecks are such Blueprints. **Map rule (D13):** scavenge objects, and actors owned by an `ARTSActorSpline` or by an actor with a `UProceduralDestructibleSplineSpawner`, **unless the actor replicates** (a replicating class built locally is a duplicate and fails the check); counted and listed apart. **Parts follow their carrier:** the origin, the allow-list and the map rule are asked of the actor at the top of the child-actor and attachment chain as well (an embedded turret or weapon of a spline-placed actor, a building attachment that is spawned and attached without an owner). Prints `spawned_by_itself= local_by_design= local_by_map_rule= classes= map_rule_classes=` | **Yes**: `Ger_Inf_Kar_C` 15, `Rus_Inf_Hazmat_Bazooka_C` 8, their weapons 23, `Ger_TW_Flak37MM_C` 3 in `step2_final` | Never |
| `gate5_no_squad_soldier_spawned_on_client` | Soldiers of local origin. The number of soldiers the squad controllers hold is printed but not judged: after squad replication a client's squad holds the host's soldiers, and a held soldier of the client's own is a local soldier and counted | **Yes**: 23 | No squad controller in the world |
| `gate5_no_gameplay_actor_removed_on_client_by_itself` | Listener from the start of the watch: actors with an owner or health, squad controllers and props, not driven by the host, removed while they still counted as alive (a unit that died first belongs to gate 3). Then the test: asks `URTSBlueprintFunctionLibrary::DestroyAllBxpsInRange` for the first building expansion that is the client's own copy | **Yes when the map has such an expansion** (the removal works). The watching part alone: no on `RTS_ToCopySmall` | Nothing was removed and there was no expansion to try |
| `gate6_overlap_changes_nothing_on_client` | **Props:** up to 5 living `ADestructableEnvActor` that have one of the three crush handlers bound on a component; the handler tells the lightest vehicle that breaks the prop (any tank, medium or heavy, heavy). Only when a living vehicle of at least that weight exists is the component's begin-overlap event fired with it, exactly as the engine does, and only such a pair is counted. **Pickups:** only when a resource manager exists (without one a pickup grants nothing and stays, gate or no gate) and a unit of the human player exists: the events of up to 3 enabled `AResourcePickup`. A prop that no longer counts as alive, or a pickup that is gone or disabled, is a failure. Prints `props_with_crush_handler= props_overlapped_by_heavy_enough_vehicle= props_broken= pickups= resource_manager= pickups_overlapped= pickups_taken=` | **Yes** when a counted pair exists: such a pair breaks the prop or takes the pickup without the gate | No counted pair: no crush prop, no vehicle heavy enough, or no resource manager / pickup / human unit. **On `RTS_ToCopySmall`: always** (no vehicle, no pickup). On a spectator client the pickup half is always vacuous (no resource manager) |

**The step 2 soldier probes lost their subjects.** The step 2 probes tried heal, damage, a fatal hit and a crush on
the client's own soldiers. Those soldiers were spawned by the client itself; this step stops that. In `step3_first`
the gate 3 watch covers 11 units instead of 37 and the client's own tries hit 6 units instead of 10; the crush probe
has no living soldier of the client left. The gate 3 checks still pass on what remains (expansions, squad
controllers, the host's aircraft), but they say less. They get soldiers back when the host's soldiers arrive as
proxies under a squad (squad replication step); until then a soldier-only regression of gate 3 on a client would not
be seen by the smoke test.

**What a second smoke map would need** (the maps are not this step's to change; `RTS_ToCopySmall` stays as it is):

| Put in the map | Makes this check real |
| --- | --- |
| A heavy tank of each player, standing | gate 6 props (a vehicle heavy enough for every handler); gate 3 crush and vehicle hits |
| A crushable prop (`ADestructableEnvActor` with `SetupCrushDestructionOverlap`), a breachable wall, a destructible spline wall, an apartment | gate 6: the prop half now; breach, spline piece and apartment once the probe reaches them |
| A resource pickup, and a client that has a resource manager (`-NetSmokeJoinerGameController`) | gate 6 pickup half |
| A trainer building with a queue, a building under construction, a research building, a resource income source of the human player | the four gate 4 checks that are VACUOUS today (training, construction, research, income) |
| A random proxy (`ARTSActorProxy`), a spline actor row, a scavenge loader | gate 5: proxy not rolled on the client; `local_by_map_rule` above 0 and the same count as on the host |

Until such a map exists, a run prints RESULT PASS with gate 6 and four gate 4 checks VACUOUS.

`Tools/Multiplayer/compare_net_smoke.py` was not changed: its legend (`"map" = the client simulates its own copy`)
and its target line (`client units_replicated -> host units`) read correctly with the origin above.

The world reader keys a unit `M:<name>` only when it is not of local origin: a client's own early spawn carries the
startup mark but the host has no actor of that name.

Limits of the checks: a gameplay actor that a client spawns and attaches to a map actor follows that carrier and is
not seen; the spawn check reads the world once at the end, so an actor that was spawned and removed
again during the run is not seen; an engine class used as a gameplay actor (a plain static mesh actor as a wreck) is
allowed; the pickup half asks for the world's resource manager, not the one a pickup stored at its own BeginPlay, so
a counted pickup can still be one that could not be taken; a scavenge object spawned by a gated path (convoy cache, sealed cache) has the class
of a loader's object and is counted under the map rule; the overlap test does not reach wall breaches (their effect
is not immediate), mines with a delayed fuse, apartments, spline pieces and trigger areas; Blueprint-bound overlap
handlers are unknown to it. On a failing build the tests leave a removed expansion, broken props and taken pickups
behind, after the last digest.

## 7b. Gates the host-event step must pass or replace

When the host tells a client "this died / this was hit / this spawned", the client has to run part of the code that
steps 1 to 3 closed. Two kinds of gates:

**Sinks: the event path itself runs into these and must bypass or replace them.**

| Gate | What a client loses there today, also for a host-driven event |
| --- | --- |
| `FRTS_Collapse::SpawnActorsFromContext` (`FRTS_Collapse.cpp:416`) | No wreck or remnant and no `OnActorSpawned` callback, so the turret toss and crew escape looks that start from that callback never start |
| `FVehicleDeathBlast::Explode` (`VehicleDeathBlast.cpp:87`) | The knock-down look of soldiers is lost together with the damage |
| `ASquadUnit::OnRunOverByVehicle` (`:71`, step 2) | The gate sits above the set-up of the run-over look |
| `ANomadicVehicle::ExecuteCreateBuildingCommand` / `ExecuteConvertToVehicleCommand` (step 2) | The whole bodies are skipped: no deploy or pack-up look |
| `FRTSUnitOwnerSpawning::SpawnUnitForPlayer` (`:123`) and the four async-spawner spawns (`RTSAsyncSpawner.cpp:426,588,967,1157`) | Anything a host death or ability "also spawns" on the client (crew squad, buried vehicle) is null there |
| `ASquadController::BeginPlay` (`:1549`, with the tick switched off), `SetSquadStartGameAction` | The squad replication step must enter loading by another door and switch the tick on again |
| `UHealthComponent::TakeDamage`, `ApplyHealingInternal`, shield damage, module damage (step 2) | Health must arrive as state, not through these |

**Decision and handler gates: fine as long as the event calls the body below them, never the gated entry.**

| Gate | The event calls |
| --- | --- |
| `TriggerDestroyActor` of `AHPActorObjectsMaster`, `AHpPawnMaster`, `ACharacterObjectsMaster` (step 2) and `ADestructableEnvActor` (`:67`) | `UnitDies` / `OnUnitDies` directly |
| `AStandaloneTurret::RemoveWallTurret`, `DieSunkThroughIce`, `FellOutOfWorld`, the bridge's `TriggerKillOnActor` including its raw `Destroy` of actors without health (step 2) | The death or removal itself |
| `OnCaptureByPlayer` (three classes), `CrushSoldier`, `ConsumeSquadOnScavengingComplete` (step 2) | The capture, crush or consume body |
| `ADestructableEnvActor::TakeDamage`, apartment and spline piece `TakeDamage` (5.1 rows 15-17) | The break itself (`OnUnitDies`, `DamagePartsAround`, `DestroySegment`), with the host's numbers |
| `AResourcePickup::OnTriggerBeginOverlap` (body: `HandlePickupByPlayerUnit`), `AFieldMine::OnMineTriggerOverlap` (body: `TriggerMineForActor`), `ADestructibleSplineActor::HandlePieceBeginOverlap` (body: `DestroySegment`), `AApartmentDestructibleActor::OnCrushSensorBeginOverlap`, `UWallTankBreachComponent::OnWallBeginOverlap`, `ATriggerArea::OnCollisionBeginOverlap` | The body below the handler |
| `ASquadController::StartPickupWeapon` | The weapon swap, told by the host |

**One event per dying actor.** Deaths that follow from another death run through gated entries and no longer chain
on a client: a bridge that kills what stands on it (`DestructibleBridge.cpp:117`), a skirmish wall that ends its
platform (`SkirmishWallPlatforms.cpp:130`), an aircraft that ends its carried tank (`AAircraftMaster.cpp:323`), a
scuttled cargo truck, a field construction that is cancelled, a scavenged object (`ScavengableObject.cpp:282`), a
crushed or breached prop (`ApplyCrushBreachDamage`). The host has to announce each of these deaths itself. What
does chain is what `OnUnitDies` does below the gate: the turret on a prop, connection collapse, the Blueprint
death graph.

The death graph of a prop (`VerticalDestruction`, `CollapseMesh`, `CollapseMeshWithSwapping`, `DestroyAndSpawnActors`
up to the collapse sink above) is open on a client, so a host death event that calls `OnUnitDies` plays it.

## 8. Single-player: where the new code is switched off

45 gates, at most two on one path (`NotifyAmmoTruckArrived` then `AddSuppliedSeconds`; a crush helper then `TriggerDestroyActor`; on a client the first one returns), each false in a standalone game after one pointer test (row 26
reads the class default object only after that test passed, so only on a client). 42 return early and do nothing
else. Three do one thing first, on a client only: `FRTS_Collapse.cpp:416` runs the two effect
statements that follow the skipped loop, `RTSAsyncSpawner.cpp:426` reports the null spawn with the statement of the
branch above it, `SquadController.cpp:1549` switches the squad's tick off.
Per-event paths, none per frame: `SpawnUnitForPlayer` (per spawn), `SpawnActorsFromContext` (per death),
`TryExecuteAbilityAtLocation` (per ability), the overlap handlers (per begin-overlap), `FireStrikeAt` (per strike),
`ASquadController::BeginPlay` (per squad), `ARTSActorProxy::BeginPlay` (per proxy), `StartBattery` (once per
battery), `SetSquadStartGameAction` / `SetTankStartGameAction` (per call), `TakeDamage` of props, apartments and
spline pieces (per hit), `BuildRuntimeActors` (per spline at BeginPlay).

## 9. Not verified

The first version was built and run once (section 7); the revision (7 gates added, 1 removed, the smoke test
changes) was not. Open points:
- The PCG graph of `ARTSLandscapeDivider` and the fuel delivery depot (section 3, 4.5).
- Whether any map uses random proxies, landscape dividers, map-setup team weapons or fuel depots.
- Taken from the read-only inventory and not read again by the author of the gates: the callers of `StartRetreat`,
  the strategic AI's handling of a refused ability (`:2614`), the callers of `FireStrikeAt`, the refinery's
  accessors on a client where the strategic AI still runs, `URepairPostComponent::EndPlay`. (The null receivers
  `ACPPController::OnBxpSpawnedAsync(nullptr)`, `UTrainerComponent::OnOptionSpawned(nullptr)` and the batch callback
  were read by the reviewer: one error line and a reset each, no dereference.)
- `AEnemyConvoyRoute` (`EnemyConvoyRoute.cpp:361`) reports the seconds until the enemy AI check (-1, "not waiting") on a
  client, where no check is scheduled; who shows that number was not read.
- Whether a connected client ever shows the faction or ability preview (`AbilityPreviewTargets.cpp:243`,
  `UnitVariantProbes.cpp:69`, `RTSMenuBattleDirector.cpp:700`): they spawn through `SpawnUnitForPlayer` and would
  get null. They run in menu worlds, which have no net driver today.
- Blueprint graphs: squads reading soldiers in BeginPlay, `SetupCrushDestructionOverlap` callers, death graphs,
  `OnTriggerAreaCallback`, Blueprint `Replicates` flags.
- `OnComponentBeginOverlap.Broadcast` from the test calls every handler bound on the prop's components, also ones
  this inventory did not classify, with an empty hit result.
- The smoke test's removal listener asks `IsUnitAlive` of an actor that is being destroyed (as step 2 does).
