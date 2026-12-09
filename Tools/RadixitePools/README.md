# Radixite crater pools (in-game build)

Owner pick 2026-12-09 from `Docs/Concepts/RadixiteCraterPools/v01`: options 3 Siedetopf, 4 Spaltquelle and
5 Trichterkette, with a moving PBR melt and a particle effect. In-game review: `Docs/Concepts/RadixiteCraterPools/ingame_v01`.

## Pipeline

1. Blender kit (`D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/RadixiteCraterPools`):
   - `rcp_kit.py -- 3,4,5 [preview samples]` writes the crater mesh, the liquid surface, the mask PNG and `kit.json`
     (bounds, decorative crystals, field crystals, nav boxes, emitters, lights) into `Kit/<3|4|5>/`.
   - `rcp_textures.py` writes the tileable molten mask and normal into `Kit/Textures/`.
2. `rp_build.py`, run headless (`sh run_headless.sh <abs path>/rp_build.py`) or inside a throwaway editor through
   `rp_cmd.py`, builds everything under `/Game/RTS_Survival/Blueprints/Environment/RadixitePools`:
   - textures, materials, Niagara (`RTS.ImpactVfx.BuildFromRecipe`), meshes;
   - `BP_RadixitePool_{Siedetopf,Spaltquelle,Trichterkette}`.
3. Test map `/Game/RTS_Survival/Maps/TestRadixitePools/RTS_RadixitePools_Test`:
   - Disk copy of RTS_ToCopySmall. Never duplicate a loaded map in the editor: loading the copy crashes because Niagara
     keeps the old world alive.
   - Open the editor on the test map with `-ExecCmds="py rp_server.py"`.
   - `rp_place.py` places the three pools and Resource_Radixite_Crystal_NoDecal fields, then saves.
   - `rp_shots.py` takes PIE pictures with fog of war off, into `Saved/RadixitePools/shots/<round>`.
   - `rp_decal_flip_test.py` proves the decal UV orientation (FlipU 0, FlipV 0 is correct).

## Mask channels (T_RadixitePool_<Name>_Mask, clamp, 48 m square centred on the actor)

| Channel | Content |
|---|---|
| R | Glaze |
| G | Glowing veins |
| B | Scorch. Its top end (next to the pool) also drives the hot rim glow. |
| A | Inside the pool: the shore crust of the liquid. Outside: the crater mesh footprint grown by about 1 m. The decal paints the same shader there, so the mesh foot has no seam. |

## Materials

- **M_RadixiteMolten**: opaque, lit, built from Custom nodes.
  - Two panning melt layers with domain warp, plus drifting crust plates with hot seams.
  - Bubbles swell and pop in WPO; the pixel normal follows them.
  - The melt's base colour is dark (MeltAlbedo 0.15). The colour comes from emissive (Glow, about 1). A bright albedo
    lit by the sun washed the melt out to cream.
  - Per-pool flow and boil values are in the `MOLTEN_MI` instances.
- **M_RadixitePool_Ground**: crater rock, glaze, glowing veins.
- **M_RadixitePool_Decal**: the same shader as a deferred decal, so it matches the mesh.
- WPO is wired through `NomadicDeployEditorLibrary.connect_world_position_offset`, because Python's MaterialProperty
  has no WPO.
