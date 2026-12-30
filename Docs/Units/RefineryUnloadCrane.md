# Refinery unload crane (knuckle boom)

The Strike Division refinery (Opel Blitz) unloads harvesters with a knuckle-boom loader on a portal over the truck nose.
A harvester reverses into the single bay in front of the nose. The boom picks the radixite out of its hopper, slews
round the open +Y side (folding up on the way), and drops it onto the truck bed, where the bed's storage-level mesh fills
as before. A "+ amount" pop-up shows over the bed on every landed load.

It reuses the HQ crane's station logic (`Docs/Units/HQUnloadCrane.md`): bay reservation, reverse-in, chunked crediting,
and what happens when the harvester leaves or the refinery packs up are all the same.

Design history: `_AssetSource/RefineryUnloadCrane/`. A rail round (`build_refinery_monorail.py`) was rejected, then six
nose cranes (`build_nose_cranes.py`); option 4, the knuckle loader, was picked on 2026-11-24.

## Twin cranes ("Zwilling", concept B, live since 2026-12-21)

The refinery now has **two bays** side by side in front of the nose, each with its own crane. The owner picked this from
four two-crane concepts (`Saved/Concepts/RefineryTwoBays/`). `Ger_Refinery_Truck` uses `BP_RefineryTwinUnloadStation`
(`ARefineryTwinCraneUnloadStation`, child of the knuckle station). To go back to one bay, run
`Source/Tools/UnloadStation/ue_hook_refinery_crane.py`, which hooks `BP_RefineryUnloadStation` again.

| | Bay 0 (-Y) | Bay 1 (+Y) |
|---|---|---|
| Crane | knuckle boom, the built portal and rig as below | level-luffing pedestal crane (Wippdrehkran) |
| Hopper (pick point) | (611, -255) | (611, 281) |
| Drop | bin socket (-176, 13) | (-290, 13), 1.14 m behind it on the bed (`bUseDropPoint`) |
| Tip / beak height | 500 | 800 (`RailHeightOffset` 300; 250 touches the knuckle) |
| Winch | `HoistSpeed` | 1.9x (`HoistSpeedMultiplier`): full unload 17.6 s against the knuckle's 17.4 s |
| Run on the shared rail | along, 0 -> 1264 cm | against, 2454 -> 1388 cm |
| Park | 630 cm out (folded over the cab) | 530 cm out (jib over the nose) |

- **One rail, two cranes.** The rail is the knuckle's tip path (hopper -> pulled in over the gap between the bays -> the
  old path through +Y -> bed), joined to the luffing beak's path (bed -> slewing over the nose -> hopper 2). The runs do
  not overlap. `FUnloadBaySettings` gained `bUseDropPoint` / `DropPoint` (a bay's own stop when two cranes share a bin)
  `RailHeightOffset` (that bay's trolley rides higher; `GetTravelHeadZ(BayIndex)` includes it) and
  `HoistSpeedMultiplier` (the raised grab hoists about 3.5x as far per trip; at 1x and 4 m the luffing bay took 27.7 s
  against the knuckle's 17.4 s).
- **Luffing rig.** The pedestal stands at (420, 620), outside the front-right corner of the sandbag wall. The house
  slews on its ring at 318. The boom (6.5 m, foot pin at house (70, 100)) luffs, and the jib (3.8 m to the beak, 1.7 m
  tail) keeps the beak level. A two-link solve (elbow up) poses both, and the tie rod is stretched from the A-frame apex
  (-70, 430) to the jib tail. Meshes: `SM_RefTwin_Luff*` from `_AssetSource/RefineryUnloadCrane/build_twin_cranes.py`.
  The C++ rig numbers mirror that script: change them in both.
- **Clearances.** `build_twin_cranes.py -- dense` sweeps both cranes, 97 poses each, against the refinery mesh, both
  docked harvesters, the portal and the pedestal. It also checks all 97 x 97 knuckle/luffing pose pairs against each
  other. Nothing touches at a 3 m beak offset; at 2.5 m the jibs touch. The knuckle's existing rams cover the new path (lengths 129-180 cm against 153-180 before).
- **Waiting.** With both bays taken, a third harvester waits at the overflow point (1000, -1050) and docks in the first
  bay that frees up (the HQ's FIFO queue).
- **Throughput.** Two bays unload at once, so the refinery takes radixite in twice as fast as with one crane, on top of
  the 2x refinery unload speed (`RefineryUnloadSpeedMultiplier`). This is not rebalanced; see `Docs/Balance`.
- **Not done.** The pedestal has no collision and no nav effect, like the cranes. It stands outside the building
  footprint, so units can drive through it. There is no folded transport pose.

## Pieces

| What | Where |
|---|---|
| Station actor | `RTS_Survival/Resources/UnloadStation/KnuckleCraneUnloadStation` (`AKnuckleCraneUnloadStation`, child of `AResourceUnloadStation`) |
| Overflow point | `AResourceUnloadStation::bUseOverflowDropOffPoint` / `OverflowDropOffPoint`, read by `UResourceDropOff::GetDropOffLocationNotThreadSafe` |
| Meshes + Blueprint | `/Game/.../ChildBlueprints/GerEco/OpelBlitz_Ref/UnloadCrane/` (`SM_RefUnload_*`, `BP_RefineryUnloadStation`); rope, grab, jaws, crystal and ingot are the HQ's `SM_HQUnload_*` |
| Model, clash sweep, renders, FBX export | `_AssetSource/RefineryUnloadCrane/build_knuckle_crane.py` (`-- render export`) |
| Import + hook-up | `Source/Tools/UnloadStation/ue_import_refinery_crane.py` (headless, DebugGame) |
| Metal | `M_RefineryCrane_TankMetal`: the refinery tanks' metal (`M_OilTanks3` textures, mirror-tiled from one clean patch, no danger labels). `ue_make_refinery_crane_metal.py` creates it, `ue_apply_refinery_crane_metal.py` puts it on both cranes and on the refinery's own grab head and jaws (`SM_RefUnload_GrabHead`, `SM_RefUnload_Jaw`). The rope keeps its own steel. The HQ crane and the metal depot elevator use the same metal (`ue_apply_tank_metal_hq_depot.py`) |
| Camo + team colour | Panther II camo with team bands on the portal, turret, booms, pedestal, house and jib (`MI_CraneCamo_*`, `MI_CraneTeam_*`): `Source/Tools/UnloadStation/ue_panther_camo_cranes.py`; grab heads: `ue_team_color_cranes.py`. See `Docs/Rendering/TeamColorShaders.md` "Unload cranes" |
| Twin station | `RefineryTwinCraneUnloadStation` (`ARefineryTwinCraneUnloadStation`), `BP_RefineryTwinUnloadStation`, `SM_RefTwin_Luff*`; model + sweep `_AssetSource/RefineryUnloadCrane/build_twin_cranes.py` (`-- render export`); import `Source/Tools/UnloadStation/ue_import_refinery_twin_cranes.py` |
| Test | `UnloadStationTestSubsystem` with `-UnloadStationValidate -UnloadStationTruck=Refinery` |

## How it works

- **The boom tip is the trolley.** The station's rail is an open spline, the path the tip follows: from the hopper
  (611, 13) round the slew pivot (220, 13) through the +Y side to the bed (-176, 13), at tip height 500. The path pulls in
  to 2.55 m reach halfway, so the boom folds up while it slews. Rope, grab, jaws and payload hang from the tip exactly as
  from the HQ trolley.
- **Rig.** Every tick the turret yaws towards the tip, then a two-link solve (knuckle up) places boom 1 (2.2 m, shoulder
  pin 4.3 m up) and boom 2 (3.0 m). Each ram's cylinder sits on its eye and points at the rod's eye, and the rod points
  back, so the pair telescopes. The rig numbers live in both the C++ defaults and `build_knuckle_crane.py`; change them
  in both.
- **Bay and overflow.** (One-bay station; the twin station keeps the overflow point as its waiting spot.) The one bay sits on the old drop-off point, so a harvester that finds the bay taken would drive
  into the docked one. The station therefore has an overflow point at (1000, -1050), on the side the boom never swings
  over, and the drop-off hands that out as its drop-off location. Since 2026-12-06 that harvester waits there with its
  cargo on board until the bay is free, then docks (see "Waiting for a bay" in HQUnloadCrane.md); nothing unloads
  instantly there. The path follower stops up to about 4.6 m short of the point (acceptance plus agent
  radius), which is why the point is 11 m from the docked hull instead of right beside the bay, and why
  `UHarvester::OnMoveToDropOffFinished` counts a successful path to an overflow point as arrived (its 3D 2.5 m check
  would fail and send the harvester to the backup spot, which can lie in the bay).
- **Cargo.** The refinery only has a radixite bin (socket `Radixite` on the bed). Since 2026-12-06 it refuses metal:
  metal harvesters go to the HQ or a metal depot instead (see "Refused cargo" in HQUnloadCrane.md).
- **Idle.** The boom waits halfway along the path, folded up over the open side.

## Tuning (BP_RefineryUnloadStation / C++ defaults)

`TrolleySpeed` 460 cm/s along the 10.7 m tip path (a slew of about 3 s each way), `HoistSpeed` 190 cm/s, three trips per
unload, `DropHeadAboveBin` 150. The speed was raised from 260 (about 50 s per unload) on 2026-11-24 so a full unload
takes about as long as at the HQ (about 37 s from docking to the last load). No balance numbers changed; see
`Docs/Balance` before touching harvest numbers.

## Clearances

`build_knuckle_crane.py` checks the whole slew path every 1/24 of its length: booms, rams, rope, grab and a hanging load
against the refinery mesh, the docked Pz IV harvester and the portal. Nothing touches. The turret only sits on its own
slew ring. The portal legs stand at (228, -142) and (228, 165), beside the hood, in front of the sandbag wall's gap.

## Headless test

```bash
MSYS_NO_PATHCONV=1 UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -unattended -nosound -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -UnloadStationValidate -UnloadStationTruck=Refinery -abslog=<file>
```

Since the twin cranes (2026-12-21) this runs the HQ's two-bay case with radixite only. Three harvesters carry a third
of the refinery's free storage each. Two dock at once and the knuckle and the luffing crane unload them together; the
third waits at the overflow point and docks in the first bay that frees up. Both rigs grab over their hopper and
release over their own drop point; metal is refused; the cargo is credited exactly; then the pack-up check. Passed
2026-12-21 (113 checks; full unload 17.4 s knuckle, 17.6 s luffing). The one-bay case below (refused-cargo reroute,
divert to the quicker drop-off) now runs only with `-UnloadStationTruck=MetalDepot`.

Before the twin cranes: spawned an unpacked `Ger_Refinery_Truck` and two Pz IV harvesters carrying radixite (each half of the refinery's free
storage, at most 450). Checks: both dock (within 1.2 m and 12 deg) and are unloaded by the crane one after the other;
the second waits within 5.5 m of the overflow point and at least 4.5 m from the docked one, with its cargo on board;
no harvester unloads instantly; a third harvester carrying metal never queues, docks or unloads here and takes it to a
second HQ spawned 65 m to the side (further away than the refinery), docks at its crane and is credited there; exactly
the cargo is credited, in at least 6 store changes, and the bay is released. Then the pack-up check from the HQ test: the refinery packs up while a load is in the
air, and cargo on board + credited must equal what was carried. Pictures: drop `-nullrhi`, add `-RenderOffscreen
-UnloadStationCapture=<folder>`.

## Known limits

- Same as the HQ: tracks do not animate during the guided slide; the crane has no collision and no nav effect.
- The station pops in once the deploy finishes and vanishes on pack-up; there is no folded transport pose on the
  driving truck.
- If the path to the overflow point fails or is blocked, the harvester still falls back to the drop-off's backup spot
  on the building side facing it, which can lie in the bay.
- The nearest-drop-off search (`UGameResourceManager`) measures to the overflow point, 11 m from the truck nose, so it
  slightly favours other drop-offs for harvesters on the far side.
- Only the Strike Division refinery and HQ have cranes.
