# Paris terrain (Coop_Paris)

The map is built by script from the layout `MapDesigner/ParisCoop/paris_A.layout.json`. Nothing in it is placed by hand.
Code: `Source/Tools/ParisMap/terrain/`. Output, pictures and logs: `Saved/Paris/terrain/`.

| Step | File |
|---|---|
| Heights, paint, river, nav boxes | `paris_terrain_gen.py` (class `Gen`) |
| City, streets, trees, craters, resources, ruined belt | `paris_dress_gen.py` (runs the terrain too; this is the one to run) |
| Level actors, landscape, grey boxes, nav areas, light, sky | `paris_map_build.py` |
| Road meshes of the avenues and quays | `paris_roads_gen.py` (called by the dress step), `paris_roads_import.py`, `paris_road_textures.py` |
| City, roads, river ends into the map | `paris_dress_place.py` |
| Packages of the other agents | `paris_placement_import.py` |
| Haze, sky and ground materials (commandlet, no map open) | `paris_haze_material.py`, `paris_ground_material.py`, `paris_ground_textures.py` |
| Back streets and the ruined edge outside the play area | `paris_back_streets.py` (called by the dress step) |
| Openings that a squad passes and a heavy tank does not | `req/gap_grid.py` (editor), `gap_scan.py`, `gap_fill.py`, then the dress step again with `PARIS_FILLS=1` |
| Narrowest place of every planned Tiger route | `route_widths.py <tag>` (after `req/gap_grid.py`) |
| What a new state moves or removes, for the teams whose fires and sounds hang on it | `moved_list.py <old folder> <new folder>`: `moved.json`, `houses.json` |
| Path lengths per agent class, player 1 against 2, bridge lanes | `paris_nav_check.py` |
| Test drives and pictures with units, in play mode | `paris_play.py` |
| Old paving, kerbs, slabs as meshes (Blender, then editor) | `blender/gen_yards.py`, `paris_yards_import.py` |
| Fallen zinc roofs (Blender with the house kit's `parislook.py`, then editor) | `blender/gen_roofs.py`, `paris_roofs_import.py` |
| Darker ballast, the yard's own track mesh, brown sleepers (commandlet) | `paris_ballast.py`, `paris_track.py` |
| River mud without the repeating black spots | `paris_sludge.py` |
| Width of the ways round the Tower | `req/nav_grid.py`, then `nav_widths.py` |
| Places where a turning Tiger can hit something | `req/turn_scan.py` |
| The fixed pictures | `paris_shots.py`, `sheet.py` |

`PARIS_ROUND` (5 to 8) chooses the state that the generator makes; without it you get round 4. The saved map (round 8, Soviet base of 26 Dec) is `gen_r8/` with `roads_r8/`, made with `PARIS_ROUND=8 PARIS_BACK=all PARIS_FILLS=1`.
`PARIS_GEN_OUT` and `PARIS_ROADS_OUT` (generator) and `PARIS_GEN` (editor, also for test drives) choose the folder: set `PARIS_GEN=gen_r8`, the default is still `gen_r4`.

| To do | Command (in `terrain/`) |
|---|---|
| Rebuild and save the map, no graphics card needed | `python paris_dress_gen.py`, then `PARIS_GEN=gen_r8 bash run_build.sh <tag>` |
| Pictures of an unsaved build on a private copy, the real map file stays free | `bash run_trial8.sh <gen folder> <tag> <views>` |
| Try a build and drive on it, nothing saved | `bash run_trial.sh <gen folder> <tag>` |
| Load the saved map and drive on it | `bash run_play.sh <tag> 900 req/load.py req/drive.py` |
| Pictures (graphics card) | `bash run_shots.sh <tag>`, then `python sheet.py <tag>` |
| Frame cost and four pictures in the real game (graphics card) | `bash run_perf.sh <tag>` |
| Frame cost of the saved map next to an unsaved build | `bash run_quiet_pair.sh <tag> <trial.umap>` (`PARIS_KEEP=1` lets `run_trial8.sh` keep that file; `PARIS_BEFORE=1` when the file is an older map than the saved one; `PARIS_ORDER="New Old"` turns the order round, `PARIS_KIND=gpu` takes a normal graphics slot) |
| Take out or move single pieces of the finished map without a rebuild | name them in `left_out.json`, then `req/take_out.py` (`_near` lists what stands by them, `_take_out` removes, `_move` moves). The generator reads the same list, so `CITY_` numbers never shift |
| Free building places in the Soviet yard | `python yard_plan.py yard_rects.json <out.json> yard_places.json`: checks the hand-picked new places of the stores (without the third file it searches places), and lists the walls and houses that are in the way |
| List of all solid pieces of the Soviet base area | `req/solid_list.py` |
| Ground material, all pictures, frame cost, after a save | `bash run_after.sh <tag>` |

`PARIS_NOSAVE=1` makes any build a trial: no map and no asset is saved. Each run uses its own settings file (`own_settings.sh`), never the owner's.

`run_all.sh` saves the map and the terrain's own assets, nothing else. Close every match and editor that has Coop_Paris open first: an open map cannot be saved.

## Labels in the map
`PARIS_<id>` points of the layout, `GREY_<package>_<key>` stand-ins, `PAR_...` packages, `PNAV_` nav areas, `CITY_` ruins and
props, `RES_` resources, `MARK_` decals, `FOOT_` rubble skirts, `ROAD_` road meshes, `END_` the fallen bridges at both river ends,
`BELT_` ruins outside the play area (`BELT_Far_` throws no shadow), `HAZE_`, `SKIRT_`, `BACK_` party walls and court backs behind the fronts,
`YARD_` small things in the courts, `STRIP_` old paving, `MON_` the broken obelisk, `RIM_` low rubble round the catacomb entrances. `PNAV_Fill`, `PNAV_Pocket` and `PNAV_TurnRoom` close filled slits,
closed courts and room round loose pieces.
Each step clears its own prefix first. A change made by hand on such an actor is lost at the next build.

## Rules worth knowing
- River: street 0, bed -480. The cut follows `ParisMap/seine/seine_line.py`.
- The bed is closed by nav boxes, except strip, stairs and metro ground, which are open to infantry only
  (`BP_NavArea_Paris_InfantryOnly`). Concorde uses `BP_NavArea_Paris_NoHeavy`: closed for medium and heavy tanks.
- Catacomb shafts are 6 m deep steps in the height map, not holes in the landscape.
- Decks and ramps copy the landscape's `body_instance`: units only drive on ground that blocks the Landscape trace channel.
- The landscape material is a child of Berlin's; Berlin's `Glass` layer is Paris's old tar, `Mud` is the river sludge.
- The co-op code finds the starts by `PlayerStartTag` "1" (host) and "2" (guest).
- Rebuild the navmesh only after all meshes have compiled (`req/settle.py`). One build without that step left all three bridges closed, the next one with it did not. Probably the cause, not proven.
- `nav_save.py` puts a grey deck in place of a bridge that stays closed, so the map is not saved without its crossings. That fallback (`grey_crossing`) has never been needed or run.
- Save with the Development editor (`run_build.sh` does) as long as the DebugGame DLL misses classes that stand on the map. `run_editor.sh` alone starts DebugGame.
- Street pieces are actors, not instances: instances cannot be crushed and give no cover.
- `KERB_` are the kerb stones of roads without a mesh. The haze material is `M_Paris_LowHaze`; `M_Paris_HazeSheet` is an unused first version.
- Road meshes lie 5 cm above the ground, have no collision and break off at craters, squares and nests. Each generator run rewrites them, so
  they must be imported again (`run_all.sh` does it).
- `LANES` in `paris_terrain_gen.py`: the three bridge decks and 15 m at both ends stay free of everything. The nav check lists what stands in them.
- `PNAV_QuayEdge` keeps units off the brink of the quays, open at the bridges and for 6.6 m at each stair. Beside each stair foot
  12 m of bed is walkable for infantry, so a soldier who falls in finds the way up. The closed strip is 3 m wide; at 1.7 m a soldier fell in.
- `PNAV_Carousel` closes 3.5 m round the living package's carousel. It is placed after living, from the actor itself.
- The setts of the squares (`T_Paris_Setts`) have the stone size of the road meshes. Thin dark joints look like cloth from the game camera.
- A house with kind `back` has no actor: it is one instance of a shared `BACK_` actor and cannot be destroyed. `CITY_` numbers change with every new house list, so match by position.
- Courts that nobody can reach are closed for every class. The river stairs look like such courts: `gap_fill.py` leaves them out by the positions in `seine_line.py`.
- On avenues tall fronts come first, and the same model never stands twice within 25 m. Hidden backs may repeat.
- A Tiger is 3.5 m from its middle to a corner, but navigation keeps only 2 m. A tank that turns on the spot can therefore hang on a loose piece.
  `step_turn_room()` moves four Tower pieces and closes 1.6 m more round the others. Unreal adds the vehicle's own radius to each closed box.
- A collision profile named `Custom` copies nothing. Copy type and answers too (`step_backs()`), or a wall stops tanks that navigation leads along it.
- A soldier walks up to 1.3 m beside the squad's path and stops up to 2.1 m beside its goal (`SquadController.cpp`, 75 cm and 150 cm per axis).
  Where the shifted point misses the navmesh he goes there all the same. Keep closed strips at a drop 3 m wide.
- Pieces without collision that are higher than 1 m may not stand where a unit walks: they look like the solid ruins, but everybody drives through. `settle8()` is the last word on this: it takes the saved
  grid of all four navigation meshes (`walk4_r8.npz`), leaves such pieces out and tilts roofs to the ground under them. Make the grid again when houses or closed ground change.
- Round 8 and later keep the first living set as it stands in the map. `others_keep.py` puts house tags and attachments back and compares every actor of other teams before and after the build.
  Anything missing or moved that `others_allowed.json` does not name switches the save off (`<tag>/others_check.json`).
- Judge pictures from a freshly loaded map. In the session that builds it, new pieces and ground marks can show flat grey, black or pale green.
- A saved map uses its assets: import trial versions under a new name (`MI_Paris_Sludge8`, `SM_Paris_YardTrack`).
- The Seine kit's steel is not set up for instances: place its boats as plain actors, or a cooked game shows the default material.
- Never force an editor closed and never cut off its run script: it can hang in Windows and keep its memory until the PC restarts.
- The mission manager comes from the mission package. After a build, `req/manager_check.py` lists its nine stages from the saved file.
