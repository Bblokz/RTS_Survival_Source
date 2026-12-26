# ADestructableEnvActor, wall holes and breaches, crushables, collapse, wrecks, CoverFinder (multiplayer research)

Status: research notes, 2026-12-15. No code changed. Paths relative to `Source/RTS_Survival/`.
Not checked (Blueprint): collision and nav after death (`BP_OnUnitDies`), wreck and remnant classes.
Overview: `Architecture_HostVsLockstep_Multiplayer.md`.

Rule used below: split every system into (A) the **state change** and (B) the **look**. The look may differ per PC
only if it never feeds back into state.

## 1. Drive-over breakage (the user's "breaking objects when driving over them")
- Props, trees (`AWpoTree`) and walls: physics overlap on the prop mesh (`Environment/DestructableEnvActor/DestructableEnvActor.cpp:68-117`).
- Fence spline pieces: overlap; breaking removes the piece's collision and nav block at once
  (`Splines/DestructibleSpline/DestructibleSplineActor.cpp:541-553,723`).
- Crops: overlap query on a timer; a crushed plant opens a nav cell (`Splines/CrushableCropField/CrushableCropFieldActor.cpp:762,824-857`).
- Wall breaches slow the vehicle and cost wall health (`WallTankBreachComponent.cpp:453,657`). Ordinary props do
  not slow or damage vehicles.

| | |
| --- | --- |
| State (must agree) | Which prop/piece/plant broke and when; its collision and nav change |
| Look (local) | Fall direction, crushed-plant yaw and lift (752-755), impulse, debris, VFX, sound |

**Can look different per PC: yes.** Caveats that need a fix:
- Impulse-mode crushed props keep blocking shots at wherever physics left them unless Blueprint disables it
  (`ImpulseOnCrushed/FImpulseOnCrushed.cpp:54-83`, `FRTS_CollisionSetup.cpp:677-685`).
- Vertical-collapse props keep collision while tipping in a random direction (`FRTS_VerticalCollapse.cpp:135-150,235`).
Fix for both: drop weapon/query collision at the moment of the crush event.

## 2. Walls (the user's "procedural wall shaders")
- State: health per actor (`DestructableEnvActor.cpp:400-417`) and per fence piece.
- Look: holes go to custom primitive data slots 8-34 (`WallHoleDamageComponent.cpp:898-909`) or a CPU texture
  (`WallHoleField.cpp:564-605`). Hole **shape** is seeded from its position (237, 276). Collision is never cut
  ("collision has no holes", 1172-1186): shots do not pass through shell holes.
- Hole position comes from the impact point (`DestructableEnvActor.cpp:350-389`).
- Tank breaches are real gameplay: weapon-block boxes change (`WallTankBreachComponent.cpp:880-990`) and nav gaps
  open (1612-1662). Rubble is unseeded but has no collision.
- Gates: open/closed toggles collision and nav (`WallGate/WallGate.cpp:516-524,569-578`).

| | |
| --- | --- |
| State (must agree) | Wall health, breach intervals, gate state |
| Look (local) | Hole mask, hole shapes, chunk mask, debris |

**Can stay local: yes, with one feedback to cut.** Breach damage is the change in total removed area, and that area
includes shell holes (`WallHoleDamageComponent.cpp:1356-1359`, `WallTankBreachComponent.cpp:713`); whole-wall
collapse also reads a face share that counts holes (584-586). Under the host model this is fine: the host's holes
decide, and clients draw holes from the host's impact points (same position, same seeded shape). Under lockstep it
would be a desync source.

## 3. Collapse and buildings
- Geometry-collection chunks are physics-only and do not block queries (`Collapse/FRTS_Collapse/FRTS_Collapse.cpp:29-32`).
- Debris never changes the navmesh (`DynamicModifiersOnly`); only nav modifier components do.
- Remnants and wrecks appear after async loads and timers (91, 225, 351-397).
- **Apartment collapse feeds back:** pieces block projectiles and visibility
  (`ApartmentDestruction/ApartmentDestructibleActor.cpp:116-127`); `CheckStructure` reads Chaos piece transforms to
  mark slots broken (862-876), which withdraws cover sockets (600-616); `TryFindHitPiece` traces moving pieces (737, 883).

State: death, slot-broken flags, remnant spawn. Look: chunks. Host model: host decides slot state and sends it;
client chunks will not match the host's exactly, so a shot may visually stop on "nothing" now and then.

## 4. Landscape deform, craters, tracks
Deform fills a Niagara array (`LandscapeDeformSystem/.../LandscapedeformManager.cpp:79-82`); craters are decals
(`Environment/ImpactDecals/LandscapeImpactDecalSubsystem.cpp:260,601-612`). Nothing edits height at runtime.
**Purely cosmetic.** Exception: Frozen Lake ice sinks vehicles and adds a Null nav box
(`Environment/FrozenLake/FrozenLakeIceSubsystem.cpp:427-458`): state.

## 5. Cover finder
- Scans all queryable bodies: PhysicsBody, Destructible, Vehicle, units (`Navigation/CoverFinder/CoverFinderWorldSubsystem.cpp:294-302`);
  only landscape and infantry are filtered (3470-3478).
- An actor with the tag `NoCover` (`RTSCoverFinderConstants::NoCoverActorTag`) never gives cover; the Purple Death blooms of Warsaw use it.
- A worker thread delivers results when ready (3691-3700); the game-thread part has a wall-clock budget (3810-3811);
  rescans every 5 s.
- No direct damage or accuracy modifier found; cover decides where soldiers stand and whether their fire is blocked
  (`SquadUnit.cpp:2287-2290`, `SquadUnitSuppression.cpp:39`).
- **Feedback:** physics debris with query collision creates cover points (aircraft wreck pieces
  `AircraftWreckActor.cpp:469-470`, wreck burst pieces `WreckDebrisBurstComponent.cpp:139`, flying turret parts).

Host model: cover runs on the host only; clients need none. Lockstep: needs a synchronous, tick-driven scan.

## 6. Wrecks, turret toss, ragdolls
- Ragdolls and baked corpses have no query collision (`Config/DefaultEngine.ini:295`, `RTSCorpseSubsystem.cpp:450`): cosmetic.
- Tossed turret and wheels fly by physics with unseeded launch values and then **get their wreck collision back
  wherever they landed** (`WreckTurretToss/WreckTurretTossComponent.cpp:153-171`, `WreckPartFlightComponent.cpp:213-218`).
  Host model: send the settle transform once, or the client's turret lies somewhere else than the thing blocking shots.
- Crew escape reads hatch sockets on wreck parts (`VehicleCrewEscapeSubsystem.cpp:278-298`): unverified whether a
  tossed part can move a hatch.

## 7. Capture, pickups, scavenging, supply, resources
Capture timer (`CaptureActor.cpp:156`), pickups on overlap and hardcoded to player 1 (`ResourcePickup.cpp:100`),
scavenge rewards unseeded (`ScavengableObject.cpp:502,505`), supply capture by overlap (`SupplyPoint.cpp:335`),
Radixite growth spawns nodes at random places (`RadixiteGrowthComponent.cpp:276,466,1387`), killable wanderer
animals (`Wanderer.cpp:157-249`). All state. Resource depletion visuals are seeded from actor location and have no
collision (`ResourceDepletionComponent.cpp:123,350`): derived locally.

## 8. Randomness
About 170 unseeded lines in ~30 files; about 80% cosmetic, about 25 lines change state (listed above).
`Procedural/` uses seeded `FRandomStream` (via `URTSRuntimeSeedManager`), with an unseeded fallback in
`RTSActorProxy.cpp:154,176`. Procedural map content must be generated from a seed the host sends, or it must be
replicated.

## Summary table

| System | State (host decides, all agree) | May differ per PC |
| --- | --- | --- |
| Crushed props, trees, fences, crops | Broke + when, collision/nav off | Fall, debris, sound |
| Wall shell holes | Impact point (sent) | Shader mask details |
| Wall breach, gates | Breach intervals, gate open | Rubble |
| Apartment / collapse | Slot broken, remnant | Chunk motion |
| Craters, tracks, deform | none (except Frozen Lake ice) | Everything |
| Wrecks | Wreck position, settle transform of tossed parts | Flight, burn, smoke |
| Ragdolls, corpses | none | Everything |
| Cover | Host only | not needed on clients |

## Open questions
1. Blueprint-side collision after death and after crush (two caveats in section 1).
2. Stable ids for instanced props (`InstancedDestrucablesEnvActor`): instance index should do; removal order must
   not renumber. Not checked.
