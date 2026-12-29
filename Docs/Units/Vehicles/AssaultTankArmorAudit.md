# Assault-tank armour boxes and vehicle modules

Audit of every `RTS_BP_AssaultTank` child (53 Blueprints, found through the asset registry's parent chain) plus
`Rus_Vehicle_IS-1_Harvest`. Two questions: do they start vehicle modules, and do shells from the side, front and rear
resolve the plate on that side? Runs from 2026-11-05 on `UT_B4Howitzer`.

## Vehicle modules (fix 1)

`ATankMaster::BeginPlay_OnModulesComplete_FinalizeVehicleModules` must be called by the Blueprint after it installs
its hull modules. `RTS_BP_TrackedTankMaster` does that in its `ReferenceCasts` macro, which `Event BeginPlay` runs after
`Parent: BeginPlay`:

```text
ReferenceCasts: InitSelectionComponent -> SetupModules
SetupModules:   ArmorCalculation = GetComponentByClass(ArmorCalculation); if valid:
                SetVehicleModuleProfile(BP_GetVehicleModuleProfileForTankSubtype(RTS.GetSubtypeAsTankSubtype))
                SetRunningGearType(Wheels if the profile is ArmoredCar, else Tracks)
                SetupModule(Engine); SetupModule(Ammo)
                BeginPlay_OnModulesComplete_FinalizeVehicleModules
```

`RTS_BP_AssaultTank` had none of it, so no assault tank ever had modules (audit: `modules_finalized=0` on all of
them, `=1` on the IS-1). The children run `SetupArmor` (ClearArmorSetup + InitArmorCalculation) after
`Parent: BeginPlay`, so after `SetupModules`, the same order as the tracked tanks. Finalization waits a tick for the
turrets, and add-on zones install then, so the cleared and re-registered armour is in place by then.

The same `SetupModules` function was added to `RTS_BP_AssaultTank`, called from its `ReferenceCasts` macro after
`InitSelectionComponent`. The only difference: a `Switch on EVehicleModuleProfile` replaces the Branch on
`Equal (Enum)`, because the editor bridge cannot create the enum-equality node. ArmoredCar goes to Wheels, the other
four profiles to Tracks. The switch has no default pin: a sixth profile value would install no modules until it is
wired. No child overrides that flow. Every child's `Event BeginPlay` calls its parent's, and
`Rus_Vehicle_Su85_Harvest` calls `RTS_BP_AssaultTank`'s directly (it skips `Rus_Vehicle_Su85`'s BeginPlay, see
Open points).

Notes:
- Neither master installs a Tracks or Wheels module. The only module types installed in C++ are turret, weapon and
  add-on armour (`TankMasterTurretModules.cpp`, `AddOnArmorPanelsComponent.cpp`). So "track modules" do not exist on
  any tank yet; the running-gear type only switches the plate rules.
- Embedded guns (`GetHasOwnVehicleModuleMount() == false`) install no Weapon module by themselves. A casemate Weapon
  module would be a Blueprint `SetupModule` call bound to the hull mesh. Not added.
- `BP_GetVehicleModuleProfileForTankSubtype` maps the Sdkfz 251 subtypes to ArmoredCar (Wheels).

## Armour audit tool

`UArmorPlateAuditSubsystem` (`Utils/RTSMapTests/ArmorPlateAudit/`), started by `Tools/ArmorPlateAudit/run_armor_audit.sh`.
It runs an offscreen game and leaves the open editor alone. It spawns each class from `assault_tanks.txt` in turn and
logs, under `RTS_ARMOR_AUDIT`:
- `vehicle`: armour component present, `modules_finalized`, installed modules;
- `mesh` and `plate`: every registered box in actor space, as the hit test covers it (see below);
- `probe`: a shell traced from the left, right, front and rear into the registered meshes, several points per side,
  with the plate the armour calculation resolves and a verdict: `ok`, `NOTE` (side shot resolves a front or rear plate,
  or the reverse), `WRONG` (opposite side or opposite end), `MISS` (trace hit no registered mesh);
- `summary` per vehicle and one `RESULT` line.

`-ArmorPlateAuditAsDrawn` also re-registers each vehicle's plates at the size the debug draw shows (unit scale) and
probes again (`<name>@asdrawn`). That previews a unit-scale migration without touching any asset.

```bash
PROJECT=D:/UE5Projects/RTS_Survival_AddOnTest/RTS_Survival.uproject \
ENGINE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe \
TAG=Name Tools/ArmorPlateAudit/run_armor_audit.sh -ArmorPlateAuditAsDrawn
```

On `UT_B4Howitzer` the map's artillery killed 9 tanks within two seconds in the first run. The audit now waits at
most 3 game seconds for the modules, and all 54 vehicles were audited.

### Sweep: every vehicle, ranked, with draft fixes

`Tools/ArmorPlateAudit/armor_sweep.sh` audits every Blueprint whose native parent derives from `ATankMaster`
(`list_tank_classes.py` writes `all_vehicles.txt` from the asset registry; base `RTS_BP_*` classes are skipped). It
then runs `armor_audit_report.py`, which writes `Saved/ArmorAudit/<TAG>_report.md` and `<TAG>_whatif.txt`:

- a ranking by wrong-face shells (hull front grid, hull aim points, turret grids), ghosts, wrong probes and fallback
  hits (outside every box, resolved by the nearest box centre);
- a ghost table per aim point: a collision problem, not a box problem;
- per vehicle, clusters of wrong hits with a fix: retype (a side box typed for the other side), grow (an existing box
  of the right facing that the lookup reaches first, within 50 cm), or add (a unit-scale slab fitted to the hits and
  oriented to their face, copying the nearest plate of that facing's type and armour);
- the draft what-if with those fixes. Run it with `WHATIF=<file> TAG=<name> armor_sweep.sh`; the report then compares
  every vehicle with its `@whatif` copy and marks REGRESSED ones (more wrong faces or wrong probes).

Each shell line carries `slot= box=` (`box=-1`: fallback) and, for a wrong face, `grow=<index>:<authored point>:<cm>`,
`add=<mesh point>` and `ref=<index>`. A passing what-if proves the faces, not the armour values: new plates copy the
nearest plate's armour, so check the values before you put them in a Blueprint.

```bash
Tools/ArmorPlateAudit/armor_sweep.sh                                      # REFRESH_LIST=1 to list vehicles again
WHATIF=D:/UE5Projects/RTS_Survival/Saved/ArmorAudit/Sweep_whatif.txt TAG=SweepWhatIf LIST=<flagged list>   Tools/ArmorPlateAudit/armor_sweep.sh
```

First sweep (2026-12-06, 249 vehicles, `Saved/ArmorAudit/Sweep_report.md`): 163 flagged, 26 without an armour component
(building trucks, trains, Sd.Kfz. 234/3 and BM-13). The draft what-if cut wrong-face shells on 131 vehicles from 3,799
to 524; 8 regressed. Main causes:
- Turret side plates typed for the other side: Tiger II, Tiger II 105, E-50, E-75 (shared turret, about 100 hits each).
- Turret fronts with no front plate covering them: Panzer 38(t) family, Pz III J/M/AA family, Sd.Kfz. 140, Pumas.
- Hull fronts reading side plates: T-26, T-28, Tiger H1 family, Wespe, Sd.Kfz. 251 family, BA-11/14, T-44.
- Ghost shells: ZIL trucks and ore trucks (about 130 of 144), Opel supply truck, IS-1 family (aim point (50,0,125): 26 of 36),
  Luchs, Brummbar.

## Root cause: legacy boxes cover extent × scale²

Most wrong-side results are not mirrored or swapped boxes. `InitArmorCalculation` multiplies each box by its
transform scale, and the hit test divides the hit by that scale again. A box authored with extent `e` and scale `s`
therefore covers `e * s²`, while `DebugArmorPlates` draws `e * s`. The box scale fix (B4b, 2026-10-27,
`ArmorBoxScaleTests.cpp`) kept that coverage on purpose and only evaluates unit-scale boxes first.

Plates are tested in hierarchy order (front, then rear, turret, and sides last), and the first box that contains the
hit wins. So an inflated front, rear or turret box swallows side shots. Examples from the dump, in actor space:
- E25 `Plate_Front` (scale 2.25 × 6.75 × 4.5) spans Y ±1456 cm on a 380 cm wide hull. Every side shot resolves
  `Plate_Front` or `Plate_Rear`.
- Su-85, Su-100, Su-122: `Turret_Front` (scale 4 × 4.5 × 3) covers the whole vehicle. Rear shots resolve
  `Turret_Front` (WRONG).
- IS-1 Harvest: `Plate_SideLeft` and `Plate_SideRight` are placed correctly (centres at Y -95 and +96). Inflated, each
  one covers both sides, and `Plate_SideLeft` is tested first, so right-side shots resolve it.
- Sdkfz 251: `Plate_Front` and `Plate_Rear` (scale 4 × 5 × 4) both cover the whole vehicle, so rear shots resolve
  `Plate_Front`.

## Genuine authoring errors

Box centres are the designer's placement (scale inflates around them).
- Brummbar, DirectSiege, LateWar: `Plate_SideLeft` sits at the rear centre (X -178, Y -1, scale 1.5 × 4 × 3). It is a
  rear box with the wrong label. `Plate_SideLowerLeft` repeats `Turret_SideLeft`'s box on the superstructure (X -10,
  Y -76, Z 228). So there is no lower-left hull plate. The right side has `Plate_SideLowerRight` at Z 79, Y +81 and no
  `Plate_SideRight`. With drawn-size boxes the right side resolves `Plate_SideLowerRight`, but the left side still
  resolves `Turret_SideLeft` or `Turret_Rear`.
- Brummbar_LateWar: `Turret_SideLeft` and `Turret_SideRight` have equal armour and hierarchy. Their order is a tie,
  so the inflated `Turret_SideRight` is tested first and catches left shots too.
- Su-85 family: `Plate_SideLowerLeft` sits at the front centre (X 233, Y 0, Z 18), so it is a front plate with the
  wrong label. Check also `Plate_Rear` (X -9, Z 196, the casemate's rear wall height) against `Turret_Rear` (X -229,
  Z 123, the hull rear): they look swapped.
- Tiger H1 RailBunker: check `Plate_RearUpperGlacis`, which sits at roof height in the middle (X 35, Z 310).

## Per-vehicle results

Run `BeforeAsDrawn` (`Saved/Logs/ArmorPlateAudit_BeforeAsDrawn.log`), with Blueprints as they were before any change.
"As drawn" is the what-if with every plate at unit scale.
- Side shots: left and right probes that resolve a plate of their own side (`Plate_Side*`, `Plate_SideLower*`,
  `Turret_Side*`), out of the probes that hit the vehicle.
- Opposite-side or wrong-end: the audit's `WRONG` count (a left shot resolving a right plate, a rear shot resolving a
  front plate, and the reverse).
- Middle: the plates the two middle-of-side probes resolve.

Plate codes: F/FUG/FLG front, upper and lower glacis; R/RUG/RLG rear; SL/SR side; SLL/SLR lower side; TF/TR/TSL/TSR
turret (superstructure) front, rear and sides; TSAR turret sides and rear; TM mantlet; TC cupola.

| Vehicle | Modules finalized | Side shots on own side plates, before / as drawn | Opposite-side or wrong-end shots, before / as drawn | Middle of left side, before → as drawn | Middle of right side, before → as drawn |
|---|---|---|---|---|---|
| Sdkfz-251_75mm | no | 0/20 / 7/20 | 7 / 2 | F → SL | F → SL/SR |
| Sdkfz-251_75mm_HeavyAA | no | 0/20 / 6/20 | 6 / 3 | F → SR/SL | F → SL/SR |
| Sdkfz-251_75mm_RadixiteCharged | no | 0/20 / 7/20 | 7 / 2 | F → SL | F → SL/SR |
| Sdkfz_234_3 | no ArmorCalculation | - | - | - | - |
| Sdkfz_234_3_IncendiarySupport | no ArmorCalculation | - | - | - | - |
| Sdkfz_234_3_StummelAssault | no | 16/22 / 16/22 | 1 / 1 | SL/SR → SL/SR | SR → SR |
| E25 | no | 0/16 / 10/16 | 0 / 0 | R → SL | R → SR |
| E25_Assault | no | 0/22 / 11/22 | 0 / 1 | R → SL/SR | R → SR |
| E25_Hunter | no | 0/26 / 15/26 | 0 / 0 | R → SL | R → SR |
| JagdE100 | no | 4/30 / 12/30 | 0 / 0 | TF → SLL/TSL | TF → SLR/TSR |
| JagdPanther_Bollwerk | no | 13/20 / 16/20 | 0 / 0 | SLL/TSL → SLL/TSL | SLR/TSR → SLR/TSR |
| JagdPanther_Flamer | no | 2/18 / 11/18 | 0 / 1 | F/TSL → SLL/TSL | F/TSR → SLR/TSR |
| JagdPanther | no | 2/18 / 11/18 | 0 / 1 | F/TSL → SLL/TSL | F/TSR → SLR/TSR |
| JagdPanther_Pfeil | no | 2/20 / 11/20 | 0 / 1 | F/SLL → SLL/TSL | F/SLR → SLR/TSR |
| JagdTiger | no | 0/22 / 10/22 | 0 / 0 | TSAR → SL/TSAR | TSAR → SR/TSAR |
| JagdTiger_Scrap128 | no | 0/22 / 10/22 | 0 / 0 | TSAR → SL/TSAR | TSAR → SR/TSAR |
| SturmTiger | no | 6/28 / 17/28 | 0 / 0 | TSL → SLL/TSL | TSR → SLR/TSR |
| SturmTiger_Scatterer | no | 6/24 / 17/24 | 0 / 0 | TSL → SLL/TSL | TSR → SLR/TSR |
| TigerH1_Rail_RailBunker | no | 18/28 / 24/28 | 0 / 0 | SL → SL | SR → SR |
| Hetzer_Flame | no | 3/24 / 14/24 | 2 / 0 | RUG/TR → SLL/TSL | RUG/TR/TM → SLR/TSR |
| Hetzer | no | 0/22 / 9/22 | 2 / 0 | RUG/TR → SLL/TSL | RUG/TR/TM → SLR/TSR |
| Hetzer_Mortar | no | 0/24 / 10/24 | 2 / 0 | RUG/TR → SLL | RUG/TR → SLR |
| Marder | no | 6/18 / 15/18 | 2 / 0 | TF → TSL/TF | TF → SLR |
| Marder_DualBarrel | no | 6/18 / 15/18 | 2 / 0 | TF → TSL/TF | TF → SLR |
| Pz1_15CM | no | 0/22 / 6/22 | 0 / 0 | TSAR/TR → SLL/TSAR | TSAR/TR → SLR/TSAR |
| Pz1_15CM_DirectFire | no | 8/22 / 11/22 | 0 / 0 | TSAR/SL → SL | TSAR/SR → SR |
| Pz1_15CM_IndirectFire | no | 0/22 / 6/22 | 0 / 0 | TSAR/TR → SLL/TSAR | TSAR/TR → SLR/TSAR |
| PanzerJager1 | no | 4/20 / 8/20 | 0 / 0 | FUG → SLL/TSAR | FUG → SLR/TSAR |
| PanzerJager1_AmbushShield | no | 6/20 / 8/20 | 0 / 0 | SLL/FUG/TSAR → SLL/TSAR | SLR/FUG/TSAR → SLR/TSAR |
| PanzerJager1_MobileBattery | no | 6/24 / 8/24 | 0 / 0 | FUG → SLL/TSAR | FUG → SLR/TSAR |
| PanzerJager_Laser | no | 6/22 / 8/22 | 0 / 0 | FUG → SLL/TSAR | FUG → SLR/TSAR |
| SDKFZ-140_Bunker | no | 25/26 / 26/26 | 1 / 0 | SLL/SL → SLL/SL | SLR/SR → SLR/SR |
| Wespe | no | 22/28 / 22/28 | 0 / 0 | SLL/TSL → SLL/TSL | SLR/TSR → SLR/TSR |
| Wespe_CamouflagedNest | no | 20/26 / 20/26 | 1 / 1 | SLL → SLL | SLR → SLR |
| Wespe_RadixiteHowitzer | no | 22/28 / 22/28 | 0 / 0 | SLL/TSL → SLL/TSL | SLR/TSR → SLR/TSR |
| Brummbar | no | 3/24 / 7/24 | 3 / 0 | TSL → TSL | TSL → SLR/TSR |
| Brummbar_DirectSiege | no | 3/24 / 7/24 | 3 / 0 | TSL → TSL | TSL → SLR/TSR |
| Brummbar_LateWar | no | 3/26 / 6/26 | 3 / 0 | TSR → TSL | TSR → SLR/TSR |
| JagdPanzerIV70 | no | 15/16 / 15/16 | 1 / 1 | SLL → SLL | SLR → SLR |
| JagdPanzerIV70_Ambush | no | 19/22 / 19/22 | 1 / 1 | SLL/SL → SLL/SL | SLR/SR → SLR/SR |
| JagdPanzerIV70_Siege | no | 15/16 / 15/16 | 1 / 1 | SLL → SLL | SLR → SLR |
| StugIII | no | 4/16 / 8/16 | 0 / 0 | TSAR/SLL → SLL/TSAR | SR/TSAR → SR/TSAR |
| Rus BM13 | no ArmorCalculation | - | - | - | - |
| Rus BM13_Forge | no ArmorCalculation | - | - | - | - |
| Rus ISU130 | no | 29/30 / 29/30 | 0 / 0 | SL → SL | SR → SR |
| Rus ISU152 | no | 29/30 / 29/30 | 0 / 0 | SL → SL | SR → SR |
| Rus SU76 | no | 28/28 / 28/28 | 0 / 0 | SL → SL | SR → SR |
| Rus Su85 | no | 0/28 / 14/28 | 6 / 1 | TF → SL/SR | TF → SR |
| Rus Su85_Harvest | no | 0/28 / 14/28 | 6 / 1 | TF → SL/SR | TF → SR |
| Rus Su85_Soviet | no | 0/28 / 14/28 | 6 / 1 | TF → SL/SR | TF → SR |
| Rus Su100 | no | 0/22 / 8/22 | 9 / 0 | TF → SL/R | TF → SR/R |
| Rus Su100_Soviet | no | 0/22 / 8/22 | 9 / 0 | TF → SL/R | TF → SR/R |
| Rus Su122 | no | 0/28 / 14/28 | 6 / 1 | TF → SL/SR | TF → SR |
| Rus IS-1_Harvest | yes | 6/28 / 12/28 | 6 / 0 | SL → SL | SL → SR |

The vehicles that already resolve their sides well (ISU-130, ISU-152, SU-76, the JagdPanzer IV/70 family) have scale 1
on every box: they were authored at unit scale. That is the model for a migration.

## Status (2026-11-05)

- **Fix 1 is saved and verified.** The user saved `RTS_BP_AssaultTank` at 10:08. The audit run `AfterModules`
  (`Saved/Logs/ArmorPlateAudit_AfterModules.log`) shows `modules_finalized=1` with Engine and Ammo installed on all
  50 assault tanks that have an `ArmorCalculation`. The 4 without one are listed under Open points. No subtype hit the
  "no module profile" error. The "Modules finalized" column in the table above shows the state before the fix.
  The unchanged asset is backed up at `Saved/BlueprintBackups/AssaultTankArmor_2026-11-05/`.
  - `run_panels_validate.sh` on `Ger_Vehicle_SDKFZ-140_Bunker` (INJECT of its panel hull, no
    `-AddOnArmorPanelsStartModuleSetup`; logs `AddOnArmorPanels_AssaultModules_Sdkfz140*.log`): modules finalize on
    their own, with no NOTE, and `modules left=9 right=10`. All six left panels are covered, and damage, crew repair
    and full service pass.
  - One check fails: "the right side keeps its armour". The armour values do not change. The same middle-right
    reading point resolves `Plate_SideRight` (50 + 15) before the crew repair and `Plate_SideLowerRight` (25 + 15)
    after it. That point sits on the Z = 128 edge between the unit-scale `Plate_SideLowerRight` box (Z 68 to 128) and
    the legacy scaled `Plate_SideRight` box (Z 76 to 220). A small change in the hull's pose flips it.
  - The earlier run with `-AddOnArmorPanelsStartModuleSetup` (Prep11) passed, but it had no Engine or Ammo modules.
    Now side hits also damage those modules and the crew repairs them, which likely moves the tank between the two
    readings. The check now logs both readings (`right now ... (intact ...)`). This is a test-point placement issue
    on the SDKFZ-140's overlapping boxes, not a module failure. Left as a FAIL.
- **Fix 2, option (a) chosen by the user: Brummbar family saved by the user at 10:14 and checked.** Both changes compile:
  - `Ger_Vehicle_Brummbar` `SetupArmor`: `Plate_SideLowerLeft` now takes a mirror of the `Plate_SideLowerRight`
    transform, built from the `Right*` getters with Y, yaw and roll negated. Both boxes are ±32, so only the
    transform needs mirroring. The old `Left*` getters and their `Make Transform` stay in the graph, unconnected.
    The `Extrasidesarmor` box at the rear centre is relabelled from `Plate_SideLeft` to `Plate_Rear`.
    `Brummbar_DirectSiege` inherits this.
  - `Ger_Vehicle_Brummbar_LateWar` `SetupArmor` (literal transforms): `Plate_SideLowerLeft` moved from
    (-5.75, -77.59, 207.5) × (2, 3, 2) to (-5.75, -78.57, 58.96) × (7, 3, 2), the mirror of `Plate_SideLowerRight`.
    `ExtraSides` is relabelled from `Plate_SideLeft` to `Plate_Rear`.
  - Not changed: the LateWar tie between `Turret_SideLeft` and `Turret_SideRight` (an ordering effect, not a label),
    and the Su-85 and RailBunker checks.
  - Originals are in the same backup folder.
  - Check run `BrummbarCheck` (`Tools/ArmorPlateAudit/brummbar_check.txt`, with `-ArmorPlateAuditAsDrawn`):
    - The dump shows `Plate_SideLowerLeft` at the lower hull (Z -48 to 207, the mirror of the right box) and the
      rear-centre box as `Plate_Rear`. All three Brummbars finalize their modules.
    - With legacy coverage, left shots still resolve `Plate_Rear`, `Turret_SideLeft` and `Turret_Front`; the
      inflated boxes come first in the check order. In the as-drawn preview the middle-left shots now resolve
      `Plate_SideLowerLeft`; before this fix they resolved `Turret_SideLeft`.
    - LateWar's middle-left shot still resolves `Turret_SideRight` (WRONG), from the tie between its two
      superstructure side boxes.
- The wider decision, kept for reference:
  - (a) Fix only the authoring errors above. Side shots on most assault tanks keep resolving front, rear or turret
    plates (legacy coverage).
  - (b) Move the assault tanks' plates to unit scale (drawn size), as previewed in the table. Opposite-side results
    drop to 0 or 1 per vehicle, and side shots on side plates roughly double. B4b left unit-scale authoring as the
    way forward; this completes it for these vehicles, at the cost of a balance change: every hit meets different
    armour. Some drawn boxes still reach past the centre line (Sdkfz 251, Su-85, E25_Assault), so (b) still needs
    per-vehicle box tuning.
  - How to convert one box through the editor bridge: in each `SetupArmor`, `Make Transform` takes Location,
    Rotation and Scale from function-local variables (for example the Brummbar's `LeftLocation`, `TurretLeftScale`).
    `Make Box` Min and Max are pin literals. So converting a box takes three patch steps (`apply_graph_patch`) and no
    local-variable edit: unwire the Scale pin, set Scale to 1,1,1, and multiply Min and Max by the old scale.

## SU / StuG / Pz IV QA (2026-12-06)

Reported: shells pass through SU casemates, StuG front hits use side armour, Pz IV turret front hits use the side and
rear turret armour. The audit now also fires world traces the way a hostile projectile does (its weapon channel,
simple collision): from 36 directions at each aim point, and a 7 x 5 x 5 grid at each turret's front arc. A miss at an
aim point is a ghost. A front face that resolves a side or rear plate is a wrong face.
`-ArmorPlateAuditWhatIf=<file>` re-probes a vehicle with edited aim points or plates (`<name>@whatif`), without saving.

| Problem | Cause | Fix (applied, all compile clean) |
|---|---|---|
| SU-85, SU-85 Soviet, SU-85 Harvest, SU-122: 29-31 of 108 shells are ghosts | `SM_SU85_Hull` and `SM_SU85_Soviet_SpacedArmor_Hull_AddOnPanels` use complex-as-simple collision, with the wreck `SM_SU85_Destroyed` as the complex mesh. That mesh has no lower hull: nothing below actor Z ~115 stops a shell. The aim points (0,0,90), (0,25,80), (100,0,70) are in that hole. | Complex collision mesh set to `SM_SU85_Collision` (the one `SM_SU100_Hull` already uses; `fix_su85_hull_collision.py`). Shells now stop from Z 60 to 200 at the centre and from Z 70 at nose and tail. Aim points also moved to the casemate centre: (0,0,150), (0,25,140), (100,0,135), so projectile spread (about ±0.8° per 10 points under 100 accuracy) stays on the hull. |
| SU casemate rear reads `Turret_Front` (50) | The casemate `Turret_Front` box (scale X 4) reaches past the rear casemate | `Make Box` Min X -32 to -21 (Su85, Su85_Soviet, Su122) |
| JagdPanzer IV/70: 10 ghosts | Aim point (25,0,130) misses from front and rear | Aim points (0,0,110), (25,0,115), (100,0,100) |
| StuG III: 11-16 front hits read side armour | `Plate_Front` ends about 20 cm short of the nose. The lower nose plate is typed `Plate_SideLowerLeft`. | `Plate_Front` box Max X 32 to 60. Nose plate type to `Plate_FrontLowerGlacis`. |
| Pz IV F1, G, H, H StandardPlus, F1 Spotter: 17-22 turret front hits read `Turret_SidesAndRear` | `Turret_Front` covers turret X 34-75. The face is at 77-89 low and about 42 at the top. | Box Max X 32 to 70 (covers 34-99.5). StandardPlus: location X 66.75, scale X 1.01 (same coverage; its box is shared). |
| Pz IV Rocket: 43 | Same, on the rocket shield | Box Max X 32 to 133 |
| Pz IV G DoubleTurret, rear Pz III turret: 33 | Same | Location X 65 to 90 (box node shared by four plates) |
| Pz IV G NavArea: 17 | Same as the G (a copy of its `SetupArmor`) | Box Max X 32 to 70 |

After the fixes, on the full list (`su_stug_pz4.txt` plus `siblings.txt`, 25 vehicles; `ArmorPlateAudit_Final.log`):
- Ghosts: 0 on every SU, the StuG and the JagdPanzer. 1 of 108 on the Pz IV family.
- Wrong faces: 0 on every fixed turret, the StuG, SU-85, SU-122 and SU-85 Harvest.
- Backups of the 12 Blueprints and 2 hull meshes: `Saved/BlueprintBackups/ArmorQA_2026-12-06/`.
- Apply script: `Tools/ArmorPlateAudit/apply_armor_qa_fixes.py`.

Left for the owner (values, not wrong boxes):
- StuG III: the nose plate is now `Plate_FrontLowerGlacis`, still at 45 (`Plate_Front` is 80).
- SU-85 family: the casemate rear wall (actor X about -15) reads `Turret_Front` 50: 3 probes and 1 shell. A `Plate_Rear`
  80 box sits exactly on that wall, but `Turret_Front` sorts first and hides it. To use it, set the `Turret_Front`
  box Min X to -10 and decide whether 80 is right. The nose box (`LowerGlacis*` variables) is also typed
  `Plate_SideLowerLeft` 45 and sits inside the `Turret_Front` coverage.
- SU casemate `Turret_Front` trim (Min X -32 to -21): rear casemate hits now resolve `Turret_Rear` 45 instead of
  `Turret_Front` 50. This changes armour on those hits; undo it if the 50 was intended.
- SU hull: from the sides, shells aimed at Z 220-240 still pass over `SM_SU85_Collision` (its top is at about actor
  Z 225) through the visible roof fittings. No aim point is that high.
- Pz IV family: 1 ghost at aim point (0,0,100) from 200 degrees. Pz IV H: one front shot over the turret hits the
  engine deck and reads `Plate_RearUpperGlacis`.

### Round 2 (owner picks, 2026-12-06)

Proved with `Tools/ArmorPlateAudit/whatif_round2.txt` and applied with `apply_armor_qa_round2.py` (backups:
`Saved/BlueprintBackups/ArmorQA_2026-12-06_round2/`). New plates are unit scale, so they sort before legacy boxes.
A hit outside every box resolves to the nearest box centre, so a small new box can pull stray hits; check the side
and rear probes, not only the front shells.

| Vehicle | Change | Wrong faces before -> after |
|---|---|---|
| SU-85 Soviet | Two `Turret_Front` 50 slabs on the glacis plane (pitch 52.1), left and right of the mantlet (mesh \|Y\| 79-178). The skirt front corners now read 50 front, not 45 + 20 add-on side. | front grid 12 -> 0, aim shells 5 -> 0 |
| SU-100, SU-100 Soviet | Casemate `Turret_Front` box Min X -32 to -21 (as the SU-85). Rear plate hits now read `Turret_Rear` 45. | aim shells 10 / 9 -> 0 |
| StuG III | Left side `Plate_SideLowerLeft` 45 -> `Plate_SideLeft` 50 (equal to the right). A `Turret_Front` 50 box on the left casemate step (one az -60 hit in an earlier run). | 1 -> 0 |
| Pz IV F1 Assault | `Turret_Front` 30 slab along the sloped compartment front (pitch 44). The 15 mm side/rear box widened to the whole compartment (it was 132 of 230 cm wide). | 118 -> 0 |
| Pz IV Rocket, IncendiarySalvo, RadixiteHail | Lower nose plate takes the F1 hull values: location (225,0,55), pitch 64, scale (2,5.5,1.5). It read three SetupArmor locals; these are now unwired literals. The variants call this SetupArmor. | front grid 26 -> 0 each |
| IncendiarySalvo | `Turret_Front` 30 box on the upper rack fronts (mesh X 9-39, Z 149-206). | 10 -> 0 |
| RadixiteHail | `Turret_Front` 30 slab on the front 22 cm of both tilted racks (the rack plates' transform, pitch 35). | 21 -> 3 |

Still open after round 2 (`ArmorPlateAudit_Round2Final.log`):
- RadixiteHail: 3 shells on the raised centre block behind the racks (actor X -23) read `Turret_SidesAndRear` 20. A
  box there pulled 2 rear probes onto `Turret_Front` (nearest-centre fallback), so it was left out.
- F1 Assault: 4 side probes within about 20 cm of the compartment front read `Turret_Front` (front corner).
- Not in this round: DoubleTurret (front-facing step of the rear turret platform, X -75, reads 30 mm hull
  `Turret_SidesAndRear`), JagdPanzer IV/70 Ambush (skirt fronts and casemate top corners), ISU-152 (casemate
  front-left top corner).

### Tiger II family turret sides (2026-12-06)

On Tiger II, Tiger II 105, E-50, E-75 and the Tiger II Rocketeer, the `Turret_SideLeft` box was on the right of the
turret (+Y) and `Turret_SideRight` on the left (-Y). Left = -Y: the audit's left probes start at the actor's Min Y.
Shells from the left read the right plate, and shells from the right read the left plate. Both plates are 80, so only
the two types were swapped. No armour value changed and damage is the same; the side name shown is now correct.
Proved with `tiger2_swap_whatif.txt` and `tiger2_rocketeer_whatif.txt`. Applied with `apply_tiger2_turret_sides.py`
(backups: `Saved/BlueprintBackups/ArmorQA_2026-12-06_tiger2/`). Checked in `ArmorPlateAudit_Tiger2Fixed.log`.

| Vehicle | Turret wrong faces before -> after |
|---|---|
| Tiger II | 71 -> 0 (what-if only: the save failed, see below) |
| Tiger II 105 | 85 -> 17 |
| E-50 | 68 -> 8 |
| E-75 | 66 -> 0 |
| Tiger II Rocketeer | 41 -> 9 |

- **Not saved:** `Ger_Vehicle_TigerII.uasset`. Twice, the headless save could not move the file: another process held
  it (an open interactive editor). Run `apply_tiger2_turret_sides.py` again when no editor has the file open. It skips
  Blueprints that are already swapped.
- **What is left is a different issue:** front-corner shells read a side plate. Tiger II 105 has 25 front shells on
  `Turret_SideLeft`. E-50 has 8 front shells near the cupola. The Rocketeer has 9 front-corner shells. The sweep draft
  adds a `Turret_Front` 185 box for this. That has not been applied.

## Open points

- Sd.Kfz. 234/3 fixed on 2026-12-26: the base has an `ArmorCalculation` and a `SetupArmor` function (called right after
  the parent's BeginPlay), so Incendiary Support and Zeltposten inherit both. Box places are the Stummel's, values are
  the Puma's (same body): glacis 18 and 20, front 30, sides 8, rear 10, deck 7. The Stummel no longer has a component of
  its own; it clears the inherited boxes and registers its own 40/13/7 mm ones as before.
- No `ArmorCalculation`: `Rus_ArmoredCar_BM13`, `BM13_Forge`. They get neither modules nor armour plates. Giving them armour means choosing
  plate values.
- `Rus_Vehicle_Su85_Harvest`'s `Event BeginPlay` calls `RTS_BP_AssaultTank`'s, skipping `Rus_Vehicle_Su85`'s
  `ReferenceCasts`/`SetupArmor`. Its armour comes from the construction script only.
- `Ger_Vehicle_SturmTiger_Scatterer`: `Turret_SideLeft/Right` carry 15 `AddOnArmorValue` from its own `SetupArmor`,
  permanently.
- `RTS_BP_TrackedTankMaster` children were not audited. The IS-1 Harvest shows they have the same legacy-coverage
  effect.
