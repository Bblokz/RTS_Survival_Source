# Live tracks: sprung wheels and real links on every tracked vehicle

Since 2026-12-27 all tracked vehicles use this, half-tracks and tracked trucks included: 25 kinds of running gear, 28 chassis
meshes. The setup lives in the chassis mesh (`TrackRunningGearData`, asset user data), so a vehicle gets it from its mesh and its
Blueprint needs nothing: `UTrackRunningGearData::SetupVehicle` adds the suspension and the anim class when the vehicle appears.
How to convert another chassis, and what the tools do: `../TrackFleet/CONVERSION_GUIDE.md`.

- The old anim Blueprints are still named in the vehicle Blueprints but no longer run, except `AnimBp_T26`: it turns the
  turret, which is part of that chassis mesh. It is a child of `TrackLinkAnimInstance` now; wheels and links are laid over its pose.
- Parts of a vehicle that are attached to the chassis with full physics collision (fuel barrels of the IS-3 Flame) are set to
  query only, or they push the hull off its springs.
- Root bones with a scale (Sdkfz 7) are allowed.
- `Ger_Vehicle_TigerH1_LiveTracks`, the first experiment, uses the mesh of the regular Tiger H1 now and is the same tank.
- Not on landscape (bridges, decks): the wheels start to look for solid ground when the springs carry too little for a moment.
  Test: `-RGMode=course -RGDeck`. Trucks that deploy and pack up: `-RGMode=course -RGDeploy`.
  Add `-RGFolds` to follow the wheels while a truck folds up; that one needs a renderer. One vehicle driven onto another:
  `-RGStack`, and laid on its side first: `-RGTip`.

The tables below are from the experiment: "regular" is the Tiger H1 with the old tracks.

## What is different
| | Regular Tiger H1 | Live tracks |
|---|---|---|
| Hull support | spheres of the physics asset slide over the ground | 20 sprung wheels (10 rays per side), hull held by springs; the spheres only stop collisions and hard hits |
| Track | one belt with a panning texture | 96 links per side with a bone each, laid around the wheels where they are now |
| Wheels | turn only | turn, and go up and down with the ground |
| Steering, path following, avoidance | `UTrackPhysicsMovement` | the same component; it pushes at the track height and takes the ground slope from the springs |

## Code (`Units/Tanks/TrackedTank/RunningGear`)
- `TrackSuspensionSolver`: springs, load per wheel, ground plane, and the ground memory. No engine objects; unit tested.
- `TrackSuspensionComponent`: rays and forces on the physics thread. Add it to a tracked tank to switch the setup on.
- `TrackSuspensionSubsystem`: solves all vehicles in one parallel batch per physics step.
- `TrackLinkPath`: the loop around the wheels and the place of every link. Unit tested.
- `TrackLinkAnimInstance`: poses wheels and links without an anim graph.
- Hooks in `TrackPhysicsMovement`, `TrackedAnimationInstance`, `TrackedTankMaster` and `TrackPathFollowingComponent`: only do
  something with a suspension. `VehicleAvoidanceScenario` has the extra switch `-VehicleAvoidanceGoalsOnGround`.
- `UTrackPathFollowingComponent::SetMeasuresAlongGround`: angle and distance along the vehicle's own ground plane instead of in
  3D, and corners that float over a dip count as reached. Only the suspension component switches it on.

A leading wheel looks the ground up every 25 cm (or each second); the wheels behind it use the same spots.

### No second pose after the physics (`RTS.LiveTracks.PoseSavings`, 1 = default, 0 = off)
The engine works all bones of a simulated mesh out again after the physics step to put the hull in the pose. It holds the lock of
the physics scene meanwhile, so the game thread waits when it moves vehicles, and it sends the bones to the renderer for
tanks out of view too. The mesh already follows its only body, so nothing changes by it. `UpdatePhysicsBlending` sets the
physics blend weight to 0 while the hull is awake; the engine's own sync still moves the mesh.

Tried and dropped: looking the ground up on one thread (did not shorten the waits, cost the physics step 6 ms), and moving links
less often on tanks under 9 % of the screen height (the player's furthest zoom, 52 m, hardly ever shows a tank that small).

### Guest of a networked game
The host sends where a tracked vehicle is and its heading, not its lean, and a guest's hull is not simulated, so the springs do
nothing there. On a guest `UTrackSuspensionSubsystem::UpdateVehiclesPlacedByHost` looks up the ground under the wheels itself (game
thread, after the net code drew the hulls) and leans the hull with it; `DrawUnit` keeps the pitch and roll it finds. Nothing
extra is sent, `Game/Net` is unchanged, and the host and single player do not run it. Only vehicles with live tracks lean.

Host and guest on one PC, 6 tanks over the hills (`net_test.sh`), 2026-12-27:
| While driving | Guest before | Guest now | Host |
|---|---|---|---|
| Track to ground, average / 95 % under | 13.2 / 29.4 cm | 0.5 / 2.7 cm | 0.4 / 2.0 cm |
| Pitch / roll against the host at the same place, average | 3.5 / 4.2 deg | 0.4 / 0.3 deg | - |

Cost on the guest: 0.012 ms per frame for 9 tanks. Not tested: many tanks, a bad connection, carried or destroyed tanks on a guest.
A tank that was dropped in and never drove stands up to 10 cm low on the guest, tracks on the ground: the net code does not resend
a standing vehicle that is less than 40 cm off (`StandingPositionToleranceCm`, all vehicles).

## Tools (`Source/Tools/RunningGear`)
`make_tiger_meshes.py`, `make_tiger_blueprint.py` (assets), `make_test_ground.py`, `make_test_map.py` (UT_RunningGear),
`run_game.sh` (one test run), `evasion.sh`, `perf_512.sh`, `perf_savings.sh` (regular / savings off / savings on), `summarize_*.py` (tables), `PASS_LIMITS.md` (set before testing).
UT_RunningGear is ignored by git (`Maps/UnitTests/.gitignore`): it exists on this PC only; the two map scripts make it again.
The assets are made by headless Python runs (`run_py.sh`); run everything through `ParisMap/run_locked.py`.

## Results, 2026-12-27
Development editor build with `-game`, 1920x1080 offscreen, fixed 30 steps per second, i9-13900K + RTX 4070, UT_RunningGear.
Logs: `Saved/RunningGear/logs`. Limits: `PASS_LIMITS.md`.

### Speed of the final version (512 tanks, one kind per game, average frame time of rounds 1 / 2 / 3)
| View | Regular | Live tracks, second pose on | Live tracks, final | Final vs regular |
|---|---|---|---|---|
| Overview, all in view | 73.45 / 73.29 / 73.42 = 73.4 ms | 77.65 / 76.24 / 77.72 = 77.2 ms | 68.19 / 67.54 / 68.26 = 68.0 ms | -5.4 ms (-7 %) |
| Battle camera, ~25 in view | 61.13 / 61.53 / 61.70 = 61.5 ms | 63.38 / 62.29 / 63.20 = 63.0 ms | 51.68 / 51.00 / 51.83 = 51.5 ms | -10.0 ms (-16 %) |

95 % of the frames are under 79.2 / 83.5 / 75.2 ms (overview) and 66.2 / 68.0 / 57.0 ms (battle). Round 1 was repeated: another program
used 90 % of the processor in the first try. The PC was about 12 % slower than in the first measurement below, also in code nobody
changed; the cause is unknown. Compare only within one table. The regular Tiger still does the second pose, which is why it is
now the slower one. Hulls, bodies and overlaps are updated as often as before; only the repeated work is gone.
Driving and evasion were repeated on the final version and meet all limits (720 / 720 finished, 0 overlaps, none gave up). Pictures close
up and in the battle view show no difference.

### Speed of the first version, without savings
Average frame time of rounds 1 / 2 / 3:
| View | Regular | Live tracks | Difference |
|---|---|---|---|
| Overview, all in view | 65.26 / 65.75 / 65.14 ms | 68.74 / 67.94 / 69.01 ms | +3.2 ms (+4.9 %) |
| Battle camera, ~25 in view | 54.59 / 54.59 / 53.54 ms | 56.54 / 55.01 / 55.87 ms | +1.6 ms (+2.9 %) |

95 % of the frames are under 71.2 vs 74.3 ms (overview) and 59.4 vs 60.7 ms (battle). The game thread sets the frame time
in both; the graphics card takes 18.1 vs 19.0 ms in the overview. The work was close but not equal: on average 464 vs 489
tanks were moving (overview) and 449 vs 467 (battle), 509 vs 507 in view, so the difference is rather a bit too high than too low.

All limits are met. Path following (16 lanes, 300 m out and back), regular vs live tracks: 32/32 arrivals for both; arrival
61.5 vs 59.5 s out, 66.4 vs 63.8 s back; mean distance from the path 26 vs 19 cm out, 303 vs 250 cm back (the turn at the
start counts); distance from the goal 84 vs 104 cm out, 108 vs 100 cm back; vertical jolts 26-30 % lower.

Evasion (12 tanks, 6 places, 5 phases), regular vs live tracks:
| Goals | Finished | Overlaps | Gave up (4 slot phases) | Total time | On their place (4 phases) |
|---|---|---|---|---|---|
| height of the clicked spot | 360 / 360 | 0 / 0 | 1 / 0 | 1376 / 975 s | 285 / 284 of 288 |
| on the ground (`-VehicleAvoidanceGoalsOnGround`) | 359 / 360 | 0 / 0 | 1 / 0 | 1413 / 965 s | 284 / 286 of 288 |

Single runs vary a lot (one regular phase ran into the 150 s limit), so read the times as "not slower".

An earlier version missed two limits: it stopped 149 cm from its goal, and three tanks gave up near goals off the ground. Its
height slack also counted at the goal, and it measured in 3D. `SetMeasuresAlongGround` replaced that slack. A second fault
showed then: parked tanks were pushed 4-7 m off their place, because a shoved tank did not count as parked and lost its grip.

## Faults found on the way
- The sphere edit in Python did not reach the physics asset (struct lists are copies). The hull rested on the old spheres; all
  numbers from before that fix are void. `springs_carry` in the course log now shows the springs hold 98 % of the weight.
- Path points float over dips. The engine counts one as reached only up to ~5 cm above the vehicle; the live-track Tiger stands
  lower and pivots exactly on the spot, so it circled under such points and gave up. It now takes a corner up to 100 cm off
  its height (`M_PathPointHeightTolerance`), on its own vehicle only. Other vehicles still have the engine's few cm.
- The live-track Tiger stands 5 cm lower: the underside of its tracks is modelled 5.5 cm above the origin, so they now touch
  the ground.
- **Open, all tracked vehicles (single player and co-op host):** a formation gives every place the height of the clicked spot
  (`UFormationController`), `FRTSPlayerCommandRouter` passes it on, and the move request does not put it on the ground
  (`ConfigureMoveRequestForPartialPathFinding`). Orders of a co-op guest are put on the ground (`RTSOrderFormation.cpp`). On a
  hill a goal can hang metres off the ground; the steering angle is measured in 3D, so the tank turns on the spot for up to
  16 s and gives up near the goal. Seen in the evasion test, read in the code for player orders. The live-track Tiger no
  longer does this (`SetMeasuresAlongGround`); all other tracked vehicles still do.
- One game crashed while the tanks were spawned (09:19, savings off): `FNDIArrayProxyImpl<FVector3f>::ProvidePerInstanceDataForRenderThread`
  on a Niagara worker. The running gear writes no effect data. Seen once in all runs; cause not found.
- Another Unreal process on the PC doubles the slowest frames (p95) of either Tiger: measure on a quiet machine.
- `Source/Tools/Multiplayer/run_net_smoke.ps1` joins with the fixed protocol number 20 while the game is at 31, so its guest is refused
  (`NetworkFailure: Protocol`). `net_test.sh` reads the number from the source instead; the shared script is unchanged.

### After the conversion (2026-12-27, evening)
512 regular Tigers, average of two rounds one after the other: overview 77.8 / 69.0 ms, battle 55.9 / 54.1 ms (old tracks, measured earlier that
day: 73.4 / 61.5). Round 1 was disturbed (95 % under 129 ms instead of 81); its middle frame, 68.5 ms, is like that of round 2, 67.9. The
experimental Tiger Blueprint stays about 4 ms faster in the overview although it has the same mesh; why is not known.
512 mixed German vehicles of the 24 test classes, middle frame, with the stat dump running: 95 / 65 ms. There is no such number for the old tracks. Beside the Tiger most of the
difference is the ticks of the vehicles before physics (+14 ms); the pose after physics is +5 ms and the springs of all 512 take 1 ms.
