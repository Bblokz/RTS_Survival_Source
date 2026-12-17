# Keyframe send rule replayed on recorded motion: results (D8 against D9)

Offline analysis of 2026-12-17. Nothing was built or run in Unreal for this note: the two `motion.csv` files of
`PathAdherence_Measurement_Multiplayer.md` were replayed in Python through a model of the committed send rule.
Scripts and raw output are in the session scratch folder (`replay/replay.py`, `main.py`, `results.json`), not in
the repository.

## 1. Short answer

- **Vehicles (tracked and wheeled): use the send rule with velocity only (A).** Giving it the navigation path (B)
  or the point the vehicle steers at (C) makes it send 1.5 to 2.2 times as many bytes, because vehicles do not
  drive those lines. Path plus progress without fallback (D) draws tanks 0.9 m (median) to 6.8 m (95%) from where
  they are; with the keyframe fallback it spends 65% of the moving time on keyframes, saves 17% of the bytes of A
  and has three times the position error and a facing error of 51 degrees (95%).
- **A is not cheap for a tank in a fight:** 3.2 sends and 84 bytes per moving second at 20 cm / 3 degrees, against
  120 for one keyframe every sample. The tanks of the mission turn (median 17 deg/s) and change speed all the time.
  Wider tolerances are the lever that works: 40 cm / 6 degrees gives 58 bytes/s.
- **Infantry: see section 11** for an un-throttled recording in a fight (added later; result: A, with
  path plus progress per squad as a possible later saving). From the first two data sets alone it is not decided.
- **Infantry in the mission and solo data: not decided by this data.** 99% of the mission's soldier samples are stepped by the optimizer; fed to
  the rule as they are, they cost 261 bytes/s, more than a keyframe every sample. On the un-throttled stretches of
  the solo run (22.7 unit-seconds, straight lanes) A costs 5 bytes/s. The host must not run the rule on a fixed
  clock over a unit it ticks slower.
- **Bandwidth is not the constraint either way:** 325 moving units cost 39 KB/s with a keyframe every sample and
  about 19 KB/s with A (soldiers judged on their own ticks), against the 90 KB/s of stock replication in the
  Phase 0 spike.

## 2. Method

**Data.** `Saved/Multiplayer/pa_marder2/motion.csv` (mission, 240 s, 71,647 rows, 197 units that moved) and
`Saved/Multiplayer/pa_solo/motion.csv` (2,528 rows: one Panzer IV, one Puma armoured car, squads on straight
lanes). One row per moving unit per 0.1 s of game time plus one row when it stops. `squad_centre` rows are left
out (a second look at the same soldiers). `team_weapon` below is crew and gun together. `overall` is every kind
but `squad_centre`.

**The model.** `kfsim3/kf3.py` (session scratch) is a Python port of `Game/Net/Keyframes/`. Checked for this note
against the committed C++ (`Source` commit 05477714, no uncommitted changes in that folder): `Decide`, `Commit`,
`NoteAck`, `BuildPrediction` with the path walk and yaw plan, `FitPredictionToWireBox`, `FRTSMoveTimeline`
(`ApplyPrediction`, `BlendIn`, the pin of the drawn moment, `ApplySentPrediction`, `Evaluate`, `PruneOlderThan`),
the pack functions and every default of `FRTSKeyframeSendSettings`. No difference in behaviour was found. `sim4.py`
was run again and gives the numbers of `results_main2.txt` to the digit. Not checked: the model's `Clock` against
`RTSHostClockEstimate.cpp`; it is not used here.

**Host side.** Each CSV row is one call of the rule for that unit, with the row's time, position, yaw and
velocity. Settings are the C++ defaults: 20 cm / 3 degrees moving, 40 cm standing, lead 0.3 s, prediction 4 s.
No yaw rate is given (the rule measures it), no turn rate, no path speed (the speed is the size of the velocity).
Every prediction counts as acknowledged at once, so no resends. After a stop row the unit is fed as standing where
it stopped, every 0.1 s, until its next row (4.5 s at most). A gap in a unit's rows with no stop row before it
(the unit was hidden, attached or dead) starts a new stay (`Reset`).

**Client side.** `FRTSMoveTimeline::ApplyPrediction` with 100 ms interpolation delay and 100 ms minimum blend, no
loss, constant latency: a prediction sent at host time T is applied when the client draws T minus 0.1 s. The
client's curve is compared with the recorded position and yaw at every row's time (10 a second, not every frame).
With these assumptions a correction always arrives before the moment it corrects is drawn, so the position error
cannot pass the tolerance. Latency that varies by more than the delay would add error; that is not simulated.

**Height is flattened.** The CSV has no vertical velocity and the path points have no height, so all variants run
in XY with Z = 0. One extra run of A uses the recorded height and a vertical speed from differences: +1% bytes for
tracked vehicles on the mission.

**Bytes.** A prediction is 27 header bits (sequence 16, epoch 8, teleport 1, count 2) plus 96 bits per keyframe
(time 32, position 17 + 17 + 14 on a 2 km x 2 km x 300 m box with 2 cm steps, yaw 16): 15.4 bytes with one
keyframe, 27.4 with two, 51.4 with four. Not counted in any variant: the unit's id on each message, the
acknowledgements, packet headers.

**Columns.** *moving unit-s*: time in rows with `moving=1`. *sends/s*, *keyframes/s*, *bytes/s*: per moving
unit-second; the sends for a stop and for standing after it are counted, the standing time is not. *position
error*: distance in XY between the client's curve and the recorded position. *slide*: how far the drawn unit moved
differently from the real one between two samples (length of the change of the error vector in 0.1 s).

**Variants.**
- **A**: no path given. Two keyframes: here, and 4 s on along the velocity (less when turning fast).
- **B**: `PathPointsAhead` = the up to six remaining navigation points of the row, `bYawFollowsPath` true (false
  while the vehicle reverses). **B2**: the same with `bYawFollowsPath` false (yaw by the measured rate).
- **C**: `PathPointsAhead` = only the point the unit steers at. **C2**: with `bYawFollowsPath` false.
- **D**: see section 5.
- **E**: one 12-byte keyframe every sample, 120 bytes/s (153.8 with the 27-bit header on each).

The six points cut a longer path short in 50 of 19,886 tracked samples and 185 of 36,290 soldier samples on the
mission (path longer than six points and the sixth within 4 s at the current speed).

## 3. Sanity check: the solo tank's first leg

Rows 6.484 to 14.559 s, 2,869 cm along X, no turn. A sends 13 predictions (25 keyframes) in 8.1 s:

| t | Reason | Speed cm/s |
| --- | --- | --- |
| 6.484 | NoPredictionSent | 63 |
| 6.779, 7.266, 8.341, 8.827, 9.408, 9.994 | PositionOutOfTolerance | 254, 322, 408, 496, 571, 641 |
| 10.769, 11.447, 12.220, 13.094, 14.073 | PositionOutOfTolerance | 382, 321, 265, 222, 179 |
| 14.559 | StoppedBeforePredictionEnd | 0 |

The tank is never at a steady speed on this leg: it accelerates from 63 to 701 cm/s in 4 s, drops to 364 cm/s in
0.4 s and then slows down to the goal. Every send but the first and last is the constant-velocity prediction
running 20 cm ahead of or behind a unit that changes speed. No yaw send, no send across the leg: the replay
behaves as the rule is written. B and C send the same 13 (same line, and the speed is the unknown, not the line).
Client error on the leg: 95% 16 cm, max 18 cm.

**Control.** The same leg made up at a steady 400 cm/s (73 rows, same length, same code path) gives three sends
for A and for B: the first, one `PredictionRunningOut` 3.8 s later, and the stop; error under 1.5 cm. So the 13
are the speed changes, not the replay. "A handful" needs a steady speed, which the solo run does not contain.

## 4. A, B, C

### Mission (`pa_marder2`)

| Variant | Kind | moving unit-s | sends/s | keyframes/s | bytes/s | position error p50 / p95 / max cm | yaw error p95 / max deg | slide p95 / max cm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| A velocity only | tracked_vehicle | 2420.5 | 3.18 | 6.07 | 83.5 | 2 / 16 / 20 | 2.4 / 3.0 | 16 / 29 |
| A velocity only | wheeled_truck_harvester | 17.9 | 3.57 | 6.59 | 91.1 | 2 / 15 / 20 | 2.4 / 2.9 | 14 / 20 |
| A velocity only | infantry_soldier | 3806.6 | 9.64 | 19.03 | 260.9 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 40 |
| A velocity only | team_weapon | 253.0 | 2.49 | 4.64 | 64.1 | 6 / 18 / 20 | 0.1 / 3.9 | 18 / 21 |
| A velocity only | overall | 6497.9 | 6.94 | 13.61 | 186.7 | 1 / 13 / 39 | 1.7 / 8.2 | 11 / 40 |
| B nav path, yaw along path | tracked_vehicle | 2420.5 | 5.59 | 13.45 | 180.3 | 1 / 16 / 20 | 2.4 / 3.0 | 17 / 29 |
| B nav path, yaw along path | wheeled_truck_harvester | 17.9 | 4.08 | 7.70 | 106.2 | 2 / 15 / 19 | 2.4 / 2.9 | 14 / 20 |
| B nav path, yaw along path | infantry_soldier | 3806.6 | 9.67 | 22.97 | 308.2 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 40 |
| B nav path, yaw along path | team_weapon | 253.0 | 2.51 | 4.75 | 65.5 | 6 / 18 / 20 | 0.1 / 3.9 | 18 / 21 |
| B nav path, yaw along path | overall | 6497.9 | 7.85 | 18.67 | 250.6 | 1 / 13 / 39 | 1.6 / 8.2 | 13 / 40 |
| B2 nav path, yaw by rate | tracked_vehicle | 2420.5 | 4.83 | 11.65 | 156.1 | 1 / 17 / 20 | 2.2 / 3.0 | 18 / 22 |
| B2 nav path, yaw by rate | wheeled_truck_harvester | 17.9 | 3.91 | 7.31 | 101.0 | 2 / 15 / 19 | 2.6 / 3.0 | 15 / 20 |
| B2 nav path, yaw by rate | infantry_soldier | 3806.6 | 9.64 | 22.90 | 307.3 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 40 |
| B2 nav path, yaw by rate | team_weapon | 253.0 | 2.49 | 4.69 | 64.7 | 6 / 18 / 20 | 0.1 / 3.9 | 18 / 21 |
| B2 nav path, yaw by rate | overall | 6497.9 | 7.56 | 17.96 | 241.0 | 1 / 14 / 39 | 1.4 / 8.2 | 15 / 40 |
| C pursuit line, yaw along line | tracked_vehicle | 2420.5 | 5.59 | 10.91 | 149.8 | 1 / 16 / 20 | 2.3 / 3.0 | 17 / 29 |
| C pursuit line, yaw along line | wheeled_truck_harvester | 17.9 | 3.96 | 7.37 | 101.8 | 2 / 15 / 19 | 2.4 / 2.9 | 15 / 20 |
| C pursuit line, yaw along line | infantry_soldier | 3806.6 | 9.66 | 19.06 | 261.3 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 40 |
| C pursuit line, yaw along line | team_weapon | 253.0 | 2.50 | 4.66 | 64.3 | 6 / 18 / 20 | 0.1 / 3.9 | 18 / 21 |
| C pursuit line, yaw along line | overall | 6497.9 | 7.85 | 15.43 | 211.7 | 1 / 14 / 39 | 1.5 / 8.2 | 13 / 40 |
| C2 pursuit line, yaw by rate | tracked_vehicle | 2420.5 | 4.86 | 9.44 | 129.6 | 1 / 17 / 20 | 2.1 / 3.0 | 18 / 22 |
| C2 pursuit line, yaw by rate | wheeled_truck_harvester | 17.9 | 3.91 | 7.26 | 100.3 | 2 / 15 / 19 | 2.6 / 3.0 | 15 / 20 |
| C2 pursuit line, yaw by rate | infantry_soldier | 3806.6 | 9.64 | 19.03 | 260.9 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 40 |
| C2 pursuit line, yaw by rate | team_weapon | 253.0 | 2.50 | 4.65 | 64.2 | 6 / 18 / 20 | 0.1 / 3.9 | 18 / 21 |
| C2 pursuit line, yaw by rate | overall | 6497.9 | 7.57 | 14.87 | 203.9 | 1 / 14 / 39 | 1.3 / 8.2 | 15 / 40 |

Send reasons of tracked vehicles, A: yaw 3,931, position 2,979, running out 345, stopped 311, first 123.
B: position 7,566, yaw 5,229.

### Solo (`pa_solo`)

| Variant | Kind | moving unit-s | sends/s | keyframes/s | bytes/s | position error p50 / p95 / max cm | yaw error p95 / max deg | slide p95 / max cm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| A velocity only | tracked_vehicle | 12.0 | 1.67 | 3.25 | 44.7 | 4 / 16 / 19 | 2.0 / 3.0 | 17 / 19 |
| A velocity only | wheeled_truck_harvester | 37.5 | 3.38 | 6.56 | 90.1 | 2 / 17 / 19 | 2.2 / 2.9 | 16 / 19 |
| A velocity only | infantry_soldier | 111.5 | 7.96 | 15.66 | 214.8 | 1 / 1 / 21 | 0.0 / 2.2 | 2 / 22 |
| A velocity only | team_weapon | 42.5 | 10.23 | 20.34 | 278.6 | 1 / 1 / 30 | 0.0 / 1.3 | 2 / 26 |
| A velocity only | overall | 203.5 | 7.22 | 14.23 | 195.1 | 1 / 11 / 30 | 1.1 / 3.0 | 10 / 26 |
| B nav path, yaw along path | tracked_vehicle | 12.0 | 3.17 | 6.26 | 85.8 | 2 / 18 / 20 | 2.4 / 2.9 | 18 / 21 |
| B nav path, yaw along path | wheeled_truck_harvester | 37.5 | 7.49 | 14.79 | 202.7 | 1 / 15 / 20 | 2.0 / 2.9 | 15 / 20 |
| B nav path, yaw along path | infantry_soldier | 111.5 | 7.97 | 15.70 | 215.3 | 1 / 1 / 21 | 0.0 / 2.5 | 2 / 21 |
| B nav path, yaw along path | team_weapon | 42.5 | 10.25 | 20.39 | 279.3 | 1 / 1 / 30 | 0.0 / 0.0 | 2 / 26 |
| B nav path, yaw along path | overall | 203.5 | 8.08 | 15.95 | 218.7 | 1 / 9 / 30 | 0.2 / 2.9 | 9 / 26 |
| B2 nav path, yaw by rate | tracked_vehicle | 12.0 | 3.09 | 6.09 | 83.5 | 3 / 18 / 20 | 0.4 / 2.5 | 18 / 21 |
| B2 nav path, yaw by rate | wheeled_truck_harvester | 37.5 | 7.43 | 14.63 | 200.6 | 1 / 16 / 20 | 1.4 / 2.9 | 16 / 20 |
| B2 nav path, yaw by rate | infantry_soldier | 111.5 | 7.96 | 15.66 | 214.8 | 1 / 1 / 21 | 0.0 / 2.2 | 2 / 21 |
| B2 nav path, yaw by rate | team_weapon | 42.5 | 10.23 | 20.34 | 278.6 | 1 / 1 / 30 | 0.0 / 1.3 | 2 / 26 |
| B2 nav path, yaw by rate | overall | 203.5 | 8.05 | 15.88 | 217.8 | 1 / 9 / 30 | 0.1 / 2.9 | 11 / 26 |
| C pursuit line, yaw along line | tracked_vehicle | 12.0 | 3.17 | 6.26 | 85.8 | 2 / 18 / 20 | 2.4 / 2.9 | 18 / 21 |
| C pursuit line, yaw along line | wheeled_truck_harvester | 37.5 | 7.49 | 14.79 | 202.7 | 1 / 15 / 20 | 2.0 / 2.9 | 15 / 20 |
| C pursuit line, yaw along line | infantry_soldier | 111.5 | 7.96 | 15.68 | 215.0 | 1 / 1 / 21 | 0.0 / 2.5 | 2 / 21 |
| C pursuit line, yaw along line | team_weapon | 42.5 | 10.25 | 20.39 | 279.3 | 1 / 1 / 30 | 0.0 / 0.0 | 2 / 26 |
| C pursuit line, yaw along line | overall | 203.5 | 8.07 | 15.94 | 218.6 | 1 / 9 / 30 | 0.2 / 2.9 | 9 / 26 |
| C2 pursuit line, yaw by rate | tracked_vehicle | 12.0 | 3.09 | 6.09 | 83.5 | 3 / 18 / 20 | 0.4 / 2.5 | 18 / 21 |
| C2 pursuit line, yaw by rate | wheeled_truck_harvester | 37.5 | 7.43 | 14.63 | 200.6 | 1 / 16 / 20 | 1.4 / 2.9 | 16 / 20 |
| C2 pursuit line, yaw by rate | infantry_soldier | 111.5 | 7.96 | 15.66 | 214.8 | 1 / 1 / 21 | 0.0 / 2.2 | 2 / 21 |
| C2 pursuit line, yaw by rate | team_weapon | 42.5 | 10.23 | 20.34 | 278.6 | 1 / 1 / 30 | 0.0 / 1.3 | 2 / 26 |
| C2 pursuit line, yaw by rate | overall | 203.5 | 8.05 | 15.88 | 217.8 | 1 / 9 / 30 | 0.1 / 2.9 | 11 / 26 |

### Reading

- **B and C are worse than A for vehicles, as expected.** Tracked on the mission: A 84, B 180, B2 156, C 150,
  C2 130 bytes/s. The path line pulls the prediction off the arc the vehicle drives, and each B prediction carries
  more keyframes (2.4 against 1.9). The wheeled car of the solo run: A 90, B and C 203.
- **Infantry and team weapon rows of these tables are the optimizer's steps, not the soldiers.** 7.96 to 10 sends
  per second is one send per sample. See section 6.
- The position and yaw error columns of A, B and C are bounded by the tolerance (20 cm, 40 cm standing, 3
  degrees) by construction, see section 2; they do not tell the variants apart. Bytes, sends and slide do. The
  few yaw errors over 3 degrees come from rows closer together than the 100 ms delay. The slide of 15 to 20 cm
  at the 95% mark means a correction usually moves the drawn unit by most of the tolerance within one sample.
- Wheeled on the mission is 17.9 unit-seconds of four vehicles: too little to rank the variants.

### What lowers A for vehicles (tracked, mission)

| Position / yaw tolerance | sends/s | bytes/s | position error p95 / max cm | yaw error p95 / max deg |
| --- | --- | --- | --- | --- |
| 20 cm / 3 deg (C++ default) | 3.18 | 83.5 | 16 / 20 | 2.4 / 3.0 |
| 30 cm / 3 deg | 2.94 | 77.1 | 23 / 30 | 2.4 / 3.0 |
| 20 cm / 6 deg | 2.66 | 69.8 | 17 / 20 | 4.8 / 6.0 |
| 40 cm / 6 deg | 2.22 | 57.9 | 32 / 40 | 4.9 / 6.0 |
| 60 cm / 10 deg | 1.75 | 45.6 | 49 / 60 | 8.0 / 10.0 |
| 100 cm / 15 deg | 1.34 | 35.1 | 80 / 100 | 12.1 / 15.0 |

Recorded tracked motion on the mission: yaw rate median 17 deg/s, 90% 52 deg/s; speed change median 137 cm/s2,
90% 788 cm/s2; speed median 178 cm/s, 90% 589 cm/s.

Extras (the last two are not what the committed C++ does):

| Variant | Kind | moving unit-s | sends/s | keyframes/s | bytes/s | position error p50 / p95 / max cm | yaw error p95 / max deg | slide p95 / max cm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| A with height | tracked_vehicle | 2420.5 | 3.21 | 6.14 | 84.5 | 2 / 16 / 20 | 2.4 / 3.0 | 15 / 26 |
| A with height | wheeled_truck_harvester | 17.9 | 3.74 | 7.03 | 97.0 | 2 / 15 / 20 | 2.4 / 2.9 | 15 / 20 |
| A with height | infantry_soldier | 3806.6 | 9.72 | 19.19 | 263.1 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 40 |
| A with height | team_weapon | 253.0 | 2.49 | 4.64 | 64.1 | 6 / 18 / 20 | 0.1 / 3.9 | 18 / 21 |
| A with height | overall | 6497.9 | 7.00 | 13.73 | 188.3 | 1 / 13 / 39 | 1.7 / 8.2 | 11 / 40 |
| A + yaw rate given | tracked_vehicle | 2420.5 | 2.84 | 5.45 | 75.0 | 2 / 16 / 20 | 2.3 / 3.0 | 16 / 26 |
| A + yaw rate given | wheeled_truck_harvester | 17.9 | 3.18 | 5.97 | 82.4 | 2 / 15 / 20 | 2.2 / 2.9 | 16 / 20 |
| A + yaw rate given | infantry_soldier | 3806.6 | 9.70 | 19.16 | 262.6 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 39 |
| A + yaw rate given | team_weapon | 253.0 | 2.59 | 4.83 | 66.6 | 6 / 18 / 20 | 0.1 / 3.9 | 18 / 21 |
| A + yaw rate given | overall | 6497.9 | 6.85 | 13.46 | 184.6 | 1 / 13 / 39 | 1.6 / 8.2 | 12 / 39 |
| A + yaw rate given + arc keyframes | tracked_vehicle | 2420.5 | 2.75 | 9.47 | 122.9 | 4 / 16 / 20 | 2.4 / 3.0 | 16 / 26 |
| A + yaw rate given + arc keyframes | wheeled_truck_harvester | 17.9 | 3.24 | 10.22 | 133.5 | 3 / 15 / 20 | 2.2 / 2.9 | 16 / 20 |
| A + yaw rate given + arc keyframes | infantry_soldier | 3806.6 | 9.70 | 20.86 | 283.0 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 39 |
| A + yaw rate given + arc keyframes | team_weapon | 253.0 | 2.59 | 5.26 | 71.9 | 6 / 18 / 20 | 0.1 / 3.9 | 18 / 21 |
| A + yaw rate given + arc keyframes | overall | 6497.9 | 6.82 | 15.98 | 214.7 | 1 / 14 / 39 | 1.7 / 8.2 | 12 / 39 |
| A, rule run only when the unit ticked | tracked_vehicle | 2420.5 | 3.18 | 6.07 | 83.5 | 2 / 16 / 20 | 2.4 / 3.0 | 16 / 29 |
| A, rule run only when the unit ticked | wheeled_truck_harvester | 17.9 | 3.57 | 6.59 | 91.1 | 2 / 15 / 20 | 2.4 / 2.9 | 14 / 20 |
| A, rule run only when the unit ticked | infantry_soldier | 3806.6 | 1.58 | 2.93 | 40.5 | 1 / 17 / 39 | 0.0 / 2.8 | 23 / 40 |
| A, rule run only when the unit ticked | team_weapon | 253.0 | 2.13 | 3.90 | 54.0 | 7 / 18 / 20 | 0.1 / 3.0 | 18 / 21 |
| A, rule run only when the unit ticked | overall | 6497.9 | 2.20 | 4.15 | 57.2 | 1 / 16 / 39 | 2.1 / 3.0 | 16 / 40 |

- *A with height*: recorded Z, vertical speed from differences.
- *A + yaw rate given*: `bHasYawRate` with the yaw rate between this row and the one before, standing in for the
  physics body's turn rate. Tracked: 75 against 84 bytes/s.
- *A + arc keyframes*: not in the C++. The prediction is four keyframes on the circle the velocity and yaw rate
  describe. Fewer sends (2.75 against 2.84) but each is twice the size: 123 bytes/s. Does not pay.
- *Rule run only when the unit ticked*: section 6.

Solo, same extras:

| Variant | Kind | moving unit-s | sends/s | keyframes/s | bytes/s | position error p50 / p95 / max cm | yaw error p95 / max deg | slide p95 / max cm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| A with height | tracked_vehicle | 12.0 | 1.67 | 3.25 | 44.7 | 4 / 16 / 19 | 2.0 / 3.0 | 17 / 19 |
| A with height | wheeled_truck_harvester | 37.5 | 3.38 | 6.58 | 90.4 | 2 / 16 / 19 | 2.2 / 2.9 | 16 / 21 |
| A with height | infantry_soldier | 111.5 | 7.96 | 15.66 | 214.8 | 1 / 1 / 21 | 0.0 / 2.2 | 2 / 22 |
| A with height | team_weapon | 42.5 | 10.23 | 20.34 | 278.6 | 1 / 1 / 30 | 0.0 / 1.3 | 2 / 26 |
| A with height | overall | 203.5 | 7.22 | 14.23 | 195.2 | 1 / 11 / 30 | 1.1 / 3.0 | 11 / 26 |
| A + yaw rate given | tracked_vehicle | 12.0 | 1.67 | 3.25 | 44.7 | 3 / 16 / 18 | 0.8 / 2.3 | 16 / 18 |
| A + yaw rate given | wheeled_truck_harvester | 37.5 | 3.28 | 6.40 | 87.8 | 2 / 16 / 18 | 1.9 / 2.8 | 17 / 21 |
| A + yaw rate given | infantry_soldier | 111.5 | 7.96 | 15.70 | 215.2 | 1 / 1 / 21 | 0.0 / 2.2 | 2 / 22 |
| A + yaw rate given | team_weapon | 42.5 | 10.28 | 20.44 | 279.9 | 1 / 1 / 19 | 0.0 / 1.3 | 2 / 21 |
| A + yaw rate given | overall | 203.5 | 7.21 | 14.24 | 195.2 | 1 / 9 / 21 | 0.4 / 2.8 | 10 / 22 |
| A + yaw rate given + arc keyframes | tracked_vehicle | 12.0 | 1.50 | 3.59 | 48.1 | 4 / 16 / 18 | 1.2 / 2.5 | 16 / 18 |
| A + yaw rate given + arc keyframes | wheeled_truck_harvester | 37.5 | 2.72 | 9.49 | 123.0 | 6 / 13 / 19 | 2.2 / 2.9 | 12 / 19 |
| A + yaw rate given + arc keyframes | infantry_soldier | 111.5 | 7.96 | 16.09 | 220.0 | 1 / 1 / 21 | 0.0 / 2.2 | 2 / 22 |
| A + yaw rate given + arc keyframes | team_weapon | 42.5 | 10.28 | 24.20 | 325.1 | 1 / 1 / 19 | 0.0 / 1.3 | 2 / 21 |
| A + yaw rate given + arc keyframes | overall | 203.5 | 7.10 | 15.83 | 213.9 | 1 / 10 / 21 | 0.9 / 2.9 | 9 / 22 |
| A, rule run only when the unit ticked | tracked_vehicle | 12.0 | 1.67 | 3.25 | 44.7 | 4 / 16 / 19 | 2.0 / 3.0 | 17 / 19 |
| A, rule run only when the unit ticked | wheeled_truck_harvester | 37.5 | 3.38 | 6.56 | 90.1 | 2 / 17 / 19 | 2.2 / 2.9 | 16 / 19 |
| A, rule run only when the unit ticked | infantry_soldier | 111.5 | 1.11 | 1.97 | 27.4 | 1 / 17 / 20 | 0.0 / 0.0 | 6 / 19 |
| A, rule run only when the unit ticked | team_weapon | 42.5 | 2.14 | 4.16 | 57.2 | 1 / 1 / 30 | 0.0 / 0.0 | 26 / 26 |
| A, rule run only when the unit ticked | overall | 203.5 | 1.78 | 3.35 | 46.2 | 2 / 17 / 30 | 1.4 / 3.0 | 16 / 26 |

## 5. D: path plus progress

**Model**, as in design section 5.2 and with the sizes of the measurement note: a path message of 10 bytes + 6
per point at every path change; a progress update of 5 bytes when the real distance along the path is more than
50 cm from `D0 + V0 x (t - T0)`, when the unit starts, stops or switches between forwards and reverse, when the
path changes, and on the way back from the fallback. The client draws the unit **on the polyline** at the
predicted distance and faces along the segment (the other way while reversing; it turns at once: a turn rate would smooth the facing error, not remove
it).
- *No fallback*: every moving sample with a path is drawn on the polyline. Moving without a path is not covered
  at all (mission: 710 of 6,498 unit-seconds; tracked 391 of 2,420).
- *With fallback*: further than 60 cm from the polyline, or moving without a path, the unit is on variant A with a
  fresh record; the first prediction of each such stretch and the progress update on the way back are the cost of
  the switch and are counted.

The polyline is rebuilt from the CSV: the unit's position at the first row of a new path, then the remaining
points as they come into the six-point window. A path change is a row whose remaining points do not continue the
row before.

### Mission

| Variant | Kind | moving unit-s | sends/s | keyframes/s | bytes/s | position error p50 / p95 / max cm | yaw error p95 / max deg | slide p95 / max cm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| D on the polyline, no fallback | tracked_vehicle | 2029.8 | 1.54 | - | 14.9 | 92 / 678 / 1900 | 100.2 / 179.6 | 50 / 1570 |
| D on the polyline, no fallback | wheeled_truck_harvester | 8.8 | 2.15 | - | 25.2 | 26 / 98 / 195 | 37.9 / 152.4 | 40 / 50 |
| D on the polyline, no fallback | infantry_soldier | 3711.5 | 6.09 | - | 40.0 | 17 / 157 / 545 | 179.9 / 180.0 | 124 / 356 |
| D on the polyline, no fallback | team_weapon | 38.3 | 5.04 | - | 63.5 | 0 / 44 / 49 | 55.9 / 157.4 | 46 / 50 |
| D on the polyline, no fallback | overall | 5788.4 | 4.48 | - | 31.3 | 45 / 404 / 1900 | 179.9 / 180.0 | 85 / 1570 |
| D with fallback to A past 60 cm | tracked_vehicle | 2420.5 | 3.00 | - | 68.9 | 5 / 49 / 88 | 51.2 / 179.6 | 29 / 78 |
| D with fallback to A past 60 cm | wheeled_truck_harvester | 17.9 | 3.46 | - | 76.4 | 3 / 45 / 68 | 5.2 / 39.0 | 36 / 69 |
| D with fallback to A past 60 cm | infantry_soldier | 3806.6 | 7.80 | - | 105.8 | 1 / 50 / 94 | 179.9 / 180.0 | 50 / 100 |
| D with fallback to A past 60 cm | team_weapon | 253.0 | 2.35 | - | 49.1 | 7 / 19 / 49 | 1.0 / 157.4 | 22 / 50 |
| D with fallback to A past 60 cm | overall | 6497.9 | 5.79 | - | 89.7 | 1 / 50 / 94 | 179.8 / 180.0 | 49 / 100 |

| Kind | path messages/s | path bytes/s | progress updates/s | progress bytes/s | keyframe bytes/s | moving time on keyframes % | switches to keyframes / back, per moving minute |
| --- | --- | --- | --- | --- | --- | --- | --- |
| tracked_vehicle | 0.172 | 6.9 | 0.56 | 2.8 | 59.2 | 65.4 | 11.2 / 9.4 |
| wheeled_truck_harvester | 0.223 | 8.3 | 0.56 | 2.8 | 65.3 | 61.5 | 20.1 / 10.0 |
| infantry_soldier | 0.312 | 10.8 | 4.82 | 24.1 | 70.8 | 27.7 | 25.6 / 24.0 |
| team_weapon | 0.296 | 7.3 | 0.47 | 2.3 | 39.5 | 84.9 | 10.7 / 6.9 |
| overall | 0.259 | 9.2 | 3.05 | 15.3 | 65.2 | 44.1 | 19.7 / 17.9 |

### Solo

| Variant | Kind | moving unit-s | sends/s | keyframes/s | bytes/s | position error p50 / p95 / max cm | yaw error p95 / max deg | slide p95 / max cm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| D on the polyline, no fallback | tracked_vehicle | 11.9 | 1.01 | - | 7.9 | 22 / 305 / 346 | 164.4 / 179.5 | 38 / 48 |
| D on the polyline, no fallback | wheeled_truck_harvester | 34.8 | 1.06 | - | 8.3 | 545 / 969 / 1017 | 169.9 / 178.9 | 59 / 89 |
| D on the polyline, no fallback | infantry_soldier | 109.2 | 0.91 | - | 7.5 | 11 / 45 / 50 | 0.0 / 94.6 | 42 / 61 |
| D on the polyline, no fallback | team_weapon | 41.9 | 2.19 | - | 12.6 | 3 / 121 / 123 | 180.0 / 180.0 | 120 / 123 |
| D on the polyline, no fallback | overall | 197.8 | 1.21 | - | 8.8 | 21 / 814 / 1017 | 180.0 / 180.0 | 57 / 123 |
| D with fallback to A past 60 cm | tracked_vehicle | 12.0 | 1.67 | - | 25.1 | 8 / 42 / 59 | 164.4 / 179.5 | 40 / 58 |
| D with fallback to A past 60 cm | wheeled_truck_harvester | 37.5 | 3.52 | - | 83.7 | 2 / 28 / 60 | 14.8 / 178.9 | 32 / 60 |
| D with fallback to A past 60 cm | infantry_soldier | 111.5 | 1.09 | - | 10.6 | 10 / 45 / 50 | 0.0 / 94.6 | 42 / 61 |
| D with fallback to A past 60 cm | team_weapon | 42.5 | 6.14 | - | 141.4 | 1 / 3 / 40 | 180.0 / 180.0 | 3 / 46 |
| D with fallback to A past 60 cm | overall | 203.5 | 2.63 | - | 52.2 | 3 / 42 / 60 | 180.0 / 180.0 | 42 / 61 |

| Kind | path messages/s | path bytes/s | progress updates/s | progress bytes/s | keyframe bytes/s | moving time on keyframes % | switches to keyframes / back, per moving minute |
| --- | --- | --- | --- | --- | --- | --- | --- |
| tracked_vehicle | 0.167 | 3.7 | 0.83 | 4.2 | 17.3 | 26.9 | 10.0 / 5.0 |
| wheeled_truck_harvester | 0.160 | 3.5 | 0.43 | 2.1 | 78.0 | 86.2 | 17.6 / 16.0 |
| infantry_soldier | 0.170 | 3.8 | 0.72 | 3.6 | 3.2 | 2.0 | 10.2 / 7.0 |
| team_weapon | 0.094 | 2.1 | 1.13 | 5.6 | 133.7 | 48.5 | 59.3 / 57.9 |
| overall | 0.152 | 3.4 | 0.76 | 3.8 | 45.1 | 28.7 | 21.8 / 19.2 |

### Check of the rebuild against `results.txt`

Mission, replay:

| Kind | moving unit-s | path changes/s | path bytes/s | progress updates/s (tol 50) | lateral p50 / p95 cm | off path 60 % | no path % |
| --- | --- | --- | --- | --- | --- | --- | --- |
| tracked_vehicle | 2420.5 | 0.172 | 6.88 | 0.564 | 91 / 679 | 49.2 | 16.2 |
| wheeled_truck_harvester | 17.9 | 0.223 | 8.26 | 0.558 | 15 / 92 | 10.7 | 50.8 |
| infantry_soldier | 3806.6 | 0.312 | 10.85 | 4.820 | 1 / 156 | 25.2 | 2.5 |
| team_weapon | 253.0 | 0.296 | 7.28 | 0.466 | 0 / 0 | 0.0 | 84.9 |
| overall | 6497.9 | 0.259 | 9.22 | 3.053 | 20 / 404 | 33.1 | 10.9 |

`results.txt` of the same run: tracked 0.161 path changes/s, 6.44 path bytes/s, 0.545 updates/s, lateral 108 / 702
cm, off path 52.4%, no path 16.2%. Soldiers 0.413, 12.83, 4.219, lateral 26 / 238 cm, off path 36.2%, no path
2.5%. Solo tank: 0.167, 3.67, 0.835, lateral 2 / 308, off path 26.9% (replay 0.167, 3.67, 0.834, 0 / 305, 26.0%).

The vehicle numbers agree within about 15%. **The soldier laterals of the replay are too small** (p95 156 against
238 cm; solo 0.3 against 78 cm): a soldier's path does not start where the soldier is, and the first point of a
path is not in the CSV. So D's error for infantry is understated here and its time on the path overstated.

### Reading

- **Without fallback D is not usable for vehicles**: tracked 92 cm median, 678 cm at 95%, 19 m max, facing off by
  100 degrees at 95%, for 15 bytes/s. The solo armoured car on a straight lane: 545 cm median.
- **With fallback, tracked: 69 bytes/s against 84 for A**, of which 59 are the keyframes of the 65% of the time
  spent off the path. Position error 49 cm at 95% (A: 16), max 88; facing 51 degrees at 95% (A: 2.4); 11 switches
  a minute per moving vehicle, each a visible change of how the unit is drawn (slide up to 78 cm).
- Infantry on the mission is again the optimizer: 4.8 progress updates a second.
- Infantry on the solo run, straight lanes: 10.6 bytes/s with fallback, error 45 cm at 95% (the 50 cm tolerance).
  **This is a floor**: the rebuild has these soldiers off their path 2% of the moving time, `results.txt` has
  13.2% (`fallback_pct`), so both the bytes and the error of D are higher in truth. The same holds for every
  infantry row of the D tables.

## 6. Infantry and the optimizer

**How the CSV shows it.** A throttled soldier keeps its position for one or more rows and then jumps, while its
velocity column stays at walking speed. Mission: 27,992 of 37,225 moving soldier rows repeat the position of the
row before. `results.txt`: `tick_throttled_pct` 99.36 (mission), 75.26 (solo) for soldiers, 0 for vehicles.

**Un-throttled stretches.** A row counts as smooth when its step from the row before matches velocity x time
(within 35% or 4 cm); a stretch is ten or more smooth rows in a row, and its first three rows are left out.
Checked against the `throttled=` flag of the solo `trace.txt` (three soldiers): 1,082 of 1,120 moving rows agree
(839 throttled and stepped, 243 neither; 20 + 18 disagree). Smooth share of soldier rows: solo 23%, mission 0.3%.

Solo:

| Variant | Kind | moving unit-s | sends/s | keyframes/s | bytes/s | position error p50 / p95 / max cm | yaw error p95 / max deg | slide p95 / max cm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| A, un-throttled stretches | tracked_vehicle | 11.1 | 1.35 | - | 37.0 | 4 / 16 / 19 | 2.0 / 3.0 | 17 / 19 |
| A, un-throttled stretches | wheeled_truck_harvester | 32.4 | 2.75 | - | 75.2 | 4 / 17 / 19 | 2.0 / 2.9 | 17 / 19 |
| A, un-throttled stretches | infantry_soldier | 22.7 | 0.18 | - | 4.8 | 1 / 8 / 19 | 0.0 / 0.0 | 4 / 19 |
| B, un-throttled stretches | tracked_vehicle | 11.1 | 2.97 | - | 81.4 | 3 / 18 / 20 | 2.5 / 2.9 | 18 / 21 |
| B, un-throttled stretches | wheeled_truck_harvester | 32.4 | 7.40 | - | 202.7 | 1 / 16 / 20 | 1.5 / 2.9 | 16 / 20 |
| B, un-throttled stretches | infantry_soldier | 22.7 | 0.18 | - | 4.8 | 1 / 8 / 19 | 0.0 / 0.0 | 4 / 19 |
| D no fallback, un-throttled stretches | tracked_vehicle | 11.1 | 0.72 | - | 3.6 | 23 / 312 / 346 | 154.4 / 170.7 | - / - |
| D no fallback, un-throttled stretches | wheeled_truck_harvester | 32.4 | 0.74 | - | 3.7 | 588 / 970 / 1017 | 151.7 / 167.5 | - / - |
| D no fallback, un-throttled stretches | infantry_soldier | 22.7 | 0.18 | - | 0.9 | 0 / 26 / 43 | 0.0 / 0.0 | - / - |
| D with fallback, un-throttled stretches | tracked_vehicle | 11.1 | 1.35 | - | 20.9 | 8 / 45 / 59 | 2.2 / 170.7 | 41 / 58 |
| D with fallback, un-throttled stretches | wheeled_truck_harvester | 32.4 | 2.81 | - | 70.6 | 4 / 27 / 60 | 2.7 / 17.4 | 19 / 60 |
| D with fallback, un-throttled stretches | infantry_soldier | 22.7 | 0.18 | - | 0.9 | 0 / 26 / 43 | 0.0 / 0.0 | 0 / 45 |
| A, all other samples | tracked_vehicle | 0.3 | 9.97 | - | 233.0 | 1 / 1 / 1 | 0.0 / 0.0 | 3 / 3 |
| A, all other samples | wheeled_truck_harvester | 3.4 | 8.06 | - | 191.9 | 1 / 1 / 3 | 2.8 / 2.9 | 6 / 6 |
| A, all other samples | infantry_soldier | 85.9 | 10.17 | - | 274.4 | 1 / 1 / 21 | 0.0 / 2.2 | 2 / 22 |
| A, all other samples | team_weapon | 42.5 | 10.23 | - | 278.6 | 1 / 1 / 30 | 0.0 / 1.3 | 2 / 26 |

Mission:

| Variant | Kind | moving unit-s | sends/s | keyframes/s | bytes/s | position error p50 / p95 / max cm | yaw error p95 / max deg | slide p95 / max cm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| A, un-throttled stretches | tracked_vehicle | 1655.9 | 2.40 | - | 65.4 | 3 / 16 / 20 | 2.4 / 3.0 | 16 / 26 |
| A, un-throttled stretches | wheeled_truck_harvester | 13.2 | 2.43 | - | 65.7 | 2 / 15 / 20 | 2.4 / 2.8 | 15 / 20 |
| A, un-throttled stretches | infantry_soldier | 10.9 | 3.04 | - | 83.1 | 1 / 15 / 19 | 0.5 / 1.1 | 11 / 19 |
| A, un-throttled stretches | team_weapon | 162.7 | 1.27 | - | 34.8 | 8 / 18 / 20 | 0.1 / 0.3 | 18 / 21 |
| B, un-throttled stretches | tracked_vehicle | 1655.9 | 5.10 | - | 171.4 | 1 / 17 / 20 | 2.4 / 3.0 | 17 / 21 |
| B, un-throttled stretches | wheeled_truck_harvester | 13.2 | 2.74 | - | 74.0 | 3 / 15 / 19 | 2.4 / 2.8 | 15 / 20 |
| B, un-throttled stretches | infantry_soldier | 10.9 | 3.77 | - | 149.7 | 1 / 11 / 17 | 0.6 / 2.7 | 9 / 17 |
| B, un-throttled stretches | team_weapon | 162.7 | 1.28 | - | 35.0 | 8 / 18 / 20 | 0.1 / 0.3 | 18 / 21 |
| D no fallback, un-throttled stretches | tracked_vehicle | 1445.5 | 0.89 | - | 7.2 | 114 / 736 / 1900 | 96.3 / 179.3 | - / - |
| D no fallback, un-throttled stretches | wheeled_truck_harvester | 6.8 | 1.03 | - | 5.1 | 30 / 88 / 104 | 5.4 / 6.1 | - / - |
| D no fallback, un-throttled stretches | infantry_soldier | 10.9 | 0.37 | - | 4.4 | 9 / 50 / 60 | 51.7 / 158.5 | - / - |
| D no fallback, un-throttled stretches | team_weapon | 9.1 | 0.99 | - | 10.5 | 0 / 5 / 46 | 0.1 / 0.3 | - / - |
| D with fallback, un-throttled stretches | tracked_vehicle | 1655.9 | 2.13 | - | 53.8 | 6 / 49 / 88 | 36.8 / 179.3 | 24 / 78 |
| D with fallback, un-throttled stretches | wheeled_truck_harvester | 13.2 | 1.90 | - | 44.3 | 7 / 45 / 68 | 4.8 / 5.9 | 36 / 69 |
| D with fallback, un-throttled stretches | infantry_soldier | 10.9 | 0.37 | - | 4.4 | 9 / 50 / 60 | 51.7 / 158.5 | 33 / 50 |
| D with fallback, un-throttled stretches | team_weapon | 162.7 | 1.30 | - | 34.7 | 8 / 18 / 46 | 0.1 / 0.3 | 18 / 49 |
| A, all other samples | tracked_vehicle | 568.4 | 4.93 | - | 125.0 | 1 / 14 / 20 | 2.3 / 3.0 | 15 / 29 |
| A, all other samples | wheeled_truck_harvester | 2.3 | 7.25 | - | 178.1 | 1 / 8 / 11 | 2.7 / 2.9 | 10 / 10 |
| A, all other samples | infantry_soldier | 3793.2 | 9.66 | - | 261.5 | 1 / 1 / 39 | 0.0 / 8.2 | 2 / 40 |
| A, all other samples | team_weapon | 79.8 | 4.46 | - | 112.6 | 1 / 18 / 20 | 0.9 / 3.9 | 18 / 21 |

The D rows of these two tables count only the updates and path messages that fall inside the stretches; a path
message is mostly sent at the start of a leg, outside them. Add the path bytes of section 5 (solo soldiers 3.8
bytes/s) for a fair comparison with A.

**What this says.**
- Solo, un-throttled soldiers on straight lanes, 22.7 unit-seconds: A sends 0.18 predictions and 4.8 bytes per
  second, error 8 cm at 95%. D costs at least the same once the path message is added (0.9 + 3.8; a floor, see
  section 5) with errors up to the 50 cm tolerance. B equals A.
- Mission, un-throttled: 10.9 unit-seconds in total. Nothing can be concluded.
- **A rule run on a fixed clock over a throttled soldier sends every sample** (261 bytes/s, more than E). This is
  a property of the pairing, not of soldiers.
- **A estimate for throttled soldiers, "rule run only when the unit ticked"** (section 4 extras): rows that repeat
  the position are not shown to the rule and not compared. Solo 1.11 sends/s, 27 bytes/s; mission 1.58 sends/s,
  41 bytes/s. This is an upper estimate of an estimate: the moment of a tick is known only to 0.1 s, which at
  walking speed is 40 cm of noise, twice the tolerance. What the client draws between two ticks is then smooth
  while the host's soldier stands and jumps; that difference (a step length) is not in the error columns.

**Not concluded:** what infantry costs in a fight. It needs a recording with soldiers ticked every frame (in view,
or the optimizer off as in spike run 2), or the tick time in the CSV.

## 7. Scaled to a battle

Share of units moving, mission: 13.8% (moving unit-seconds / (197 units x 240 s)); counted per
sample: mean 13.5%, 95% of the time under 29.9%, peak 43.7%. The 197 are the units that moved
at least once. Units that never moved are not in the CSV, so this share is an **upper bound** on the share of
all units: `results.txt` saw 265 units (whether that count includes the 31 squad centres was not checked), which
would give about 10.2%. In the other direction the mission has quiet minutes, so its mean is low for a
fight; the peak column is the better guide there. The Phase 0 scene had 325 of 555 units moving (59%).

KB/s host to one client, 1 KB = 1000 bytes, movement only, mission mix of kinds (59% of the moving time soldiers,
37% tracked):

| Mode (mission mix of kinds) | bytes per moving unit-s | 100 units | 200 units | 400 units | 100 units | 200 units | 400 units | 325 moving units |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| | | **13.8% moving (mission mean)** | | | **43.7% moving (mission peak)** | | | **Phase 0 scene** |
| E naive, 12-byte keyframe every sample | 120.0 | 1.65 | 3.30 | 6.60 | 5.2 | 10.5 | 21.0 | 39.0 |
| E naive with the 27-bit header on every message | 153.8 | 2.12 | 4.23 | 8.46 | 6.7 | 13.4 | 26.8 | 50.0 |
| A as recorded (infantry stepped by the optimizer) | 186.7 | 2.57 | 5.14 | 10.28 | 8.2 | 16.3 | 32.6 | 60.7 |
| A, rule run only when the unit ticked | 57.2 | 0.79 | 1.57 | 3.15 | 2.5 | 5.0 | 10.0 | 18.6 |
| B nav path | 250.6 | 3.45 | 6.90 | 13.79 | 10.9 | 21.9 | 43.8 | 81.4 |
| C pursuit line | 211.7 | 2.91 | 5.83 | 11.65 | 9.2 | 18.5 | 37.0 | 68.8 |
| D with fallback to A, as recorded | 89.7 | 1.23 | 2.47 | 4.94 | 3.9 | 7.8 | 15.7 | 29.2 |

**Budget: 90 KB/s** average (135 peak) is what stock replication needed in the Phase 0 spike for 325 moving units
of 555. Every row is under it at 325 moving units, B only just; A with soldiers judged on their own ticks is at a fifth.
"A as recorded" is dominated by the stepped soldiers and is not a design anyone would ship.

## 8. Caveats

- **Stepped infantry**, section 6. Every infantry and team weapon number outside the un-throttled tables is the
  optimizer's doing.
- **Small samples**: solo tank 12.0 moving seconds (two legs), solo armoured car 37.5, mission wheeled 17.9,
  un-throttled soldiers 22.7 (solo) and 10.9 (mission).
- **Turning on the spot is not in the CSV** (rows exist only above 10 cm/s). `results.txt` counts 48.7
  unit-seconds of it for tracked vehicles on the mission, against 2,424 moving. Its sends are missing from A.
- **The first row after a stop** can come up to 0.1 s after the unit started; standing is assumed until then. The
  error against that assumption (up to 56 cm for tracked, 168 cm for a stepped soldier) is not in the tables.
- **B was given less than a real caller could give**: no turn rate (`MaxTurnRateDegreesPerSecond` 0), no path
  speed. A turn rate would add the turn-in keyframe; it would not move the prediction onto the arc.
- **The reverse flag** of the CSV is the follower's (22.6% of tracked rows); the measurement note says it is stale
  while the hull turns its rear to the target.
- **D's polyline start** is the unit's position, not the path's own first point, and a path first seen part-way
  has its point count estimated from `cur_idx`.
- **Not simulated**: loss, varying latency, resends, the host clock estimate, frames between samples.
- **Height** flattened (section 2).
- The solo run's orders come from the driver: three move orders per leg.

## 9. Recommendation

| Kind | Mode | Why |
| --- | --- | --- |
| Tracked vehicle | **A: send rule, velocity only, no path** | Cheapest keyframe variant (84 bytes/s; B 180, C 150). D needs the fallback 65% of the time and buys 17% for three times the error and a wrong facing. |
| Wheeled / truck / harvester | **A** | Same picture on the solo car (A 90, B/C 203, D with fallback 84 with 86% of the time on keyframes). Thin data: one car, plus 18 s on the mission. |
| Infantry soldier | **A, with the rule run when the soldier's movement ticks** (or on soldiers the host ticks every frame) | Un-throttled on straight lanes A is 5 bytes/s at under 20 cm; D is no cheaper there (its figure is a floor) and less exact (26 to 45 cm at 95% against 8). The mission says nothing about soldiers. The un-throttled recording is in section 11. |

For all kinds: do not give the rule the navigation path as `PathPointsAhead` for vehicles; do not build D before
an un-throttled infantry recording shows a case for it; if vehicle bytes matter, widen the tolerances (40 cm / 6
degrees: 58 bytes/s) or pass the physics turn rate (75 bytes/s) before anything else.

## 10. Could not be determined

- Infantry cost on the mission, for any variant (throttling).
- The cost of vehicles turning on the spot (not recorded).
- B with a real turn rate and path speed; B with the unit's true path start.
- D's true error for soldiers (path start unknown); D with a turn-rate-limited facing.
- Bytes for unit ids, acknowledgements and resends; behaviour under loss and jitter.
- Wheeled vehicles in a fight; team weapons while pushed (85% of their moving time has no path).
- Whether the tanks' constant turning on this mission is typical of other maps.

## 11. Infantry, un-throttled, in a fight (pa_drive2)

Added 2026-12-17, same method and scripts (`replay/d2.py`, `sq.py`, `drive2.py` in the session scratch folder).
Offline only. Data: `Saved/Multiplayer/pa_drive2/motion.csv`, the driver scenario on the small test map, 180 s,
32 soldiers, 305.7 moving unit-seconds (`results.txt`: 306.6). 20 of 3,101 moving soldier rows repeat the position
of the row before, so the optimizer plays no part here.

### Short answer

- **D as designed is no cheaper than A** for infantry in this fight: 62 against 60 bytes per moving
  soldier-second with both at 50 cm / 10 degrees (69 against 74 with the keyframes at 20 cm / 3 degrees).
- **D with every saving applied is about a quarter to a third cheaper than A**: path re-sent only when its points
  changed, one path message per squad, fallback to A. About 43 against 60 bytes/s at 50 cm / 10 degrees, about 50
  against 74 with the keyframes at the default tolerance. The squad figure is a floor.
- **What that buys:** 16 to 25 bytes/s per moving soldier, 1.6 to 2.5 KB/s for 100 moving soldiers, against a
  90 KB/s budget. **What it costs:** a second movement mode on the client, 22 changes of mode per moving
  soldier-minute, a path cache with ids, a squad offset that is not exact at corners, 45 cm error at 95% where A
  at 20 cm has 12, and A is still needed for 30% of the moving time.
- **Recommendation: A for infantry now.** D-per-squad is a real but small saving; build it only if infantry
  bandwidth turns out to matter, and then only in the per-squad, changed-only form.
- 27% of A's bytes go to moves without a path and 18% to moves under 5 m (26% of the moving time together);
  D does nothing for the first.

### The path start, fixed

The first point of a path is not in the CSV. Starting the polyline at the soldier's own position (section 5) is
wrong for soldiers: it gives lateral p95 10 cm and 0% of the time over 60 cm, where `results.txt` has 322 cm and
17.4%. Using the position of the row before changes nothing (p95 29 cm).

What works: a squad's soldiers get offset copies of the first soldier's path, so a copy starts at **the first
soldier's start plus the soldier's offset**, not where the soldier stands. Rebuilt like this:
- the first soldier of a squad is the soldier whose path points equal those of a `squad_centre` row (that row
  carries the first soldier's path) in the same sample or up to two samples either side;
- the other members are soldiers that get a new path in that same sample with the same number of points and a
  goal within 7 m of the first soldier's goal;
- a member's path start = the first soldier's position in that row + (member's goal - first soldier's goal).
  All other paths start at the soldier's own position.

37 groups cover 111 of the 225 path changes visible in the CSV.

| | lateral p50 / p95 cm | off path 30 / 60 / 120 % of moving time | progress updates/s (tol 25 / 50 / 100) |
| --- | --- | --- | --- |
| `results.txt` | 4 / 322 | 24.9 / 17.4 / 11.0 | 1.66 / 1.45 / 1.36 |
| replay, own position as start | 0 / 10 | 0.1 / 0.0 / 0.0 | - |
| replay, squad offset start | 0 / 266 | 19.8 / 14.2 / 8.1 | 1.26 / 1.00 / 0.91 |

The rebuild now explains about four fifths of the off-path time. What is left (14.2% against 17.4% over 60 cm)
means D's fallback share and bytes below are still slightly low, by roughly 3 points of fallback time. The
update rate is lower than measured by 0.45/s, which is the rate of path changes the CSV cannot show (next
paragraph): the measurement counts an update at each of them.

### Path changes: the driver's and the game's own

`results.txt`: 1.19 path changes per moving second = 365. Of these 148 are first paths (the unit had none) and
217 replace a path; 159 (0.52/s) are in place; 72.8% of the replacements keep the goal (158) and 60.8% of the
points of a replacement are points of the old path's remainder. So **about 43% of all path changes are the
game re-planning to the same goal**, and the rest (207, 0.68/s) are new goals: the driver's orders (57 orders,
three moves each, for 10 units of which 9 are squads) and the game's own combat moves, which the file does not
tell apart.

The CSV shows 225 of the 365 (0.74/s): a path change that comes out with the same remaining points at the same
index is invisible in it. Of the 217 replacements 94 are visible, 37 of them with the same goal; the 123 that are
not visible must keep the goal too (37 + 123 = 160 against the measured 158). These unseen changes are the ones a
"send only when changed" rule skips; that they change nothing the client needs is an inference from the CSV, so
the 18.5 bytes/s below is a floor. Of the visible 225: 7 have the old remainder at another index, 68 are paths
shorter than 5 m.

A rough split of the new goals: the goals of the visible path changes fall into 32 clusters (within 3.2 m, the
formation spread). The four largest hold 130 of the 225 (one is the driver's anchor); the driver has 8 waypoints
and logs no per-order lines, so "about 60% driver waypoints, about 40% the game's own moves" is an estimate, not a
count.

### Results, infantry_soldier

Bytes and sends per moving unit-second. Facing for D: along the segment, turned at once.

| Variant | sends/s | bytes/s | position error p50 / p95 / max cm | facing error p95 / max deg | slide p95 / max cm | moving time on keyframes % | switches to keyframes / back per moving minute |
| --- | --- | --- | --- | --- | --- | --- | --- |
| A velocity only, 20 cm / 3 deg | 3.07 | 74.4 | 1 / 12 / 40 | 0.0 / 7.6 | 11 / 40 | 100 | - |
| A, 20 cm / 10 deg | 3.01 | 72.8 | 1 / 12 / 40 | 0.1 / 9.7 | - | 100 | - |
| A, 40 cm / 10 deg | 2.73 | 65.2 | 1 / 26 / 40 | 0.6 / 10.0 | - | 100 | - |
| A, 50 cm / 10 deg | 2.51 | 59.9 | 1 / 37 / 50 | 0.8 / 10.0 | - | 100 | - |
| B nav path, yaw along path | 3.13 | 82.4 | 1 / 13 / 40 | 0.6 / 7.6 | 10 / 40 | 100 | - |
| B2 nav path, yaw by rate | 3.05 | 78.7 | 1 / 13 / 40 | 0.0 / 7.6 | 11 / 40 | 100 | - |
| D no fallback, tol 25 | 3.00 | 33.2 | 4 / 287 / 1774 | 41.7 / 176.6 | 28 / 879 | 0 | - |
| D no fallback, tol 50 | 2.44 | 30.4 | 5 / 296 / 1774 | 41.7 / 176.6 | 43 / 850 | 0 | - |
| D no fallback, tol 100 | 2.25 | 29.5 | 6 / 302 / 1774 | 42.1 / 176.6 | 53 / 850 | 0 | - |
| D + fallback to A, tol 25 | 3.46 | 56.3 | 1 / 34 / 60 | 9.3 / 176.6 | 19 / 62 | 30.4 | 22.0 / 18.6 |
| D + fallback to A, tol 50 | 3.20 | 55.0 | 1 / 45 / 70 | 9.4 / 176.6 | 27 / 62 | 30.4 | 22.0 / 18.6 |
| D + fallback to A, tol 100 | 3.11 | 54.5 | 1 / 58 / 110 | 10.0 / 176.6 | 38 / 98 | 30.4 | 22.0 / 18.6 |

The D rows count the 225 path messages the CSV shows (19.0 bytes/s), and their fallback keyframes run at the
default 20 cm / 3 degrees. "D no fallback" is per second with a path and covers nothing of the 49.3 unit-seconds
(16%) moved without one. Its max of 1,774 cm is above the measured largest lateral (1,494 cm): at least one
squad-offset start is wrong.

D with fallback at progress tolerance 50, by part and by how the path is sent. Two columns for the keyframe
part: at the default tolerance, and at 50 cm / 10 degrees so that D and A are compared at the same tolerance.

| How the path is sent | path bytes/s | progress bytes/s | keyframes at 20 cm / 3 deg | total | keyframes at 50 cm / 10 deg | total |
| --- | --- | --- | --- | --- | --- | --- |
| At every path change, as the design says (`results.txt`: 365 changes, 1.45 updates/s) | 30.3 | 7.2 | 31.0 | **68.5** | 24.8 | **62.3** |
| Only when the points differ from the old path's remainder | 18.5 | 4.9 | 31.0 | **54.4** | 24.8 | **48.2** |
| The same, once per squad + 4 bytes per further soldier (37 groups found) | 13.7 | 4.9 | 31.0 | **about 50** | 24.8 | **about 43** |
| The same, loose grouping (same sample, same point count, goals within 7 m) | 12.6 | 4.9 | 31.0 | **about 49** | 24.8 | **about 42** |
| A alone, for comparison | - | - | 74.4 | **74.4** | 59.9 | **59.9** |

Position error of D with fallback: 1 / 45 / 70 cm (p50 / p95 / max) with the keyframes at 20 cm, 1 / 46 / 70 at
50 cm.

- The tolerance hardly matters for the bytes (56.3 / 55.0 / 54.5): progress updates are 5 of the 55. It sets the
  error.
- **Per squad is a floor.** The copies are not exact: in the 8 groups with more than one path point the members'
  inner points differ from "first soldier's point + goal offset" by 78 cm (median) to 150 cm. A client that draws
  the offset copy is off by that at corners, or the host sends those points per soldier. Not simulated.
- A's sends: yaw 396, position 372, stopped 87, running out 46, first 37. A wider yaw tolerance alone buys 2%;
  the yaw sends come with turns that also move the soldier off the line.
- B is worse than A here too (82 against 74): the soldier does not start on the line of its path.

### Walking on an order against combat and cover moves

Split by what the soldier is doing in each row: on a path that was at least 5 m long when it was given
("order"), on a shorter path ("short move"), or moving without a path (coasting after arrival 11%, the rest
pushed or animation-driven moves, often with zero velocity in the CSV while the position jumps).

| Part | moving time | A bytes/s at 20 cm / 3 deg | D + fallback, changed-only, per soldier | A at 50 cm / 10 deg | D + fallback at 50 cm / 10 deg | of which path |
| --- | --- | --- | --- | --- | --- | --- |
| Order, path 5 m or longer | 227.6 s (74%) | 54.8 | 35.2 | 43.7 | 33.1 | 17.9 |
| Short move, path under 5 m | 28.8 s (10%) | 142.9 | 85.8 | 123.0 | 82.9 | 54.3 |
| No path | 49.3 s (16%) | 124.9 | 124.6 | 97.6 | 97.3 | 0 |

The no-path row carries more than its motion: 171 of the stop rows fall in it, so the stop sends of soldiers that
arrived are booked there (79 of its 326 sends at the default tolerance). Its rows with zero velocity and a moving
position are not an artefact that inflates A: with the velocity taken from the steps instead, A rises from 74 to
83 bytes/s (206 rows changed). These moves are jerky as recorded.

D helps where the soldier walks an order: 35 against 55 bytes/s, about 30 with the path per squad (33 and about
28 against 44 at 50 cm / 10 degrees). The orders here
are short (path length median 10 m, a quarter under 4 m; the driver gives a new 3-waypoint order every 20 to 30
s), so both A (start, speed-up, stop) and D (a path message) pay their fixed cost every few seconds. On the long
straight walk of the solo run A was at 5 bytes/s.

### Vehicles in this file

No contradiction with the mission. Tracked (101.7 moving s): A 80.9, B 122.2, C 118.4 bytes/s. Wheeled (153.6 s):
A 68.6, B 178.9, C 169.1.

### Recommendation for infantry

**A now. D only as a later saving, and then per squad with changed paths only.** The numbers, per moving
soldier-second in this fight:

| | bytes/s, keyframes at 20 cm / 3 deg | bytes/s, keyframes at 50 cm / 10 deg | position error p95 / max cm |
| --- | --- | --- | --- |
| A | 74 | 60 | 12 / 40 and 37 / 50 |
| D per soldier, as designed, + fallback | 69 | 62 | 45 / 70 |
| D per soldier, changed paths only, + fallback | 54 | 48 | 45 / 70 |
| D per squad, changed paths only, + fallback | about 50 (floor) | about 43 (floor) | 45 / 70 or more |

- As designed, D is not cheaper than A.
- With both savings D-per-squad is 28% under A at the same tolerance and 33% under A at the default one: 16 to 25
  bytes/s per moving soldier, 1.6 to 2.5 KB/s for 100 moving soldiers of a 90 KB/s budget.
- The true saving is smaller than that: the squad copy is not exact at corners, and the rebuild still has less
  off-path time than the measurement (14.2% against 17.4%).
- It costs a second movement mode on the client, 22 changes of mode per moving soldier-minute, a path cache with
  ids, and A stays in use for 30% of the time.
- The owner's suspicion is right in direction: path plus progress does help infantry where it does not help
  vehicles. The size of the help is what argues for A first.

### Still unknown

- Long marches under fire on a real map: the driver's orders are short and frequent. Longer legs lower both A and
  D; which falls faster was not measured (on the solo lanes A already costs 5 bytes/s).
- How many of the new-goal path changes are the driver's and how many the game's.
- The true off-path share: the rebuild gives 14.2% over 60 cm, the measurement 17.4%.
- D-per-squad's real error at corners and the bytes to correct it.
- D with a turn-rate-limited facing; loss, jitter, unit ids and acknowledgements, as before.
- 306 moving unit-seconds of 32 soldiers on one small map is one sample.
