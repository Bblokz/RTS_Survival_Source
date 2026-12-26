# Paris landmarks and skyline

Ruined secondary landmarks of the Paris co-op map and the far silhouettes round it (package `Landmarks`).

| What | Where |
|---|---|
| Blueprints, meshes, materials | `/Game/RTS_Survival/Blueprints/Environment/Paris/Landmarks/` |
| Blender kit | `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisLandmarks/` (`gen_landmarks.py`, `lmk_lib.py`, `landmarks_kit.json`) |
| Build, test, placement | `Source/Tools/ParisMap/landmarks/` |
| Places on the map | `Saved/Paris/landmarks/placement.json` (written by `make_placement.py`) |

## Landmarks

Units cm, pivot on the ground in the middle, modelled in map direction (yaw 0; Chaillot's 18 degrees are in the mesh).

| Blueprint | Size | Ways in |
|---|---|---|
| `BP_ParisLmk_Palais` | 26 x 50 m | open east end, gaps in the north and south wall |
| `BP_ParisLmk_Orsay` | 26 x 56 m | blown-out front (north), gap in the south wall, west tunnel arch, east end |
| `BP_ParisLmk_Chaillot` | 15 x 42 m | none, solid |
| `BP_ParisLmk_Ecole` | 20 x 60 m | none, solid |

- Parent is the native `ADestructableEnvActor` without a death graph: nothing happens when the health runs out, so a
  landmark never falls. Health is 100,000 all the same.
- Each building is split into sections `Mesh_*`. Sections with flat walls have their own `Holes_*`
  (`UWallHoleDamageComponent`, no grid, 6 holes each); the hit mesh picks the component. Holes depend on lost health, so
  `MaxHiddenShareWhileAlive` is 60 instead of 0.65. Raise or lower both numbers together.
- Ironwork has no collision: shells and orders go through the ribs. Floors, tracks and rubble keep theirs.
- Navigation comes only from the hidden `NavBlock_*` boxes. Rebuild the navmesh after placing or moving a landmark.

### Metal in the two halls

The big metal pieces carry the nav area `NavArea_Obstacle`: tanks avoid them at almost any cost, so a ring of pieces closes
a hall although every gap is wide enough. Keep the middle and one lane to each gate free. This set does (Orsay: turned by
180 degrees round the hall's centre), checked with a Tiger in both halls:

`Rails (110, -1330) yaw 90, Rails (-200, -1300) yaw 91, Barrels (-600, -1150) yaw 0, Ruin1 (-420, 1330) yaw 0`

The final world positions for both halls are in `placement.json` under `hall_metal`.

`check_hall.py` in the kit folder checks another set in seconds (`HALLS` at the top; `map` prints the free floor).

## Materials

Instances of the Berlin ruin material (`BerlinRuinKitMaterial.md`), colours in `materials.json`. Vertex colour: red soot,
green lost stone face, blue dust. `*_Holes` are the masked copies for shell holes. The clock face is the only new material
(`M_ParisLmk_Dial`, one texture) besides the one of the skyline: no opaque material in the project takes a picture as a parameter.

## Skyline

`BP_ParisLmk_Far_*`: SacreCoeur, NotreDame, MansardRow_A and _B, Blocks, Chimneys, Factory. 440 to 1,750 triangles, no
collision, no navigation, no shadow. `make_placement.py` sets the named ones and two lines of house rows just past the
landscape on all four sides (z 410, the horizon plane). `MI_ParisLmk_FarCity` holds the look: `T_ParisLmk_Far` (made by
`make_far_texture.py`) is one tiling facade with window rows and soot; vertex red is soot, green switches between facade and
plain grime, blue is haze from the ground up. Its parent `M_ParisLmk_Far` is new, because the ruin masters take no picture.

## Rebuild

1. `Blender5.0.exe -b --factory-startup --python gen_landmarks.py [-- palais orsay chaillot ecole skyline]`
2. `sh cmdlet.sh run_build.py build` imports the meshes, checks size, hulls, vertex colours and LODs, and builds the Blueprints; `sh build_sky.sh` does only the skyline.
3. `sh landmarks_test.sh logic` drives a Tiger through both halls, fires at every wall section and checks that nothing falls;
   `probe` prints the navmesh of both halls; without a word it also takes pictures (needs the graphics card).
4. `python make_placement.py`, then the map importer.
