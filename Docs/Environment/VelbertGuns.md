# Velbert: control bunker, observation post, gun places (package `guns`)

Assets: `/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/`. Tools: `Source/Tools/VelbertMap/guns/`. Working files: `V:/RR_Velbert/guns/`, `V:/RR_Velbert/blender/guns/`.

## What the mission uses

| Tag | Blueprint | States |
|---|---|---|
| `VEL_ControlBunker` | `BP_VEL_ControlBunker` | 0 Shield, 1 ours |
| `VEL_ObservationPost` | `BP_VEL_ObservationPost` | 0 Shield, 1 ours |
| `VEL_GunPlace_1` to `_3` | `BP_VEL_GunPlace_1` to `_3` | 0 empty, 1 in use, 2 destroyed |

- Class of the first two: `AVelbertCapturePost`, a capture actor. Infantry takes it with the normal capture order (2 men; bunker 15 s, post 12 s). It then sets its own state 1
  and fires `OnPostCaptured(Post, Player)`. It takes shell holes and cannot be destroyed. A state set by the mission fires nothing.
- Class of the gun places: `AVelbertGunPlace`. The guns are units (self-propelled, 9 x 3.3 m). `GetPadTransforms()` gives the three pads; the same numbers are in `V:/RR_Velbert/guns/pads.json`.
  Guns come in from the north: a lane 4 m wide due north of each pad is kept free in states 0 and 1. In state 2 debris up to 0.6 m lies in some lanes.
- No state changes the navigation. Navigation boxes are data in the Blueprint (`NavBlocks`); the meshes never cut it.
- Moving parts: `SearchlightYoke`, `SearchlightHead` (hangs on the yoke) and `LocatorHorns` are movable components. Nothing here turns them; the package `living` does.

## Rebuild

1. `go.sh <bunker|tower|works|machines> <Bunker|Tower|Works|Machines>`: model, unwrap, paint (Machines: `vg_shade.py Machines --size 1024`).
2. `pbr_gate.py V:/RR_Velbert/guns/sets.json`; `relief_by_tag.py <Atlas>` tells which material is flat. `region_audit.py [folder]` measures brass and sacking of the Works atlas alone.
3. `vg_export.py` (Blender): puts modules together, writes FBX and `kit.json`. Then always `fbx_slots.py` (Blender): triangles per material in each FBX, `fbx_slots.json`.
4. `ue_build.py` through `ue.sh`: textures, materials, meshes, Blueprints. Rerunnable. Step `earth`: material of the dud holes. Step `audit`: reads all meshes, compares every section with the
   material and collision that is meant, changes nothing. Step `nets`: only the collision per section. `VG_ATLAS=Duds` limits step `materials` to one atlas.
   `VG_TRIAL=1` imports over copies in `Guns/Trial`, a folder that no map uses. `guard()` refuses the live folder in a trial, and outside an installation window that names `vel-guns`.
5. `guns_placement.py`: positions by hand, checked against ground, roads, bridges, craters, my own gun places and the other packages; nothing may stand below -100 cm; writes `placement.json` and `moving.json`.
6. `guns_play.py` (logic, no graphics), `guns_pics.py` (pictures), both through `gpu.sh`. `map_round.sh` does import, test and pictures on an own copy of Ger_Velbert in one turn and deletes the copy. `install.sh` replaces single meshes that already stand on the map; it stops before it starts when another program holds a file. `check.sh` compiles the C++ alone before it goes to the shared build.

A gun place is a list of modules in `vg_places.py`; pads and yaws are in `guns_layout.py`. Change them there, then steps 3 to 6.

## Materials

Five atlases (`Bunker`, `Tower`, `Works`, `Machines`, `Duds`) on `M_ParisStreets` (vertex red = tint and occlusion, green = lamp glow), `_WallHoles` twins for bunker and post.

- `MI_VEL_GUN_Bank` (child of `M_FieldTrench_Bank`): banks, craters, track ruts, turf on the shelters. It takes the colour of the ground from the map's `RVT_Environment`
  volume; without that volume (a test map) it is white.
- `MI_VEL_GUN_Net` (child of `M_ParisStreets`, two-sided): camouflage nets. A net is geometry (`vg_soft.net`: strips of cloth, ropes, stakes) on the painted canvas of the Works atlas.
  `MI_SovietCamonet` is not used: it shows red here.
- Atlas `Duds` (`vg_duds.py`, `atlas_duds.py`, 1024): the pieces of the bomb graveyard that must be readable at a camera height of 45 to 50 m: two standing tails, a case split open, a torn-off tail unit.
  Bleached paint, rust, bare edges. Their yaws in `vg_places.graves()` are chosen for the moon in the south-west: turn one, and look at it at night again.
  The warning fence (`WarnStakes`) stands round each hole; `vg_places.WIDE` stretches it in plan.
- `M_VEL_GUN_Earth`: holes and spoil of the duds (`vg_soft.dud_pit`, forms in `vg_places.graves()`). It reads the field textures of package `terrain` (`T_VEL_Field_D` and `_M`, not changed; `_M` holds the normal in R and G, the height in B, the roughness in A), laid on from above in world space.
  Vertex red = earth, green = foot (takes colour and normal of the ground from `RVT_Environment`), blue = dark to light.

## Traps

- **A reimport over an existing mesh keeps the old slot names and materials.** Only `imported_material_slot_name` is new. `fit_slots()` finds out what a section is by its triangle count, sets name and material,
  and `check_slots()` saves nothing if one is wrong. An import into an empty folder does not show this fault; `VG_TRIAL` copies the live mesh first.
- The number of a section is not the number of its slot: ask `get_lod_material_slot`.
- The big earth banks have no collision on purpose (`AVelbertGunPlace::ApplyLook`). Slot `Bank` inside the `_Sound` meshes is the turf on the shelters.
