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
   - `rp_place.py` places the three pools, then saves. It places no crystal actors: each pool spawns its own.
   - `rp_shots.py` takes PIE pictures with fog of war off, into `Saved/RadixitePools/shots/<round>`.
   - `rp_decal_flip_test.py` proves the decal UV orientation (FlipU 0, FlipV 0 is correct).

## Colour (2026-12-09)

The owner asked for toxic green (Tiberium-like) instead of lava orange. The colours are in `rp_build.py`:
`MOLTEN_COLOURS` and `GROUND_COLOURS` (also written into every pool's material instances), the particle colours
`SPARK`, `EMBER`, `HEAT`, `FUME` and `VAPOUR`, and the glow light colour in `build_bp`. To rebuild only the look
(no imports), run `rp_build.py look`.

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

## Harvestable crystals and regrowth (2026-12-09)

Every pool Blueprint carries a `URadixitePoolCrystalsComponent` (`Source/RTS_Survival/Resources/RadixitePool`):

- At BeginPlay it spawns a `Resource_Radixite_Crystal_NoDecal` on each spot in `M_CrystalSlots`, set on the surface
  below the spot (crater rim or landscape). The spots are the kit's rim crystals (`deco`, 2.5 m apart, moved out to at most 3.5 m from where a medium tank can stand) followed by the
  field (`field`, 4 m apart), written by `crystal_slots()` in `rp_build.py`. Crystals spawn at actor scale 1, so each
  holds what a normal placed crystal holds.
- The rim crystals have editor-only preview meshes (`CrystalPreview_*`) so the pool reads right in the level editor;
  in game the crystal Blueprint rolls its own mesh, tilt and size.
- When a crystal is emptied or destroyed, a new one grows back on its spot. The **Regrowth** settings on the component
  can be changed per placed pool: delay (120 s), grow time (4 s), start size, amount share (1), regrowths per spot
  (0 = forever), and the radius in which a unit holds regrowth back (3 m, retried every 5 s).
- Rebuild only the Blueprints with
  `UE_CMD_EXE=<engine>/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe sh run_headless.sh "<abs>/rp_build.py bp"`
  (or the Development exe once that build has the component).
- Map test: `Source/RTS_Survival/Resources/RadixitePool/Tests/run_radixite_pool_test.ps1` (-RadixitePoolValidate)
  spawns the three pools, checks every crystal is registered and has a harvest spot within 9 m that a harvester can
  path to from outside the pool, has real harvesters cut five crystals per pool, and checks regrowth, the unit block
  and a re-harvest of a regrown crystal.
