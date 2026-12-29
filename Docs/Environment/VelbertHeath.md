# Velbert: rock walls, burnt hill, heath (package `heath`)

Assets: `/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/`. Tools: `Source/Tools/VelbertMap/heath/`. Working files: `V:/RR_Velbert/heath/`, `V:/RR_Velbert/blender/heath/`.
Every piece with size, use and density: `V:/RR_Velbert/heath/kit.json`.

## Pieces

| Group | What | Placed by |
|---|---|---|
| `BP_VEL_Wall_*` | 10.3 m high rock wall: straight 12, 9, 6 m, corners 22.5 and 45 degrees, broken pieces, two open ends | `placement.json` |
| `BP_VEL_Talus_*`, `Fall_*`, `Block_*` | rubble at the foot | `placement.json` |
| `BP_VEL_FieldWall_*`, `BP_VEL_Tree_Fence_*` | broken field walls (cover, collision) and rail fences (no collision) for rims and ramp feet | `placement.json` |
| `BP_VEL_Tree_*` | stumps, snags, fallen trunks, root plates, log pile. `*_Crush` and `Survivor_*` are `AWpoTree`: tanks push them over | `placement.json` |
| `BP_VEL_Boulder_*`, `Slate_*`, `Gravel_*`, `Bank_*`, `CraterRim_*`, `RadCrust_*` | loose land: fields, stream beds, old craters, warm ground | `placement.json` |
| `BP_VEL_Veg_*` | patches of broom, thorn, bramble, bracken, tall heather that tanks crush (`ACrushableCropFieldActor`) | `placement.json` |
| `BP_VEL_Veg_Patch_*` | low joined patches of heather, straw and fern, one mesh each (round 6; they replace the single tall heather and bracken plants) | `placement_r6.json` |
| `FT_VEL_Veg_*` | low plants as foliage | package `terrain` scatters them |

Wall frame: pivot on the lip at the start, +X along the run, +Y to the low side, Z 0 = lip. Each wall is two components: `Rock` (collision, navigation, shadow) and `Fringe` (turf edge and plants, neither).
The landscape is cut to `wall_line.json`; the hulls end at the lip, so there are no navigation boxes.

**Round 6 walls** end in `_n6` (the drop faces away from the camera: pale broken edge slabs, 0.5 m wide, show the player where a tank cannot go) or `_r6` (south faces, no slabs). They have the same frame,
hulls and lengths as the old pieces. The map has used them since round 6 (29 December, 10:26). The old ones stay in Content until a reference search is empty.
**Round 7 walls** end in `_n7` and replace `_n6` where the drop faces away or sideways: sods of turf that slid over the edge with a dark crack behind them, large ledges 0.5 to 1 m past the edge, hanging grass
and roots, no row of small stones. Frame, hulls and lengths are the same again. Trunks, fences and root plates that the drop cuts through stand on them as own actors with `pitch`.
`BP_VEL_Tree_Oak_a/b/c`: dead oaks, 11 to 13 m, for empty open ground. `BP_VEL_Break_1` to `_6`: torn paving, one for each hole in the road (order A to F). Every stone has the height of its own spot in
terrain's `gen_r7/height.npy`; the actor stands at z 0 in the middle of the hole, +X away from the road axis. When the ground at a hole changes, run `gen_extra7.py` again.
The walls of the burnt hill stand on 900, where terrain's ground lies. On 1000 they floated and showed black gaps.
The ravines close with a head wall 21 to 26 m outside the play area. Terrain must cut the ground to `wall_line_r6.json` for that; inside |x| 30,500 that line is identical to `wall_line.json`.

## How repetition is hidden

All sheets share one bed table (`strata.py`), so any piece fits any other. Sheet B (more shale and coal) starts inside a piece and never at a joint. `pick.py` chooses pieces so that neighbours differ and
their ledges meet, with the strictest cost on south faces, which the camera sees.

## Materials

- `M_VEL_Rock` (rock, scree, wood, crust): base, normal and ORM, plus ground colour from the map's `RVT_Environment` and `RVT_Height`. Without those volumes the turf shows the fallback colour.
  Vertex colour: R shade, G moss, B iron seep, A rock (0 = ground colour). `GlowAmount` is above 0 only on `MI_VEL_RadCrust`; its mask is the alpha of the base colour and is never 0 in the file.
  `GroundShift` takes the turf's ground colour that many cm further into the hill, because the landscape is painted as rock at the lip. `RimShade` and `TopShade` darken the rock below the lip and faces that look up.
  Walls use `MI_VEL_WallA/B`, loose stones `MI_VEL_StrataA/B`.
- `M_VEL_Cap` (round 6): masked turf of the wall tops. Takes colour, normal and roughness of the ground from `RVT_Environment` at its own spot. Vertex colour: R shade, B torn inner edge. The whole cap
  looks the same distance inland (`GroundShift` 360, since round 7 700), because the landscape is painted as rock at the lip. Do not fade that distance to 0: it stretches the ground picture into a blue-grey strip. `MI_VEL_Lip` is the rock of the edge slabs, `MI_VEL_Mats` the atlas `T_VEL_Heath_Mats_*` for the round 6 plants.
- `M_VEL_Foliage`: copy of `M_GroundFoliage` with an ORM picture.

## Rebuild

1. `gen_sheets.py`, `gen_wood.py`, `gen_plant_cells.py` + `compose_plants.py`: textures. Gate: `pbr_gate.py V:/RR_Velbert/heath/sets.json`.
2. `wall_line.py`: lip line and chain of pieces, with the openings for bridges, ramps and stairs.
3. Blender: `gen_walls.py`, `gen_trees.py`, `gen_plants.py`, `gen_land.py`. Previews: `pv.sh`.
4. `cmdlet.sh ue_walls.py walls`, then `ue_flora.py flora`, `ue_land.py land`, `ue_verify.py verify`.
5. `pick.py`, `make_placement.py` (keeps clear of roads, lanes and what the other packages have placed; leaves out classes that are not in Content), `make_kit.py`.
6. `add_round3.py`: adds rims, ramp cover, brook stones and growth to the frozen `placement_r2.json`, and keeps solid pieces 4.2 m off every way that terrain tests.
7. `nav.sh <tag> req_round3.py`: imports the placement into a copy of the map and compares the route table before and after. Run it before each handover.

Round 6 on top: `gen_mat_cells.py`, `compose_mats.py` (then always `gen_plants6.py` and `gen_walls6.py`: the picture cells move), `ends6.py`, `make_round6.py` (writes `placement_r6.json` and `round6_changes.json`),
`cmdlet.sh heath6_ue.py <log>` until it reports `LEFT 0`, `cmdlet.sh ue_verify6.py <log>`, `nav.sh r6 req_round6.py`, `look.sh <tag> req_pics6.py`, `lip_line6.py <tag> placement_r6.json` (how much of the edge reads), `gaps7.py <tag> <view> <wall numbers>` (where a rim has no stone).
`backs6.py`: how much of the open wall backs the camera can see, over all walls and four headings.

Once the map uses the pieces, every program that has it open holds them. `finish6.sh` waits until they are free (`free6.ps1`), imports what is left, then runs `prove6.py` (is the newest version on disk?) and `ue_verify6.py`.
`DEV=1` before `finish6.sh`, `cmdlet.sh`, `look.sh` or `nav.sh` uses the Development editor instead of DebugGame.

Round 7 on top: Blender `gen_walls7.py` and `gen_extra7.py` (into `fbx7/`, `walls7.json`, `extra7.json`), `dry7.py` (which plants stand in terrain's water), `make_round7.py` (writes `placement_r7.json` and
`round7_changes.json`), `HEATH7=trial cmdlet.sh heath7_ue.py <log>` (into `Heath/TrialR7/`), `after7.sh <tag>` (proof with `prove7.py`, pictures `req_pics7.py`, routes `req_round7.py`),
`capfall.py <tag> placement_r7.json` (brightness 1 to 15 m inland of the lip). `install7.sh` writes to the live folder and swaps `placement.json`; it runs only while `install_window.txt` names heath.

Round 8 on top: Blender `gen_round8.py` (broom with a closed crown, crust with a scorched rim; same names, into `fbx8/`), `HEATH8=trial cmdlet.sh heath8_ue.py <log>` (into `Heath/TrialR8/`, three strengths),
`look.sh <tag> req_pics8.py` (samples side by side), `pick8.json` (chosen strength), `install8.sh` (window only, undo copy in `undo_r8/`), `prove8.py`. The map and `placement.json` stay as they are.
`req_check7.py` (`nav.sh` or `look.sh`): is every piece of `placement.json` on the saved map, and does the real landscape fit the oaks and the paving?

`cost_rims.py oldrims|noplants|all`: variants for the cost run; they show the round 3 rims, or hide the plants.

## Traps

- Unreal drops a material slot that no face uses. The 35 wall pieces on sheet A alone therefore have no `MI_VEL_StrataB` slot; materials are assigned by slot name, never by number.
- PIL's resize blackens colour under alpha 0. Resize colour and mask apart.
- Create Blender UV and colour layers first, then fetch them by name: older pointers go stale.
- After a new terrain cut, compare the ground with the lip: ground more than 135 cm low behind it shows as a gap behind the turf.
- Blender draws both sides of a face, Unreal the front only. The previews therefore cull back faces, and `check_facing()` stops the export when ground faces down or a rock face points into the hill.
- `M_VEL_Foliage` is DefaultLit without light through the leaves. A plant that seems to glow has too bright a cell (`TONE` in `compose_plants.py`) or tint (`PL` in `ue_walls.py`).
- Files held by another editor or game cannot be saved. `ue_walls.py` skips them and reports `left`; run it again (`settle_walls.sh`).
- Changing a piece that stands on the map: build it in a trial folder, prepare one install script, then ask `main` for a window (contract section 3).
- An editor started with `-nullrhi` crashes on `spawn_actor_from_class`. `nav.sh` sets `VELBERT_NULL=1`, which uses terrain's own spawner.
- The game's tone curve is steep for dark plants: straw at value 0.66 instead of 1.0 came out nearly black (about 40 instead of 140). Change `compose_mats.py` in small steps and judge in the game picture.
- `RockTint` of `MI_VEL_Lip` decides how well the player sees the edge: 1.22 was chalk white, 0.86 nearly gone, 1.02 is the approved value. Change it in `heath6_ue.py`, and the expected values in `prove6.py` if they are concerned.
- A bush of cards that lean outwards reads as a dark ring from above. Close the middle: a few upright cards and a crown of flat ones (`broom()` in `gen_round8.py`).
- Measure a cap only against its own ground (`capfall.py`). Pooled over a whole picture, other hills and tree shadows made rim2 look 24 points too pale.
- Unreal's Python has no numpy.
- Pictures and tests use a copy of the map: `look.sh` makes and deletes it.
