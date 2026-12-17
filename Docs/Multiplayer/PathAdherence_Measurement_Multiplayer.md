# Path adherence measurement: URTSPathAdherenceSubsystem, run_path_adherence.ps1 (D9, path plus progress)

Status: first version compiled and run twice on 2026-12-17 (`pa_drive`, `pa_marder`). The corrections to the
lateral distance, the trace, the solo run and the motion CSV described here are **written but not compiled or run
yet**. Host only, single player, no networking.
Design it serves: `HostModel_Design_Multiplayer.md` section 5.2 (decision D9). Paths relative to
`Source/RTS_Survival/` unless they start with `Engine/` or `Tools/`.

Question it answers: if the host sent a ground unit's path once and then only small "at time T you are D along
the path at speed V" updates, how often would it have to send, and how much of the time is the unit not on its path
at all (those stretches fall back to keyframes, section 5.1)?

## 1. How ground units move and where their paths live

Every ground unit that follows a route does it through a stock `UPathFollowingComponent` (or a subclass) on its AI
controller. The path and the segment the unit is on are public engine accessors
(`Engine/Source/Runtime/AIModule/Classes/Navigation/PathFollowingComponent.h`):

| What | Accessor | Line |
| --- | --- | --- |
| Path (shared pointer, null when idle) | `GetPath()` | 364 |
| Points of the path | `FNavigationPath::GetPathPoints()` (`NavigationSystem/Public/NavigationData.h`) | 302 |
| Index of the point the current segment starts at | `GetCurrentPathIndex()` | 349 |
| Index of the point the unit drives to | `GetNextPathIndex()` | 350 |
| The target point itself | `GetCurrentTargetLocation()` | 352 |
| Idle / Waiting / Paused / Moving | `GetStatus()` | 340 |
| Id of the move request the path belongs to | `GetCurrentRequestId()` | 348 |
| Cut short at the goal (unreachable) | `FNavigationPath::IsPartial()` | NavigationData.h 113 |

The component is reached with `Cast<AAIController>(Pawn->GetController())->GetPathFollowingComponent()`
(`AIController.h:448`).

### Tracked vehicles, wheeled vehicles, base trucks, harvesters
- All are `ATrackedTankMaster` (`Units/Tanks/TrackedTank/TrackedTankMaster.h:58`); `ANomadicVehicle` derives from it
  (`Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h:102`); a harvester is a tank with a `UHarvester` component.
  Wheeled and tracked differ only in the animation instance (`UWheeledAnimationInstance`) and tuning.
- Controller: `AAITrackTank : AAITankMaster : AVehicleAIController : AAIController`
  (`Units/Tanks/TrackedTank/AI/AITrackTank.h:13`, `Units/Tanks/AITankMaster.h:62`); `AAINomadicVehicle : AAITrackTank`
  (`Units/Tanks/WheeledTank/BaseTruck/AINomadicVehicle.h:13`). `ATankMaster::GetAIController()` (`TankMaster.h:501`).
- Path follower: `UTrackPathFollowingComponent : UVehiclePathFollowingComponent : UPathFollowingComponent`
  (`Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h:144`), set as the controller's
  path following component in `AITrackTank.cpp:11-13`.
- Extra public state on it: `GetCurrentDrivingDestination()` (.h:208, differs from the path point while avoiding),
  `GetIsFollowingPath()` (213), `GetIsStuck()` (221), `GetUnstuckDestination()` (223), `IsReversing()` (271,
  non-const), `GetVehicleAvoidanceState()` (225). Turn rate: `ATankMaster::GetTurnRate()` (`TankMaster.h:509`).
- Driving: `FollowPathSegment` (.cpp:1621) calls `UpdateDriving` (1230), which sets throttle and steering (PID) for
  the physics thread; reversing is decided there (1314, `ShouldTrackVehicleReverse` 2512). `SetMoveSegment` (1814)
  and `DetermineStartingPathPoint` (1763) pick the segment; a new path can start at a later point than 0.
- Leaves the path on purpose: stuck handling drives to `UnStuckDestination` or teleports
  (`TeleportOrCalculateUnstuckDestination`, .cpp:2283, `SetActorLocation` 2297); overlap and vehicle avoidance steer
  off the segment (`TrackPathFollowingAvoidance.cpp`); reverse dead zone; pushing by other hulls (Chaos contacts).
- When the path is replaced:
  - every move order: `AAITankMaster::MoveToLocationWithGoalAcceptance` (`AITankMaster.cpp:56`) ->
    `TryMoveToLocationWithOffNavRecovery` (589) -> `MoveTo`; a new move request id.
  - avoidance re-paths the same move: `RepathAfterNavigationChange` / `RepathAroundParkedVehicles`
    (`TrackPathFollowingAvoidance.cpp:813-840`) -> `AAITankMaster::TryRepathActiveMovementRequest`
    (`AITankMaster.cpp:171`), which issues the move again (new request id, new path object).
  - the navigation system re-plans an invalidated path **inside the same `FNavigationPath` object** (same pointer,
    same request id, new points); nav footprints of parked vehicles trigger this on 0.6 s / 2 s timers
    (`Navigation/VehicleNavFootprint/RTSVehicleNavFootprintSubsystem.cpp:15-41`).
  - staged paths: a search cut short at its node budget is continued in up to 6 stages and the stages are appended
    to the same path (`Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h:34,46`, `.cpp:30`), from
    `AVehicleAIController::FindPathForMoveRequest` (`Units/Tanks/VehicleAI/VehicleAIController.cpp:17-24`) and again
    after every re-plan. The path a follower holds is already the complete one.
  - partial paths are allowed (`ConfigureMoveRequestForPartialPathFinding`, FRTSNavigationHelpers.h:23).

#### What a vehicle steers at (read from the code, lines of `TrackPathFollowingComponent.cpp` unless said)
A vehicle does **not** keep to the line between two path points. It steers at a **point**:
- `FollowPathSegment` (1621) takes `GetCurrentTargetLocation()` (1634), the engine's `CurrentDestination`: the path
  point with index `GetNextPathIndex()`, the end of the segment `GetCurrentPathIndex()` starts. No look-ahead point,
  no formation offset, and nothing pulls the hull back onto the line it left. It hands that point to `UpdateDriving`
  (1690), or `UnStuckDestination` while stuck (1645-1647).
- `UpdateDriving` (1230) steers by the angle between the hull and `AvoidanceOutput.SteeringDestination` (1264-1266).
  Without neighbours that is the path point (`TrackPathFollowingAvoidance.cpp:1162`); with neighbours it is a point at
  the same distance in a direction pushed sideways (`BuildVehicleAvoidanceOutput`, Avoidance 1308-1314). The path is
  not replaced for this. `GetCurrentDrivingDestination()` (.h:208) returns the path point (or unstuck point) handed
  in, not the pushed one, and keeps its last value after the move ended.
- So the true current segment is `GetCurrentPathIndex()` to `GetNextPathIndex()`; the measurement used the right
  accessor. What the unit drives is the straight line from **wherever it is** to the point `GetNextPathIndex()`.
- The next point becomes the target in `UpdatePathSegment` (engine, then 1695) when `HasReachedCurrentTarget` (1783)
  says so: within the point acceptance radius (`VehiclePathPointAcceptanceRadius`, set per Blueprint; the comment at
  1785 names 400 cm) and, beyond 150 cm from the corner, only when the line to the point after it is free on the
  navmesh. The vehicle then steers at the following point from where it is: **corners are cut by design**.
- `SetMoveSegment` (1814) writes the segment's end point back into the path (1849-1856) after
  `AVehicleAIController::OnNewPathSegment`, a BlueprintNativeEvent whose C++ body returns the point unchanged
  (`VehicleAIController.cpp:28`). A Blueprint override could move path points; not checkable from the code.
- It leaves the polyline on purpose:
  - **turn at the start of a leg.** Steering is at its limit above `MaxAngleDontSlow` (1349) while the throttle
    still drives at a reduced corner speed (`TrackGetSlowdownSpeed` 2397-2404): the hull drives an arc. It turns on
    the spot only in the dead zone (target nearer than `DeadZoneDistance` and further off than `DeadZoneAngle`,
    `UpdateDeadzoneHysteresis` 1530, throttle 0 at 1385). After the arc it heads straight for the point from where
    the arc ended: it never returns to the line it started on.
  - **reversing** (`ShouldTrackVehicleReverse` 2512): asked for (`bWantsReverse`), or the target is more than 140
    degrees off (`ShouldReverseAngle`) and nearer than 1000 cm (`ReverseMaxDistance`); never on the first segment
    when the target is 2000 cm or more away (`FaceFirstPointIfEndDistanceGreaterThan`, 2519-2523). Before an
    asked-for reverse the hull turns its rear to the target on the spot (1271-1296). Asked for by a reverse move
    order (`TrackedTankMaster.cpp:974`) and by a harvester backing into its unload bay
    (`UHarvester::SetForceReverse`, `Resources/Harvester/Harvester.cpp:3322-3335`, which also sets the pivot-first
    flag); the bay approach itself was not read further.
  - **stuck**: drives to `UnStuckDestination` (1647) or teleports (`TeleportOrCalculateUnstuckDestination` 2283).
  - **vehicle avoidance**: sideways push (above), back-off (`UpdateBackOff`, Avoidance 1057-1092: reverse with
    steering for a set time), flocking (`TryStartFlocking`, Avoidance 720), waiting behind a blocker; overlap
    steering (`CalculateOverlapAdjustment` 1053, blended in at 1402-1420).
  - **arrival**: the move ends inside the goal acceptance radius (`UpdatePathSegment` 1736), or early when vehicles
    hold the goal (`bShouldSettleNearGoal` 1734). `OnPathFinished` (1899) calls the engine's, whose `Reset()` drops
    the path and sets the status to Idle (engine `PathFollowingComponent.cpp:608, 786, 800`): the roll-out after
    arrival and any turn to the ordered end rotation happen **without a path**.
- Status (engine): `Waiting` = a request without a path yet (no path object); `Paused` = `PauseMove` was called, the
  path object is kept but the follower does not steer; `Moving` = following. Nothing in `Units/`, `Utils/` or
  `Player/` calls `PauseMove`.

### Infantry
- `ASquadUnit` is an `ACharacter` with its own `AAISquadUnit : AAIController`
  (`Units/Squads/SquadUnit/AISquadUnit/AISquadUnit.h:12`) and the stock path following component; staged search in
  `AISquadUnit.cpp:21-30`.
- A squad move (`ASquadController::GeneralMoveToForAbility`, `Units/SquadController.cpp:2164`) has two forms:
  - **squad path with offsets:** `GenerateBaseSquadPath` (1952) finds one path; `GeneratePaths_Assign` (2067) gives
    the first soldier that path unchanged and every other soldier a **copy with each point moved** by its formation
    offset times a random 0.8-1.2 and re-projected onto the navmesh. `ASquadUnit::ExecuteMoveAlongPath`
    (`SquadUnit.cpp:3423`) hands the copy to `RequestMove`. The squad's own path is **not kept**
    (`M_SquadUnitPaths.Empty()`, 2213).
  - **planned move** (formation preview, `Player/SquadMovePreview/SquadMovePlanner.*`): every soldier gets its own
    destination and finds its own path (`ASquadController::ExecutePlannedMove` 2139, `ASquadUnit::ExecutePlannedMove`
    `SquadUnit.cpp:1611`).
- Other soldier moves with their own path search: `MoveToAndBindOnCompleted` (`SquadUnit.cpp:3480`), cover moves
  (914), evasion (2850). Cover-approach montages move the capsule by root motion without a path.
- `ASquadUnit::M_CurrentPath` (`SquadUnit.h:1085`) is private and not a UPROPERTY; the measurement does not need it,
  the controller's path follower holds the same path.
- Squad centre: no stored path and no stored centre. `ASquadController::GetSquadLocation()` (`SquadController.cpp:1028`)
  averages the soldiers but calls `EnsureSquadUnitsValid()` first; the controller actor itself is only moved to the
  average now and then (`UpdateControllerPositionToAverage`, 4256). `M_TSquadUnits` (`SquadController.h:971`) is a
  private UPROPERTY.
- A soldier that nobody sees can be **teleported** onto its planned spot (`PlaceUnseenUnitOnPlannedPosition`,
  `SquadUnit.cpp:1531`).

### Team weapons
- Gun: `ATeamWeapon` with `UTeamWeaponMover : UPathFollowingComponent` (`Units/TeamWeapons/TeamWeaponMover.h:36`).
- Pushed move (`ATeamWeaponController::StartMoveWithPushedWeapon`, `TeamWeaponController.cpp:1463`): the gun slides
  along the squad path in `UpdatePushedMovement` (`TeamWeaponMover.cpp:224`, `SetActorLocation` 503); the crew gets
  **no paths**, a formation keeps them on their posts (`StartPushedCrewFormation`, 1497).
  The path is `UTeamWeaponMover::M_PushedPath` (`TeamWeaponMover.h:107`), **private and not a UPROPERTY**, and the
  base class `GetPath()` stays empty. **This path cannot be read from outside.** Only the point index
  `M_CurrentPathPointIndex` (110) is a UPROPERTY.
- Legacy move (`TeamWeaponController.cpp:1455-1459`): the crew walks a normal squad move and the gun is placed at the
  crew's centre (`TeamWeaponMover.cpp:403`).

### What could not be read, and the accessors that would fix it
| Kind | Problem | Accessor to add |
| --- | --- | --- |
| Team weapon gun, pushed | path private, not reflected | `const FNavPathSharedPtr& UTeamWeaponMover::GetPushedPath() const`, `int32 GetPushedPathPointIndex() const` |
| Squad centre | the squad path is thrown away after the copies are made | keep it: `const FNavPathSharedPtr& ASquadController::GetCurrentSquadPath() const` |
| Squad soldier list | only a non-const getter that reports and prunes | `const TArray<ASquadUnit*>& ASquadController::GetSquadUnitsUnchecked() const` (read by reflection for now) |

## 2. What is measured

`Game/Net/PathAdherence/`: `RTSPathAdherenceSubsystem` (the UCLASS, created only with `-PathAdherenceMeasure`),
`RTSPathAdherenceMeasurement` (finds and reads units), `RTSPathAdherenceSampler` (per-unit state and the D9
simulation), `RTSPathAdherencePath` (closest point on a path), `RTSPathAdherenceStats` (sums, histograms, log
lines), `RTSPathAdherenceDriver` (optional units to measure), `RTSPathAdherenceTrace` (per-sample trace lines and
the motion CSV). All of it is compiled out of Shipping
(`RTS_WITH_MAP_TESTS`).

Every 0.1 s of game time every unit is sampled. New units are looked for once a second.

**Kinds**
- `tracked_vehicle`: an `ATankMaster` that is none of the below. Trains are left out.
- `wheeled_truck_harvester`: a nomadic vehicle, a vehicle with a harvester component, or one whose animation
  instance is a `UWheeledAnimationInstance`.
- `infantry_soldier`: one soldier of a squad.
- `squad_centre`: the mean location of the squad's soldiers that have a controller, measured against the path of
  the squad's **first soldier** (the one that gets the squad path without an offset). On a planned move that
  soldier's path is its own, so the centre is then expected to sit beside it by a constant offset. No yaw.
- `team_weapon_crew`: one soldier of a team weapon squad.
- `team_weapon_gun`: the gun actor, against the path of its crew's first soldier. During a pushed move there is no
  readable path, so the gun and its crew show up as "moving without a path" (see `no_path_pushed_gun_pct`).
- `overall`: all kinds except `squad_centre` (which is a second look at the same soldiers).

Left out of a sample: units with no health left (a wreck stays in the world and gets shoved), hidden units, units
attached to another actor (towed, carried, mounted), soldiers of a squad inside a vehicle. The first sample after
that starts afresh.

**Definitions** (all distances in XY only; "seconds" are unit-seconds of game time)
- *speed*: distance between this and the last sampled location, divided by the time between them.
- *moving*: speed above 10 cm/s. One exception: a unit the optimizer ticks slowly (see `tick_throttled_pct`) that
  is on a path only counts as stopped after 0.55 s below that, because it does not move between two samples.
- *has a path*: its path follower's status is `Moving` and it holds a path of at least two points. A paused
  follower keeps its path object but does not steer along it, and a waiting one has none yet: both count as "no
  path" and are reported apart (`no_path_paused_or_waiting_pct`).
- *closest point*: the nearest point on the path from one segment before the one the follower is on (two before for
  `squad_centre` and `team_weapon_gun`) **up to the end of the path**. The part behind is left out: a unit does not
  go back to a point it passed. Of two equally near segments the earlier wins.
- *lateral*: distance from the unit to that closest point. *progress*: length of the path from its first point to it.
- *aligned*: the unit's yaw is within 15 degrees of the path direction at the closest point (of the opposite
  direction while it reverses): the turn at the start of the leg is over.
- *pursuit line*: the straight line from where the unit was when the point it steers at last changed (new path or
  next segment) to that point. A vehicle drives this line, not the segment (section 1).
- *jump*: a sample that implies more than 5000 cm/s. Counted, not measured (teleports: unstuck, unseen soldier).

**The line `RTS_PATH_ADHERENCE kind=...`** (`final=0` every 10 game seconds, `final=1` at the end)

| Field | Meaning |
| --- | --- |
| `units` | units of this kind that moved at least once |
| `moving_unit_seconds` | time spent moving, summed over units; the denominator of every `_pct` and `_per_s` below |
| `lateral_p50_cm` / `p95` / `max` | lateral distance while moving with a path, time-weighted, in 2 cm bins up to `lateral_percentile_limit_cm` (2048). A percentile that falls past the limit is printed **as the limit** and means "at least this"; `max` is exact |
| `lateral_percentile_limit_cm` / `lateral_over_limit_pct` | the limit, and the share of the moving-with-path time at or past it |
| `offpath30_pct` / `60` / `120` | share of the moving time spent further than 30 / 60 / 120 cm from the path |
| `no_path_moving_pct` | share of the moving time with no path at all: pushed, physics, root-motion moves, pushed guns |
| `progress_updates_per_s_tol25` / `tol50` / `tol100` | simulated D9 progress updates per moving second, see below |
| `replans_per_s` | path changes per moving second: the points differ from the last sample (2 cm steps), first paths included |
| `path_points_avg` | points per new path |
| `path_bytes_per_s` | (10 + 6 x points) per new path, per moving second |
| `yaw_vs_tangent_p50_deg` / `p95` | angle between the unit's yaw and the path direction at the closest point (the opposite direction while it reverses), while moving |
| `yaw_follow_error_p95_deg` | error of a client that turns towards the path direction at the unit's own turn rate, see below |
| `reversing_pct` | share of the moving time driving backwards (vehicles: the path follower's own flag; others: moving against their facing) |

**The line `RTS_PATH_ADHERENCE DETAIL kind=...`**: `moving_with_path_unit_seconds`, `path_len_avg_cm`,
`path_points_max`, `path_partial_pct`, `path_replacements_per_s` (the unit already had a path),
`inplace_replans_per_s` (same move request id: re-planned under the unit), `replan_same_points_pct` (points of a
replacement path, without its first, that are also points of the not yet driven rest of the old path, within 5 cm),
`replan_same_goal_pct`, per limit `offpathN_episodes` / `offpathN_avg_s` / `offpathN_longest_s` (an episode runs
from crossing the limit until back inside, or until the unit stops or loses its path), `no_path_pushed_gun_pct`,
`tick_throttled_pct` (moving time in which the optimizer ticked the unit slower than it was sampled),
`jumps`, `pivoting_unit_seconds` (standing with a path, yaw changing faster than 5 deg/s), `stuck_unit_seconds`
(vehicle path follower reports stuck), `yaw_follow_error_p50_deg`, `..._p95_rate60_deg`, `..._p95_rate120_deg`,
`fallback_pct`, `d9_bytes_per_s_tol25/50/100`, `naive_keyframe_every_tick_bytes_per_s` (120: one 12-byte keyframe
every sample; **not the comparator**, see section 3), `aligned_pct_of_with_path`, `lateral_aligned_p50_cm` / `p95` /
`lateral_aligned_over_limit_pct` (lateral of the aligned samples only: the straight part of a leg),
`lateral_to_pursuit_line_p50_cm` / `p95` / `..._over_limit_pct` (distance to the pursuit line),
`no_path_coasting_pct` (moving without a path within 2 s after the unit last had one: the roll-out after arrival
and the turn to the end rotation), `no_path_paused_or_waiting_pct`, `closest_on_later_segment_pct_of_with_path`
(the closest point lay on a later segment than the follower's: a cut corner, or on a path that doubles back a later
lap, which makes `lateral` too small and `progress` jump; a high value on long paths means the lateral numbers of
that run are a lower bound).

How to read the three laterals together: `lateral` large with `lateral_to_pursuit_line` small = the unit drives
straight at its next point from off the line (real behaviour: a client that moves the unit along the polyline is
wrong by `lateral`). Both large = the unit is pushed, avoids, or arcs. `lateral_aligned` small with `lateral` large =
the error is made in the turn at the start of legs.

**Progress simulation (the D9 rule).** Three copies run side by side, one per tolerance (25, 50, 100 cm). Each
remembers the last update: time T0, progress D0, speed V0 (the unit's velocity along the path direction; for squad
centres and guns the speed between samples). At every sample of a unit that has a path and is within 60 cm of it,
the prediction is `D0 + V0 x (now - T0)`, clamped to the path. An update is counted when
- the real progress is further than the tolerance from the prediction, or
- the unit started or stopped moving, or switched between forwards and reverse, or
- the path changed, or
- the unit came back from the keyframe fallback (off path or no path).

No updates are counted while the unit is further than 60 cm from its path or has none: that time is keyframes.

**Facing simulation.** The client starts with the unit's real yaw at every path message and then turns towards the
path direction at the closest point (plus 180 degrees while the unit reverses) at a fixed rate. Three rates: the
unit's own (`ATankMaster::GetTurnRate()`, `UCharacterMovementComponent::RotationRate.Yaw`; 120 deg/s when
unreadable), 60 and 120 deg/s. The error is sampled while the unit moves or turns on the spot.

**`RTS_PATH_ADHERENCE RESULT`** (once, at the end; `PASS`, `NO_MOVEMENT` or `FAIL reason=`):
`d9_bytes_per_moving_unit_s_tol25/50/100` =
`(path bytes + 5 x progress updates) / moving seconds + fallback share x 120`, next to
`naive_keyframe_every_tick_bytes_per_moving_unit_s=120`. `of_which_tol50_path / progress / keyframe_fallback` splits
the tol50 figure. `fallback_pct` = `offpath60_pct + no_path_moving_pct`.
**The 120 is not the comparator.** It is one keyframe every sample. The keyframe design sends by a send rule
(`PredictedKeyframes_Timeline_HostClock_Multiplayer.md`), which sends far less for a unit that moves steadily. The
real comparison is that send rule replayed on the same motion: the motion is written with `-PathAdherenceDumpCsv`
(section 5), **the replay is not done here**. The keyframe-fallback part of the d9 figure is priced at the same naive
rate, so the d9 figure is too high by the same factor for its fallback share.

## 3. Assumptions in the byte estimates
None of these messages exists; the sizes are constants in `RTSPathAdherenceStats.h`.
- Path message: 10 bytes header (unit id 2, path id 1, point count 1, host time 4, start yaw 2) + 6 bytes per point
  (X and Y in 2 cm steps, 24 bits each = 335 km; no Z, the client puts the unit on the ground). Sent whole at every
  path change; `replan_same_points_pct` shows what sending only the changed part could save.
- Progress update: 5 bytes (path id, time, distance, speed, reverse flag), as given in the task. The reverse flag and
  a yaw on "stopped" are assumed to fit.
- Keyframe: 12 bytes (time 32 + position 48 + yaw 16 bits, `PredictedKeyframes_Timeline_HostClock_Multiplayer.md`),
  10 a second = 120 bytes/s. This is the plain "one keyframe per 0.1 s" cost, not the predicted-keyframe cost of
  section 5.1, which is lower.
- Fallback: a unit further than 60 cm from its path, or moving without one, costs 120 bytes/s for that time (the
  naive rate; see the RESULT line above).
- Not counted: packet and unit addressing overhead, acknowledgements, resends of the reliable path message, turret
  yaw, visibility filtering. A standing unit costs nothing in either format.

## 4. Things that bend the numbers
- **The optimizer.** Units outside the host camera are ticked slower (soldier movement 0.2 / 0.5 s), so their
  location comes in steps and the constant-speed prediction misses more often. `tick_throttled_pct` says how much of
  the moving time that was. The driver works where the start camera looks for this reason. Design section 7.1 has to
  solve this for a real host anyway.
- **Squad centre** is measured against one soldier's path, not a squad path (there is none).
- **Pushed team weapons** cannot be read (section 1).
- The actor location is used; the path follower uses the movement component's agent location. Equal in XY unless a
  unit's root is offset from its movement component. The trace prints both (`x`/`y` and `agent=`).
- **Vehicles steer at points, not along lines** (section 1). `lateral` against the polyline is therefore large by
  design after every turn at the start of a leg and at every cut corner; it is what a client that slides the unit
  along the polyline would get wrong, not a fault of the measurement.
- The reverse flag of a vehicle is the follower's `bReversing`, which is not refreshed while the hull turns its rear
  to the target before an asked-for reverse (`TrackPathFollowingComponent.cpp:1271-1296`). The trace prints the
  speed along the hull next to it (`speed_along_hull`, negative = really backwards).
- A unit whose identical route is requested again counts as no path change (the points are compared, not the object).
- **With `-Drive` the driver's own orders are in the numbers.** Every order is three move orders (one that resets
  the queue, two queued), each a new move request with a new path, mostly a straight line of two points on open
  ground. So `replans_per_s`, `path_bytes_per_s`, `path_points_avg` and the start/stop share of the progress updates
  follow the driver's cadence, and corners inside one path only occur where the map has obstacles. The driver logs
  `RTS_PATH_ADHERENCE DRIVER progress ... orders_issued=N` every 10 s: subtract those from the path changes to see
  the game's own re-plans (`inplace_replans_per_s` never contains them). A skirmish or mission run without the
  driver is the better source for path sizes and re-plan rates; the driver run is the better source for pushing,
  crossing and lateral error.
- Whether player 2 is hostile to player 1 on the map decides whether the driver's units fight at all.

## 5. How to run
`Tools/Multiplayer/run_path_adherence.ps1 -Label <L> [-Map /Game/...] [-Seconds 120] [-Drive] [-Solo] [-Trace N]
[-TraceKind kind] [-DumpCsv] [-NoStartGame] [-StartTimeoutSeconds 300] [-ExtraFlags A,B=1]` starts one headless
process (`-game -RenderOffscreen -unattended -nosound`), waits for it to quit, stops only that process tree if it
hangs, and writes `Saved/Multiplayer/<Label>/path_adherence.log`, `results.txt` (without the trace lines),
`trace.txt` (the trace lines) and `motion.csv`.

**From Git Bash the `-Map /Game/...` argument needs `MSYS_NO_PATHCONV=1`** in front of the command
(`MSYS_NO_PATHCONV=1 powershell -File .../run_path_adherence.ps1 -Label solo1 -Solo -Map /Game/...`): Git Bash
otherwise rewrites `/Game/...` into a Windows path under its install folder and the engine loads no map. From
PowerShell or cmd nothing is needed.

Switches of the game process:
- `-PathAdherenceMeasure`: creates the subsystem. Reads only.
- `-PathAdherenceSeconds=N`: measure N game seconds, log the end lines and quit the process. Without it the
  measurement runs until the world ends and logs then.
- `-PathAdherenceStartGame`: presses the start button and unpauses every tick (a headless map sits paused
  otherwise). The runner passes it unless `-NoStartGame`. **Writes game state.**
- `-PathAdherenceDriveUnits` (runner: `-Drive`): spawns Pz IV H, Panther D, Luchs, Puma, Pz I harvester, Panzer
  Grenadiere, Jäger Kar98k and a PaK 38 for player 1 and a T-26 and a Mosin squad for player 2 beside the middle,
  around the ground the start camera looks at (or `-PathAdherenceAnchorX= -PathAdherenceAnchorY=`). Player 1's
  units are ordered around a figure of eight (two rings of `-PathAdherenceLoopRadius=`, default 1800 cm, six points
  each, every second point pulled in to 55 % for sharp turns) with `FRTSPlayerCommandRouter::Submit` (`MoveUnits`,
  every third leg an attack-move). One order is three waypoints: the first resets the queue, the next two are queued
  behind it. The next order comes when the unit is within 450 cm of the last of them or after 90 s. Every second
  unit walks the loop the other way, so they meet head-on and cross in the middle. A hostile unit that died is
  spawned again 15 s after it was last asked for. **Writes game state.**
- `-PathAdherenceStartTimeout=N`: real seconds the game may take to start (with `-PathAdherenceSeconds` only).
- `-PathAdherenceDriveSolo` (runner: `-Solo`, which also passes `-PathAdherenceTrace=3
  -PathAdherenceTraceKind=all`): the validation run. One Pz IV H, one Puma and one Panzer Grenadiere squad for
  player 1, **no hostile units, no attack-move**. The wheeled vehicle is the Puma and not a truck: the Zil trucks
  are convoy units and the Opel supply truck takes no orders, and whether a Zil takes a player's move order was not
  established; the Puma drove in `pa_drive`. Each unit gets a straight lane
  of its own: three parallel lanes of 3000 cm, 3000 cm apart, the tank's on the anchor (in view of the start
  camera) and the other two either side; both ends are projected onto the
  navmesh (they may move 150 cm at most) and the line between them must be free on the default navmesh. When that
  does not fit the map, lanes of 2400 / 1800 cm, 2000 / 1200 cm apart and the directions 90, 45 and 135 degrees are
  tried, and `DRIVER solo_lanes_chosen` logs what was taken. Units spawn on one end facing along the lane and get a
  plain `MoveUnits` order (queue reset, end rotation along the lane) to the other end every 20 game seconds; logged
  as `DRIVER solo_lane` and `DRIVER solo_order`; a unit that refuses 20 orders in a row is reported once
  (`DRIVER solo_order_refused`). **Writes game state.**
- `-PathAdherenceTrace=N` (runner: `-Trace N`): logs every sample (also the standing ones) of the first N units **of
  each traced kind** that start moving. `-PathAdherenceTraceKind=<kind name or all>` picks the kind; without it the
  two vehicle kinds are traced. Stops after 60,000 lines (`NOTE trace_stopped`). Lines:
  - `RTS_PATH_ADHERENCE TRACE unit= kind= unit_id= t= x= y= yaw= speed= status=<idle|waiting|paused|moving|none>
    path_ptr_id= request_id= cur_idx= next_idx= n_points= seg_a=(x,y) seg_b=(x,y) target=(x,y) driving_dest=(x,y)
    stuck= follower_reversing= avoid_mode= avoid_push= backoff_s= closest=(x,y) closest_seg= lateral=
    lateral_to_pursuit_line= progress= reversing= moving= has_path= path_changed= paused_or_waiting= throttled=
    speed_along_hull= agent=(x,y)`.
    `status` to `target` are read from the follower itself at that moment, whatever its status (`path_ptr_id` and
    `n_points` show a path object that is still held); `closest` to `has_path` are what the measurement made of it.
    `driving_dest` keeps its last value after a move.
  - `RTS_PATH_ADHERENCE TRACE_PATH unit= unit_id= t= request_id= partial= n_points= shown= points=(x,y);(x,y);...`
    each time the points of the unit's path change (40 points at most).
- `-PathAdherenceDumpCsv=<file>` (runner: `-DumpCsv`, to `motion.csv`; a relative path goes under `Saved/`): one row
  per **moving** unit per sample, of every kind, plus one row with `moving=0` at the sample in which it stops.
  Columns: `unit_id` (stable for the run), `kind`, `t`, `x`, `y`, `z` (0 for a squad centre), `yaw`, `vx`, `vy`,
  `has_path`, `cur_idx` (-1 without a path), `moving`, `reversing`, `points_left`, then `p1_x,p1_y` to `p6_x,p6_y`:
  the point the unit steers at and the five after it, empty when the path has no more. Stops after 200,000 rows and
  says so (`NOTE csv_stopped reason=row_limit`). `squad_centre` rows are a second look at the soldiers' rows.

### Reading the solo run
The run answers one question: is a large `lateral` a fault of the measurement or what the vehicle does?
- Every second leg starts with a half turn, and a tank outside its dead zone drives that turn as an arc (section 1).
  So `lateral` is **not** expected to be near 0 over the whole run even when the measurement is right. The first
  leg of every unit starts facing along the lane and has no turn: there `lateral` must stay within a few cm, and on
  the later legs `lateral_aligned_p95_cm` and `lateral_to_pursuit_line_p95_cm` must stay small. If the first leg
  already shows a large `lateral`, the measurement is wrong and the trace line shows where (`seg_a`, `seg_b`,
  `closest`, `agent` against `x`/`y`).
- In `trace.txt`, per leg: `TRACE_PATH` must be two points that match the `DRIVER solo_order` line (`unit_at` and
  `to`); `status=moving` with `cur_idx=0 next_idx=1`; `lateral` growing while `yaw` turns and shrinking linearly to
  the goal = arc then straight at the point; `status=idle` with `moving=1` after arrival = roll-out without a path
  (`no_path_coasting_pct`).

To measure a skirmish or mission: add `-PathAdherenceMeasure -PathAdherenceSeconds=120` (and
`-PathAdherenceStartGame` if nothing else starts the match) to that run's command line, or use the runner with
`-Map`.

## 6. Results
(to be filled in)

The runs `pa_drive` and `pa_marder` of 2026-12-17 were made before the changes below and are not comparable:
- their lateral percentiles were clipped at 512 cm (a p95 equal to the max meant "over 512 cm", not the max);
- the closest point was only searched one segment either side of the current one;
- a paused follower's path counted as the unit's path;
- `yaw_vs_tangent` counted a reversing vehicle as 180 degrees off.

| Run (label, map, driver, seconds) | Kind | moving unit-s | lateral p50 / p95 / max cm | off path 30 / 60 / 120 % | no path % | updates/s tol 25 / 50 / 100 | replans/s | path bytes/s | yaw follow p95 | D9 bytes/s tol50 | naive keyframe every tick bytes/s |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| | | | | | | | | | | | 120 |
