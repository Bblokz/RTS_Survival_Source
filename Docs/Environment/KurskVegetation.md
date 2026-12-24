# Kursk vegetation (SK_Kursk)

Small steppe plants: 9,927 painted foliage plants (20 meshes) and 102 crushable patches of 8 kinds. Built 2026-12-23.
All of them share one atlas, `T_KU_Vegetation_BC` / `_N` (2048 x 2048, 4 x 4 slots of 512), and one material instance,
`MI_KU_Vegetation` on the shared `M_GroundFoliage` (do not change that master for this map).
Assets: `/Game/RTS_Survival/Blueprints/Environment/Kursk/Vegetation/{Textures,Materials,Meshes,FoliageTypes}`.

## Atlas slots

| | 0 | 1 | 2 | 3 |
|---|---|---|---|---|
| **row 0** | 0 feather grass | 1 fescue | 2 meadow grass | 3 tussock from above |
| **row 1** | 4 wormwood | 5 thistle | 6 dock | 7 sunflower |
| **row 2** | 8 reed | 9 burdock leaf | 10 blackthorn | 11 tumbleweed |
| **row 3** | 12 wildflowers | 13 herb mat from above | 14 straw litter from above | 15 hogweed |

All 16 are used. A new plant is a new mesh from these slots (`build_veg_meshes.py`), not a new texture.

## Crushable patches

`BP_KU_Veg_*`, children of `BP_CropField_Wheat`: any tank flattens the plants it touches, soldiers walk through, no effect on navigation.

| Kind | Patches | Plants | Cue `Cue_KU_Crush_` | Where |
|---|---|---|---|---|
| Sunflowers | 6 | 625 | Stalks | stubble fields, rows along the field |
| Reeds | 22 | 429 | Reeds | waterline, away from fords, bridge and road |
| ThistleThicket | 12 | 103 | Stalks | road edges, village, kolkhoz |
| Blackthorn | 12 | 71 | Twigs | tree belts, old crater rims |
| Tumbleweed | 10 | 104 | Tumbleweed | caught at wrecks, gun pits, trench lines |
| Burdock | 8 | 48 | Leaves | yards, stream banks |
| Wormwood | 14 | 122 | DryGrass | along roads and cart tracks |
| TallGrass | 18 | 504 | DryGrass | pale feather grass drifts, off the hills and fields |

A patch has at least 3 plants, and its edge stays 118 m or more from a start. Nothing clears these actors.

## Painted foliage

- Only an AI truck that unfolds clears foliage under itself (`StartBuildingConstruction_ClearAIFootprint`). Other buildings and the
  player's do not, so within 110 m of a start there are only flat mats and litter.
- Kept free: roads, cart tracks (the village's own `TwoTrack` splines too), footpaths, trenches, props, gun pit plates, resource nodes, fords.
- The drift noises are turned by 180 degrees like the map (`fair()`), so both teams get the same amount.
- 9,927 plants in 20 meshes. Reeds cast no shadow: from above, dark blocks with long shadows looked like soldiers.

## Rebuild

1. `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/Vegetation/`: `build_veg_cells.py` (Blender; `--only 0,7`
   for single slots), `compose_veg_atlas.py` (Python), `build_veg_meshes.py` (Blender; `--render` draws `preview_sheet.jpg`). A new slot
   outline changes the meshes too, so always run the last one.
2. Editor: `Kursk/Sound/ku_crush_sounds_import.py`, then `Kursk/Vegetation/ku_veg_import.py`. It never reimports over a mesh: delete the
   `Vegetation` asset folder first and import in an editor on an empty map (`KU_MAP=/Engine/Maps/Entry sh ku_editor_nullrhi.sh`).
3. Places: `ku_vegetation.py` (run by `ku_terrain_gen.py`), then `ku_map_build.rebuild_all(landscape=False)`.
4. `ku_plant_test.py` drives a light tank through two patches of every kind, `ku_cross_test.py` sends a wheeled car and a squad through one
   each (16 of 16 crossed, soldiers flatten nothing). The sound is checked as assigned, not as heard. Start them a minute after the editor is ready:
   before the navigation is rebuilt, tanks far from the middle of the map do not move and the test says CHECK.

## Traps

- Foliage added by script is invisible until `foliage.RebuildFoliageTrees` has run (`step_foliage` does this). `ku_map_build.check_foliage()`
  is only right after the map was loaded again.
- The game camera looks almost straight down. Upright cards show as a dark ring there: `tuft()` bends the outer cards over and puts a
  star of blades (slot 3) across the middle.
- `NeverStream` is on for both textures: streamed, the atlas was a blur in the capture editor. The barn roof and haystacks still blur in
  those pictures and are sharp with `r.Streaming.FullyLoadUsedTextures 1`, so that is the pictures, not the map. The older wheat fields
  (`MI_KU_DeadWheat`) stay a smooth golden mass even then.
- A Blueprint's `crush_fx` is a live view of the parent's default. Copy it before you change it, or the shared wheat field changes too.
- `Cue_KU_Crush_*` hold no attenuation: always pass `Att_Collapse` and `SC_Collapse`.
