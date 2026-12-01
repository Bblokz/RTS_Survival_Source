# Ger_Berlin: Tiergarten boulevard airstrip and star roundabout (concept v01)

Status: **C "Behelfspiste" built 2026-12-01** (owner pick). Assets saved; `place()` dry-run PASS on an unsaved copy.
The map itself is written by the coordinator (see Built).

**Placed on Ger_Berlin, 2026-12-01 12:48.** The coordinator ran all four new-POI `place()` calls in one
`-nullrhi` editor, rebuilt nav once, and saved with the guard. After a save and reload, every `check()` passes
(gasometer 48, church 88, harbour 90, boulevard 45, 0 FAIL), and berlin_nav_check finds 0 problems. Backups:
`Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_prePOI.umap` (before) and `_postPOI_1248.umap` (after). Not committed.
Not seen in PIE or by eye.

The owner's brief, from the list of new POIs:
- a straight avenue about 60 m wide through the Tiergarten, from the Gate
- the lamp posts cut and the trees felled so planes can land
- a wrecked liaison plane on the avenue
- a star roundabout at the end, with a column and five streets leading off
- hook: long tank sight lines and a crossroads hub

## Files

- Sheet: `Docs/Concepts/BerlinBoulevard/v01/BerlinBoulevard_v01_sheet.png`, plus `_sheet_small.jpg` and the detail pages
  `BerlinBoulevard_v01_A.png` to `_C.png`.
- Scripts: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinBoulevard/Concepts/`.
  - `blvd_versions.py`: the geometry and the three versions, as data.
  - `blvd_prep.py`: ground, paint and scene data from the generator data of 2026-11-14, read-only.
  - `blvd_blender.py`: the renders. It is run through `cycles_cpu_wrap.py`, which forces Cycles on the CPU so no GPU
    is needed while editors are open.
  - `blvd_sheet.py`: composes the sheet.

## Shared footprint (all three versions)

**Axis.** It runs from the Brandenburg Gate ruin's west face (Y -9950) west to the star centre (-2200, -32000):
- 220 m long, a 60 m corridor
- 44 m paved: two 20 m carriageways and a 4 m median for the lamps
- 8 m verges
- trees felled 45 m either side, which turns 98 of the Tiergarten's roughly 170 dead trees into stumps

**The axis is 22 m south of the Gate's centre line.** The Reichstag forecourt's south edge is X 900; on the Gate line,
the north verge would cut into it. The corridor stays in the Gate's southern half.

**Star.** The island has a radius of 20 m and the paved ring reaches 38 m. Five 20 m arms leave it:

| Arm | Ends at | Leads to |
|---|---|---|
| E | the axis itself | the Gate |
| NE | (7300, -28600) | the north lane |
| NW | (6300, -38700) | the north lane's west leg and the Spree bank |
| WSW | (-7600, -41600) | the Zoo, along the central lane |
| S | (-11800, -29400) | the Tiergarten's south edge and the south-lane side |

**Lanes and zones.** The central lane already follows the axis. No detection zone touches the corridor: dz_shield_base
is more than 20 m away, and the Zoo trigger is about 15 m past the end of the WSW arm.

## Versions

| | Name | Look | Hook |
|---|---|---|---|
| A | Freie Achse | lamps cut, column standing, log rows, two Storch wrecks | 220 m open sight line, ungarrisoned hub |
| B | Gestürzte Säule | column fallen across the NW arm, craters, AT ditch (3.5 m gap) and hedgehog line, Soviet block on the star (2 AT guns, MG, squad) | contested hub, sight line broken in two, NW arm infantry-only |
| C | Behelfspiste | working Soviet strip: white lamp stumps, landing T, 3 Il-2s in log revetments, fuel dump, 2 flak, banner on the column | raid target (planes, fuel); a second Soviet field |

The detail pages list, per version: Built from (existing assets), New (meshes to make) and Watch.

## Open questions and unverified points

- **Column height.** It is drawn 40 m (game scale); the real column is 67 m. This is not measured against camera
  occlusion.
- **Nav.** The ditch, the hedgehog gaps and the closed NW arm in B are planned against the map's bollard-lane
  convention (3.45 m = light only), not tested on a navmesh.
- **C and the air patrol.** C would be a second Soviet air field. The existing pad row stays at (-18482, 16132).
  Linking C to `AirPatrol_South` is mission work.
- **Old map data.** The context comes from the generator data of 2026-11-14, so props from the detail pass after that
  date are missing.

## Built (version C "Behelfspiste", 2026-12-01)

**Entry points** (all in `Source/Tools/BerlinMap/poi/boulevard/`):
- `boulevard_assets.build()`: material instances + legacy FBX import (UCX kept), materials by slot name, bounds and hull
  counts checked against `Boulevard_Report.txt`. Saves only the packages in the asset folder.
- `boulevard_place.place()`: every map edit, idempotent, saves nothing. Order: delete `BLV_*`, clear, landscape,
  spawn. `survey()` is the dry version of the clear and the landscape step. `undo_removed()` restores the clear and the
  ground.
- `boulevard_check.check()`: PASS/FAIL lines (after `place()` and a nav rebuild). `boulevard_layout.py` holds the
  geometry and the one cleared-footprint test (`in_cleared`) that both scripts use.

**Assets** in `/Game/RTS_Survival/Blueprints/Environment/Berlin/Boulevard/` (Blender source
`.../BerlinBoulevard/Model/gen_boulevard.py`, FBX in `Model/FBX/`):

| Asset | Size (cm) | UCX | Notes |
|---|---|---|---|
| SM_BLV_VictoryColumn | 2370 x 2370 x 4520 | 10 | plinth with 4 stairs, colonnade, shaft with gilt rings, Victoria; flag pole on local +X |
| SM_BLV_Revetment | 1950 x 2580 x 390 | 3 | log + earth U, opening +X, camo net over the back |
| SM_BLV_Il2_Parked | 1113 x 1421 x 420 | 3 | real Il-2 frame + prop, simple gear, tail down |
| SM_BLV_FlakSandbagRing | 936 x 959 x 110 | 9 | real sandbag wall bent to r 4.5 m, 2.6 m opening on +X |
| SM_BLV_StorchWreck | 1015 x 1381 x 431 | 1 | right gear collapsed, wing broken |
| SM_BLV_LampStump | 92 x 92 x 154 | 1 | cut lamp, white band |
| SM_BLV_WindSock | 331 x 89 x 784 | 1 | |
| SM_BLV_RunwayDash / SM_BLV_LandingT | 897 x 65 / 1059 x 1222 | 0 | flat white paint, no collision |
| MI_BLV_Granite, _Gilt, _WhitePaint, _SockCloth, _StorchPaint | | | children of MI_BG_Sandstone, M_BG_BronzePatina, MI_FS_Canvas, MI_FS_PaintedSteel |

**Destructible column (2026-12-01, owner request).** The owner asked for the column to be destructible like the other
meshes that react to projectiles, with a straight-down death that sinks 350 cm and stays.
- **`BP_BLV_VictoryColumn`**: a child of `BP_BerlinRuin_Base` (ruin-kit death graph, `BerlinRuinKit.md` "Death"),
  built by `poi/boulevard/boulevard_column_bp.py`.
- Health 10000, damage reduction 20, 4 aim points.
- `WallHoleDamage` uses the hero hole class. Shell holes go on slot 0 granite (`Holes/MI_BLV_Granite_WallHoles`) and
  slot 1 sandstone (`Holes/MI_BLV_Sandstone_WallHoles`). Both are copies under the Gate's existing masked master
  `M_BG_Sandstone_Procedural_WallHoles`; the Gate's own instances are untouched. The gilt and iron slots get no holes.
- Debris: the Gate's `SM_BG_Gate_Debris_0..7`.
- Death values: `SinkDeltaZ` 350, `SinkTime` 6 s, tilt 0, yaw 0, `LeaveRemnant` true, and the hero dust. All 5
  NavBlock boxes are tagged `RemnantNav`, because 41.7 m of column still stands. There are no heaps.
- The mesh no longer affects nav itself. The boxes do, so the walk round the column is a little longer:
  Character 39 → 45 m, MediumTank 44 → 50 m.
- The banner and bar are Movable and attached to the column, so they go down with it.
- PIE test (`newpois/sink_death_pie_test.sh`, -nullrhi, RTS_ToCopySmall): with apply_damage it dropped exactly
  350 cm in 6 s with 0° tilt and stayed. The rider moved 350 cm with it, and a second kill moved nothing.
  Result: `Saved/BerlinPOI/coord/sink_death_pie.json`.
- Shells hitting it in a real game were not tested; the mesh blocks the Projectile channel.
- **Map state: SAVED on Ger_Berlin, 2026-12-01 15:24** (`newpois/sink_death_finish.py`, guarded save).
  - Backup: `Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_preSink_1522.umap`.
  - After a reload from disk: the column is `BP_BLV_VictoryColumn_C`, and the riders are attached and Movable.
  - Checks after the reload: 45 PASS / 0 FAIL, 0 nav problems.
  - `boulevard_place.py` now spawns the Blueprint and attaches the banner.

**Destructible bay 2 (2026-12-01, owner request): `BLV_Revetment_2` + `BLV_Il2_2`.** The owner asked for these two to
become destructible objects. Bays 0 and 1 stay static meshes. `boulevard_layout.DESTRUCTIBLE_BAYS = {2}` makes
`place()` spawn the Blueprints for bay 2.
- Both Blueprints are children of `BP_DestructableEnvActor`, saved in the Boulevard folder. Each has a `StaticMesh`
  at zero offset plus three `NavBlock_00..02` boxes, one per UCX hull: dynamic obstacles with no collision, hidden.
  The mesh itself no longer affects nav, so a dead piece leaves no stale hole under DynamicModifiersOnly.
- BeginPlay runs `SetupComponentCollisions`, so the meshes block projectiles and weapon traces.
- **`BP_BLV_Revetment`**:
  - Health 2200, damage reduction 30. That is about 12 medium-tank shots; rifles do nothing.
  - 7 aim points on the three banks, none in the empty bay.
  - NavBlocks use `NavArea_Null`, so everything goes round the U.
  - No crush. Death: `VerticalDestruction` 400 cm down in 4.5 s, no tilt or yaw, with `NS_DestructionSmoke_Large`
    and `Cue_Collapse_Tree`. The actor is removed after the sink.
- **`BP_BLV_Il2Parked`**:
  - Health 740, damage reduction 10. That is about 4 medium-tank shots.
  - 4 aim points: fuselage, both wings, tail.
  - NavBlocks use `RTS_NavArea_BlockCharLight`, as the T-34 wrecks do. Infantry and light vehicles go round;
    medium and heavy tanks path through it and crush it (`SetupCrushDestructionOverlap` MediumOrHeavyTank).
  - Death: a Medium explosion at the engine, a Gas explosion 0.6 s later, and a scorch decal. Then a
    `VerticalDestruction` 450 cm down in 3.5 s with 5-15° yaw, `NS_DestructionSmoke` and the metal-object cue.
    The actor is removed after the sink.
- Killing the revetment does not touch the plane: nothing is attached.
- No shell holes on either piece. Holes would need masked copies of the mud, log and Sturmovik materials.
- Swap: same transform, label and folder (offset 0 cm).
  - Backup: `Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_preRevetIl2.umap`.
  - Ger_Berlin was saved in the owner's editor at 17:14; it had no other unsaved changes.
- Editor nav queries after the swap:
  - Character through the back wall of revetment 2: 48 m, so it goes round.
  - Bay mouth to back: Character 24.2 m (round the plane), LightTank cannot reach, MediumTank 16.8 m (straight
    through, crushing).
- Kill test: `newpois/revet_il2_kill_test.sh` (-nullrhi, RTS_ToCopySmall), all pass.
  - Before the kill both had full health (2200 / 740), and the mesh blocked the Projectile channel.
  - After apply_damage, 1.5 s in: the revetment was 134 cm down and the Il-2 191 cm down.
  - Both actors were gone after the sink, and the log shows no errors.
  - Result: `Saved/BerlinPOI/coord/revet_il2_kill.json`.
  - Not tested: real shells hitting the aim points, a tank crushing the Il-2, and the look of the explosions and dust.

**On the map** (111 `BLV_` actors, folder `Berlin/POI_Boulevard`): `BLV_VictoryColumn` (yaw 90, pole toward the Gate)
with `BLV_Column_Banner`/`_BannerBar`; 16 `BLV_LampStump_*`; 18 `BLV_Dash_*`; `BLV_LandingT`; `BLV_WindSock`;
`BLV_Revetment_0..2` with `BLV_Il2_0..2`; 15 `BLV_FuelDump_*`; `BLV_FuelTruck_*` (ZIL chassis + hull + 6 barrel
stacks); `BLV_Flak_0/1` (Rus_BXP_Bofors, owner 2, pit mesh swapped for the sandbag ring); `BLV_StorchWreck`;
5 `BLV_LogRow_*`; 34 `BLV_Stump_*`; `BLV_Strongpoint` (duplicate of RY_Strongpoint, one Mosin squad post, release
Never, no trenches, no minimap).

**Clearing** (`removed.json` in `Saved/BerlinPOI/boulevard/`, undo tested: everything comes back, 140 attached nav
blockers as before; a retry that removes nothing keeps the record, a fresh run keeps the last one as
`removed_prev.json`). The cleared footprint is the 60 m corridor (stops at the Gate's west face), the ring + 9 m, the
arm clear zones (17 m) and the set-piece rectangles, minus the Reichstag keep-out. Removed in the dry run:
- 266 actors: 116 felled trees, 89 nav blockers attached to them and to hedgehogs, 9 ruins (`RUIN_B3_Facade4St_0103`,
  `E5_Shell1St_A_0398`, `E6_HeapFin_B_0399/_0415`, `E7_HalfHouse_A_0500/_0501`, `E7_HalfHouse_B_0388/_0523/_0543`),
  and 52 props: 4 cover heaps, 13 hedgehogs, 15 logs, 3 sandbag corners, 12 furniture pieces, crates, drums, a flag,
  barbed wire. 28 of the props are the Reichstag-side detail dress `DET_B_rt_*` (camp, flag, hedgehogs, posts, trees,
  wire) that stood in the corridor.
- 70 ISM/HISM instances (rubble, cars, sandbags, planks, signs and 15 `FOOT_` ruin aprons)
- 85 decals (rubble/debris/furniture in the footprint; craters on the paved shape, under the set pieces and the column)

Kept in the footprint: 11 `AMB_Litter_*` Niagara emitters and `ATM_Sheet_L0_001` (ambient, not ruins).

**Landscape.** Region (460,162)-(691,506): paved shape levelled toward a 20 m low-pass (+5 cm, at most 50 cm),
BerlinCobble on the paved shape, mud/scrub on the felled verges and the island. Computed from `land/orig_*` (the
unmodified map, written once, never overwritten) on the cells this POI owns; other cells keep the current ground, so
another POI's edit in an overlapping corner survives. Masked: Gate, ruins that stay, Mission/RT_ actors, Reichstag
forecourt.

**Dry run** (fresh Ger_Berlin load, `-nullrhi`, not saved, 2026-12-01 12:15): **45 PASS, 0 FAIL**
(`Saved/BerlinPOI/boulevard/check_final_1215.txt`). All four nav classes route Gate → star ring (4 points) → all four
arm ends at their designed end points (t = 1.0) and on to the lanes; central and north lanes and
`RT_PatrolRoute_Gate` route; nothing worse than the baseline; paths go round the column (39/44 m vs 29 m) and the
three revetment back walls (41 m vs 9 m); footprint clear (no ruin/dress actor, no ISM/HISM instance, no rubble
decal, no standing tree, no nav blocker); pieces outside the corridor; no detection zone touched (Ger_Berlin has
no zone actors, so this line checks nothing on this map); owner 2; post > 25 m from wall gates;
protected actors unmoved, ground under them unchanged; `berlin_nav_check` 0 problems. A second `place()` in the same
session rebuilds the same 111 actors and finds nothing more to clear or paint.

**Deviations from the sheet**
- Two ruins stay just outside the footprint but lose their `FOOT_` rubble apron, whose bounds reach in:
  `RUIN_E1_CornerTower_0059` (apron `FOOT_CornerTenement_0`) and `RUIN_B2_Facade2St_A_0203` (apron `FOOT_SlabPlot_B_1`).
  The rule is "remove nothing outside the footprint"; check the look (Follow-ups).
- The column is 45 m tall (sheet: 40 m), its base 23.7 m wide.
- The Il-2s of bays 0 and 1 are static meshes; bay 2 is destructible (see above). The fuel truck is ZIL meshes, not a
  vehicle BP.
- Flak crews are whatever Rus_BXP_Bofors brings; not checked in PIE.

**Not verified:** looks (no pictures: materials, banner on the pole, revetment net, stumps); PIE behaviour (BXP nav
modifiers and the strongpoint garrison appear in PIE only, map is DynamicModifiersOnly); camera occlusion of the column.

**Follow-ups**
- Raid / salvage hooks on the Il-2s and the fuel dump, link to `AirPatrol_South` (mission work, out of scope).
- PIE check: Bofors crews and owner, strongpoint spawn, nav around the BXPs.
- Look pass in the owner's editor: banner placement, gilt and granite tints, white paint brightness.
- Look check of the two ruins that lost their aprons (see Deviations).
- `undo_removed(restore_land=True)` writes the whole original region back, including any overlapping corner another
  POI edited after.
