# Smooth driving

Vehicles used to circle their goal and make small turns that led nowhere, half-tracks most of all. The driving code now has
nine parts against that. They apply to every vehicle with `UTrackPathFollowingComponent`, on the host and in single player.
Code: `TrackSmoothDriving.h`, `TrackPathFollowingComponent.cpp`, `TrackPathFollowingAvoidance.cpp`.

`RTS.SmoothDriving` is the sum of the parts that are on. 255 = the first eight (default), 511 = all, 0 = the old driving.

| Value | Part | What it does |
|---:|---|---|
| 1 | AlignAtGoal | Within 2.5 m of the goal the hull turns until it points at the goal, then drives. Before, it drove off up to 50° wrong, missed a goal of 25 cm and started again. After five pivots at one goal the move ends there. |
| 2 | EaseSteering | Steering lets go 0.18 s early, so the hull stops on its direction instead of behind it. |
| 4 | OnePassingSide | The passing side is chosen once per frame, for the nearest vehicle. |
| 8 | NoPullTowardsOthers | A side kept from before stops pulling the vehicle towards the one it passes. |
| 16 | GradualReturn | After passing, the sideways pull is let go gradually. A stronger pull or a change of side still counts at once. |
| 32 | NoReverseFromAvoidance | Making room alone does not put a vehicle into reverse. |
| 64 | StandStillWhileWaiting | A vehicle that waits for an idle ally stands still. Before, it repeated its last steering and span. |
| 128 | AlignBesideWall | A vehicle that starts beside a wall turns on the spot before it drives off. Before, it could press against the corner for minutes. |
| 256 | RoomToTurn | Off by default. Paths keep the hull's corner clear of building corners. |

With AlignBesideWall three half-tracks between blocks finished 44 orders in 240 s instead of 29, twelve in 180 s 118 instead of 111 (five runs
each), and no vehicle touched a building in six base tests. RoomToTurn moves the points of a path with the engine's `OffsetFromCorners`. In its
present form a Panther brushes the Flak 88 bunker by 40 cm in most base tests, without a gain in crowds. Dropping every path that turns over 20°
more than the tight one kept clear of the bunker, but crowds then finished fewer orders (95 against 109).

A vehicle can no longer be tipped onto its side by another one (`TrackPhysicsMovement.cpp`). Before, it lay on its roof or snapped upright; test: `tip.sh`.

Tried and left out: letting go of contacts early once hulls move apart (more standing, no gain), and backing up when an unstuck
teleport did not help (got stuck more in crowds).

## Tests (DebugGame, no graphics card, three games at a time)

- `run.sh <label>`: six recordings, 1-3 minutes. `SMOOTH=0` in front for the old driving.
- `short.py <label> ...`: totals per recording. `measure.py <label> ...`: rates per 100 m. `stands.py`: long stands.
- `wide.sh <label>`, `wide.py <label>`: Tiger and Puma, old against new, at six places, about 12 minutes.
- `SET="0 127" one_vehicle.sh <label>`, `screen.py <label> ...`: Puma only, any set of parts; prints the effect of each part.

- `corners.sh <label> <rounds> <setting>...`: only the scenes with building-size blocks.
- `basenav.sh <setting> <round>`: routes through a real base (needs `run_locked.py ue ... --debuggame`). Some checks fail at every setting,
  also with the old driving: the open ground at two unloading bays and harvesters that miss their second unloading. What counts is
  `no_hull_drove_into_a_building` and the arrival times. Run it three times or more, one run proves nothing.
- `tip.sh`: two heavy vehicles crossing, how far they lean and whether one ends on its roof.

Results are in `Saved/SmoothDrive/runs`. One Puma round varies by more than 20 %, so compare at least three rounds. Judge by
finished orders and time: a vehicle that stands still instead of spinning raises the standing time, and that is not a fault.

## Speed (2026-12-28, 512 Pumas, Development, three quiet rounds, median frame)

| | Overview | Battle view |
|---|---:|---:|
| Regular Puma, old driving | 69.7 ms | 56.1 ms |
| Regular Puma, new driving | 69.7 ms | 56.3 ms |
| Puma with sprung wheels, new driving | 62.2 ms | 48.6 ms |

`perf.sh <label>` repeats it, about 25 minutes. Another Unreal process or a video export spoils it: rounds of one setup must agree.
