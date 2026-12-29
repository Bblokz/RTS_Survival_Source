# Velbert: village, farm props and the radio mast

Houses of the Bergisches Land for `Ger_Velbert`, abandoned for a year. Assets: `/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/`. Scripts: `Source/Tools/VelbertMap/village/`. Working files: `V:/RR_Velbert/village/`, FBX in `V:/RR_Velbert/blender/village/FBX/`.

## What there is
| Kind | Blueprints (`BP_VEL_...`) | Behaviour |
|---|---|---|
| Houses, each whole and as a ruin (`_A`, `_B`) | `Slate`, `Frame` (half-timbered), `Farm` (barn door), `Inn`, `Kotten`, `Barn`, `Trafo` | Shell holes. At zero health the house sinks under the ground, dust hides the lower half, `BP_VEL_Remnant_<kind>` stays: prone cover, vehicles keep out, infantry can walk in |
| Stone walls, 6 m | `DryWall_A/B/Gap/End`, `StoneWall_A/Gap` | Cover with sockets, shell holes, crushed by medium and heavy tanks |
| Light props | fences, gate, handcart, privy, hay rack, signposts | Crushed by every tank |
| Heavier props | cart shed, bus stop, wayside cross, milestone, fruit trees | Crushed by medium and heavy tanks. Well: only by heavy tanks |
| Small places | `StoveCart`, `Shrine`, `HayWaggon`, `HayBarn`, `Trough`, `ShepherdHut`, `LogPile`, `SawPlace`, `LineRepair`, `BurntLorry`, `LorryLoad` | Crushed: both carts, hut, saw place, cable drum and load by every tank; hay barn and trough by medium and heavy; shrine, logs and lorry only by heavy tanks |
| Start camp | `CampTent_A/B/C/D`, `CampFuel`, `CampStores`, `CampWash`, `CampDugout` | Crushed by every tank, the dugout by medium and heavy tanks. The wash line does not touch navigation |
| Solid small places | `Kiln`, `HeadFrame` | No health, never move, vehicles drive round them |
| Tall single things | `Tall_GableSlate`, `Tall_GableBarn`, `Tall_Strut` (leg of a winding frame), `Tall_PowerMast`, `Tall_Stack` (chimney with a corner of its house) | No health, never move, vehicles drive round them. They stand in empty views so that their moon shadow falls into the picture |
| Signpost of the camp | `Signpost_Camp` | Crushed by every tank. With yaw 0 one arrow points north (works), one 61 degrees to the right (hill 1) |
| Paving | `Flags_Path_A/B`, `Flags_Yard` | No collision, lies on the ground |
| Poles, wires, mast | `Pole_A/B/Broken`, `Wires_West/East/North`, `Mast_*` | No health, never move. Poles stop vehicles, not shells |

## How it is made
- `vel_textures.py` paints five texture sets (House and Props 2048; Rubble, Camp and Wood 1024; colour, normal, ORM). Wood is for crates and battens: painted pale, painted olive, tarred oak, bare; no metal in it. The bands `pale` and `olive` of Props are painted **steel** and only for drums, cans and fittings. `vel_atlas.py` holds the layout.
- `houses.py`, `props.py`, `places.py`, `camp.py`, `mast.py`, `tall.py` build the meshes in Blender with `vellib.py`; `export_fbx.py` writes FBX and `pieces.json`. `preview.py` draws them under the map's light rig.
- `vel_build.py` imports everything and builds the Blueprints. Repeatable. `STEPS=` and `ONLY=` limit a run. `build_all.sh` builds, checks and tests everything; `build_places.sh` only the small places; `build_camp.sh` only the start camp and its texture set.
- `vel_build.py` saves in the live folder only while `V:/RR_Velbert/locks/install_window.txt` names `vel-village`. `TRIAL=<folder>` with `STEPS=wood,mesh,props ONLY=<pieces>` builds pieces (and the Wood set) in `Village/<folder>` and refuses every other step; `STEPS=verify` checks them in a new process. When a piece on the map changes its material slots, build the old model in the trial folder first and the new one over it (`r8.sh`): the engine keeps the old slot list unless `reset_to_fbx_on_material_conflict` is set, and an empty folder does not show it.
- Every program that has `Ger_Velbert` open holds these files and they cannot be saved then. `held.py` lists such programs; `vel_build.py` asks it first and changes nothing when a file is held. Changes to pieces on the map need an installation window (`VelbertBuild.md`, section 3).
- `M_VEL_Village` is one small master for all. The ruin masters of Berlin and Paris have no normal map and no metal. Vertex colour carries soot (R), moss (G) and dust (B); a noise in the object's own space breaks them up, so they stay in place while a house sinks. `Glow` lights the mast lamp.
- Each remnant needs its own copy of the falling base (`BP_VEL_House_Base_<kind>`): the graph of `BP_BerlinRuin_Base` names the spawned class as a literal. `vel_build.py` changes it with `RTS.Blueprint.SetPinDefaults`.

## Placement
`place_gen.py` holds the positions by hand, checks them against roads, ramps, routes, resources, rock walls and the other packages, and writes a draft, `V:/RR_Velbert/village/draft_placement.json`. With `--live` it writes `placement.json` and `wires.json`, but only when no rule is broken. New pieces keep 10 m from the ways in terrain's `nav_ways.json`; the first 90 actors, listed in `placement_round2.json`, are exempt because terrain's navmesh check passed with them. It also prints the distance between the small places and how much of the play area is more than 40 m from any piece. Pieces look along +X; yaw 180 turns the front to the south, to the player's camera.

`camp_place.py` is a second generator for the package `camps` (`V:/RR_Velbert/camps/placement.json`, prefix `VEL_CAMP_`): the resistance camp round the headquarters and the ruined farmyard at the forward base. It keeps 30 m free round both centres, because crushable pieces block the placing of buildings as well (channel `BuildingPlacement`, `ABuildingGridOverlay`), 10 m to the ways in the start lanes, 8 m to the lane through the yard, keeps clear of what `living` has placed, tests that a corridor of 10 m leads from the forward base to every gate of its field, and counts the pieces that each of terrain's pictures shows. It also writes `tracks.json`, the worn tracks that terrain paints.

`camp_ground.py` lists what lies on the ground inside the 30 m circle: 15 decals (trodden paths, one pair of ruts, oil; materials `MI_VEL_CampGround_*`) and 3 duckboards of `guns`, sunk to 4.8 cm, all without collision, so a building can go on top. Paths and ruts have their own atlas `T_VEL_CampGround_BCO/_NRS` (`camp_ground_tex.py`); path pieces overlap by a third because their ends fade. The long side of a decal picture lies along Y of the decal, so the component is turned by 90 degrees. `camp_ground.sh` builds them and proves with the game's own `BP_BuildingGridOverlay` that no tile of the 45 m build radius is blocked; a cube and the camp stores must be found as a counter-proof. `camp_place.py` puts them into `placement.json` as the group `ground` only after that proof, because the importer leaves out a whole package when a class is missing. `DEV=1` runs `cmd.sh` and `vel_pics.sh` in the Development editor (then `run_locked.py` without `--debuggame`). Not used at the moment: `BP_VEL_CampGround_TentA/TentB` (pressed grass, read as carpets from above).

**First own view of the player** (mission sets it): ground point (-20200, -31200), height 2862, pitch 70, yaw 0. The stove cart stands between tent D and the stores, 30 m from the headquarters, because the panels of the interface cover the left and the right upper corner. `V:/RR_Velbert/village/camp/scan8.py` calculates which pieces lie free of the panels at 16:9 and 21:9.

**Tall things** keep 11 m to the roads of mission (`ROADS_M` in `mission/content/plan.py`, which `nav_ways.json` does not hold), 10.5 m to every route, 12 m to the bomb holes. `place_gen.py` names the nearest free place when one is too close.

The wires are one mesh per line, made from the real pole positions. **After moving a pole:** run `place_gen.py`, then `export_fbx.py -- Wires_<line>`, then `vel_build.py` with `STEPS=mesh ONLY=Wires_<line>`, then `place_gen.py --live`.

No wire runs to a house: the house can fall and the wire would hang in the air. Torn ends on the roof brackets show the old connection.

## Tests
`vel_test.sh` (no graphics card): holes, tank fire, crushing, falling, navigation and cover (`NEW=1`: holes and crushing of the small places and the camp) on `RTS_ToCopySmall`, never saved. `vel_pics.sh` (graphics card): opens a scratch copy of `Ger_Velbert`, which it deletes afterwards, puts the village in from `placement.json` in memory and takes pictures; then a falling house in play on the test map. Nothing is saved.

`camp_view.py` (`sh cv.sh "live first,start_usual,fob,yard"`, no graphics card turn) draws the views of start and forward base in Blender from the placement of `camps`; the ground is a plain stand-in.
