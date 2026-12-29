# Ger_Velbert: ground, light, navigation

The map file is made by scripts and can be built again at any time. Scripts: `Source/Tools/VelbertMap/terrain/`. Work files, pictures, logs: `V:/RR_Velbert/terrain/`.
Assets: `Content/RTS_Survival/Blueprints/Environment/Velbert/Terrain/`. Contract: `Source/Docs/Campaign/VelbertBuild.md`.

## Order of the steps
| Step | Command | Result |
|---|---|---|
| Heights, paint, tone map, closed ground | `python vel_terrain_gen.py` | `gen/` (16-bit height, 8 layer files, `T_VEL_GroundTone.png`, layout, preview) |
| Ways on the finished ground | `python vel_routes.py` | `gen/routes.txt`, `gen/nav_ways.json` |
| Edges of roads, hills, border | `python vel_dress_gen.py` | `gen/dress.json` |
| Ground textures | `python vel_ground_textures.py`, then `../pbr_gate.py texsrc/sets.json` | `texsrc/` |
| Tints from the textures | `python ground_tune.py` | `ground_tuning.json` |
| Look at the ground without Unreal | `python ground_preview.py <out.jpg> x,y,width ...` | picture, brightness, colour, contrast |
| Dull copy of the scrap metal | `run_cmdlet.sh vel_scrap_material.py scrap render` | `Scrap/M_VEL_Scrap`, 3 instances |
| Materials | `run_cmdlet.sh vel_materials.py materials render` | `M_VEL_Landscape`, `M_VEL_Skirt`, haze, night sky |
| Stones | `vel_stones_blender.py` (Blender), `run_cmdlet.sh vel_stones_ue.py stones render` | `Meshes/SM_VEL_*` |
| Map | `run_build.sh build <tag>`, `resave <tag>`, `fresh <tag>` | `Ger_Velbert.umap` with its navmesh |
| All of these in one go | `chain_dev.sh <tag> [first step]` (Development editor) | stops at the first failure |
| Pictures | `run_editor.sh gpu 1500 req/pics.py`, `python sheet.py <folder>` | 19 fixed views, brightness |
| Running game | `run_game.sh start <tag>`, `look <tag>` | first view, pictures with units; `VELBERT_ONLY=start,form_graves` takes only these views, `VELBERT_MAP` another map |
| Gate before the save | `VELBERT_BEFORE=<tag of the round before>` with `run_build.sh build` | `vel_round_gate.py`: actors of each package against its list, navigation, every route against the round before (5 m). Something differs: nothing is saved |
| Frame cost | `run_cost.sh <tag> [minutes]` | 11 views x 5 modes on a quiet machine; it says NOT VALID when a mode failed. `VEL_COST_VIEWS=lie1,lie3` measures a part |

## Ground
- 1009 x 1009 points, 1 m apart. Valley 0, hill tops +900, stump hill +1000, ravine beds -800, decks of bridges 0.
- Hills and ravines are one hard step, 120 cm behind the lip that the package Heath uses for its rock walls (`V:/RR_Velbert/heath/wall_line.json`). Ramps, stairs and bridge ends come from `bridges/brg_plan.py`.
- `LEVEL` in `vel_terrain_gen.py` lists the places that other packages build on. They are level within 10 cm.
- Layers: VelBurnt, VelGrass, VelHeath, VelField, VelSlag, VelGravel, VelRoad, VelSlate. A new layer needs a layer info in `Data/` with the same name.
- `ground_tuning.json` is written by `ground_tune.py`. Set the colour of a layer there (`WANT`: red/blue, green/blue, brightness), not in the JSON file: the tint follows from the mean of the texture.
- `vel_forms.py` decides what grows on open ground: field strips, meadow, heath, bare earth, stony ground, bracken, wet hollows, foot paths and the camp place at the start, 15 to 60 m in size. Layers, tone map and plants read the same forms. Hand-placed lists: `STRIPS`, `HOLLOWS`, `PATHS`. Colour and brightness of each kind: `KINDS`. It must never change a height.
- Parcels follow the place: camp, hill top, brink and foot of a wall, wet ground, open valley. Within about 130 m one kind leads (60 of 100 parcels), a second follows (30), a third is the accent (10). Edges dissolve over 3 to 8 m; only a ditch or a path stays a line.
- Standing water: only the pools of the wet hollows (`forms.water`) and the deepest graveyard craters (`g.pools`). The tone map paints them 0.05, everything else is 0.36 or lighter, and the material makes smooth dark water below 0.32. Damp ground gets darker, never shinier: shine on damp ground reads as snow.
- `CALM` in `vel_tone.py`: the start and the bomb graveyard get less fine detail, so that units stand out. The share in B also weakens the small normals and the relief shading. It reads the noise texture blurred over about 0.8 m there: `T_RTSNoise_MacroVariation` has much fine contrast, which was the speckle. Do not blur more, the ground starts to look soft.
- Roads carry their own contrast: two pale wheel tracks (0.9 to 2.1 m from the centre), a dark grassy middle, a dark ditch on both sides (4.7 to 6.5 m). The last 18 m before a bridge take the mean light of the same road 20 to 40 m before it. The package Bridges matches its mud to this, so tell it when the road changes.
- `MOVED` in `vel_terrain_gen.py` holds places that moved after the layout was drawn (the scrap field).
- The tone map (`vel_tone.py`, one picture over the whole landscape, 0.5 m a pixel) says how light (R), how grey (G), how much fine detail (B) and how warm (A: 0 cold, 1 warm) a place is: hill tops lighter, a dark band under every north rim, dark yards of the lies, wheel lanes, worn tracks from the ramps, dark ravine beds. A layer says what lies there; the tone map says what the player must read from above.
- `python ground_measure.py <pictures>` gives the numbers of the round 2 review. Goals for unlit ground: brightness 45 to 70, red minus blue -5 to -10 on average with some warm places, amber pixels under 12 %, fine detail under 30 % and large forms over 45 % of the contrast.
- `python precheck.py` measures the generated files before a build: repeats in the ravine beds, straight edges at the north border, the road against its ground, tracks at the ramp tops, plants.
- Past the border `wide_copy()` lets hills and ravines bend away and run out within 40 m. A straight copy of the border row shows as stripes.
- `GRAVE` in `vel_terrain_gen.py` lists the deep craters of the bomb graveyard. The steepest side is 38 degrees, so infantry and tanks can still cross them. Ten craters have a lip of 0.055 x radius; `height_check_r6.py` in the work folder proves that nothing else moved.
- Every texture is read twice, the second copy turned, mixed by noise. So no grid of tiles shows from the player's height.
- Plants are the meshes of the package Heath, placed in clumps by layer (`plants()` in `vel_dress_gen.py`, labels `PLANT_`).
- The material reads a layer only where it is painted. Numbers to tune are in `ground_tuning.json`; `VELBERT_MATERIAL=instances` writes only these.
- The railway mesh is baked to the finished heights. Heights may not change within 15 m of the rails, also outside the border (`off_rails()`).
- `RVT_Environment` and `RVT_Height` get colour and height of the ground: banks and props can blend with it.

### Round 7: things that happened to the ground
- `vel_terrain_gen.py`: `BREAKS` (six bomb holes at the road edge; the other half of the road stays free, `bypasses()` draws the tracks round them), `ROAD_ENDS` (the high road leaves hb1 and hb2 straight), `SCRAP_EARTH` (earth over the lower half of the scrap; the scrap itself keeps its height), `MOVED` (features that stand elsewhere than in the layout file).
- `vel_forms.py`: the field strips have banks, silted ditches and furrows with real height (`relief`, up to 48 cm). `flat_near()` keeps them 4 m off single things and 12 m off houses, camps and guns, read from the placement files: run the generator again when another package moves something.
- `vel_dress_gen.py`: `GROUPS` puts ten groups of old things beside the roads and `SCRAP_PARTS` a wheel set, a girder and plates into the scrap; both use Blueprints and meshes of the other packages unchanged. Labels `WAY_` and `SCRAP_`.
- `vel_tone.py` draws every second border of the field strips as a real edge at half a metre (`Forms.hard_d`: signed distance to the border); the others stay soft. It also paints scorched ground under and round the crust plates of the Radixite. The plates come from `crust.json`; when heath moves them, run `crust_places.py <placement.json>` and the generator again.
- A thing in `SCRAP_PARTS` with a scale below 0 gives the wanted length of its longest side in cm.
- `run_cost7.sh` measures the frame cost of all views and then a fight at lie 2 with the mission's own script words.
- A hole, a bank or a moved field changes heights and routes: give `gen/height.npy` to the packages that calculate seats themselves (heath), and name the moved goal for the save gate: `VELBERT_MOVED=radixite_3`.

## Navigation
- Closed by boxes `WNAV_Closed`: the ravine beds, the tops of the stump hill and of both spurs. The walls are too steep on their own.
- Bridges, stairs and ramps bring their own boxes. While the package Bridges is missing, `WNAV_StandIn*` do the same: footbridges and stairs for infantry only.
- The broken bridge hb2 is open for every class in the saved map. A way that is shut when the map is saved can never open in play, because empty navigation tiles are not saved. Bridges shuts it in the running game for medium and heavy tanks. `VELBERT_HB2=shut python vel_routes.py` writes the table for that state.
- `CORRIDORS` in `vel_terrain_gen.py`: two strips of ground and navigation 26 m past the border, for the inspection column. Each has its own bounds (`NavCorridor_*`).
- Units are held by the end of the navmesh. The boxes `MapBoundaries` stop nobody. The camera is held only by the square of the fog of war (37,500 cm), so it can leave the border by 75 m to the north and south until the mission calls `RegisterCameraBoundary` (`UMissionBase`).
- `vel_places_check.py` (part of `fresh`): ramp feet, bridge heads, capture places and howitzer lanes on the stored navmesh.
- After every build run `resave` in a new process and then `fresh`: a map saved in the session that built it can hold a navmesh with holes.

## Light
`vel_light.py` holds the only copy of the numbers (moon, sky, exposure). It writes `V:/RR_Velbert/terrain/light_rig.json`; `light_rig.py` shows the same light in Blender.

`vel_fill.py` finds the ground beside the routes that lies in the moon shadow of a wall and puts a weak light over it: no shadows, no shine, reach 13.5 m, off beyond 140 m. `HAND` adds places without a route. Run it after `vel_routes.py`.
Target: mean brightness 45 to 70 of 255 in the player's views. There is no height fog; haze is made of flat cards (`ATM_VEL_Haze`).

## Packages
`vel_placement_import.py` reads `V:/RR_Velbert/<package>/placement.json` (and `place.py`) of every package with a `READY.txt`. `living`, `death` and `mission` come last.
Then it spawns every class again and compares the values: an editor that was open while a Blueprint was saved places empty or old actors. `VELBERT_HOLD=<package>` leaves a package as it stands in the map.

- `LEFT_OUT` and `PUSHED` in `vel_placement_import.py`: pieces of heath that stay out, or are pushed against their neighbour, because a tank got stuck in the gap. Both use labels, so check them when heath renumbers its list.
- `VEL_CameraBounds` (`step_camera_bounds`): the box the mission gives to `RegisterCameraBoundary`. The game refuses a camera move that ends outside it; it does not shorten the move.

## Traps
- Every mission starts paused, and the clock stands at 0 until the start plate is pressed. `req/start_view.py` presses it the way a click does. Then the mission runs its camera tour.
- After the tour a mouse at the edge of an unattended window scrolls the camera away. `play_look.py` holds the camera with `SetCameraMovementDisabled`.
- Units crush living's small props, and Python cannot even ask `is_valid()` about a collected actor: catch the TypeError (`req/cost_mode.py`).
- Two test sides in one place open fire at once: place units just before their picture.
- Another process that shows the map holds the material and texture files, and saving them fails. `held.py <seconds>` waits until they are free; `chain_dev.sh` does this by itself.
- Never change a shell script while a run of it is waiting: bash reads on at the old place in the new file. Write a new file and move it over the old one.
- A material on instanced meshes needs `MATUSAGE_INSTANCED_STATIC_MESHES`, set in its script. The editor sets it by itself and hides the fault; the running game draws the default material.
- A vector parameter's first pin is only RGB. `RGBA` does not exist on it: append the alpha.
- An unpainted layer weight is 2 of 255, never 0: components without a layer render pale.
- Never spawn with `-nullrhi` after the first viewport tick except through `vel_common.without_graphics()`.
- `ground_preview.py` needs the real noise picture (`V:/RR_Velbert/terrain/texref/`), else it shows no speckle at all.
- Game pictures get darker towards the sides (middle 1.10, edge 0.85 of the mean). Do not compare two places of one picture without this.
