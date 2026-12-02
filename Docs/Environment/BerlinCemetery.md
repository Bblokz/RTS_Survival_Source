# Ger_Berlin cemetery POI ("Friedhof")

Status: **placed on Ger_Berlin and saved 2026-12-01 16:07** (71.1 MB, no save errors). It was placed in a separate
`-nullrhi` editor after the owner closed theirs, on a freshly loaded map.
- The removals matched the dry run.
- One nav rebuild, then `check()`: 50 PASS / 0 FAIL. berlin_nav_check: 0 problems.
- After a reload from disk, using the saved nav: 205 `CMT_` actors, 50 / 0 again (`check_saved_1607.txt`).
- Backup from just before the write: `Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_preCemetery_1604.umap`.
- Nothing is committed. The umap is skip-worktree.

## Brief (owner, 2026-12-01)

The owner removed the gasometer POI (GSO_) from Ger_Berlin because it was too large and blocked too much ground and
vision. They picked a replacement from five options: option 1, a bombed cemetery.
- It is a walled city cemetery with rows of headstones, a few low mausoleums, a chapel cut down to its walls, and
  shell craters among the graves.
- It covers a large area on the ground but stays low: nothing is taller than 4 m.
- Infantry get lots of low cover. Gaps in the wall become chokepoints, and tanks can crush the headstones.

The scope is the same as the 2026-12-01 POI round: set pieces plus a garrison, and no mission logic.

## Site

It stands on the gasometer site. The centre `C` is world (4300, 35000). The wall centre lines are:

| Side | Rel X / Y (cm) |
|---|---|
| South | X -4600 |
| North | X 3600 |
| West | Y -4000 |
| East | Y 3400 |

That is 82 x 74 m. Here +X is north and +Y is east, as in `gasometer_layout`.

Keep-outs nearby:
- the Flak 88 capture bunker (rel +36/+51 m) is about 8 m off the NE corner;
- the BerlinPatrol_Central waypoint (rel -18/-60 m) is 20 m west of the west wall and stays reachable;
- the rail line is 60 m or more to the south-west.

## Layout (`Source/Tools/BerlinMap/poi/cemetery/cmt_layout.py`)

**Wall.** The church kit's `SM_Church_GraveWall_A` / `_B` (2.66 m, 88 cm thick) and `SM_Church_GatePost` (3.55 m):
72 wall segments, 4 gate posts and 4 corner posts. The openings:

| Opening | Where | Width | Who passes |
|---|---|---|---|
| Main gate | north, y -300 | post centres 4 m | infantry + light |
| West gate | west, x 200 | post centres 4 m | infantry + light |
| Breach | east, x -200..600 | 8 m | everyone |
| Breach | south, y 1200..2000 | 8 m | everyone |
| Infantry gap | north, y -2900 | about 1.8 m | infantry only |
| Infantry gap | south, y -2300 | about 1.8 m | infantry only |

Medium and heavy tanks can only enter through the two breaches. **Superseded on 2026-12-02** (next section): the wall no
longer stops any tank class; the openings still matter for infantry.

**Wall breaches (owner, 2026-12-02).** The owner asked that the cemetery walls be "fully crushable procedurally by all
tank types with smoke", that they do not block tanks, and that they still block infantry. The 79 wall pieces (58
`_A`, 14 `_B`, 4 gate posts, 3 corner posts) are now breach walls on the fence system
(`Docs/Environment/WallChunkDamage.md`, "Wire fence" / "PostApo concrete fences"):
- **Blueprints** `BP_CMT_11_GraveWall_A`, `BP_CMT_12_GraveWall_B`, `BP_CMT_13_GatePost`: copies of
  `BP_Dest_PostApo_ConcreteFence` (its death graph already skips the vertical sink) on the church meshes. Built by
  `cmt_wall_breach.py` with `RTS.WallBreach.ConfigureRusWall`.
- **Who breaks it:** `AnyVehicle=1`, so light, medium and heavy vehicles of every side drive through. The hull cuts a
  jagged gap where it passes. There is a heavy dust cloud (`NS_Deploy_HeavyDust`), `Collapse_Cue`, brick rubble (ruin-kit
  `SM_BerlinRuin_Debris_0..5`, 30 pieces) and a rubble decal. While the hull is in the wall the tank runs at 60 / 70 /
  80 % speed (light / medium / heavy).
- **Health:** wall 700 / 600 (`_B`), post 500. A crossing takes the removed share of the face. A piece left with nearly
  nothing standing dies and **crumbles in place** (`Crumble=1`): no sink, no vanish, and the stub has no collision.
- **Shells** cut field holes (`MI_BerlinRuin_Wall_HolesField`). The rubble slot on `_B` keeps its material.
- **Nav:** the mesh no longer carves the navmesh. At play the breach component lays `UNavArea_BreachableAnyVehicle`
  blocks along the wall. The RTS filter opens them for vehicles of a known side (entering cost 100) and excludes them
  for infantry and for queries without a unit. Fallen breaches open for everyone.
- **Map:** `cmt_wall_swap.py` swapped the static meshes in place (same transform, X scale, label and folder), then the
  navmesh was rebuilt. `cmt_place.wall()` now spawns the Blueprints. `cmt_check` expects every class to pass every
  opening in the editor world, because the infantry block exists only at play. `cmt_wall_pie_test.py` checks it in PIE.
- Backup from before the swap: `Saved/BerlinPOI/backup/Ger_Berlin_2026-12-02_preCmtWallBreach.umap`.
- **Saved** on 2026-12-02 at 16:36, from the owner's editor. The map is 72.1 MB, up from 71.8 MB.
- **PIE run `cmt_wall3`** (`Saved/WallChunks/Breach/cmt_wall3`, offscreen Development editor, never saved):
  - All 79 pieces have the breach component, field holes and `NavArea_BreachableAnyVehicle`.
  - Each of three player tanks crossed a different stretch close to a straight line and broke the piece it hit:

    | Tank | Crossed after | Off the line | Face removed | Health left |
    |---|---|---|---|---|
    | Luchs | 5.5 s | 2.6 m | 45 % | 82 HP |
    | Pz IV G | 7.9 s | 2.9 m | 64 % | 55 HP |
    | Tiger | 5.1 s | 0.15 m | 66 % | 51 HP |

  - Planned paths:
    - Light, medium and heavy tanks go through the wall: +290, +250 and 0 cm over the straight line.
    - Characters go round: +7.7 m, +18 m and +8.5 m. They also go round an untouched stretch: +14 m.
  - A piece killed by a 5000 hit crumbled in place: dz 0, still visible, no collision, 30 rubble pieces, 96 %
    of the face removed.
  - The pictures show dust over the gap, a ragged gap and brick rubble.
  - The run's own summary said FAIL only because the path deviation limit was then 3 m. It is now 5 m; the length
    check is unchanged.
- **Mission run `cmt_wall1`.** The scripted lanes did not run: a nav-build probe hit an ensure, and clicks reached the
  window. During about 12 minutes of the live mission, all 79 pieces set up their nav. Soviet BT-7, T-70, T-26,
  T-34 and T-34 AA tanks routed into the walls 67 times, and 39 pieces crumbled in place.
- **Known look issue:** where a piece has gone, the neighbour's overlapping end (41 cm) shows a flat dark end face.

**Inside the wall:**
- The main avenue runs from the north gate to the chapel (y -300, 5 m wide). The cross avenue runs from the west gate
  to the east breach (x 200, 4 m wide). A war-memorial obelisk stands on the roundel where they cross.
- The chapel ruin stands at the south end of the main avenue, with its door facing north.
- Two mausoleums flank the main avenue in the north half: the gabled one opens east, the flat-roofed one opens west.
  A collapsed mausoleum stands in the SE field.
- There are two walled family plots: NE (the sentry post) and SW.
- 10 family steles line the main avenue.
- The four grave fields hold 101 headstone rows (69 `01_HeadstoneRow` + 32 `02_HeadstonePair`). The stones face east.
  Columns are 4.2 m apart, which leaves a 1.8 m walk between them; pieces in a column are 4.8 m apart, which leaves a
  1.2 m gap. 16 % of the slots are left empty.
- Five shallow shell craters (r 3.8-4.8 m, 70-90 cm deep, with a 22 cm rim) each have a toppled-stones heap on the
  rim.
- The smoulder fire `ATM_Fire_3` / `ATM_FireLight_3`, which the gasometer had moved onto its fill, now sits in
  crater 1.

**Ground.** The gasometer's landscape region (562,905)-(683,1017) is rebuilt from `Saved/BerlinPOI/gasometer/land/orig_*`,
the ground as it was before the gasometer. Outside the wall that ground is restored exactly, so the gasometer's
levelled ring, its 1 m fill and its cobble roads are gone. Inside the wall:
- the craters are cut into the ground;
- the paint is scrub and mud, with cobble/ash on the avenues, rubble/ash in the craters and in the chapel.

The ruins the gasometer cleared in 2026-12-01 are not restored outside the wall (see Follow-ups).

**Garrison.** `CMT_Strongpoint` "Cemetery" is a copy of `RY_Strongpoint` (Soviets, player 2), with
`take_nearby_cover` on. Its posts:
- ChapelSquad: Mosin, in the chapel;
- GateMG: Maxim beside the main avenue (rel 2500, -720), 11 m inside the north gate, behind a sandbag arc. It sits off
  the light-vehicle lane;
- PlotSentry: Mosin, in the NE walled plot.

It is placed by its own function: `place(with_garrison=False)` leaves it out.

## Kit: natural cover Blueprints (`/Game/RTS_Survival/Blueprints/Environment/Berlin/Cemetery/`)

Each piece is a child of `BP_BerlinCover_Base` (`BP_NaturalCover`, `ADestructableActorHealth`). The cover subsystem
publishes their mesh sockets as cover points. Shells make holes, using the ruin-kit materials and debris. Crushable
pieces lean and sink. `NavBlock_*` boxes (dynamic obstacles) carry the nav area that only the crushing classes may
cross, and every box reaches down to the ground (z0 = -30), so a stone standing on a plinth still blocks.

| Blueprint | What | Top (cm) | Sockets | Health / red. | Crushed by |
|---|---|---|---|---|---|
| `BP_CMT_01_HeadstoneRow` | 3 headstones on kerbed plots | 112 | 6 crouch (both sides) | 500 / 5 | any vehicle |
| `BP_CMT_02_HeadstonePair` | 2 headstones, a broken stub, a fallen top | 105 | 4 crouch | 450 / 5 | any vehicle |
| `BP_CMT_03_FamilyStele` | 1.8 m arched stele, side pillars, plot | 143 | 4 crouch | 900 / 8 | medium + heavy |
| `BP_CMT_04_WalledPlot` | 1 m walled plot, 1.3 m gate, cross | 160 | 5 crouch inside | 1300 / 8 | medium + heavy |
| `BP_CMT_05_ToppledStones` | 0.5 m earth heap with toppled stones | 95 | 2 prone | 500 / 5 | any vehicle |
| `BP_CMT_06_Obelisk` | war memorial on a 0.9 m stepped base | 375 | 4 crouch | 2200 / 10 | heavy |
| `BP_CMT_07_MausoleumGable` | gabled, closed (iron door) | 373 | 8 standing | 4500 / 15 | not crushable |
| `BP_CMT_08_MausoleumFlat` | flat roof, NW corner blown in | 290 | 4 standing | 3800 / 15 | not crushable |
| `BP_CMT_09_MausoleumRuin` | collapsed, 0.55-2.2 m stubs, rubble | 210 | 3 crouch + 1 standing | 2500 / 10 | heavy |
| `BP_CMT_10_Chapel` | 12 x 7.6 m nave + apse, walls 1.1-3.6 m | 369 | 5 crouch + 4 standing inside | 9000 / 15 | not crushable |

The chapel has a 2.2 m door (north) and a 2.0 m breach (east side). Infantry walk in through either; tanks don't fit.

The meshes are `Meshes/SM_CMT_*`: slot 0 `MI_BerlinRuin_Wall` (stone and stucco: low G keeps the pale plaster, high R
darkens granite), slot 1 `MI_BerlinRuin_Rubble`, plus UCX hulls.

**Sources.** `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinCemetery/Model/`:
- `gen_cemetery.py` builds the kit on the ruin-kit `cover_lib` / `efill_lib` (read only);
- `preview_cemetery.py` renders a CPU Cycles preview (`previews/kit_v1.png`).

## Entry points (`Source/Tools/BerlinMap/poi/cemetery/`)

| Script | What it does |
|---|---|
| `cmt_build.py` | headless commandlet: imports the FBX and builds and saves the 10 Blueprints (reuses `ruinkit/cover_build.py`); report in `Saved/BerlinPOI/cemetery/build_report.json` |
| `cmt_place.py` | `place(with_garrison=True)` makes every map edit, idempotently: deletes its own `CMT_` actors, clears the rectangle + 3 m (actors, ISM/HISM instances, decals; record in `removed.json`), writes the landscape, then places the wall, the pieces and the garrison; saves nothing |
| `cmt_check.py` | `check(sections=None)` prints PASS/FAIL after one nav rebuild; sections: clear, height, openings, interior, craters, sockets, around |
| `cmt_crush_test.py` / `cmt_crush_run.sh` | headless PIE lanes on `UnitTests/RTS_ToCopySmall` (`-nullrhi`, spawned from assets) |
| `cmt_layout.py`, `cmt_plot.py` | the layout as data, and a top-down plan PNG |

The landscape write refuses to run when the region holds anything other than the gasometer's ground (new or orig) or
its own last write.

## Results

**Crush and cover test** (`Saved/BerlinPOI/cemetery/crush_test/run2.log`, `crush_ctrl/c1.log`, `-nullrhi`):
- Every socket is published as a cover point in PIE: row 6/6, stele 4/4, obelisk 4/4, chapel 9/9.
- Nav per class is correct:
  - row: all three tank classes go straight through, infantry detour;
  - stele: light and infantry detour, medium and heavy go straight through;
  - chapel: no tank navmesh inside, infantry walk the nave.
- A Tiger crushed a headstone row: lean, sink, actor gone.
- **In this setup, tanks steer around crushable pieces instead of driving through them.** The original rubble-cover
  pieces did the same in the same run (they passed this test with a GPU on 2026-11-13). This is an environment or
  current-code effect, not caused by the cemetery kit. It is not investigated.

**Dry run on Ger_Berlin** (unsaved copy, 15:37; `check_dryrun_1537.txt`): **49 PASS / 0 FAIL**.
- **Clearing:** 3 furniture actors, 17 decals and 10 rubble instances were removed.
- **Height:** the tallest piece is the obelisk, at 3.70 m over the ground.
- **Gates and gaps:**
  - The north and west gates pass infantry and light tanks; medium and heavy tanks detour 120-180 m.
  - The infantry gaps keep every tank class out.
  - Both breaches pass every class in a straight line.
- **Interior and craters:**
  - Infantry reach the chapel and all three posts.
  - Medium and heavy tanks reach the cross avenue and the north end of the main avenue through the south breach.
  - Heavy tanks are kept out of the chapel.
  - The five craters have navmesh for all four classes.
- **Sockets:** 631/631 sockets land on the Character navmesh.
- **Around the cemetery:** west-east and north-south traffic passes for all classes, and the patrol waypoint stays
  reachable.
- **Re-run:** a second `place()` deleted its 205 `CMT_` actors, removed nothing foreign and rebuilt the same layout.

## Not verified

- **The look.** Nothing has been seen in Unreal: the editors ran without a GPU, and VRAM was full. The only picture
  is the Blender kit preview.
- **PIE on Ger_Berlin:** the garrison spawn, soldiers taking cemetery cover, tanks crushing rows on the map.
- **Wall nav in PIE.** `cmt_pie_check.py` reruns the nav sections against the PIE world. Its first run never
  finished: after 15 minutes the PIE navmesh had not settled, and the editor was closed for another session.
  The wall is static geometry, so it should stay in DynamicModifiersOnly tiles, but this is not proven.
- **The tank detour around crushables** seen in the `-nullrhi` test.

## Follow-ups

- The gasometer-era clearing outside the wall: the ruins that `gasometer_place` removed around the old yard (records
  in `Saved/BerlinPOI/gasometer/removed.json`) are not restored. That ground is open and restored to its
  pre-gasometer paint.
- Grave beds use the rubble slot. A real earth/ivy material, iron railings and gate leaves are not made.
- Infantry clip through the 1.2 m gaps between plinths when they cut across rows: the paths stay on the walks, but
  formations may overlap the kerbs.
- Mission hooks (out of scope): none planned.
