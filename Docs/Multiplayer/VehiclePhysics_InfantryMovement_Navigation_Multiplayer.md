# UTrackPhysicsMovement, ASquadUnit movement, UAircraftMovement, navigation (multiplayer research)

Status: research notes, 2026-12-15. No code changed. Paths relative to `Source/RTS_Survival/`.
Blueprint defaults (RVO, CharacterMovement settings, collision profiles) were not checked.
Overview: `Architecture_HostVsLockstep_Multiplayer.md`.

## What each system does today

### Tracked and wheeled vehicles: Chaos rigid bodies driven by forces
- `UTrackPhysicsMovement` is a `UAsyncTickActorComponent` (`Units/Tanks/TrackedTank/TrackPhysicsMovementComp/TrackPhysicsMovement.h:121`).
  `AsyncTick` (`.cpp:113`) runs on the physics thread. Hull position is the Chaos solver's output.
- Live drive calls: `ATP_AddForce` (511), `ATP_SetAngularVelocityInDegrees` (543, 551), `ATP_AddTorque` (573).
- Physics steps at a fixed 100 Hz (`Config/DefaultEngine.ini:524-525`); the game frame rate is variable.
- Throttle and steering come from the game-thread path follower through atomics (185-188), so the physics step that
  picks up an input depends on frame timing.
- Ground traces run from the physics thread (316-392).
- `ANomadicVehicle` derives from `ATrackedTankMaster`: same physics.
- Unstuck teleport: `TrackPathFollowingComponent.cpp:2295`.

### Infantry
- `ASquadUnit` is an `ACharacter` with the stock CharacterMovementComponent; each soldier also has its own
  `AAISquadUnit` controller (two actors per soldier).
- Cover-approach montages move the capsule by root motion (`SquadUnit.cpp:991,1106`).
- Team weapons move kinematically with variable DeltaTime (`TeamWeaponMover.cpp:224,403`).

### Aircraft
- `UAircraftMovement : UFloatingPawnMovement`, kinematic, sub-stepped per variable frame (`AircraftMovement.cpp:157-166`).

### Navigation
- Path queries are synchronous and node-limited (`FRTSNavigationHelpers.cpp:88`, `SquadController.cpp:2051`,
  `AITankMaster.cpp:191,787`).
- Navmesh: `RuntimeGeneration=DynamicModifiersOnly` (ini:241). Idle tanks toggle a Null nav area
  (`TrackedTankMaster.cpp:287,551,571,600`), deployed trucks add footprints (`NomadicVehicleNavFootprint.cpp:153`).
  Tiles rebuild on worker threads; repaths fire on 0.6 s / 2 s timers (`RTSVehicleNavFootprintSubsystem.cpp:15-41`).

### Local-viewer inputs into movement (the dangerous part)
- `URTSOptimizer` reads the local camera (`RTSOptimizer.cpp:352-388`) and, out of view, slows: CharacterMovement tick
  to 0.2 / 0.5 s (`RTSSquadUnitOptimizer.cpp:33-63`), tank actor tick to 0.5 s, turret tick to 0.2 / 0.5 s
  (`RTSTankOptimizer.cpp:39-91`), and disables skeletal mesh ticks (253-254).
- A soldier whose mesh was not rendered recently is **teleported onto its planned spot** (`SquadUnit.cpp` ~1559,
  `PlaceUnseenUnitOnPlannedPosition`). Cover-approach root motion only runs if rendered (1048).

### Randomness that changes movement outcomes (all unseeded)
Formation offsets (`SquadController.cpp:4170-4171`, 2085), team-weapon positions (`TeamWeaponController.cpp:2495,3582`),
crush dodge rolls (`RTSVehicleCrushSubsystem.cpp:254-258`), cover timing (`SquadUnit.cpp:832,947-951`), aircraft dive
side (`FAircraftPath.cpp:828-829`), crew-escape survivor count (`VehicleCrewEscapeSubsystem.cpp:471-523`), module
fire and cook-off (`TankMasterModules.cpp:185,221`).

### Physics events that write gameplay state
- Crushing infantry: footprint test on a timer, kills via `UnitDies` (`RTSVehicleCrushSubsystem.cpp:53-137`).
- Breaking fences and walls: hull overlap (`DestructableEnvActor.cpp:108-125`, `WallTankBreachComponent.cpp:208`).
- Hull-vs-hull blocking: Chaos contact; overlap evasion issues move orders (`RTSOverlapEvasionComponent.cpp:50,578`).
- Death blast: damages soldiers, knocks vehicles back (`VehicleDeathBlast.cpp:154`).

## Three-bucket verdict

| Bucket | Contents |
| --- | --- |
| Must agree | Hull, soldier, aircraft and team-weapon transforms and velocities; path results; crush kills; breach and fence events; death blast; crew survivors; formation slots |
| Derived locally | Soldier positions inside a squad (if squads are replicated instead of soldiers); wheel/track/suspension pose from hull velocity; turret pitch pose |
| Purely cosmetic | Track and chassis animation, dust, ragdoll throws (`RTSRagdollSubsystem.cpp:195-205`), wreck/turret/wheel toss flight, sounds |

## Under lockstep
Close to a rewrite: kinematic fixed-step vehicle and infantry movement, synchronous navmesh changes, all rolls on a
seeded stream, no camera or render inputs, no physics-thread input races.

## Under host-authoritative
- Host keeps everything as it is. Clients do not simulate movement; they interpolate.
- Suggested state per update: vehicle ~20-28 bytes (position, yaw, optional pitch/roll, planar velocity, yaw rate,
  turret yaw); soldier ~10-14 bytes (position, yaw, movement state); aircraft position + full rotation + velocity.
- Navmesh exists on the host only. Clients need none (the spike showed client-side copies of map units erroring
  on every nav call; those copies must not run AI on clients).
- The optimizer on the **host** must not use only the host's camera for gameplay ticks: either consider every
  player's view or stop throttling gameplay. On clients it can stay, cosmetic only.
- The unseen-unit teleport on the host must go or become view-independent; otherwise a client watches soldiers snap
  because the host was not looking.
- Spike measurement (2026-11-25, one Pz IV H, loopback, headless): client view 16-17 cm behind while driving,
  5 cm and 0.4 degrees at rest. Default replicated yaw is quantised to 1.4 degree steps. (From session notes; the
  `Saved/NetSpike` logs no longer exist.)

## Open questions
1. Replicate each soldier, or squads with locally walked soldiers? Decides bandwidth (see overview section 4).
2. Do clients keep Chaos bodies on vehicles (for local debris/contacts) or switch them kinematic? Unverified.
3. Wreck blocking and nav after death are set in Blueprint; not checked.
