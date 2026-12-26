# Warsaw: tenements, Old Town, Praga, rubble and streets

The houses of `Ger_Warschau`. They use the Berlin ruin system: shell holes, falling, and navigation ([BerlinRuinKit.md](BerlinRuinKit.md)).

**Assets:** `/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/`
(`Blueprints`, `Cover`, `Meshes`, `Footprints`, `Line`, `Streets`, `Materials`, `Textures`)

| Group | Blueprints | Look |
|---|---|---|
| Inner city | `BP_WAR_House_T16A-G`, `T12A-F`, `T10A-D` (13 m deep), `TM16/14/12 A-B` (10 m), `TW16`, `TW16B` (18 m, back house) | stucco fronts, balconies, bay windows, light-well court; from standing to stump |
| Corners | `TC12A-C` | second front on local -Y |
| Small | `TS12`, `TS8`, `TS8B`, `TS5` | yard houses, gap fillers |
| Old Town | `O45A-C`, `O50A-C`, `O65A-B` | one room wide, steep gables, clay tiles, buttresses, cellar stairs |
| Praga | `P16A-B`, `P12A-C`, `P10A-B`, `PM12`, `PM14`, `PS8` | 2-3 storeys, mostly standing, tin roofs, wooden shop fronts |
| Remnants | `BP_WAR_Remnant_<plot>_<roof>` (25) | what a fallen house leaves; roof `TI` tiles, `SH` tin, `NO` none |
| Rubble | `BP_WAR_Heap_*` (7) and the meshes `Field_A`, `Field_B` | infantry cover; the fields are flat and have no collision |
| Building line | meshes `Line/SM_WAR_Line_*` (8): broken fronts of 8 and 12 m, party wall, yard wall with gate, open cellar, heap | instances between the houses; no damage; placed by the terrain package |
| Streets | `BP_WAR_Street_*`: lamps, advertising column, kiosk, two barricades, toppled tram | posters are blank |
| Tram tracks | decals `MI_WAR_Track_Mid_0-3`, `_End_0-3` | switched off in `place.py`: the map has its own rails; the terrain package uses them for the tram loop |

The number is the width in metres (45, 50 and 65 mean 4.6, 5.0 and 6.6 m). Sizes, heights and colours: `Saved/Warsaw/tenements/kit_table.json`.

## Conventions
- Pivot: centre of the plot, on the ground. Local +X is the street front. Scale 1.0 to 1.07, never negative.
- Foundations reach 40 cm down. Put a house at the **lowest** ground under its plot.
- Each house has a rubble apron (`foot` in the table): same transform, no collision.
- The first colour has the plain name; others are child Blueprints: `BP_WAR_House_T16A_PinkGrey`.
  A child is needed because `DamagedMaterials` cannot be set per actor.
- Building-line pieces: the origin lies on the building line (the front face of the houses), not in the middle of the plot. Sizes and navigation
  boxes: `Saved/Warsaw/tenements/line_table.json`.
- Instance variation: custom primitive data 0-2 tint, 3-4 soot and dust.
- One navigation box covers the whole plot of a standing house.

## Placement
`Saved/Warsaw/tenements/place.py`, `run(world, seed=1944)`: removes `WAR_TEN_*`, then fills the layout's rock regions and streets.
- Zone by position: Praga east of the river, Old Town around the market square, inner city elsewhere.
- A front that would hide its own street from the game camera (view to the west) gets a house of at most 12 m.
- The same house does not stand twice within about 50 m if another size fits.
- Regions `br_*`, `pw_*` and `ot_*` are left out: they belong to the Pockets package.
- No heap, wreck or street thing stands in a driving lane: ramps, slipways, fords, convoy and raid routes, and the middle 7 m of every road.
  `drives()` lists the lanes, `keep_lanes_open()` removes what still reaches into one, and the offline check prints `in_driving_lane`.
- `STREET_PROPS` and `TRAM_TRACKS` at the top switch the street things and the tracks off, each on its own.
- `python place.py` without Unreal checks overlaps, roads and repeats, and draws `plan.png`.
- `war_budget.py` counts draw calls and triangles.

## Materials
Instances of `M_ParisRuin` and `M_ParisRuin_WallHoles` with Warsaw textures; no new master. The tracks are instances of
`M_BerlinRubbleDecal` with their own atlas (`war_track_gen.py`, `war_track_build.py`). Each house has two slots, wall and rubble.
Vertex colour: R soot, G lost plaster, B dust. The street cars and some remnants are Paris Blueprints, so those assets must be cooked.

## Falling
A sinking house keeps its top, not its foot. So every house sinks completely and is removed; its remnant stays.
1. 0 s: the house starts to sink (4.8 m/s, 2.4-4.8 s, 3-6 degrees tilt). A burst comes out of it.
2. 0.1 s: dust from points round the walls, on up to three levels, never above half the height.
3. 0.35 s: the remnant appears inside the walls that still stand. Bursts go on until the house is under.

- **Remnant:** wall stumps, a rubble bank as long as the house, pieces of that house's own roof. One per plot size and roof.
- **Navigation:** vehicles go around the plot. Infantry may walk over the rubble but not through the stumps (`BP_NavArea_WAR_InfantryOnly`).
  So a soldier who stood at the house or inside its box is not shut in.
- **How it works:** the death graph of the Berlin base names the classes that it spawns, so each remnant has its own copy of the base,
  `BP_WAR_House_Base_<plot>_<roof>`. The graph makes dust at every place of `DeathHeapsSmall`. That list is only the dust points here:
  its class, `BP_WAR_DustSpot`, is empty and removes itself. `DeathHeapsLarge` holds the one remnant.
- **Numbers:** `war_death.py` calculates sink, tilt and dust from the footprint and height. Run it to print the table: the highest point
  after the sink must be below the ground for each house. `war_death_build.py` writes only these values and checks all Blueprints.

## Rebuild
Scripts: `Source/Tools/WarsawMap/tenements/`. Blender: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawTenements/`.
1. Textures: `python war_textures_gen.py`.
2. Models: `sh go.sh gen` in the Blender folder, then `validate_fbx.py` with Blender.
3. Look: `run_locked.py preview <owner> -- sh go.sh block marsz_far,praga_far` (part of the plan from the game camera).
4. Import and check: `run_locked.py ue <owner> --debuggame -- sh build_all.sh`. One house: `KIT_ONLY=T16A`; building line: `KIT_ONLY=Line`.
   A save fails while another editor has the map open: the script tries again, then names the houses that are left (`wait_free.py` waits for the files).
5. Test: `run_locked.py gpu <owner> --debuggame -- sh ten_test.sh street` (pictures), `holes+death` (shell holes, falling),
   `cost` (five houses at once against five Berlin ruins, then collapse pictures on the map).
   Without graphics: `ten_test_null.sh squads` (a squad at a falling house), `death+death2`.
