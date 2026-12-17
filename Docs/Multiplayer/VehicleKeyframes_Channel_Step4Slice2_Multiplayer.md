# Vehicle and aircraft keyframes through the state channel: step 4 slice 2 (multiplayer)

Status: written 2026-12-17 with the code, in two rounds. **Round 1** (protocol 1) was compiled and run by the
coordinator: 96 of 96 unit tests, net smoke `s4_slice2` (90 s, `-DriveVehicles`) passed (section 9). **Round 2**
(this text: the review fixes of section 11 and wire protocol 2) **was not compiled or run in Unreal**; what was
run for it is Python only (section 9). Slice 2 of
`UnitMovementReplication_Step4_Plan_Multiplayer.md`: vehicle and aircraft pawns move on the client from keyframes
the host sends through the slice 1 channel (`NetStateChannel_Clock_Acks_Step4Slice1_Multiplayer.md`). Soldiers,
turret yaw, aircraft attitude, weapons and the fog are other slices. Paths are relative to `Source/RTS_Survival/`
unless they start with `Tools/` or `Docs/`. `Engine:` = `Engine/Source/Runtime/Engine/` of the source engine (5.5).

## 1. What exists

| Piece | File | What it does |
| --- | --- | --- |
| `FRTSNetUnitId`, `FRTSNetUnitIdWire` | `Game/Net/State/RTSNetUnitId.h` | Pure. The opaque unit id (today the actor's `FNetworkGUID::ObjectId`) and its bytes on the wire |
| `FRTSNetWireSetup`, `FRTSNetMoveEntry` | `Game/Net/State/RTSNetMoveEntry.h/.cpp` | Pure. Wire box, steps and protocol version; one movement entry packed and read with bounds checks |
| `FRTSNetMoveSender`, `FRTSNetWallTimeRule`, `FRTSNetMeasuredMotion`, `IRTSNetMoveBatchSink` | `Game/Net/State/RTSNetMoveSender.h/.cpp` | Pure. Host pass: send rule per unit, batch filling, commit only when sent, units per sent batch, acknowledgements to the records, moving start; the pause and time dilation rule; the rule that tells a placement from a drive |
| `FRTSNetHostUnits`, `FRTSNetAttachHold` | `Game/Net/State/RTSNetHostUnits.h/.cpp` | Host, one per client. The pawns that client is sent: id once the actor channel is open, state per frame, attached pawns kept on engine movement until 1 s after they came loose (the hold rule is pure) |
| `FRTSNetClientUnitTable` | `Game/Net/State/RTSNetClientUnitTable.h/.cpp` | Pure. Client: one timeline per unit id; units that never had an actor are kept (at most 512), units whose actor went away 5 s |
| `FRTSNetClientUnits` | `Game/Net/State/RTSNetClientUnits.h/.cpp` | Client. Reads batches into the table, finds actors by id, makes them puppets, moves them once per frame |
| `ARTSNetStateChannel` (edited) | `Game/Net/State/RTSNetStateChannel.h/.cpp` | Wire values as five initial-only replicated properties; host move pass before the heartbeat; client parse, tick and apply; acknowledgements to the sender |
| `ATrackedTankMaster::SetIsDrivenByHostKeyframes` (new) | `Units/Tanks/TrackedTank/TrackedTankMaster.h:99`, `.cpp:335` | The one new public function on a gameplay class, with two guards (section 5) |
| `URTSOverlapEvasionComponent` (edited) | `Units/Tanks/FRTSOverlapEvasion/RTSOverlapEvasionComponent.cpp:113`, `:254` | Both overlap entries return at once on a connected client (section 5) |
| Unit tests | `Game/Net/State/Tests/RTSNetMoveEntryTests.cpp`, `RTSNetMoveSenderTests.cpp`, `RTSNetClientUnitTableTests.cpp`, `RTSNetHostUnitRulesTests.cpp` | 11 tests under `RTS.Net.State.` (section 8) |
| Smoke drive | `Game/Net/Smoke/RTSNetSmokeVehicleDrive.h/.cpp`, `RTSNetSmokeClientTracks.h/.cpp`, `RTSNetSmokeAttachCase.h/.cpp` | Host spawns and drives vehicles and hangs one on another for 5 s; both sides log `TRACK` lines (inside `RTS_WITH_MAP_TESTS`) |
| Smoke lines | `Game/Net/Smoke/RTSNetSmokeStateProbes.cpp` | One `MOVE` line per digest and side, one `MOVEWHY` line per digest on the host |
| Smoke checks | `Tools/Multiplayer/compare_net_smoke.py`, `run_net_smoke.ps1 -DriveVehicles` | Six checks (section 8) |
| Byte model | `Tools/Multiplayer/move_entry_model.py` | The known bytes of the entry tests and the bytes-per-second arithmetic |

Still two UCLASSes. No new USTRUCT or UENUM, no `RTS_SURVIVAL_API`, no Blueprint. New reflected things: five
`UPROPERTY(Replicated)` members on the channel. The channel now also derives from the plain C++ interface
`IRTSNetMoveBatchSink`.

## 2. Wire format of one entry

A movement batch is a slice 1 batch (9-byte header, at most 900 bytes, entry kind `MovePrediction`) with entries
back to back. An entry:

1. **Unit id**, 1 to 10 bytes: 7 bits per byte, lowest first, top bit = another byte follows. Ids below 128 take
   one byte, below 16,384 two, below 2,097,152 three.
2. **A run of bits**, lowest bit of each byte first, padded with zero bits to a whole byte:
   sequence 16, epoch 8, teleport 1, keyframe count less one 2 (the core's 27-bit prediction header), then per
   keyframe: X, Y, Z in the grid's bits, yaw 16; every keyframe but the first has, before its position, 12 bits
   of time: the milliseconds since the keyframe before it.

**Times (protocol 2).** The first keyframe has no time in the entry: it is the stamp of the batch. The host makes
every prediction of a frame at one time, the frame's stamp in whole milliseconds (`RunMovePass`), and stamps
every movement batch of the frame with it. Two keyframes are at most 4,095 ms apart. **Clamp rule: there is
none.** An entry is never written with another time than the prediction has, because the host's record of what
the client holds must stay exact. `FRTSNetMoveEntry::Write` returns 0 for a prediction that does not start at
the stamp, has a longer gap or goes back in time; the sender then commits nothing, counts `not_writable` and
asks the unit again next frame. So that it does not happen, `FRTSNetMoveSender::SetSettings` cuts
`MaxPredictionSeconds` to 4.0 (the core's default). **To extend:** a longer prediction needs more keyframes
(the core's limit is four, so 16.38 s) or a wider delta field, which is a new protocol version. The reader adds
the deltas in 64 bits and stops at the last stamp value instead of wrapping.

The keyframe values are the keyframe core's own (`FRTSKeyframeWire::PackKeyframe` / `UnpackKeyframe`). The
prediction written is the one `FRTSKeyframeSendRules::Commit` returned, which is already in wire form, so what
the client reads is bit for bit what the host's record says the client holds.

**Grid.** `FRTSNetWireSetup` defaults: box (-1,048,576, -1,048,576, -32,768) to (1,048,574, 1,048,574, 229,372)
cm, steps 2 cm along the ground and 4 cm in height: 20 + 20 + 16 bits per position, 72 bits per keyframe. The
box is the fixed default, not fitted to the map: a map of 4 km a side would need 18 + 18 bits along the ground
(4 bits, half a byte, less per keyframe). Not done. The
host's values replicate once with the channel actor (`COND_InitialOnly`), so they are on the client before its
`BeginPlay` and before any batch. A client whose protocol version differs or whose values give no grid reads no
movement and acknowledges no movement batch.

| Entry | Bits | Bytes with a 1-byte id | with a 2-byte id | Protocol 1 (2-byte id) |
| --- | --- | --- | --- | --- |
| Standing unit, 1 keyframe | 99 | 14 | 15 | 19 |
| Moving unit, 2 keyframes (velocity only) | 183 | 24 | 25 | 32 |
| 4 keyframes | 351 | 45 | 46 | 58 |

A batch holds 59 standing entries with 2-byte ids ((900 - 9) / 15). The protocol version is 2; a client on
another version reads no movement.

**Bytes per second** (`move_entry_model.py`): per second a vehicle moves, entries per second x (bytes per entry
+ 9 header bytes / entries per batch). The first run (protocol 1, 8 vehicles): 3.54 entries/s x (30.9 + 8.3) =
138.8. The same sends in protocol 2: 114. At the 2.3 to 2.6 entries/s of the replayed drives: 74 to 84. The
excess of the first run is in the entry rate (3.54 against 2.3 to 2.6), which the `MOVEWHY` line now splits by
send reason; nothing in this round lowers it on purpose.

## 3. Host pass

`ARTSNetStateChannel::Tick` (`TG_PostPhysics`, also while paused) → `RunMovePass`
(`RTSNetStateChannel.cpp:211`), only after the client's first acknowledgement, then `SendHeartbeatIfDue` (every
movement batch carries a stamp, so a heartbeat only goes out in a frame without one).

1. **Time.** `M_FrameHostSeconds` = (`FPlatformTime::Seconds()` - host clock start) in whole milliseconds,
   rounded down, sampled once in `Tick`. Every keyframe and every movement stamp of the frame is that value.
2. **Pause and time dilation** (`FRTSNetWallTimeRule`): keyframe times are wall time, so a prediction must be
   made from wall-clock speeds. Velocity and turn rates are multiplied by the effective time dilation, by zero
   while `UWorld::IsPaused()`. A paused moving vehicle therefore decides as "stands, but the prediction moves
   on" and is sent to a standstill in the first paused frame; it gets a new prediction in the first frame the
   match goes on. Not relied on: that `GetVelocity()` is zero in a pause.
3. **Read** (`FRTSNetHostUnits::ReadInto`, `RTSNetHostUnits.cpp:169`), per pawn of the list:
   - gone → removed from the sender;
   - **attached** (`FRTSNetAttachHold`, `UpdateEngineMovement`, `RTSNetHostUnits.cpp:90`): while
     `GetAttachParentActor() != nullptr` the engine's movement replication is on and the pawn gets no state.
     When it comes loose the replication **stays on for 1 s more**: the engine sends what an actor is attached
     to only while it replicates movement (`Engine: Private/ActorReplication.cpp:565`), so switched off in the
     same frame the null parent would never reach the client. Keyframes go out again from the frame the pawn
     came loose (new epoch on both changes, `ForceNetUpdate` on both). The switch is compared with the actor's
     real `IsReplicatingMovement()`, not with what this list did last. Polled every frame;
   - no id yet → gets one when the connection has an actor channel for it and the GUID cache knows it. Ids 0
     and 1 name no unit (`FRTSNetUnitId::GetIsValid`);
   - state: position, yaw, `GetVelocity()`, `MaxTurnRate = ATankMaster::GetTurnRate()` (0 for aircraft);
   - **measured motion** (`FRTSNetMeasuredMotion::Apply`, pure, `RTSNetMoveSender.cpp:29`), over the whole
     wall time since the last read (not clamped): a ground pawn more than 500 cm from where it was whose own
     reported speed does not cover half that way is a **teleport**; so is an aircraft more than 500 cm on at
     more than 300 m/s. A pawn that reports no speed (trains, kinematic movement) and moved gets the measured
     velocity, unless that is above 5,000 cm/s (ground; 30,000 for aircraft): then a step of more than 100 cm
     is a teleport and a shorter one is left to the position rule (no velocity, no teleport: two reads close
     together after a long frame). A measured speed above the maximum is never made into a prediction;
   - **yaw rate** (`FillInYawRate`, `RTSNetHostUnits.cpp:47`): a simulating chassis reports its own
     (`GetPhysicsAngularVelocityInDegrees().Z`, clamped to the turn rate); anything else (trains, kinematic
     pawns, aircraft) is measured from its yaw over 0.15 s windows. Handed to the send rule (`bHasYawRate`),
     whose own measurement needs decisions 0.05 s apart. No path points: predictions are velocity only.
4. **Decide** (`FRTSNetMoveSender::RunPass`, `RTSNetMoveSender.cpp:164`), starting at the row the last pass
   stopped at. A unit is looked at in a pass when it was never decided, when its position, yaw or velocity
   changed, **when it waits for a report** (`bHasUnackedPrediction`), or every 0.25 s. `Decide`; a decision
   that sends nothing is committed at once; a refused decision is counted and skipped.
5. **Commit means sent.** A sending decision is committed on a *copy* of the record; the entry is packed from
   the prediction `Commit` returned and appended to the open batch. When the batch is full it is sent
   (`TrySendBatch`, class `Movement`: `IsNetReady`, budget, sent ring, RPC). Taken: the copies replace the
   records and the batch's units (id, epoch, sequence) are stored under its number. Refused: the copies are
   dropped, the pass ends, the next pass starts with the first unit of that batch.
6. **Acknowledgements.** `OnBatchesAcked` → `FRTSNetMoveSender::NoteBatchesAcked` with the time converted to
   host time: every unit of an acknowledged batch gets `NoteAck(epoch, sequence, now)`. 256 batches are
   remembered, by `number % 256`; a slot holds its number, so the report of a batch whose slot was taken over
   reaches nobody and its units are resent by the core's rule.
7. **Resend.** The core's rule: a prediction without a report is sent again (as the state of now) once
   `max(0.25 s, 1.5 round trips)` have passed since it went out; the wait **doubles with every resend and stops
   at 2 s** (`ResendBackoffFactor` 2, `MaxResendWaitSeconds` 2), and starts again at the first value after a
   report or a teleport. Because a waiting unit is looked at in every pass, the resend goes out in the first
   frame after the wait. **Worst case for a lost stop keyframe:** the client drives on along the old prediction
   for one wait plus one frame plus the trip: about 0.25 s + 17 ms + half a round trip on a line with a round
   trip under 167 ms, 1.5 round trips + a frame + half a trip above that; at the prediction's speed that is the
   overrun (1.6 m at 6 m/s and 0.27 s). A second loss in a row adds 0.5 s, a third 1 s, every further one 2 s.
   Before this round the look happened only every 0.25 s for an unchanged unit, so the first resend could come
   up to 0.25 s later than the rule said. A new record's round trip starts at the mean of the channel's sent
   ring.
8. **Counters by reason** (`FRTSNetMoveSendStats`, `MOVEWHY` line): every entry sent counts under exactly one of
   first, teleport, position, yaw, stopped (the prediction moved on, the unit stands), running out, resend
   standing, resend moving. `keyframes` / `move_entries` is the mean prediction length.

Tolerances are the core's defaults: 20 cm, 40 cm standing, 3 degrees, 0.3 s lead, 4 s prediction.

## 4. Client apply

- **Receive** (`ClientReceiveState_Implementation`, `RTSNetStateChannel.cpp:311`): clock sample as in slice 1,
  then a `MovePrediction` batch goes to `FRTSNetClientUnits::ReadMoveBatch` with the batch stamp. A batch that
  cannot be read to its end is **not acknowledged** (the host takes an acknowledged batch for delivered). An
  entry whose id names no unit (0 or 1) is passed over. Other kinds (`AircraftAttitude`, D20) are passed over
  and acknowledged: that is the hook for the attitude stream.
- **Unknown id.** A prediction for an id whose actor is not there yet is kept in a timeline under the id and
  drawn once the actor is found, **however long that takes**: for a unit that stands still the acknowledged
  keyframe is the only one the host ever sends. Only beyond 512 such units is the one that waits longest
  dropped (`MaxUnitsNeverBound`, counted `pushed_out`). A unit whose actor was there and went away (destroyed)
  is dropped after 5 s (`UnboundExpirySeconds`).
- **Bind.** An id is only bound to an actor that is a vehicle or aircraft pawn
  (`FRTSNetHostPawnRegistry::GetIsUnitPawn`, `RTSNetClientUnits.cpp:71`).
- **Tick.** The client's channel ticks in `TG_PrePhysics` (set in `BeginPlay_InitClientSide`), also while paused:
  after the frame's packets were read, before physics, animation and the camera. `FRTSNetClientUnits::Tick`
  (`RTSNetClientUnits.cpp:180`): no clock read until a unit is held; render time = `GetRenderTime(local now)`
  (host estimate less 0.1 s). The timelines are emptied **only when the clock's epoch changed** (a new time
  base); a jump back within one epoch is the clock correcting itself and the keyframes stay. Per unit: find
  actor (`FNetGUIDCache::GetObjectFromNetGUID`, cached in a weak pointer), prune 0.25 s behind the render time,
  evaluate, draw.
- **Not drawn** while `IsReplicatingMovement()` is true: the pawn is attached on the host, or was until less
  than 1 s ago, and the engine moves it.
- **Detach on the client** (`DetachWhenHostLetGo`, `RTSNetClientUnits.cpp:121`): a copy with a valid sample
  whose movement replication is off but that still has an attach parent is taken off it
  (`DetachFromActor(KeepWorldTransform)`) and drawn. The host's 1 s hold should make this unnecessary; it is the
  second line for a lost or late update.
- **Draw** (`DrawUnit`, `RTSNetClientUnits.cpp:143`): `SetActorLocationAndRotation` with the sample's position
  and yaw and the actor's own pitch and roll, `ETeleportType::None`. `TeleportPhysics` only for a **jump**: the
  first draw after a bind, the first draw after frames in which the unit was not drawn (engine moved it, no
  sample), and the frame the render time reaches the first keyframe of a teleport prediction or of a new epoch
  (`FRTSNetClientUnit::bHasJumpPending`, set in `FRTSNetClientUnitTable::ApplyPrediction`). Root
  `ComponentVelocity` = sample velocity; for an aircraft also its movement component's `Velocity`.

## 5. Puppet set-up (on bind, `FRTSNetClientUnits::SetUpPuppet`, `RTSNetClientUnits.cpp:91`)

| Unit | What is switched off | Where |
| --- | --- | --- |
| `ATrackedTankMaster` (all vehicles but trains) | Chassis kinematic, track physics movement anchored | `SetIsDrivenByHostKeyframes(true)`, `TrackedTankMaster.cpp:335` |
| `AAircraftMaster` | Movement component tick; the channel is made to tick after the aircraft (`AddTickPrerequisiteActor`) | `RTSNetClientUnits.cpp:99-114`, from outside (the class's .cpp is another session's and was only read) |
| `ATrainUnit` | `UTrainSplineMovementComponent` tick | `RTSNetClientUnits.cpp:115-118` |

**Aircraft.** `AAircraftMaster::Tick` (`AAircraftMaster.cpp:400`) first places the selection decal on the ground
(`Tick_ProjectDecalToLandscape`, `:1422`) and feeds the propeller animation, then runs the flight states. Round
1 switched the whole actor tick off, which lost the decal projection and the propeller. Now the actor tick stays
on. What that costs: the copy's own flight state machine runs every frame (a copy without orders that spawned
airborne circles, `Tick_IdleCircling`); its movement component does not tick, so nothing it asks for is carried
out, and whatever it writes to the transform directly is overwritten in the same frame because the channel
ticks after the aircraft. **Lost / wrong:** the CPU of that state machine; the decal trace starts from the
position of the frame before (one frame behind); pitch and roll are whatever the copy's own flight model set
this frame, not the host's (D20 attitude stream); landing, take-off and bay states of the host are not mirrored.

**Overlap evasion.** `URTSOverlapEvasionComponent::OnChassisOverlap` and `OnChassisEndOverlap` return at once on
a connected client (`FRTSNetRole::GetIsConnectedClient(*this)`): a kinematic puppet that touches an ally would
otherwise queue evasion moves on the client's copy, whose orders nobody carries out and which would fight the
keyframes if anything did.

`ATrackedTankMaster` got one flag `bM_IsDrivenByHostKeyframes` (`.h:404`) and two guards so the class does not
hand a puppet back to the simulation: `SetChassisAnchored(false)` returns early (`.cpp:356`) and
`OnRTSUnitSpawned_SetEnabled` turns the simulation off again right after turning it on (`.cpp:1715`). Each
frame `KeepPuppet` (`RTSNetClientUnits.cpp:131`) also checks the root and repeats the set-up if it simulates
(counted: `phys_off_again` in the `MOVE` line).

Animation: `UChassisAnimInstance::SetMovementParameters(speed, yaw rate, forward)` is fed from the sample when
the root is a skeletal mesh with that anim instance (`RTSNetClientUnits.cpp:168-178`).

## 6. What stays wrong on the client

- **Pitch and roll** (decided: stay frozen for ground vehicles in this slice): a keyframe has position and yaw
  only. A puppet keeps the pitch and roll it had when it was bound: a tank on a slope stands level, a tank that
  was tilted stays tilted.
- **Tracks, wheels, suspension**: only what `SetMovementParameters` drives. Track speed in a pivot turn takes
  the yaw rate of the timeline, which is zero within one straight segment.
- **Turret yaw, gun pitch, recoil**: not sent.
- **Aircraft**: attitude (pitch, roll, bank) not sent (D20); see section 5 for what the copy's own tick does.
- **After a detach** the copy is moved by the engine's 2 Hz movement updates for up to 1 s (the hold) before
  the keyframes take it back with a jump.
- **`GetVelocity()` of a client ground vehicle** is not the sample's when it has a movement component:
  `APawn::GetVelocity` reads that. An aircraft's is the sample's.
- **Height** in 4 cm steps; the ground on the client is not consulted.
- **Teleports** are detected by the measured-motion rule of section 3 (a jump of more than 500 cm in one read
  that the pawn's own speed does not explain). A placement of less than 500 cm is not flagged: the client drives
  the copy there over 0.1 s. The teleport flag travels in the entry; the client jumps (physics state reset) in
  the frame its render time reaches the teleport's keyframe, 0.1 s after the host.
- **Before the first keyframe** a client vehicle simulates its own physics where the engine spawned it
  (typically a few frames; until the client's first acknowledgement for vehicles that were there at join).
- **A wreck / death** is whatever the actor does today; nothing here handles it.
- **Vision**: every vehicle and aircraft is sent to every client (always relevant). The fog is a later slice.

## 7. Single player

Nothing of this exists without `ARTSNetStateChannel`, which is only spawned by the bootstrap for a remote player
on the host. Per edited existing file:

| File | Why standalone is unchanged |
| --- | --- |
| `TrackedTankMaster.h/.cpp` | Pure insertions. `bM_IsDrivenByHostKeyframes` is false unless `SetIsDrivenByHostKeyframes(true)` is called, and its only caller is `FRTSNetClientUnits`, which only a client's channel owns. With the flag false the two guards are skipped |
| `RTSNetStateChannel.h/.cpp` | The actor does not exist in standalone |
| `RTSNetHostPawnRegistry.cpp` | Only used by the host's channel. `TryRegister` now leaves the movement replication of a pawn that is attached alone, so the set-up for a second client cannot switch an attached pawn's attachment replication off |
| `RTSOverlapEvasionComponent.cpp` | Pure insertion: one include and the same early return at the top of two functions, taken only when `FRTSNetRole::GetIsConnectedClient` is true, which is false in standalone and on a host (`Game/Net/RTSNetRole.h:26`) |
| `RTSNetSmokeSubsystem.cpp` | One include and one call, inside `RTS_WITH_MAP_TESTS`, in a function that only runs with `-NetSmokeHost` / `-NetSmokeClient` |
| `RTSNetSmokeStateProbes.cpp` | Same |
| `compare_net_smoke.py`, `run_net_smoke.ps1` | Tools |

## 8. Checks and what they do not see

**Unit tests** (`RTS.Net.State.`): `UnitId.Wire`, `MoveEntry.Wire` (known bytes from
`move_entry_model.py`, equality with the core's `RoundTripPrediction`, every cut length refused, the first
keyframe read at the batch stamp, a wrong start, a gap of 4.096 s and a time going back not written, the last
second of the stamp range), `MoveSender.BatchFilling` (200 units → 59/59/59/23, 894 and 354 bytes, reason
counters, resend after 0.3 s, acknowledged → silence), `MoveSender.CommitMeansSent`, `MoveSender.Fairness`,
`MoveSender.AckMapping` (incl. 257 batches), `MoveSender.ResendOnTime` (the resend goes out in the first pass
after the wait although the unit was looked at in between; waits 0.25, 0.5, 1, 2, 2 s), `MoveSender.Pause`,
`ClientUnitTable` (never-bound units kept, late bind, 5 s after a lost actor, jump flags, 512 limit),
`HostUnits.MeasuredMotion`, `HostUnits.AttachHold`. Blind: everything with an actor (`FRTSNetHostUnits`,
`FRTSNetClientUnits`, the channel) has no unit test; the reader's "never past the buffer" is only a memory error
under a checker.

**Net smoke** with `run_net_smoke.ps1 -DriveVehicles` (use `-Seconds 90`): the host, 6 s after the client
joined, spawns up to four vehicles of player 1 on lanes under its camera and up to two of player 2 on a lane
180 to 300 m from the joined player's view (only a parked one when that ground has no navigation mesh; on a map
without such ground player 2 gets the last near lane and `state_runtime_vehicles_arrive` fails). Player 1's
orders go through the command router, player 2's through `ICommands::MoveToLocation`. `-DriveAircraft` adds a
Bf 109 that is spawned and not flown; it is off by default because spawning an aircraft outside an airfield was
never tried.

**Attach case** (`RTSNetSmokeAttachCase.cpp`; off with `-NoAttachCase`): one more Luchs of player 1 is parked
half a lane beside the first near lane (lane `carried`, no orders). 8 s after it and the first lane's vehicle
are known to the client, the host switches its physics and collision off and calls
`AttachToActor(carrier, KeepWorldTransform)`; 5 s later `DetachFromActor`, sets it on the ground it is over
(teleport), collision and physics on again. Engine calls only, no game code. Feasibility: a simulating chassis
cannot hang on another actor, so the case has to switch the simulation off itself, as carrying code does.
Unknown until run: whether the game's own tick of a tank minds a chassis that is kinematic for 5 s.

| Check | Passes when | Does not see |
| --- | --- | --- |
| `state_runtime_vehicles_arrive` | Every spawned vehicle is in the client's `TRACK` lines within 5 s, one at least beyond 15,000 cm from the joined view | Vehicles spawned by gameplay; destruction |
| `state_vehicle_position_cm` | p95 ≤ 50 cm and yaw p95 ≤ 5° while the host's vehicle is faster than 50 cm/s, from 5 s after spawn, ≥ 100 samples, ≥ 20 per vehicle on a lane | Standing vehicles; pitch and roll; anything between two 10 Hz samples; packet loss (loopback has none) |
| `state_movement_bytes` | ≤ 150 payload bytes per vehicle second of movement, ≤ 26 bytes per entry, ≤ 4.5 entries per vehicle second of movement, ≥ 10 such seconds. Reports bytes per entry (about 24), entries per moving second (replay 2.3 to 2.6, first run 3.54), entries per batch and the header share separately | The engine's bytes around each RPC; standing vehicles' bytes are in the numerator |
| `state_no_engine_movement` | No client line with movement replication on or a simulating chassis, ≥ 98% drawn from keyframes, no host line with movement replication on; the vehicle of the attach case is left out | Attached vehicles (see the last row) |
| `state_render_delay_ms` | Client local time - host clock start - host time drawn for, per client frame with `TRACK` lines from 2 s after the first, is always within 80 to 200 ms (same PC only: one clock). On the first run's log: 101.0 to 104.2 ms over 863 frames | Frames without `TRACK` lines (10 a second are logged) |
| `state_detach_reaches_client` | From 2 s after the attach the client has the vehicle attached in half or more of its lines and every host line in between has it attached with movement replication on; from 3 s after the detach ≥ 10 client lines, all loose, without movement replication, drawn from keyframes, within 60 cm of the host's vehicle | Which of the two lines freed the copy (the host's 1 s hold or the client's own detach; the client `MOVE` line's `detached` counts the second); attachment through game code (rope sling, towing) |

The 50 cm / 5° bound: the send rule lets the client drift 20 cm / 3° before it corrects; on top come the grid
(1 cm), the clock estimate (a few ms at 6 m/s), the straight line between host track points and the blend into
a correction.

The host's `TRACK` time is the channel's frame time (the time its keyframes carry); the client's is the render
time it evaluated the timelines at; both positions are read at the end of the frame. **The "97 s" of the first
run** (host lines with local time - host start - `t` up to 97 s, mean 2.8 s) was the test, not the clock: 145 of
5,018 host lines, all in the last 3 s after the client had left and the host had destroyed the channel, carried
`t=-1.0`; the other 4,873 were within 1.5 ms. The host line now keeps the clock start it saw and writes this
frame's time on it when there is no channel, with `channel=0`.

## 9. What was run

**Round 1, by the coordinator (Unreal):** compiled after one test fix; 96 of 96 unit tests; net smoke `s4_slice2`
(90 s, `-DriveVehicles`) PASS: 6 of 6 runtime vehicles on the client within 0.8 s at 300 to 400 m; position p50
3.5 / p95 13.0 / max 18.9 cm; yaw p95 1.5°; 100% drawn from keyframes; 2,565 of 2,565 batches acknowledged;
138.8 bytes per second per moving vehicle (2,386 entries, 2,195 batches, 8 resends).

**Round 2 (Python only; nothing compiled):**

- `Tools/Multiplayer/move_entry_model.py`: the known bytes of the entry tests (protocol 2), the 15 / 59 numbers
  and the bytes-per-second figures of section 2.
- `compare_net_smoke.py` on 14 synthetic `results.txt` (scratchpad `slice2b/make_fake_drive.py`): good data →
  six PASS; 80 cm error, movement replication on, 300 B/s, 40 bytes per entry, 6 entries/s, render delay 250 ms
  and 50 ms, client stays attached, client never attached, carried vehicle 300 cm off, no detach line, host not
  on engine movement while attached → the matching check FAIL each; no carried vehicle → "not judged".
- `compare_net_smoke.py` on the first run's real `results.txt`: `state_render_delay_ms` PASS (101.0 to 104.2
  ms); `state_movement_bytes` FAIL as it must for protocol 1 (30.9 bytes per entry against the limit of 26).
- `ast.parse` of the compare script, the PowerShell parser on the runner (0 errors), line endings and BOM of all
  files.

## 10. Open points

- The wire box is the fixed default, not fitted to the map (section 2).
- `FRTSNetHostUnits` reads `GetVelocity()`; whether an aircraft's movement component reports its real velocity
  is unverified (the measured speed stands in when it reports none).
- The turn rate clamp assumes `ATankMaster::GetTurnRate()` is degrees per second (default 30).
- The chassis yaw rate assumes the physics angular velocity about world Z has the sign of the actor's yaw.
- A waiting unit is decided every frame: one `Decide` per unacknowledged unit and frame on the host. Not
  measured.
- The entry rate of the first run (3.54 per moving second against 2.3 to 2.6) is not explained yet; the
  `MOVEWHY` line of the next run says which rule sends them.
- `compare_net_smoke.py` is 753 lines; the drive checks could move to a module of their own.
- `UnitsLeftInLastPass` counts rows, due or not.
- `UnitsLeftInLastPass` counts rows, due or not.

## 11. Review round (after the first run)

| Id | Finding | What changed |
| --- | --- | --- |
| C1 | A detach never reached the client: with the movement replication the host also switched the attachment replication off | Host keeps the engine's movement replication on for 1 s after the detach (`FRTSNetAttachHold`); client detaches its copy itself when the host moves it by keyframes again (section 4) |
| C2 | The registry of a second channel could switch an attached pawn's replication off | `TryRegister` leaves an attached pawn's movement replication alone; the host list compares with the actor's real state |
| C3 | A never-bound unit lost its only keyframe after 5 s; any backward clock jump emptied the timelines | Never-bound units are kept (512, longest waiting out); reset only on a new clock epoch |
| C4 | A lost stop keyframe was resent up to 0.25 s late | A unit that waits for a report is decided in every pass; worst case in section 3 point 7 |
| C5 | Measured velocity divided by a clamped frame time; a short placement became a prediction | `FRTSNetMeasuredMotion` (section 3), unit-tested |
| C8 | Yaw rate measured from yaw differences for every pawn | The chassis angular velocity where the root simulates |
| B | An id could bind any actor; id values 0 and 1 | Bind only to unit pawns; ids up to 1 name no unit on both sides |
| D1 | Overlap evasion ran on the client's puppets | Early return on a connected client (section 5) |
| D2 | Every draw reset the physics state | `ETeleportType::None` except for jumps (section 4) |
| D3 | Aircraft: actor tick off lost the selection decal and the propeller | Actor tick on, channel ticks after the aircraft (section 5) |
| D4 | Pitch and roll | Stay frozen; documented (section 6) |
| G | Bytes | First keyframe time from the batch stamp, 12-bit deltas, protocol 2; reason counters; three-part byte report and tighter limits |
| E1, E2, E4 | Checks | `state_render_delay_ms`; the 97 s explained and the host line fixed; attach case with `state_detach_reaches_client` |
| F | Errors of the first text | Status line (round 1 was compiled and run); the detach text (a detach did not reach the client); line references; the resend rule (doubles, stops at 2 s) and its bound; the aircraft decal; the teleport flag (in the entry, client jumps at the keyframe's time) |
