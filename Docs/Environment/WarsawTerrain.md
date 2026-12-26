# Warsaw terrain (Ger_Warschau)

The map is generated from `MapDesigner/Warsaw/warsaw_C.layout.json`. Nothing on it is placed by hand: change a script or a list and build again.
Map: `/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau`. Own assets: `/Game/RTS_Survival/Blueprints/Environment/Warsaw/Terrain/`.

## Build

From `Source/Tools/WarsawMap/terrain/` (check `Source/Tools/AgentEditor/status.ps1` first; everything goes through the machine lock):

| Step | Command |
|---|---|
| Layout masks and test routes (only after a layout change) | `python warsaw_nav_ways.py` |
| Heights, paint, dressing, navigation boxes | `python warsaw_dress_gen.py` |
| Differences from the built plan, before a build | `python dry_run.py <gen folder> [old gen folder]` |
| Tram line of the start square (after a change of `warsaw_start_rails.py` or of the heights there) | `bash run_start.sh <gen folder>` |
| Road meshes of the great streets (after a change of heights or streets) | `bash run_roads.sh <gen folder>` |
| Build, check navigation, back up, save (no graphics card) | `bash run_build.sh <tag>` (`WARSAW_NOSAVE=1`: trial) |
| Take single things out of the saved map (`repairs_r6.json`): first on a copy, then the map itself | `bash run_repair.sh copy`, `bash run_repair.sh real`, `bash run_repair.sh fresh` |
| Navigation picture against the layout | `python warsaw_nav_picture.py <tag>` |
| New ground pictures only (`warsaw_ground_textures.py <name>` first; no editor may have the map open) | `WARSAW_MATERIAL=textures bash run_cmdlet.sh <folder>/warsaw_ground_material.py ground_tex` |
| Avenue pictures (holes, tram bed), then road materials only | `python warsaw_road_textures.py`, then the line below |
| Road materials and tints only | `WARSAW_ROADS=<gen>/roads WARSAW_ROADS_ONLY=materials bash run_cmdlet.sh <folder>/warsaw_roads_import.py roads` |
| Frame time and draw calls in the running game | `bash run_cost.sh <tag>` |
| Fixed pictures | `bash run_shots.sh <tag>`, then `python sheet.py <tag>` |

`warsaw_terrain_gen.py` makes heights and paint, `warsaw_dress_gen.py` puts the city on it, `warsaw_dress_place.py` and `warsaw_map_build.py` run in the editor.
Results: `Saved/Warsaw/terrain/<tag>/`. Backups of the map (last six): `Saved/Warsaw/map_backups/`.

## Ground

Landscape 1008 x 1008 m, 1 m per point; the play area is 620 x 750 m, the rest is the ruined belt for the camera.
Upper city +12 m, river bed -3 m, island -1 m, sludge floor -3.85 m. The slope follows `Saved/Warsaw/escarpment/terrain_spec.json`.
River heights are agreed with the package River: do not change them alone.
Six layers (limit of the material): rubble, sand, setts, asphalt, dry grass, river silt. Master `M_WAR_Landscape_B`, a copy (`warsaw_ground_material.py`).
It tints three districts: upper city grey brick dust, Praga brown with cinders, river road dark and damp; the bed below -60 cm is left alone.
Setts lie in arcs 2 m wide with stones of 30 cm. Straight rows of 20 cm along the map axis gave horizontal stripes, because the camera looks along that axis.
The start square is one whole old square with worn ways from its four streets; the material darkens it within 60 m of the start. The torn tram line is a mesh without collision
(`SM_WAR_StartRails`), at most 31 cm high inside the building area, so the base fits everywhere.
Theatre Square and the vault yard get paving remains, damp hollows and driven lanes (`PLACE_LANES` in `warsaw_terrain_gen.py`, `places()` in `warsaw_dress_gen.py`).
River silt: plates of about 28 cm on half of it, large plates only in a few old pools, wet by world height (full at z -335, dry at -300).

## Great streets and the city outside

Marszalkowska, Targowa and Jerozolimskie have Berlin's avenue atlas with tram rails, the Royal Route and three more streets its setts atlas. `warsaw_roads_gen.py` makes 40 m
ribbons that follow the ground, broken at shell craters, ruins, ramps and squares. Decals are not placed on them (craters excepted): the ribbons have their own marks. The materials `MI_WAR_Road_M_A` and `_D_A` are copies; Berlin's assets stay unchanged.
The avenue atlas is our own copy of Berlin's: six holes instead of seventeen, matt and darker.
The meshes have no collision: units drive on the landscape under them.

`warsaw_line_walls.py` closes the holes in the rows of houses with the low street walls of Tenements (`line_table.json`), prefix `LINE_`. They have collision.
It keeps 5.6 m free on both sides of every tested vehicle way and a gap of 10 m at least every 34 m.
`correct()` in `warsaw_dress_gen.py` holds the single corrections: forward base free, no brick on the river bed, things on the west rim of the start square, cover at ambush 2.
`frozen_r5.json` (environment `WARSAW_FROZEN`) keeps trees, cover, wrecks, decals and debris where the ways were tested; new things have dice of their own. Empty = all by dice again.
Behind the parapet the ground runs on at 1200 inside `Saved/Warsaw/escarpment/raise_area.json`.

The camera's pivot stops 375 m from the middle and sees 66 m ahead and 114 m into a corner of the picture, so street blocks (instances without collision) stand up to 486 m from the middle.

## Labels

| Prefix | What |
|---|---|
| `MARK_<id>` | named points of the layout, for the mission |
| `STAND_<package>_` | stand-ins; they go when that package is delivered |
| `WNAV_` | navigation boxes of the terrain |
| `CITY_`, `HEAP_`, `FOOT_`, `BELT_`, `VEG_`, `DECAL_`, `RES_`, `KERB_`, `LINE_`, `ROAD_` | dressing, replaced by every build |
| `WAR_<XXX>_` | packages, from `Saved/Warsaw/<package>/placement.json` and `place.py` |

## Navigation

Closed for all: sludge, the brink of the quay, the slope outside ramps and steps, solid lots. Infantry only: stone steps, fallen quay pieces, lanes under 6 m.
No medium or heavy tanks: raft chain, pontoon wreck, lanes under 8 m. No heavy tanks: lanes under 10 m.

`nav.txt` also warns when one class of tank goes over 8 % further than the quickest class and the layout has no reason for it.
A build stops without saving the map when an own material cannot be saved (another process holds the file).

## Pictures

`tag.txt` names the folder of the next set. A `tune.flag` or `play.flag` in `Saved/Warsaw/terrain/` adds the look variants (`req/tune.py`) or the running game with units
(`req/play_look.py`) to the same editor session. `shots.txt` may name another request file to run instead of the full set.
The cloud shade on the sun stays on (without it a picture is about 20 points too bright), but the clock of the materials stands still (`warsaw_shots.CLOUD_TIME`), so two sets compare.

## Traps

- The template's landscape cannot be saved without a graphics card (engine crash); `step_duplicate` drops it first.
- Save only when the navmesh has finished. `pc.save_map` refuses otherwise.
- Build material graphs in a commandlet, never with a map loaded.
- A navmesh built in the same session that places the street walls (`LINE_`, instances with collision) does not know them: tanks could stand in 457 cells beside walls (25 December, proven with `run_repair.sh fresh`). After every `run_build.sh`: `run_repair.sh resave` (new process: load, rebuild, save; written after round 6, not run yet), then `run_repair.sh fresh`; no cell beside a street wall may differ.
- A map outside Content (`/Temp/...`): save it with `save_map(world, path)`, load it with `new_map_from_template(path, False)`. `load_map` ends the editor.
- The editor grows the navmesh again after every load: paths asked before it has finished fail on every map, also on Coop_Paris.
- Berlin's layer graph mixes a four times larger sample of each albedo over the ground. Patterns with a known size (plates, setts) must switch it off.
- Pale green slabs in a picture are most likely the default material of a shader that is not compiled yet. `warsaw_shots.py` waits for it.
- `repairs_r6.json` lists the things (14) taken out by hand after round 6. `warsaw_dress_place.py` leaves them out in every later build; the plan in `gen/` still has them.
- `reveal_unexplored_fog` on the mission manager is set by every build (`req/r2_build.py`).
- `gen/` holds the current plan. Write a new plan to another folder with `WARSAW_GEN_OUT` and copy it when no build runs.
