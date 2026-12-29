# Velbert: bridges, stairs and ramp walls

Everything that crosses the two ravines of `Ger_Velbert` (24 m wide, 8 m deep), the four stairs, the walls beside the six ramps and the stonework in the ravines.
Assets: `/Game/RTS_Survival/Blueprints/Environment/Velbert/Bridges/`. Sources: `V:/RR_Velbert/blender/bridges/`. Scripts: `Source/Tools/VelbertMap/bridges/`.

## Who may cross

| Piece | Blueprint | Infantry | Light | Medium | Heavy |
|---|---|---|---|---|---|
| hb1, nb1, nb2 | `BP_VEL_HighBridge`, `BP_VEL_NorthBridge1`, `BP_VEL_NorthBridge2` | yes | yes | yes | yes |
| hb2, state 0 (broken) | `BP_VEL_BrokenBridge`, tag `VEL_BrokenBridge` | yes | yes | no | no |
| hb2, state 1 (mended) | same | yes | yes | yes | yes |
| f1, f2 | `BP_VEL_Footbridge1`, `BP_VEL_Footbridge2` | yes | no | no | no |
| s1..s4 | `BP_VEL_Stair1..4` | yes | no | no | no |
| r1..r6 | `BP_VEL_RampWalls1..6` | yes | yes | yes | yes |

All decks have their collision at height 0. The clear road is 12 m, the body 14.4 m.

## How it works

- **Positions** come only from `brg_plan.py`; it reads the layout. `make_placement.py` writes `V:/RR_Velbert/bridges/placement.json`. Blueprints are modelled in map orientation: always yaw 0.
- **Broken bridge**: C++ `AVelbertBrokenBridge` (`Source/RTS_Survival/Environment/Velbert/Bridges/`), an `IVelbertStateful`. State 1 builds trestles, beams and planks one after the
  other (`SecondsPerStage`); the way opens when the planks lie. With `bInstant` the end look comes at once, without effect or sound.
- **Navigation**: the project only allows modifiers at run time, so the whole 12 m deck is always baked and boxes close parts of it. The boxes are the array `NavBoxes` of the Blueprint
  (centre, half size, yaw, area, used when broken, used when mended). For that reason the planks keep their collision in state 0, hidden.
- **Baked open, shut in play**: a navigation tile that is fully closed for an agent while the map is built is not saved, and then no modifier can ever open it. So before play the bridge always
  shows the boxes of state 1, and `BeginPlay` puts on those of the real state. A check in the editor therefore finds hb2 open for all tanks; that is right.
- **Areas**: `BP_NavArea_VEL_InfantryOnly` and `BP_NavArea_VEL_LightOnly` are normal ground for the named agents and closed for the others.
- **Material**: one own master, `M_VEL_BRG_Layered`, with eight instances. Reason: the shared `M_SD_PBR_BcNormalOrm` has only three textures; this one adds soot (vertex red), moss (green) and
  dust (blue), more moss on faces to the north, and slow light and dark over a piece, so that long walls do not repeat.

## Changing something

1. Edit the generator (`gen_high.py`, `gen_broken.py`, `gen_north.py`, `gen_foot.py`, `gen_ways.py`, `gen_ravine.py`); `sh prev.sh <generator> <words>` draws it under the night light, the word `export` writes the FBX.
2. `python V:/RR_Velbert/blender/bridges/fbx_bounds.py` notes the true sizes; then `BRG_STAGES=mesh BRG_ONLY=HighBridge sh V:/RR_Velbert/bridges/cmdlet.sh <ue_build.py> build` imports and checks it (headless).
3. `sh V:/RR_Velbert/blender/bridges/scan_all.sh <piece>` looks for faces that Unreal would not draw (wrong winding, open backs, holes under missing stones): 16 cameras round each piece on the real
   ground. It ends with `GATE ok`, or exit 1 when a piece has more than 0.5 m² of openings: then do not import. The exporter itself refuses closed parts that are turned inside out.
4. `sh V:/RR_Velbert/bridges/test.sh` proves the ways of all four agents and both states on the map, and lets real tanks cross. The map is never saved by it.

`UWarsawPathHeightSubsystem` works only on maps named `Ger_Warschau*`; nothing here depends on it.

## The road of the four stone bridges

- hb1, hb2, nb1 and nb2 share the texture set `SettsRoad` (12 x 12 m, drawn as the deck lies: right = along, up = across). Joints, earth, sunken and missing stones and the wet ruts are in the picture and its roughness;
  the vertex colour (`road_paint`) only adds slow changes. Stairs, culverts and the fallen slab keep the older set `Setts`.
- `brg_parts.road_end()` dissolves each end. The closed sheet stops 2.7 m before the end of the bridge. From there every stone is its own piece (outlines in `setts_road.json`, written by `gen_textures.py SettsRoad`),
  fewer and fewer up to 2.9 m behind the end, over a bed of `RoadMud` that dives under the landscape. So the visible mesh is up to 4 m longer than the collision at each end. The collision did not change.
- This relies on the landscape: level at height 0 from the end of the bridge outwards, 25 cm deep under the road from 2 m before the end inwards. `V:/RR_Velbert/blender/bridges/ends_z.py` prints it; look at it after a change of the ground there.
- `RoadMud` follows the ordinary road 20 to 40 m before the bridges on average (1.05). That road runs from grey 50 to 79 between the ends, so one texture cannot match each of them. `mud_mask.py` (Blender) and `V:/RR_Velbert/bridges/mud_ratio.py <picture folder>` measure it.
- After `gen_textures.py SettsRoad` export the four decks again: the loose stones are cut from that picture.

## Changing pieces that stand on the map

`Source/Tools/VelbertMap/bridges/install.sh trial` builds the road set into `Velbert/BridgesTrial`, which no map uses; `pics_road.sh` photographs it on an own copy of the map; `BRG_ENDS=1` takes only the road ends; `install.sh` without a word writes over the real files.
It refuses while a program holds them (`held.ps1`), keeps the old files in `V:/RR_Velbert/bridges/before_install_live` and puts them back when a check fails.

- `install.sh live slots` writes only the material slots of the four decks. `BRG_DEV=1` runs `install.sh` and `pics_road.sh` in the Development editor instead of DebugGame.
- A reimport over an existing mesh keeps the old slot name; only `imported_material_slot_name` is new. `set_slots()` in `ue_build.py` therefore takes name and material from the imported name. `wrong_slots()` compares every slot,
  and for the four decks also the triangles of every material with `slot_tris.json`. After an export of these decks run `slot_tris.py` in Blender again, or the check refuses them.
- Test a change over old meshes, not only in an empty trial folder: `V:/RR_Velbert/bridges/slots_test.py`.
- Measure the size by the vertices of the full mesh. After a rebuild Unreal's bounding box also holds the reduced levels, which stand out up to 6 cm.
- After an install photograph the map itself: `BRG_LIVE=1 BRG_ENDS=1 bash pics_road.sh`.

## Trestle timber and the map plate

- `BP_VEL_TrestleTimber` stands beside the rails of ring 2 over stair s2 (generator `gen_trestle.py`). No collision, no navigation.
- Map plate `BP_VEL_MapLayer`: planned for round 8, not installed on 29 December 2026. A plane at 200 m that only scene captures see. The minimap and the tactical map share one top-down capture, so both show its hills, ramps, roads, bridges and ravines; other maps are untouched.
  Any other scene capture on this map sees it too. `V:/RR_Velbert/bridges/minimap_layer.py <terrain folder>` draws it, `mm_build.py` builds it, `minimap_game.sh plate` with `mm_diff.py` tests that play never shows it.
  Draw it again after a change of roads, hills or ravines.
