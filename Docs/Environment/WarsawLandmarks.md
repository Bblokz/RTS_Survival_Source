# Warsaw landmarks

Ruined landmarks of `Ger_Warschau` (package `Landmarks` of `Docs/Campaign/WarsawBuild.md`): real places after the razing of 1944 and 32 years of neglect.

| What | Where |
|---|---|
| Blueprints, meshes, materials | `/Game/RTS_Survival/Blueprints/Environment/Warsaw/Landmarks/` |
| Blender kit | `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawLandmarks/` (`gen_wlm.py`, `wlm_lib.py`, `warsaw_landmarks_kit.json`) |
| Build, test, placement | `Source/Tools/WarsawMap/landmarks/` |
| Places on the map | `Saved/Warsaw/landmarks/placement.json` (written by `make_placement.py`) |

Units cm, pivot on the ground in the middle of the footprint, modelled in map direction (yaw 0).

| Blueprint | Footprint (N-S x E-W) | Units | What the player recognises |
|---|---|---|---|
| `BP_WAR_RoyalCastle` | 38 x 24 m | blocked | courtyard plan, arcaded river front with one gable (east), stump of the clock tower with the gate (west), heaps |
| `BP_WAR_GrandTheatre` | 20 x 44 m | blocked | colonnade and half a pediment (south), round burnt-out hall, stage wall |
| `BP_WAR_Prudential` | 17 x 22 m | blocked | bent steel frame, 37 m, mast folded over, a few hanging floors |
| `BP_WAR_CentralStation` | 24 x 76 m | blocked | long roof sunk in the middle, burnt trains, round head building with the letters (read from the east) |
| `BP_WAR_SigismundColumn` | 14 x 12 m | walk round | pedestal, shaft broken in three towards the north-east, bronze king |
| `BP_WAR_SaxonColonnade` | 20 x 6 m | infantry through the three arches | three plain arches, broken column stumps on both sides |
| `BP_WAR_SaxonFountain` | 12 m round | blocked | dry basin, upper bowl slid off |

## Damage

- Nothing here is ever destroyed. The first four and the colonnade are children of the native `ABellTower` without bells: 16,000
  health that stops at a quarter, and loose parts (`Mesh_Drop_*`, tags `WarStage1..3`) that fall at 93, 80 and 60%. The class reports
  an error without a ring sound, so one is set and the first ring lies ten million seconds away.
- Column and fountain use `ADestructableEnvActor` with 100,000 health, as the Paris landmarks.
- Each section with flat walls has its own `Holes_*` (`UWallHoleDamageComponent`). Holes depend on lost health: change
  `MaxHiddenShareWhileAlive` (8, or 60 for column and fountain) only together with the health.
- Steel frame, hanging floors, station roof and the king have no collision: shells and orders go through.
- Navigation comes only from the hidden `NavBlock_*` boxes. Rebuild the navmesh after placing or moving a landmark.

## The Prudential and the camera

At normal zoom the camera hangs 24 to 28 m high, inside the height of the tower, and nothing in the game fades things near the lens.
So there is only open steel between 20 and 29 m: no floor plates, no stone. `check_camera.py` in the kit folder measures it against a
plain 12 m house on the same plot. Run it again after any change to the tower.

## Surfaces

- `MI_WAR_Lmk_Masonry` (and `_Masonry_Holes` for shell holes) carries every wall, roof, frame and floor. It is an instance of the Paris ruin
  wall, the family of the tenements, with one own texture pair: `T_WAR_Lmk_Face_D` (clean side: plaster, sandstone, concrete, iron, tar,
  paving) and `T_WAR_Lmk_Core_D` (what shows where the face is lost: brick, rust). 15 strips, 16 m wide; the list is in `lmk_atlas.py`,
  the pictures come from `lmk_textures_gen.py` (needs 3 GB: run it through the lock tool).
- Pale stone is kept dark on purpose (`aged()` in the generator: soot below the ledges, dirt at the foot), so that the theatre front does not
  outshine its square. Goal: lightest 5% of a game picture not above 140, measured by `landmarks_game_views.py sheet`.
- Vertex colour: red soot, green share of the face that is lost, blue dust. The kit paints it per building (`SKINS` in `wlm_lib.py`).
- Broken wall tops are stepped brick courses with their own strip.
- `Mesh_Foot` is the rubble apron and the courtyard paving: no collision, no effect on navigation, no shadow. It reaches past the footprint
  and thins out before the roads.
- Birch, bramble and grass are darker, dry copies of the ore flora and Kursk instances. No new master material.

## Rebuild

1. `python run_locked.py ue landmarks -- python lmk_textures_gen.py`, only after a change to the strips or colours;
   `sh cmdlet.sh run_textures.py tex_import` then imports just the two pictures. Nothing may have `Ger_Warschau` open while it saves.
2. `Blender5.0.exe -b --factory-startup --python gen_wlm.py [-- castle theatre prudential station column colonnade fountain]`; look at it with
   `preview_wlm.py` (preview lane), check tall changes with `check_camera.py -- <name>`.
3. `sh cmdlet.sh run_build.py build` imports textures and meshes, checks size, hulls, slots, vertex colours and LODs, and builds the Blueprints.
4. `sh landmarks_test.sh logic` checks navigation, holes, falling parts and survival without the graphics card.
5. `landmarks_gpu_pictures.sh` takes pictures of `Ger_Warschau` in the running game, then after damage (graphics card, at most 8 minutes, saves nothing).
6. `python make_placement.py`, then the map importer.
