# Berlin roads (Ger_Berlin + Coop_Berlin)

The roads are baked, terrain-conforming Nanite meshes built from the lane polylines in
`Saved/Berlin/terrain/Ger_Berlin_layout.json`. The craters have geometry (broken slabs and rubble), a dug bowl in the
landscape and a random water-crater decal on top. Concept set A of each tier:

| tier | concept | used on |
|------|---------|---------|
| M_A main | Asphaltallee mit Strassenbahn (26 m, tram rails, granite kerbs) | road_east, central_lane (stops before the blast crater) |
| D_A medium | Grosspflaster-Strasse (~15 m) | north_lane, south_lane (2 runs), flank_lane (2 runs) |
| S_A small | Kopfsteingasse (7 m, no kerb) | flank_spur |

Every run starts from the ORIGINAL exports in `Saved/Berlin/roads/land_<TAG>/`, so a re-run is idempotent.
`TAG` is `Ger` or `Coop`.

## Run order

1. Textures (Blender folder `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRoads/Concepts`):
   `python rd_atlas.py M_A,D_A,S_A` and `python rd_parts_tex.py` produce tiling 40 m atlases and the kerb/rail/rubble
   sheet.
2. Export: do this once per map, with the map loaded in the throwaway editor. You need the landscape r16, the layer
   r8s and `decals.json` in `land_<TAG>/`, then `rd_obstacle_probe.py` (TAG set) for `obstacles.json`.
3. Plan: `python rd_plan.py <TAG> all`. It writes `plan_<TAG>/`: meshes/*.npz, new_height.r16, new layers, plan.json,
   delta.npy and previews.
4. FBX: `Blender5.0.exe -b --factory-startup --python rd_fbx_blender.py -- <plan dir>`.
5. Editor (`berlin_cmd.py`, `exec(open(rd_ue_build.py).read()); TAG='Ger'`):
   `step_assets(textures=True)` or `import_meshes()`, then `delete_stale_meshes()`, `dump_movers()`.
   Then run `python rd_moves.py <TAG>`.
   Then `step_place()`, `step_land()`, `apply_moves()`, `save_map()`.
6. Checks: wait for the navmesh, then run `berlin_nav_check.run()` and `rd_crater_nav.py` (paths past and into each
   crater). Take shots with `rd_shots.py`.

## Rules baked into the planner

- The road edge stops at obstacles (ruins, rail beds, the river, bridges, craters and sinkholes). It also stops where
  ground and profile differ by more than +45 / -25 cm. Ends break off on a ragged line and sink, and kerbs and rails
  stop 2.6 m short.
- Landscape: graded 5 cm under the road, with the outside change clipped to [-40, +15] cm. Crater bowls dig up to
  1.1 m deep with a throw-side lip, painted mud and rubble.
- Craters: existing crater decals on the carriageway are reused as sites. Random sites are then added at 1 per
  45/60/75 m, away from gates, spawns, starts, captures and bridges.
- Decals: `RDDECAL_*` uses darker child MIs of the Dirt, Bricks and Scorched water-crater MIs (never Concrete, which
  gives a pale halo). The pick is seeded by position. Old crater decals under the road are hidden in
  `Berlin/Roads/ReplacedDecals`; a later plan restores them if it no longer covers them.
- The ground under every standing actor (obstacle cell over 40 cm high, dilated 1 m) is frozen at its old height,
  inside the footprint too. Some lanes run under the Soviet base buildings, the Zoo flak tower, Forge targets and the
  capture bunkers; the road mesh passes underneath them, hidden.
- Props within 60 cm of the old ground are re-seated by dz. The prefixes are in `RESEAT_PREFIX`.
- For Coop (TAG != Ger), every cell whose height differs from Ger_Berlin (co-op terrain work, for example the AI
  Radixite field) is kept out of the road and the grading. Its meshes go to `Meshes_Coop/`.

- Kerbs (M_A, D_A) are real geometry baked into each road chunk: 95 cm granite stones on a 1 m pitch (5 cm dark
  joints), 30 cm wide, chamfered top (4 cm road side, 1.5 cm back), standing `KERB_PROUD` = 4 cm (+-1) over the
  pavement. `MeshBuf.kerb` emits them as npz material 2; `rd_fbx_blender.py` welds each stone into a closed solid
  (outward normals) and puts it in the Parts slot. The chunks have no collision and do not affect navigation, so the
  kerbs never block units or change the navmesh. The Parts atlas kerb quarter is plain speckled granite with a soft
  tone drift. Before 2026-12-21 it used quantized palette patches that looked like camouflage and made the stones
  read as paint. To change only the kerbs: re-run `rd_plan.py <TAG> all`, check that `plan.json` names, pivots and
  `delta.npy` are unchanged, then run `rd_fbx_blender.py` with the `SM_BerlinRoad_M_A` / `SM_BerlinRoad_D_A` filters
  and `import_meshes(filter)`. You do not need to place, land or save a map.

## Junctions and level crossings (2026-12-21, `rd_junc.py`)

- One road per stretch: a later lane is dropped where its centreline lies more than 1 m inside an earlier road
  (`Road.margin`). Its runs get end types: `free` (ragged break-off) or `merge` (joins the earlier road). A run that
  leaves an earlier road and returns within 40 m is dropped. road_east is a composite: Frankfurter Allee, then
  central_lane from Alexanderplatz on (`composite_line`). central_lane keeps only its start stub.
- Every `merge` end gets a junction piece (`SM_BerlinRoadJunc_*`, folder Berlin/Roads/Junctions). The zone is a
  capsule of radius B.half + 7 m round B's centreline where the two footprints overlap. Road chunks drop their
  triangles 1 m inside it, and their kerbs 0.5 m inside it. The piece is a 25 cm grid over the union of both
  footprints (3 m closing) with one carriageway surface (5 m closing, gore filled). Kerbs run on the carriageway
  contour, with a flush granite row on the A seam. Two tram roads get B's tracks Hermite-curved into A's.
  Texture coordinates follow the owner road; cells beyond its band mirror back into it (`fold`). The landscape
  under a piece is graded to the piece's own surface.
- Level crossings: any lane crossing a `rail_splines.json` spline at 15 degrees or more. The rail mask is cleared
  25 m round the crossing, and the road is raised flat to the rail heads (spline z + 112.5 cm; road 4 cm under the
  plank tops) with 10 m smoothstep ramps and no camber or kerb on the deck. The `_deck` mesh has oak planks between
  and beside the rails (a few missing) and dark flangeways. The `_furn` mesh (cast shadow) has St Andrew's crosses
  on the right of both approaches about 7 m from the track, and barriers: one boom raised, one snapped with the rest
  lying on the road. It uses the Furn atlas (`rd_furn_tex.py`, MI_BerlinRoad_Furn).
- Built crossings: south_lane1 x RY_Rail_Main (-3609, 33789; next to BerlinPatrol_South) and flank_lane3 at
  (8500, -42028). At (-1968, 18881), south_lane1 runs along the rail (0.4 degrees): no crossing.
- npz files carry a `slots` list of material names. Blender folds kerb mat 2 into slot 1 and moves 3+ down by one;
  UE assigns materials by slot name. Plan chunks carry `folder` and `shadow`. The planner re-accepts last plan's
  craters first, so trimming roads does not reshuffle them.

## Sett colour (2026-12-22)

- The carriageway stones (setts, gutter rows, stones showing through the asphalt, the S_A field stones) are graded in
  `M_BerlinRoad` to the grey of the landscape's Film mix cobbles. Asphalt, rails, kerbs, mosaic and slabs are untouched.
- Selection: `_M` blue of M_A / D_A / S_A is a mask painted by `rd_atlas.py` (`rd_paint.shade(..., stones)`). It was an
  unused height before. On Parts and Furn blue is still a height, so `SettsGrade` must stay 0 there.
- Parameters (group Setts; values in `SETTS_DEFAULTS` / `SETTS_INSTANCES`): `SettsGrade` 0 = plain texture, 1 = graded;
  `SettsBrightness`, `SettsSaturation`, `SettsContrast`, `SettsTint`, `SettsLumaMid`. If `Film_Cobble*` changes on the
  landscape, retune these.
- Rebuild only this, in a commandlet: `step_setts()`. It needs no mesh import and no map save.

## Cobble depth (2026-12-29)

- `MI_BerlinRoad_M_A`, `_D_A` and `_S_A` use a new master, `M_BerlinRoadCobble`: a copy of `M_BerlinRoad` with a 4 m
  stone tile on the setts and a short parallax search that fades out between 12 and 24 m from the camera.
- `M_BerlinRoad` is unchanged. Paris, Warsaw, Parts and Furn still use it.
- **Trap:** `build_material()` and `step_setts()` in `rd_ue_build.py` set the old parent again, which removes the
  cobbles without a warning. After running them, set the parent of the three instances back to `M_BerlinRoadCobble`
  and save them; the cobble values stay in the instances.
- Off again: switch `CobbleOn` off in an instance. That gives the old look at the old cost.
- Gutters, rails, manhole covers and asphalt are protected by position (`CobbleLayout`, `CobbleHasRails`,
  `CobbleHasCover`), so these instances fit only the Berlin road meshes.
- Textures `T_Cobble_<Setts|Field>_<CA|NRH|H>` never stream (about 34 MB): the streamer cannot see the tiling.
- Cost, RTX 4070, 2560x1440, road filling the screen: at most about 0.02 ms more than before.
- Scripts: `cobbles/`. They ran from `Saved/CobbleDepth` (not in git) and still point there for textures and backups.

## Landscape on the road edges (2026-12-29)

- `M_BerlinRoadCobble` blends the outer edge of the road into the landscape colour from `RVT_Environment`, so the edge
  follows whatever ground is painted beside it. Only the colour is read (one texture layer).
- The distance to the edge is in vertex colour red: 0 on the outer edge, 1 from 4 m inward. Meshes without vertex
  colours read as 1, so they show no blend.
- Run order: `rd_plan.py`, `rd_edge.py`, `rd_fbx_blender.py`, then `import_meshes()`. Without `rd_edge.py` the import
  still works, but the blend is gone.
- Parameters: `EdgeWidthM` 1.5 (S_A 0.8), `EdgeDust` 0.25 (S_A 0.15), `EdgeStrength` 1. 2.4 m buried the pavements.
- Off again: switch `EdgeBlendOn` off in an instance.
- Cost, RTX 4070, 2560x1440, road filling the screen: about 0.05 ms at 45 m and 0.1 ms at 12 m.
- Scripts: `cobbles/edge_*.py`.
- `T_BerlinRoad_<D_A|M_A|S_A>_*` never stream. From 45 m the streamer asked for 64 to 128 px (S_A) and 256 to 512 px
  (D_A, M_A) of 2048, which removed the wheel stains and turned the puddles into smooth white patches. This was not
  caused by the edge blend: the old meshes have the same UV density.
- Trap: editor pictures taken with `r.TextureStreaming 0` hide this. `edge_check.py` with `PLAY=1` checks it from the
  player camera, `stream_read.py` prints the loaded sizes.

## Assets

`/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads/`: Textures, Meshes (Ger), Meshes_Coop, Decals,
M_BerlinRoad, MI_BerlinRoad_<tier|Parts>. Actors: `RD_*` (folder Berlin/Roads/<lane>) and `RDDECAL_*`.

## Known

- Ger_Berlin crater nav flags 1 of 62 since the junction pass: road_east_07 (was central_lane_05) at (7868, 13322),
  HeavyTank gets no path past it, near the HeapCover rubble with no navmesh at about (8200, 14160). Not compared
  against a pre-road Ger backup.
- A plain `UnrealEditor.exe ... /Game/...` launch from Git Bash mangles the map path (opens StartGame): prefix it
  with `MSYS_NO_PATHCONV=1`.
- Coop_Berlin central_lane legs 0 and 1 are blocked for vehicles. This was already the case on the pre-road backup.
- Not built: side streets with S_A, tram masts, lamps and street trees from the concepts.
