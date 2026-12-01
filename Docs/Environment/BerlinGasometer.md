# Ger_Berlin gasometer POI: concept v01

Status: **B "Halbes Gerüst" built 2026-12-01** (owner's pick), dry-run only: the map is not saved by the builder. See
"Built" at the end.

**Placed on Ger_Berlin, 2026-12-01 12:48.** The coordinator ran all four new-POI `place()` calls in one
`-nullrhi` editor, rebuilt nav once, and saved with the guard. After a save and reload, every `check()` passes
(gasometer 48, church 88, harbour 90, boulevard 45, 0 FAIL), and berlin_nav_check finds 0 problems. Backups:
`Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_prePOI.umap` (before) and `_postPOI_1248.umap` (after). Not committed.
Not seen in PIE or by eye.

The owner-approved brief: a round steel guide frame about 60 m across, with the gas bell half-collapsed inside it. It
is the only round object on the map, and you can see through it. Hook: a gantry partway up gives infantry an
observation post (OP) with extra vision.

- Sheet: `Docs/Concepts/BerlinGasometer/v01/BerlinGasometer_v01_sheet.png` (`_sheet_small.jpg` is half size). It
  shows the three setups, each with a top-down plan and a game-camera view.
- Detail pages: `BerlinGasometer_v01_A.png` to `_C.png`. Each has the full plan, a close view, the game view, the full
  asset lists and the distance checks.
- Scripts: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinGasometer/Concepts/`.
  - `gso_versions.py` holds the three setups as data.
  - `gso_site_scan.py` and `gso_site_crop.py` were used to find the sites (open ground, keep-outs, lanes).
  - `gso_prep.py` prepares the ground and context data and writes the distance checks to `work/check.txt`.
  - `gso_blender.py` renders headless in Blender 5 through `cycles_cpu_wrap.py` (Cycles on the CPU, no GPU).
  - `gso_sheet.py` composes the sheet.
  - They reuse the extra-Radixite and start-resource concept tools read-only (map generator data of 2026-11-14).

## Sites

| Site | Centre (cm) | Why |
|---|---|---|
| Friedrichshain (A, B) | (4300, 35000) | Open block between the central lane (58 m) and the south lane (52 m), 110 m from the start, 80 m from `rail_east`. The frame edge is 27 m from the electrical station and 90 m from the yard DZ. A side street through the block would be painted over. |
| Kreuzberg back block (C) | (-20300, 43600) | One whole quiet block with streets on all four sides, 95 m south of `rail_east`, 125 m from the brewery, 160 m from the south lane, 44 m from the supply-point crane. |

An earlier south-east candidate at (-19900, 35000) was dropped: the brewery vaults, a street through the ring and the
map edge left no room for the yard.

## The three setups

All three share the frame: 16 lattice columns on a 60 m circle, lattice ring girders and cross bracing. The bell sits in
a brick basin of r 28.6 m.

- **A "Säulenring":** the frame stands (36 m, rings at 12 / 24 / 36 m; two tops kinked). The bell has caved into a
  sludge pit. The OP is a walkway on the 12 m ring at the east, reached by a stair tower. The basin wall is a 1.8 m
  cover ring with two infantry breaches. Vehicles stay outside. Retort house, chimney, pipe bridge and coal heaps sit
  to the west.
- **B "Halbes Gerüst":** three west columns lie across the yard as a girder tangle, and three more hang bent. The bell
  is torn in half: the standing north half is a steel cave held by a Soviet squad and an MG nest. The south half of the
  basin is filled with rubble, so a tank road runs in at the south breach and out at the ESE breach toward the south
  lane. The OP sits on the 24 m ring of the standing half, reached by column ladders.
- **C "Gaswerk Kreuzberg":** a whole gas works in one block. The frame is 30 m high. The bell's crown has sunk to
  ground level, so a works road runs N-S through the frame and over the crown. A Soviet observer team sits in a cabin
  on the 30 m ring and watches `rail_east`, where the Shield's response train enters. The retort house and chimney are
  across the east street, joined by a pipe bridge; a small crushed gasholder is in the next block west.

The "Built from" (existing asset) and "New" lists for each setup are in `gso_versions.py` and on the detail pages.
- New pieces: 6 for A, 6 for B, 5 for C.
- Every setup needs one lattice column mesh and one ring-girder bay mesh.
- The `DestroyedSteelTowers` masts (FBX on disk) are candidates for the bent and fallen columns.

## Open questions

- **OP vision:** which system grants the vision bonus at 12 / 24 / 30 m (garrison slot, team-weapon-style spot, or a
  trigger)? What radius? The sheet draws 80 m as a placeholder.
- **Destructible frame:** should the frame be destructible (columns dropping)? None of the setups assumes it.
- **Not verified:** the nav for B's through road and C's crown road was not tested, and no setup was checked against
  the live map (only against the 2026-11-14 generator data plus the POIs built since).
- **Asset sizes:** the sizes of the existing assets (pipes, stair blocks, chimney, tanks) were not measured.

## Built (B "Halbes Gerüst", 2026-12-01)

Set pieces + garrison only (no OP vision, no mission logic). The main thread runs `place()` on the real map, rebuilds
nav once and saves; the builder never saved `Ger_Berlin.umap`.

**Entry points** (`Source/Tools/BerlinMap/poi/gasometer/`):
- `gasometer_place.place()`: every map edit, idempotent (deletes its own `GSO_` actors first), saves nothing. Order:
  clear, landscape, kit, yard, tank blockers, garrison.
- `gasometer_check.check(lanes=True)`: PASS/FAIL lines after a nav rebuild, using the 4 RTS nav filters. It covers the
  through road per class, the breach widths, the west and tangle crossings, the cave, the garrison posts, the footprint
  clear (the clearing rule finds nothing left), an independent bounds-overlap test against every set piece, and
  `berlin_nav_check`.
- `gasometer_layout.py` holds the layout as data (shared with Blender `gso_kit.py`).
- `gasometer_import.run()` imports the kit; `gasometer_navwait.py` is a dry-run nav rebuild helper.

**Dry run** (fresh load of Ger_Berlin, -nullrhi, 12:10): `place()`, then `RebuildNavigation`, then `check()`:
**48 PASS, 0 FAIL**. Running `place()` a second time cleared 46 own actors and 0 new ones; the landscape was left alone
("current = new").

**Assets** (`/Game/RTS_Survival/Blueprints/Environment/Berlin/Gasometer/`, from Blender `BerlinGasometer/Model/FBX`):
- `SM_GSO_FrameStanding`: 61.9 m across, 36.2 m high, 16 UCX on the footings only.
- `SM_GSO_FrameBroken`, `SM_GSO_Walkway` (24 m ring, top 25.1 m), `SM_GSO_BellCrown` (to 9.1 m): no collision.
- `SM_GSO_BellHalf`: r 26 m, 7.8 m high, 17 UCX (the cave walls).
- `SM_GSO_BasinWall_A/B/C`: 1.75 to 1.95 m high, 2 UCX each.
- `SM_GSO_BreachRubble`, `SM_GSO_RubbleFill`: no collision. The fill is the landscape hump.
- `SM_GSO_FallenColumn_08/10/11`: 32 to 36 m long, 6.2 m to each side; no collision.
- `SM_GSO_Tower_003/004/006/009`: LOD0 re-exports of `DestroyedSteelTowers`. 004 is imported but not used.
- Materials: `M_BF_Crane_WornSteel`, `MI_BerlinRuin_Wall/Rubble`, `MI_Berlin_Ruin_Concrete`.

**Labels** (folder `Berlin/POI_Gasometer`, blockers in `/Nav`):
- frame: `GSO_Frame_Standing`, `GSO_Frame_Broken`, `GSO_OP_Walkway`
- basin: `GSO_Basin_Wall_NN` (12), `GSO_Basin_BreachRubble_*` (7), `GSO_Basin_RubbleFill`
- bell: `GSO_Bell_Half`, `GSO_Bell_Crown`
- tangle: `GSO_Fallen_Column_08/10/11`, `GSO_Tangle_GSO_Tower_003/006/009`
- yard: `GSO_Yard_Retort_Shell_S/N`, `GSO_Yard_Retort_Gable`, `GSO_Yard_Chimney`, `GSO_Yard_CoalHeap`, `GSO_Yard_T34Wreck`
- nav: `GSO_Nav_Tangle_08/10/11`, `GSO_Nav_WSW_Breach_09/10`, `GSO_Nav_CaveMouth`
- garrison: `GSO_Strongpoint` (id "Gasometer", player 2: a Mosin squad and a Maxim team in the cave), `GSO_MGNest`,
  `GSO_MGNest_Sandbags`

**Measured nav** (dry run):
- clear width at the column line: S breach 10.75 m (heavy) to 14.25 m (infantry); ESE breach 10.75 to 14.5 m
- road S approach -> ESE exit: 55 m straight, 55-56 m for every class
- west: tanks detour 119-142 m or get only a partial path; infantry go straight through the tangle and the WSW bays
- cave: tanks get only a partial path; the squad and MG posts are on infantry nav

**Clearing** (fresh-load run 12:10): **51 actors, 111 decals, 77 ISM/HISM instances** removed. The instances are
`BER_ISM_*` rubble/props, `FOOT_*` ruin footprints and `DET_I_*` debris. The smoulder fire `ATM_Fire_3` and
`ATM_FireLight_3` were moved onto the basin rubble. No foliage instances were in the footprint.
- The footprint is the 42 m ring (actors whose centre is inside 40 m), the approach and exit roads (6.5 m), the fallen
  columns (7.5 m to each side of their axis), the tower wrecks' mesh boxes, the retort house + 4 m, the chimney (6 m),
  the coal heap (11 m) and the T-34 (5.5 m).
- Actors and instances go when their bounds reach 1.5 m / 1 m into it. Decals, effects and lights go by their pivot.
  `BP_CaptureGerBunker_Flak88`, `BER_Wreck_1` and `BER_PileupWreck_18` are kept.
- Undo record: `Saved/BerlinPOI/gasometer/removed.json`, one entry per run: class, label, folder and transform for
  each actor; owner, component, mesh, index and transform for each instance; and the moves.
  - Dry-run entries are in it too. **The undo record for the real map is the run stamped at the main thread's
    `place()`.**
  - Instances were removed in descending index order per component. Undo by re-adding the recorded transforms.
  - Blueprint actors can be respawned from the record, because their class names the asset. Native-class actors
    (`DecalActor`, `NiagaraActor`, `StaticMeshActor`, lights) are recorded with label, class, folder and transform,
    but not their material, system or mesh. Restore those by label from
    `Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_prePOI.umap`. This is the same depth as the airfield record.
- Landscape: region (562, 905)-(683, 1017). Originals are in `Saved/BerlinPOI/gasometer/land/orig_*`; the edited region
  is in `new_*`.

**Deviations from the sheet:**
- Column 8 is a 4 m stub whose upper part lies toward 250 deg, as the third thrown-down column.
- The breaches follow the column bays: S = bay 7, ESE = bay 4, WSW = bays 9 + 10 (closed to vehicles by blockers).
- The OP walkway and ladders are scenery without collision. No unit can stand on them, and there is no vision bonus.
- The retort house is two `E5` shells and a `B4` firewall, 26 m long (sheet: 30 m).
- The chimney is `BP_Dest_PostApo_Chimney` scaled to 30 m.
- The tangle is visual (no collision). Tanks are stopped by `BP_NavBlocker_VolumeBlockTanks` volumes 10 m wide.

**Trap (blockers):** `BP_NavBlocker_VolumeBlockTanks` spawned and then scaled in the same editor session keeps its
spawn-time modifier, a patch of about 2 m at the pivot, through `RebuildNavigation`. That was the 18 FAILs of the first
run. `place()` toggles the Box's `can_ever_affect_navigation` with `set_editor_property` after scaling, which
re-registers it. Don't edit the Box's other nav properties on a placed instance: each `set_editor_property` reruns the
construction script and resets earlier instance edits. A map loaded from disk registers the saved scale, so the saved
map is fine.

**Not verified:**
- The look: the editor ran -nullrhi and no pictures were made.
- The garrison spawning and fighting in PIE.
- The garrison against the mission detection zones.
- The blockers after save and reload. This is inferred from the map's own `BER_TankBlock_*` volumes.
- That shells and sight pass through the tangle (the columns have no collision).
- `GSO_Nav_Tangle_10` on its own. Its tank lines end with "path none". An endpoint probably lies in the pocket
  between the col 10 and col 11 blockers, so the line does not test that blocker alone. The other five blockers show
  real detours.

**Follow-ups:**
- OP vision bonus and an OP post on the 24 m walkway (needs walkway collision or a nav link). These are mission scope.
- Decide whether the frame or tangle should be destructible, or cover for infantry (no cover component now).
- Look pass on the GPU: steel tint, rubble fill, basin seams, the scale of the tower wrecks.
- Placeholder garrison strength.
- `SM_GSO_Tower_004` is unused.
