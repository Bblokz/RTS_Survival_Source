# Towed guns with physics: how it works and how to convert a gun

Pilot: the 53-K (`SK_TW_53K`). Code: `RTS_Survival/Units/TeamWeapons/TowPhysics/`. Tools and data: this folder.

## What it does

A towed gun used to be glued to the truck and rocked by a made-up sway: tyres floated or sank, and the wheels turned at a
fixed rate or not at all. A gun with **carriage data** is now a small rigid body:

- Its tow eye sits on the hook of the truck (a ball joint). Everything else follows from weight, tyres and ground.
- Every tyre is a spring against the ground below it, with grip sideways and little resistance forwards. So the gun trails
  through a turn, leans on a slope, dips into a crater and lands again.
- The trail comes to rest against the truck at 65 degrees and eases into that stop. Up and down
  it stops at 50 degrees: a gun that hung straight down from a truck on a crater wall swung round and turned over. In reverse the crew keeps it straight; a
  real trailer would fold up.
- Wheels turn by the distance they really roll and move up and down to touch the ground. This also holds when the crew
  pushes the gun, so the old fixed-rate wheel animation is off for these guns.

Decisions that you can overrule:

- **The truck does not feel the gun.** Speed, paths and avoidance of the truck are exactly as before.
- **A gun on a hook is no ground.** Trucks find the ground with the landscape trace, and guns answer that trace. The trails of
  the leFH 18 reach below its truck, so the truck stood on them and was thrown into the air. From the moment it is hooked on
  (`StartTow`) until it is let go, no part of the gun answers that trace, also after a change of owner (`OnGunCollisionReset`).
- **Gravity on the gun is three times the real one.** Vehicles here follow the ground and never fly. With real gravity a
  light gun behind a fast truck jumped more than a metre over craters.
- Every PC works it out for itself from the movement of the truck. Nothing extra goes over the network.

`RTS.TowPhysics 0` in the console brings the old towing back, to compare. `RTS.TowPhysics.Trace 1` writes every gun to the log.
A mesh without carriage data keeps the old sway. Pits and bunkers that use the same mesh do not read the data.

## Code

| Part | Job |
|---|---|
| `UTowedCarriageData` | Asset user data on the skeletal mesh: wheels, tow eye, centre of mass, size, tuning |
| `FTowedCarriageSolver` | The rigid body; plain C++, unit tested (`RTS.TowPhysics.*`) |
| `UTowedCarriageComponent` | Created by `ATeamWeapon` when its mesh has the data: finds hook and ground, places the gun, turns the wheels |
| `FTeamWeaponAnimProxy` | Puts the wheel bones in place after the animation graph |

## Data of one gun: `guns/<mesh>.json`

All positions are in **mesh space with the trails packed**, in the units of the mesh. The gun looks along +X, so its trail and
the truck are at -X. Left is -Y, right is +Y, ground is near z = 0.

| Field | Meaning |
|---|---|
| `axles[].left_bone`, `right_bone` | The two wheel bones. Only the wheel may hang on them |
| `left_centre`, `right_centre` | Middle of the wheel, fitted to its vertices. **Not** the bone position: that can be off by centimetres |
| `radius` | Outside of the tyre |
| `track_thickness` | Only on tracks: what lies between road wheel and ground |
| `role` | `Fixed`; `Steered` for the front axle of a wagon (the one nearest the truck); `Roller` turns with the way but does not spring |
| `carries_weight` | Stands on the ground |
| `tow_eye` | Middle of the ring or hook at the end of the closed trails, on the beams and not on a lifting handle above them: the spades must hang clear of the ground, `check_gun.py` works that out |
| `centre_of_mass` | See below |
| `hull_size` | Box with the weight in it: without the thin ends of barrel and trails |
| `drawbar_play` | 0 for one axle. For a wagon, how far (cm) its drawbar eye moves up and down by itself: 25 |
| `tuning` | Only fields that must differ from the defaults in `FTowedCarriageTuning`, in snake_case, with the reason in your report |

Centre of mass: on one axle, 5 to 15 % of the way from the axle to the tow eye, so the trail rests on the hook. Up: about 1.1 to
1.3 wheel radii for a field gun, less for a low carriage, never above 0.62 of the track width. Halfway a wagon.

## Kinds of carriage

1. **One axle**: nearly all guns and the mortars on wheels.
2. **Wagon, two axles** (Flak 88): both axles carry, the one nearest the truck is `Steered`, `drawbar_play` 25.
3. **Tracks** (B-4): the road wheels are the carrying axles, role `Roller` (they turn, the bogies keep their place). Drive,
   idler and return wheels are `Roller` with `carries_weight` false. The solver takes at most eight carrying axles.
4. **Wheels that are part of the body** (Maxim): first give the wheels bones of their own; see the brief.
5. **No wheels** (Bofors): a carriage of its own that is only there while towed. The gun's JSON names the mesh of that carriage
   (`import_carriage.py` brings it in) and how high the gun stands on it; the wheels are data on the carriage mesh.

## Steps

```
python measure_gun.py SK_X          # first draft (--force to replace)
python picture.py SK_X              # Saved/TowFleet/pictures/SK_X.png: side view above, top view below
python check_gun.py SK_X            # must print no FAIL
bash set_carriage.sh SK_X           # writes it into the mesh (QA only; backs the mesh up first)
bash tow_test.sh x 1 Tank_Sdkfz250:Squad_X   # flat ground and hills (QA only)
bash net.sh x Squad_X               # host and guest over craters (QA only)
```

`Saved/TowFleet/facts/SK_X.json` holds the vertices and bones, `Saved/TowFleet/poses.json` the packed pose; `posed.py` puts both
together. Look at the picture: the green circle must cover the tyre exactly and the red dot must sit where the hook goes.

## When is a gun good

| Check | Limit |
|---|---|
| Turns over, on any ground | never (`jumps.py`: largest roll below 45) |
| Tyre more than 5 cm off the ground or sunk in, while driving | at most 5 % of the time, flat and hills |
| Turned angle of the wheels against the way they went | 0.95 to 1.05 |
| Tow eye on the hook | always |
| Stopped gun | stands still |
| Detach, deploy, push by the crew, hook on again | still pass |

Measured on the 53-K behind an SdKfz 250 (2026-12-29):

| | Old towing | Carriage physics |
|---|---|---|
| Tyre more than 5 cm off the ground, flat / hills | 48 % / 44 % | 0 % / 0 % |
| Wheel turned per way rolled | 0.00 | 0.99 |
| Craters of half a metre at 37 km/h | not measured | one wheel up to 50 to 75 cm in the air for 0.7 s, lands again |

## All guns (2026-12-29, behind an SdKfz 250, `fleet_test.sh`)

| Gun | Tyre more than 5 cm off, flat / hills | Rolled | Note |
|---|---|---|---|
| 53-K, PaK 38, PaK 40, ZiS-3, M-30, ML-20, BS-3, sFH 18, Mörser, Nebelwerfer | 0 % / 0 % | 0.98 to 1.00 | |
| 120 mm mortar, both 80 mm mortars | 0 % / 0 % | 0.99 to 1.00 | The Soviet ones hang on the hook by the muzzle. German one: flat ground only |
| Flak 37 (3.7 cm) | 0 % / 0 % | 0.99 to 1.00 | Very short drawbar: nods up to 45 degrees when the truck brakes or turns |
| Flak 88 | 0 % / 4 to 5 % | 1.01 to 1.04 | |
| leFH 18 | 0 % / 0 % | 1.00 | **Data not saved in the mesh yet** (file held): tested with the data loaded from a file; run `finish_lefh.sh`. Leans up to 49 degrees on hills in 4 of 15 runs |
| Bofors | 0 % / 1 to 2 % | 1.00 | The three checks on its crew while pushed also fail with the old towing |
| Maxim | 1 % / 5 % | 0.99 | 92 cm from hook to axle; `max_lean_degrees` 10, `max_pitch_degrees` 65 |
| B-4 | 7 to 8 % / 20 % | 0.90 to 1.00 | One stiff track unit of four road wheels: it bridges dips, the end wheels hang free |

Not converted: the fuel trailer of the Infernus keeps its own code. The ZiS 57 mm has no Blueprint.

On the machine of a guest nobody tells the gun that it is towed; `UTowedCarriageComponent` finds that out from the truck it hangs on.

## The build for these tests

`own_build.sh` builds in `V:/RR_TowBuild`: a copy of the source with a junction to the real `Content`, so that half finished work
in the shared folder cannot stop the tests. All test scripts use it (`TOW_PROJECT` for another folder). Take the junction away
(`rmdir V:/RR_TowBuild/Content`) before you ever delete that folder, or the real Content goes with it.

Truck tests: `trucks.sh evasion|perf <label> [Squad_X]`. It must print `guns on the hook: 12` (or 128); without that line nothing
was towed. In matches and truck tests, guns out of sight show `rolled=0.00` and stale tyre gaps: `URTSOptimizer` stops the
animation of what the camera does not see. Read `jumps.py` there, it looks at the solver.

## Traps

- The Animation Blueprint may pose a bone differently from the packed animation: the barrel of the 120 mm mortar lies 11 degrees
  lower in game. Look at pictures of the hook in game (`tow_test.sh` without `NULL=1`), not only at `picture.py`.
- A centre of mass that is high for the track makes a gun tip in turns. The solver lets the tyres slide before that
  (`LimitGripForStability`).

- Measure in the **packed** pose. Several packed animations scale or move the whole gun (ZiS-3: twice the size), and wheel bones of
  the PaK 38 stand elsewhere in the reference pose.
- A vertex far out on one side makes a "largest minus smallest" radius wrong (Mörser: 60 instead of 65). Trust the outermost
  vertex seen from a well fitted centre and the wobble check.
- The middle between the two trail ends is the tow eye only when the trails are closed. A stray vertex can pull the draft away
  from the real hook (120 mm mortar).
- A gun that passes once can still fail one run in three: spawning with the gun on the hook takes a long frame, and what happens in
  it depends on its length. Repeat a new gun at least ten times and look at the first `RTS_TOW` line (`hook_up` near zero).
- After unhooking, a pushed gun could stop 15 m short and say it had arrived. The navigation renews its route all the time, with
  fewer points after a corner is passed, and `UTeamWeaponMover` kept counting in the old list. `FollowRenewedPath` finds the place
  again. All pushed guns use this code. It showed up with the new towing (3 of 4 runs, never with the old), because the gun now
  stops somewhere else. Not tested around the corners of buildings.
- A crew can let go of its gun while the truck is on its way. The truck hooked it up all the same, stiff and for good. It now leaves
  a gun without a crew behind (`ATankMaster::GetTowTargetData`; test with `-TWQualityTowLoseCrew` after `tow_test.sh`).
- A gun at rest must still be placed each frame: on the machine of a guest something else moves it, and an axle sank 15 cm.
- Known on hills: `retow_drive_no_jitter` fails (131 to 143 against 120 degrees per second) for both 80 mm mortars, the Maxim and
  mostly the Flak 37. They are light and short, and swing fast.

## Cost and avoidance (measured 2026-12-29)

- DebugGame, not optimised, 128 guns at once: 44 microseconds per frame for a towed 53-K, 146 for the B-4. Nothing when not towed.
- 12 trucks with 12 guns at three places: no overlaps. Time lost standing still 870 s without guns, 1159 s with the old towing,
  1040 s with this one.
