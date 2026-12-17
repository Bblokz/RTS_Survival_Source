# ARTSNetStateChannel, keyframe batches, unit ids, client puppets: plan for phase 2 step 4 (multiplayer)

Status: plan, written 2026-12-17 from reading code, engine source and the run `Saved/Multiplayer/step3_final`.
**Nothing built, nothing run.** Paths relative to `Source/RTS_Survival/` unless they start with `Tools/`, `Docs/`,
`Config/` or `Engine:` (= `Engine/Source/Runtime/Engine/` of the source engine, 5.5).
Goal of the step: **a spectator client shows the host's units moving.** Builds on
`PredictedKeyframes_Timeline_HostClock_Multiplayer.md` (the pure logic, called "the core" below; its section 9 are
the caller rules) and on gates 1 to 6. Marked **(not verified)** = could not be settled by reading.

## 1. Findings the plan rests on

| # | Finding | Evidence |
| --- | --- | --- |
| F1 | No class of the game sets any replication flag, has a replicated property or an RPC. Pawns replicate by engine default with movement, 100 updates/s, priority 3, **not** always relevant, cull distance 150 m | grep over the module (only `Game/Net/Smoke` reads such flags); `Engine:Private/Pawn.cpp:83-87`, `Engine:Private/Actor.cpp:197-220` |
| F2 | **Runtime-spawned replicating pawns do not reach the client today.** Host: 8 `Rus_Inf_Hazmat_Bazooka_C` + 1 `Ger_Inf_Kar_C`, all `replicating=1`; client: 0 of them, `channels=9` for the whole run | `step3_final/results.txt` CLASS lines, `compare.txt` |
| F3 | **The two "replicated" pawns are the map's two PE-2 aircraft**, and what the client shows is its own map-loaded copy with a proxy role, not a live channel: x/y frozen at one position that matches no host sample for 20 s while the host's fly 60 to 120 m away; z went 2258 -> 2344 once and speed reads a constant 1650 (the copy's own `AAircraftMaster::Tick` runs its take-off and sets its movement velocity; `UFloatingPawnMovement` only moves a locally controlled pawn) | `results.txt` UNIT lines of `M:Rus_PE2_Aircraft_3x250_C_1`; `Units/Aircraft/AircraftMaster/AAircraftMaster.cpp:400,1467,1564` |
| F4 | Cause of F2 and F3, **most likely relevancy (not verified)**: a pawn is relevant only within `NetCullDistanceSquared` of the viewer (the joiner's spectator pawn), and a hidden pawn without root collision is never relevant. A startup actor that is not relevant keeps its channel but gets no updates; a spawned one gets no channel at all | `Engine:Private/Pawn.cpp:1241-1264`, `Engine:Private/NetDriver.cpp:5604-5615`; the phase 0 spike set `bAlwaysRelevant` on every unit for this reason (`RTS_NetSpike/NetSpikeBattleRunner.cpp:815-825`) and its units did arrive |
| F5 | The host's fog hides units with `SetActorHiddenInGame`; `bHidden` is a replicated actor property and also feeds the relevancy test of F4 | `FOWSystem/FowComponent/FowComp.cpp:84,130,152,242`; `Engine:Private/ActorReplication.cpp:547`; spike note section 6 (client hidden flag = host's in 100% of samples) |
| F6 | Not replicated at all (plain actors): `ASquadController`, `ATeamWeaponController`, `ATeamWeapon` (`AEmbeddedTurretsMaster`), `ABuildingExpansion`, `AStandaloneTurret`, all turrets. Map-placed ones are the client's own `ROLE_None` copies; runtime-spawned ones do not exist on a client | class headers; `step3_final`: 14 `map` units = 5 squad controllers + 9 expansions; 3 `Ger_TW_Flak37MM_C` host only |
| F7 | Replication model is the stock one ("Generic"), not Iris | `step3_final/client.log:1394` |
| F8 | Bandwidth cap is **100,000 bytes/s by default, not 10 to 15 KB/s**: client asks `ConfiguredInternetSpeed` 100000, host clamps to `MaxClientRate` 100000. The listen-server "dynamic net speed" (7000) is never applied in these runs (no "New Dynamic NetSpeed" line) | `Engine/Config/BaseEngine.ini:1697-1698,1718-1719`; `Engine:Private/World.cpp:6591`; `step3_final/host.log:2360` "Client netspeed is 100000" |
| F9 | **The cap is scaled down by the host's frame rate.** The per-frame send allowance is `CurrentNetSpeed x min(frame time, 1 / DesiredTickRate)`, at most two frames saved up. `DesiredTickRate` is the engine's frame cap clamped to `MaxNetTickRate` (120), and 120 when there is no frame cap. So the real cap is about `CurrentNetSpeed x host fps / 120`: 100 KB/s at 20 to 25 fps gives 17 to 21 KB/s, which fits the spike's unexplained 18 to 25 KB/s (**fits, not proven**: the frame cap of that run was not read) | `Engine:Private/NetConnection.cpp:4505-4514,4806-4836`; `Engine/Config/BaseEngine.ini:1724`; spike note 2.1, 5 and 8 |
| F10 | An unreliable **client** RPC is sent at once, and **dropped without any return value** when the connection is saturated. An unreliable **multicast** is queued until the actor's next replication and capped at 2 calls per net update | `Engine:Private/NetDriver.cpp:2607-2612,2896-2963`; `Engine:Private/DataReplication.cpp:35-37,2224` |
| F11 | Packet size is 1024 bytes. A larger bunch is split; all parts must arrive; 8 or more parts turn the bunch reliable and pause the channel; 64 KB is the hard limit | `CoreUObject/Public/UObject/CoreNet.h:789`; `Engine:Private/DataChannel.cpp:89,102,1368,1413-1419` |
| F12 | A client's character movement keeps simulating a proxy every tick from its last velocity | `Engine:Private/Components/CharacterMovementComponent.cpp:1710-1719` |
| F13 | Animation is fed from code a client does not run: tank tracks from the path follower through `UTrackPhysicsMovement` (`TrackPhysicsMovement.cpp:194`), soldiers from the squad tick (`SquadController.cpp:1611-1621`, tick off on a client: gate 5) | as cited |
| F14 | One registration choke point for units exists: `URTSComponent::AddOwnerToUnitManager` / `RemoveOwnerFromUnitManager` (`RTSComponents/RTSComponent.cpp:163-213`) into `UGameUnitManager` | as cited |
| F15 | No C++ game mode (the mode is a Blueprint on `AGameModeBase`); `FRTSSurvivalModule::StartupModule` is not the registered module class (`RTS_Survival.cpp:6` uses `FDefaultGameModuleImpl`). `FGameModeEvents::GameModePostLoginEvent` exists | `Engine:Classes/GameFramework/GameModeBase.h:640-667`, `Engine:Private/GameModeBase.cpp:1048` |
| F16 | `URTSPlayerViewsSubsystem::SetRemotePlayerView` exists (D7, receiving side); nothing sends a client's view yet | `Game/Players/RTSPlayerViewsSubsystem.h:58` |

## 2. Shape of the solution

```
HOST                                                   CLIENT
URTSNetMatchBootstrap (game instance subsystem)        (same class, does nothing on a client)
  on PostLogin of a REMOTE player in a networked world:
  spawns ARTSNetStateChannel, Owner = that controller ─► replicated to its owner only
ARTSNetStateChannel (host instance)                    ARTSNetStateChannel (client instance)
  FRTSNetHostUnits   registry: actor, id, kind,          FRTSHostClockEstimate
                     FRTSMoveSendRecord per unit         FRTSNetClientUnits: id -> actor, FRTSMoveTimeline
  Tick (after physics): sample -> Decide/Commit          Tick: clock -> Evaluate -> set transform, feed anim
  -> FRTSNetMoveBatchWriter -> ClientReceiveState ─────► FRTSNetMoveBatchReader -> ApplyPrediction
  NoteAck  ◄──────────────────────── ServerAckState ◄── batch numbers received (+ later: camera view)
```

Two UCLASSes in all (`URTSNetMatchBootstrap`, `ARTSNetStateChannel`), no `RTS_SURVIVAL_API`, no USTRUCT, no
Blueprint. Everything else is plain C++ in `Game/Net/State/`. One channel actor **per client connection**, not one
multicast actor: records are per receiver (core rule 4), 1v1 will filter per receiver, and F10.

## 3. Unit identity (question 1)

**Carrier in this step: the engine's actor replication, used for existence only.** Tanks, nomadic vehicles,
aircraft and soldiers are pawns/characters and replicate already; the host switches off everything else about
them. The host channel does this from outside, per unit, when it registers the unit (the spike's method, no class
edit): `bAlwaysRelevant = true`, `SetReplicatingMovement(false)`, `SetNetUpdateFrequency(2)`.

- `bAlwaysRelevant` must be set **before the unit's first replication** (F4): registration happens in the frame the
  unit spawns (world `OnActorSpawned` handler, bound only by a host channel) and for map units when the first
  channel is created. Always relevant is right for co-op (shared vision, RTS camera: distance to a pawn means
  nothing). 1v1 later replaces it with the visibility grid deciding relevancy; out of scope.
- Blueprint construction and meshes on the client: a replicated pawn is spawned by class on the client and runs
  its own construction script and BeginPlay there, as the 586 units of the spike did. Gate 1 already keeps
  controllers away. Async soft loads inside a unit (weapons, child actors) run locally. Not blocked by a gate:
  `ASquadUnit::BeginPlay` (`SquadUnit.cpp:3092`) and `ATankMaster::BeginPlay` have no client return. **Blueprint
  `Replicates` flags are unread** (Content is off limits); the CLASS `replicating=` column of the smoke test is the
  only evidence and shows pawns 1, everything else 0.
- Dormancy is **not** used in slices 1 to 4 (its destroy and late-join paths were not read). Slice 5 measures the
  cost of 550 awake channels at 2 updates/s and tries `DORM_DormantAll` if it shows.

**Id on the wire: the engine's `FNetworkGUID` of the actor**, written as a packed integer (2 to 3 bytes).
- Host: `NetDriver->GuidCache->GetNetGUID(Actor)`, cached in the registry row. A unit is sent only once its actor
  channel to that connection exists (`Connection->FindActorChannelRef`), so the client can know the id.
- Client: `GuidCache->GetObjectFromNetGUID(Guid, true)`, cached. Unknown id (the spawn bunch is still under way):
  the timeline is kept under the id and the actor looked up again each frame; dropped after 5 s.
- Why not a host-assigned uint16 "replicated once": it needs a replicated property on four base classes or an
  announce-and-acknowledge protocol of its own, because an RPC that carries an actor the client does not have yet
  arrives with null (`net.DelayUnmappedRPCs` is 0, `Engine:Private/DataReplication.cpp:41-46`). The net id is free,
  the smoke test already pairs units by it (`RTSNetSmokeWorldReader.cpp:110`), and the map uses one type
  (`FRTSNetUnitId`, a uint64 like the engine's `ObjectId`, `Core/Public/Misc/NetworkGuid.h:19`) so the scheme
  can change without touching the batch format.
- Non-replicated map actors (squad controllers, expansions, standalone turrets) need no id in this step except in
  the squad roster (slice 3), which passes them as actor pointers in a reliable RPC: the engine sends a map actor by
  path whether it replicates or not.

## 4. Transport (question 2)

**Engine movement replication off, own channel on.**
- Off on the host per unit (`SetReplicatingMovement(false)`, section 3): `bReplicateMovement` itself replicates,
  so the client's copy follows. Character extras (`ReplicatedBasedMovement`, `ReplicatedMovementMode`) are small
  step values and stay. Single player: the call is made by the channel, which does not exist there.
- Client side: network smoothing is not touched; the client channel stops the movement component instead (6).

**`ARTSNetStateChannel`**: `bReplicates`, `bOnlyRelevantToOwner`, Owner = the joiner's `APlayerController` (the
smoke joiner is a plain `APlayerController`, so nothing may depend on `ACPPController`), no root needed for
relevancy (owner test comes first, `Engine:Private/ActorReplication.cpp:386`).

| Message | Kind | Content |
| --- | --- | --- |
| Set-up | 4 replicated properties, sent with the spawn bunch (so before any RPC of the channel) | wire box min, max, step (`FRTSWirePositionGrid`), protocol version. The host takes the box from the map: `AFowManager::GetMapExtent` (`FowManager.h:169`) for x/y, a fixed height range, else the level bounds |
| `ClientReceiveState(TArray<uint8>)` | Client, **unreliable** | One batch: header (clock epoch 8 bits, host stamp 32 bits ms, batch number 16 bits, entry count 8 bits), then entries: unit id (packed), prediction header 27 bits, 1 to 4 keyframes (time 32, position per grid, yaw 16). 0 entries = heartbeat |
| `ServerAckState(TArray<uint8>)` | Server, **unreliable** | Newest batch number received + a 32-bit mask of the 32 before it. Later also the client's camera view for D7 (F16) |
| `ClientSetSquadRoster(...)` | Client, reliable (slice 3) | Squad actor, soldier actors in slot order, gun actor |
| `ServerRequestResync()` | Server, reliable | After a clock reset: host `Reset()`s all records of this client (core client rule 6) |

Rules that follow from the engine:
1. **A batch is at most 900 bytes** (one packet, F11). Never a partial bunch: one lost part loses the batch.
2. **Acks are per batch, not per unit.** The host keeps the (unit, epoch, sequence) list of its last 64 batches;
   an acked batch number calls `NoteAck` for each entry. This is the "one per packet" option the core note left open
   (its section 7.1) and costs 7 bytes per ack message instead of 3 bytes plus id per prediction.
3. **Commit means sent (core rule 1) against F10.** Before each batch the host tests `Connection->IsNetReady(false)`
   and its own byte budget (token bucket, default 90,000 bytes/s, `-RTSNetMoveBudget=`). Not ready: the units that
   are left are **not decided** this frame; the pass starts with them next frame (rotating start index).
4. **Raise the engine cap far above our own budget** so F10 never fires in normal play: on channel creation the
   host sets `NetDriver->MaxClientRate`, `MaxInternetClientRate` and `Connection->CurrentNetSpeed` to 1,000,000
   (the spike set 4,000,000 the same way, `NetSpikeBattleRunner.cpp:448-451,1011`). Because of F9 a cap of
   200,000 would be 33 KB/s on a host at 20 fps; our own budget, counted in real seconds, is the limit that counts. No ini change in this step, so single player
   and the outer repo's `Config/` are untouched. The shipped answer is `Config/DefaultEngine.ini`
   `[/Script/OnlineSubsystemUtils.IpNetDriver] MaxClientRate / MaxInternetClientRate` and `[/Script/Engine.Player]
   ConfiguredInternetSpeed / ConfiguredLanSpeed`; decide with the lobby step.
5. **Cadence.** The host pass runs every host frame; batches go out as they fill, the last one at the end of the
   pass. No dependence on `NetUpdateFrequency` or `NetServerMaxTickRate` (client RPCs are written at once and
   flushed with the frame). A heartbeat batch goes out when nothing was sent for 100 ms (core rule 7: 5 per second).
   The client acks at most once per frame, only when a batch arrived.
6. **Clock.** Host stamp = `FPlatformTime::Seconds()` minus its value when the first channel was made (wall time,
   never paused: core host rule 5). Client local time = `FPlatformTime::Seconds()`. Clock epoch 0 for the match.
7. `ResendAfterSeconds` stays 0 until slice 2 has the ack path proven (core rule 8), then 0.25.

Not chosen: **Iris** (not enabled, F7; a second replication system under a project that has none); **fast arrays /
push model** (property replication is state, not timestamped keyframes: no clock, no prediction, per-property
header cost, and it is compared per update instead of sent on our decision); **unreliable multicast** (F10: queued
behind the actor's update rate and capped at 2 per update, and not per receiver).

## 5. Host side (question 3)

**One central pass over a registry, in the channel's tick (`TG_PostPhysics`). No per-component hook.**
- Registry rows: weak actor pointer, kind, cached id, `FRTSMoveSendRecord`, last sampled position/yaw/time. Filled
  by a world `OnActorSpawned` handler plus one sweep at creation, filtered to `ATankMaster`, `ASquadUnit`,
  `AAircraftMaster` (later `ATeamWeapon`). A stale weak pointer removes the row. No edit of `URTSComponent` or
  `UGameUnitManager` is needed (F14 is the fallback if spawn order proves wrong).
- State per kind (the readers already exist in `Game/Net/PathAdherence/RTSPathAdherenceMeasurement.cpp:489-540`):
  position and yaw of the actor, `GetVelocity()`, `MaxTurnRateDegreesPerSecond` = `ATankMaster::GetTurnRate()` /
  `RotationRate.Yaw` of the character movement. **No path points** (replay result: velocity only).
  `bHasYawRate` false at first (measured by the record); the physics yaw rate of the chassis is the known lever.
- **"When its movement ticks".** A unit whose position, yaw and velocity are unchanged since the last sample did
  not tick. Standing: decide at most every 0.25 s (resends only). Moving and unchanged (stepped by the optimizer):
  do not decide; if a resend is due, send the last ticked state carried forward along its velocity, which is what
  the prediction already assumes. Against core host rule 2 ("commit every decision"): a frame without a decision
  is a slower host tick for that unit, which the rules allow; but the record measures the yaw rate between
  decisions 0.05 to 0.5 s apart, so a soldier stepped at 2 Hz or a unit starved by the budget for longer loses
  its measured rate. Give such units `bHasYawRate` with the rate over their own last two ticks. Units the optimizer steps are those no view sees; with F16 unsent the host only
  knows its own camera, so **the client's view must be sent before soldier error is judged** (slice 3).
- Skipped, with `Record.Reset()` on return: hidden-for-training, attached (cargo, towed, carried), dead.
- Tracked and wheeled vehicles are the same reader (`ATankMaster`); aircraft need a taller wire box or their own
  grid (core 7.4) and pitch/roll (decision O3); pushed team weapons and turret yaw are later streams (section 8).
- **Single-player cost: no per-frame work, but not "no object".** No channel actor, registry or timeline
  exists. `URTSNetMatchBootstrap` **does** exist in single player: one object per process, no tick, one delegate
  call per player login that returns after `FRTSNetRole::GetIsNetworkedMatch`. The brief asked for nothing at
  all; the alternative is a hook in `ACPPGameState::BeginPlay` (BUSY) or in the Blueprint game mode.

## 6. Client side (question 4)

**The client channel's tick applies every timeline centrally** (one loop, cache friendly, order under our control):
`RenderTime = Clock.GetRenderTime(FPlatformTime::Seconds())`, then per unit `Evaluate`, `SetActorLocationAndRotation`
(no sweep, `TeleportPhysics`), `PruneOlderThan(RenderTime, 0.25)`. Pitch and roll of ground units: kept from the
ground normal by one line trace per unit every N frames (core decision); slice 2 starts with yaw only.

When the client first binds an actor to an id it turns the copy into a puppet, and keeps it one:

| Runs on the client copy today | What the channel does | Where |
| --- | --- | --- |
| Chaos body of a tracked/wheeled chassis (`SetSimulatePhysics(true)` at `TrackedTankMaster.cpp:358,1691`) | Kinematic. `SetChassisAnchored` is private (`TrackedTankMaster.h:392`): add one public `SetIsDrivenByHost(bool)` on `ATrackedTankMaster` that anchors and keeps `OnRTSUnitSpawned_SetEnabled` from un-anchoring. Until then: root `SetSimulatePhysics(false)`, re-tested each frame | hook H1 |
| `UTrackPhysicsMovement` async tick | Idle without a path follower; anchored by H1 | - |
| Character movement `SimulatedTick` (F12) | `SetComponentTickEnabled(false)` on bind; velocity written by the channel (`Movement->Velocity = Sample.Velocity`) so `GetVelocity()` readers stay right | from outside |
| `AAircraftMaster::Tick` state machine (F3: sets z, rotation, velocity) | `SetActorTickEnabled(false)` on bind; a class gate is cleaner but the file is in use | from outside; hook H3 later |
| Animation (F13) | Tanks: `UChassisAnimInstance::SetMovementParameters(speed, yaw rate, forward)` from the sample. Soldiers: `ASquadUnit::UpdateAnimationStateFromVelocity()` (public, `SquadUnit.h:626`) after the velocity write | from outside |
| `URTSOptimizer` / squad unit and tank optimizers | Left alone. Read: they only set tick **intervals** (character movement `RTSSquadUnitOptimizer.cpp:33-63`, turret actors `RTSTankOptimizer.cpp:54-78`) and switch skeleton ticks (`RTSOptimizer.cpp:172-331`); none re-enables a component or actor tick the channel switched off. The transform comes from the channel whatever the tick rate. The "no controller" errors of a spectator stay until it has an `ACPPController` | - |
| Fog (F5) | Nothing hides locally on a spectator (its fog manager does not start), and the host's `bHidden` arrives with the actor. **In this step the spectator sees the host player's fog.** No un-hide by the channel: it would also undo wanted hides (held for training, parachute drop, cargo: `SquadController.cpp:4797-4804`). Fog off the replicated flag is the fog step | - |
| Collision | Unchanged: gates 6 keep overlaps from writing state; D10/D11 want vehicle overlaps on the client | - |
| Selection decals, health bars | Follow the actor; health values are not synced (later step) | - |

**Squads.** A client's squad controller has no soldiers and no tick (gate 5). The host's soldiers arrive as
replicated characters with no squad. Minimum for this step: **soldiers are visible, move and animate without their
squad** (channel-driven, as above). Slice 3 adds the roster so a squad holds them: reliable
`ClientSetSquadRoster(Squad, Soldiers[], Gun)`, re-sent when membership changes and until every pointer resolved on
the client (the client answers with the count it resolved). The client calls a new
`ASquadController::AdoptHostSoldiers(const TArray<ASquadUnit*>&)`: `SetSquadController(this)`, fills
`M_TSquadUnits` in slot order, **does not** call `OnAllSquadUnitsLoaded`, keeps the tick off. Address of a soldier
= squad + index in that array, as the design wants. Deferred: squad tick on a client, squad data/abilities/health
sum (`InitSquadData`), selection and command UI (needs `ACPPController` on the client), team weapon gun and crew
poses, runtime-spawned squad controllers (decision O2), cargo/garrison seats, **owner and team colour of
runtime-spawned units** (owner is not replicated: the client shows the Blueprint default, spike note section 6).

## 7. Map-placed units (question 5)

| In the map | On the client today | In this step |
| --- | --- | --- |
| Pawns (vehicles, aircraft; soldiers placed for a map-setup team weapon) | Loaded with the map, proxy role, driven by nobody (F3, F4) | Same actor, now always relevant, bound by its static net id, driven by keyframes |
| Squad controllers, team weapon controllers | Own copy, `ROLE_None`, empty (gate 5) | Slice 3: adopt the host's soldiers by roster |
| Expansions, standalone turrets, embedded turrets, props | Own copy, standing | Unchanged (do not move; turret yaw is a later stream) |

Units the host destroyed stay as copies on the client (`Ger_SquadTW_Flak37MM_C`: host 1, client 3): deaths belong
to the event step. Destroyed **replicated** pawns do vanish on the client through the engine's channel close.

## 8. Slices

Every slice: new code under `Game/Net/State/`, tests under `Game/Net/State/Tests/` (`RTS.Net.State.*`,
`WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR`), smoke checks inside `#if RTS_WITH_MAP_TESTS`. Hooks into files that
`git status --short` in `Source` lists as modified today are marked **BUSY**.

### Slice 1: channel, clock, ack round trip
- New: `RTSNetMatchBootstrap.h/.cpp` (UCLASS 1), `RTSNetStateChannel.h/.cpp` (UCLASS 2),
  `RTSNetMoveBatch.h/.cpp` (writer/reader over `FBitWriter`/`FBitReader`, pure), `RTSNetAckWindow.h/.cpp` (batch
  number + mask, host ring of batch contents, pure), `RTSNetSendBudget.h` (token bucket, pure).
- Hooks: none in game classes. Smoke: `RTSNetSmokeSubsystem.cpp` logs `CLOCK` lines (new probe file
  `RTSNetSmokeStateProbes.h/.cpp`, the subsystem file is at 850 lines), `compare_net_smoke.py`, `run_net_smoke.ps1`.
- Unit tests: batch round trip bit for bit against `FRTSKeyframeWire::GetPredictionBits`; 0, 1, max entries; a
  batch that would pass 900 bytes is closed; truncated and garbage payloads are refused whole; ack mask over a
  16-bit wrap; doubled and lost acks; budget refill.
- Smoke check `state_pawns_arrive` (can fail, **fails today: 9 against 0**): the host channel registers every
  pawn with `bAlwaysRelevant` only (no keyframes yet); pass: the client's count of replicating unit pawns equals
  the host's in the last digest. This is the proof of F4, and slice 2's driver-spawned vehicles depend on it.
- Smoke check `state_clock_within_ms` (can fail): host logs `host_start` (the `FPlatformTime` its stamps count
  from); the client logs once a second its estimated host time and `FPlatformTime`; one PC, one clock, so the error
  is exact. Pass: 5 or more stamps/s received, |error| <= 50 ms after the first 3 s, never ahead by more than 5 ms.
  `state_ack_round_trip`: host logs batches sent/acked; pass: acked >= 90% of sent, measured round trip < 200 ms.
  Also logged, not judged: `CurrentNetSpeed`, `DesiredTickRate`, saturated frames, host fps (settles F9).

### Slice 2: ids and vehicle keyframes
- New: `RTSNetHostUnits.h/.cpp` (registry, sampling, decide/commit loop), `RTSNetClientUnits.h/.cpp` (id table,
  timelines, apply), `RTSNetUnitReaders.h/.cpp` (per-kind state readers and puppet set-up).
- Hooks: H1 `Units/Tanks/TrackedTank/TrackedTankMaster.h/.cpp` (clean today), one public function.
- Unit tests: id table (unknown id kept and bound later, expiry, rebinding after a destroyed actor), registry
  rotation under a budget (every unit served within N frames), "did not tick" rule on recorded samples.
- Smoke: the map has no vehicle. Host runs with `-ExtraHostFlags PathAdherenceMeasure,PathAdherenceDriveUnits,
  PathAdherenceStartGame,PathAdherenceSeconds=600` (the driver spawns through `ARTSAsyncSpawner` and orders a
  figure of eight; **not verified** that it lives beside the smoke subsystem and does not quit the host first:
  `RTSPathAdherenceMeasurement.cpp:74`).
- Check `state_vehicle_position_cm` (can fail). **The check as briefed cannot be made with today's script**: it
  pairs 1 Hz samples by nearest wall time, and the client draws 100 ms behind on purpose (44 cm at 437 cm/s before
  any error). Instead: host logs `TRACK key ht x y z yaw` 10 times a second per sampled vehicle; the client's UNIT
  line gains `rt=` (render host time) and `driven=`; the script interpolates the host track at `rt`. Pass: at
  least 3 vehicles with 20 moving samples each, position 95% <= 50 cm and max <= 150 cm, yaw 95% <= 6 degrees,
  `units_replicated` = host vehicles, 0 `AppliedDroppedNeeded`, held frames (`bIsPastLast` while the host moves)
  < 2%. Expect it to fail first on relevancy (F4) if `bAlwaysRelevant` is late.

### Slice 3: soldiers and squads
- New: soldier reader/puppet in `RTSNetUnitReaders`; `RTSNetSquadRoster.h/.cpp`; client view sender (F16) in the
  ack. The headless smoke client has no camera: it sends a fixed view that covers the test area.
- Hooks: H2 `Units/SquadController.h/.cpp` `AdoptHostSoldiers` (clean in git today; named busy in
  `phase1_rules.md`: ask first). `Units/TeamWeapons/TeamWeaponController.cpp` is **BUSY**: map-setup adoption and
  the gun are left out. `URTSPlayerViewsSubsystem` call only.
- Checks: `state_soldier_position_cm` (95% <= 50 cm, soldiers in the client's view), `gate5` checks still pass
  (`soldiers_spawned_by_itself=0`), `soldiers_held_by_squads` = host's for map-placed squads (the compare table
  "Soldiers per squad" must show no `*`), gate 3 soldier probes get their subjects back (step 3 note section 7).

### Slice 4: runtime spawns and removals
- Trained tanks and spawned squads appear on the client by the engine's spawn bunch and move within 1 s; a removed
  pawn disappears by the engine's channel close; its timeline and record go with it.
- Decide O2 first (runtime-spawned squad controllers and team weapon guns are not pawns, F6).
- Belongs to the **event step**, not here: death type and death looks (ragdoll, wreck, turret toss, crew escape:
  the sinks of step 3 note 7b), deaths of non-replicated actors, health, shots. A unit that dies on the host
  simply vanishes or freezes on the client in this step.
- Checks: `state_spawned_units_arrive` (every host pawn spawned during the run has a driven client actor within
  2 s; fails when relevancy or the id binding breaks), `state_no_orphan_timelines` (no unbound id older than 5 s,
  no client pawn without a host pawn 2 s after its removal).

### Slice 5: bandwidth at scale
- Driver spawns towards the spike scene (100 vehicles, 100 squads). Host logs per second: bytes of our RPCs,
  predictions, resends, budget refusals, undecided units, host ms in the pass; engine `net_bytes` for the total.
- Check `state_bandwidth_kb_per_s`: movement stream average <= 90 KB/s and position checks of slices 2/3 still pass.
  Expected from the replay: about 19 KB/s at 325 moving units. Then: lower budget until error rises (finds the
  floor), `NetUpdateFrequency`/dormancy trial for the 550 idle channels, net emulation (delay, loss) for the
  resend path, a host at 20 fps (F9).

### For every slice
- Single player: nothing exists (`URTSNetMatchBootstrap` spawns only for a remote player in a world with a net
  driver; each hook's body starts with `FRTSNetRole::GetIsConnectedClient` or is only ever called by the channel).
- Shipping: the two classes and the pure code compile in Shipping (they are the feature); probes and TRACK lines
  are `RTS_WITH_MAP_TESTS` only. Export limit: 2 UCLASSes, no API macro, about 6 UFUNCTIONs/UPROPERTYs.
- Suites after each slice: `RTS.Net.Keyframes.*`, `RTS.Net.State.*`, `run_net_smoke.ps1`, one single-player
  baseline scenario.

## 9. Open decisions for the owner

**O1. Soldiers: the brief and D5 disagree.** D5: "squad sends a compact soldier array; client soldiers are local
puppets", not replicated actors. This plan carries soldiers as replicated characters.
- (a) **Replicated characters now, D5 later (recommended).** Spawn, class, removal come from the engine; the spike
  ran 450 of them; the keyframe stream is the same either way (the id is opaque). Cost: about 450 channels, a join
  burst of about 2 MB (spike), one id of 2 to 3 bytes per soldier prediction.
- (b) D5 now: soldiers not replicated on the host in a networked match, the client squad spawns puppets through a
  new door in gate 5, id = squad + slot. Needs replicated or announced squad controllers first (O2) and more edits
  in `SquadController.cpp`. Saves the channels and about 1 byte per prediction.
- (c) (a) for this step with a fixed date to measure (b) in slice 5.

**O2. Runtime-spawned squad controllers and team weapon guns on a client** (F6).
- (a) **Host switches replication on for them at spawn from the channel** (`SetReplicates(true)`, always relevant),
  as the spike did for units (recommended; no class edit; the client copy hits the gate 5 return).
- (b) The client spawns its own controller from the roster message (class + id): keeps them non-replicated, needs
  a spawn door through gate 5.
- (c) Defer: in this step runtime-spawned soldiers move without a squad and guns are not shown.

**O3. Aircraft attitude.**
- (a) **Yaw from keyframes, bank derived from the yaw rate, pitch from the climb rate (recommended for this step).**
- (b) A second small stream with pitch and roll (2 x 8 bits per keyframe).
- (c) Aircraft stay on engine movement replication for now (few units, wrong smoothing accepted).
Also needs the taller wire box (second grid, 8 cm step) in every option but (c).

**O4. Where the rate caps live and how hard the budget is.**
- (a) **Runtime, set by the channel, own budget 90 KB/s, engine cap 1,000 KB/s because of F9 (recommended until the lobby step).**
- (b) `Config/DefaultEngine.ini` now (outer repo; applies to every build at once).
- (c) (a) plus a lower default budget (40 KB/s) to leave room for the event stream, raised only by measurement.

## 10. Risks not resolved by reading

1. **F4 is inferred**, not observed: no log line shows the relevancy test failing. Slice 2's check proves or
   refutes it on the first run.
2. **Net id timing.** Whether a static (map) pawn's id is known on the client when its first keyframe arrives, and
   whether `FindActorChannelRef` is the right "client has it" test once channels close for other reasons.
3. **`bHidden` from the host's fog** keeps arriving and hidden pawns without collision lose relevancy unless always
   relevant (F5). The per-frame un-hide is a stopgap and wrong for 1v1.
4. **Blueprints** of replicated pawns on a client: construction scripts and BeginPlay graphs unread; the spike saw
   12,000 error lines but no crash.
5. **`SetReplicates(true)` on a map-placed non-replicating actor** from the host only (O2 does not need it, a
   later squad-state step might): role exchange on the client copy was not read.
6. **Throttled soldiers** (optimizer): the "did not tick" rule is from the replay, not tested live; until the
   client's view reaches the host (F16) soldiers in the client's view are stepped on the host.
7. **F9's numbers fit the spike but the frame cap of that run was not read**; slice 1 logs `DesiredTickRate`.
8. **Attached units** (cargo, towed guns, carried tanks): whether the engine still sends `AttachmentReplication`
   with movement replication off was not read; they are skipped by the host pass and may stand still on the client.
9. **Client CPU**: 550 `SetActorLocationAndRotation` calls per frame with attached components; measured only in
   slice 5.
10. Pause and game speed (core 7.2) are untouched: a paused host keeps stamping; units simply stand.

## 11. Where this differs from `HostModel_Design_Multiplayer.md`

- Section 5 / D5: soldiers as replicated actors in this step (O1).
- Section 5: "Vehicles ... Replicated actor" holds; "Buildings, expansions: replicated actor" is **not** true today
  for expansions (F6) and is not changed here.
- Section 5: "idle units go dormant" is postponed to slice 5; idle units cost no keyframes, but keep an awake channel.
- Section 7: the client hides through "a path that is not the replicated `bHidden` flag": not built; today the
  replicated flag is the only path (F5).
- Section 4 gate 5: "map-placed units are host-owned and replicated, not duplicated" holds for pawns only; squad
  controllers, expansions and turrets stay duplicated copies (F6).
- Section 10 "replication system: open": answered for now, stock (F7).
- The brief's "defaults 10 to 15 KB/s": the default is 100 KB/s (F8), scaled by host fps / 120 (F9).
- Spike note section 6 "owner is not replicated" still holds: runtime-spawned units show the wrong owner and team
  colour on the client in this step.

## Owner decisions after this plan (2026-12-17): they override the text above where it differs

- **O1 → D18: squad-only, puppets.** Soldiers and crews are NOT engine-replicated. Slice 3 changes: the host switches replication OFF for soldiers in a networked match; the client spawns soldiers from the squad's roster (soldier type per slot) with the existing local spawn code behind a host-driven entry; keyframe entries for soldiers are addressed by squad id + slot number; slot numbers never change (no compaction on the wire); deaths and reinforcements arrive as messages by squad and slot.
- **O2 → D19: replicated squad actor.** The host marks squad controllers and team weapon guns replicated in a networked match; the roster travels as replicated data of the squad actor (reliable, late-join safe).
- **O3 → D20: aircraft pitch and roll are sent** in a small extra stream; not derived.
- **O4 → D21: runtime cap, one budget of 90 KB/s, movement at most 60.**
