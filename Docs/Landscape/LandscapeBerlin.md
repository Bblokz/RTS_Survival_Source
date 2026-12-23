# M_RTS_Landscape_Berlin: the Ger_Berlin ground

Berlin 30 years after the 1945 strike: rubble, ash, broken cobbles, vitrified blast glass, dead park scrub and river mud. `ls_berlin_build.py` in this folder builds everything; don't hand-edit the master, because the next run replaces its whole graph.

| Asset | Path (`/Game/RTS_Survival/Materials/ground/Landscape/Berlin/`) |
|---|---|
| Master | `M_RTS_Landscape_Berlin` |
| Instance | `MI_RTS_Landscape_Berlin` (`LS_TankTrails` on, `TankTrailStrength` 1): StartGame, Ger_FrankfurtOder, SK_Domruine, SK_Spreeinsel, Field_BerlinKanal |
| Instance on Ger_Berlin and Coop_Berlin | `MI_RTS_Landscape_Berlin_Film` (child of the one above, `LS_FilmMix` on; see "Film mix") |
| Layer infos (weight-blended, no phys material, like DryCastle's) | `DATA/<Layer>_LayerInfo` |
| Textures (made by `Source/Tools/BerlinMap/berlin_textures_gen.py`) | `Textures/T_Berlin_<Layer>_D` (sRGB albedo, A = linear roughness), `Textures/T_Berlin_<Layer>_N` (normal map) |

## Layers

Each texture tile covers about 5 m.

- **Texture names:** `<Layer>` is the full layer name (`T_Berlin_BerlinRubble_D`). The builder also accepts the short form (`T_Berlin_Rubble_D`).
- **Luma mid:** the median linear luminance of the generated albedo (measured on the PNGs on 2026-11-12). The blend height centres on it, because ground albedo sits far below 0.5.
- **Height contrast:** about 0.25 / the luminance standard deviation, higher on the crisp hard layers.

| Layer | Ground | Tank ruts | Height offset / contrast / luma mid |
|---|---|---|---|
| `BerlinRubble` | base, soft | yes, at 60 % | 0.05 / 6 / 0.156 |
| `BerlinAsh` | soft | yes | -0.10 / 3 / 0.265 |
| `BerlinCobble` | hard | no | 0.15 / 8 / 0.160 |
| `BerlinGlass` | hard, glossy slag | no | 0.10 / 6 / 0.030 |
| `BerlinScrub` | soft, dead grass earth | yes | 0.00 / 4 / 0.065 |
| `BerlinMud` | soft, wet | yes | -0.15 / 8 / 0.045 |

If the textures are regenerated with a different brightness, update the luma mid defaults in `LAYERS`, or override `<Layer>_HeightLumaMid` in the instance.

## Pipeline

```
per layer: albedo (tile sample + large-scale sample mixed by macro noise) x tint, roughness = albedo A x scale,
           normal x (strength, strength, 1), blend height from albedo luminance
  -> LandscapeLayerBlend (LB_HeightBlend on all six)
  -> MF_RTS_ColorVariation_Landscape (InNoiseTillling 4, InNoiseStrength 0.5)   <- RVT output reads here
  -> MF_RTS_LS_TankTrails [LS_TankTrails], SoftGround = saturate(Rubble*0.6 + Ash + Scrub + Mud)
  -> BreakMaterialAttributes -> BaseColor, Metallic, Specular, Roughness, Normal, Emissive, AO
```

- **Height blend:** height = saturate((luma - `_HeightLumaMid`) x `_HeightContrast` + 0.5 + `_HeightOffset` + macro-noise jitter). The engine moves each layer's weight by its height, so cobbles and glass poke through at a transition and ash and mud fill the hollows, instead of an airbrushed fade.
- **Repetition:** each layer samples its albedo a second time at `Berlin_MacroScale` (0.23 x, offset per layer). One sample of `T_RTSNoise_MacroVariation` (the colour variation's texture) mixes the two between `Berlin_MacroBlendMin` and `Berlin_MacroBlendMax`. Normals use the tile sample only. `MF_RTS_TillingVariation` (engine TextureVariation: extra fetches plus gradient sampling) was left out for cost.
- **Samplers:** every sample uses the shared wrap sampler (`SSM_Wrap_WorldGroupSettings`), so the six layers' 12 textures cost no sampler slots. The sampler type follows each texture's own settings, so a different import (non-sRGB, masks) doesn't break the compile.
- **Runtime virtual texture:** the output is the same as DryCastle and DesertPaintable:
  - From the colour-variation result: BaseColor, Specular, Roughness, and Normal through Transform (tangent to world).
  - WorldHeight: absolute world Z.
  - The RVT caches its pages, so the tank trails come after it.
- **Tank trails:** `TankTrailStrength` is `MF_RTS_LS_TankTrails`' own parameter. Above 0 on the landscape material, `UTankTrailSubsystem` draws trails on the map (`Environment/TankTrails.md`).
- **Shared functions:** `MF_RTS_ColorVariation_Landscape` and `MF_RTS_LS_TankTrails` are only called, never rebuilt.

## Film mix (`LS_FilmMix`, 2026-12-22)

The owner found Berlin too bright and picked look 11 "Film mix" from twelve renders (`Saved/Berlin/landscape_looks_v01`), with the painted street cobbles kept and recoloured to match. The old ground reflected about four times as much light as the roads, and had no shapes at metre scale.

- **Where:** `MF_RTS_LS_BerlinFilm` (`Landscape/Functions/`, built by `ls_berlin_film.py`), between the colour variation and the RVT output, behind the static switch `LS_FilmMix`. The switch is off in the master, so the other maps keep the old look (checked: mean difference 0.1 to 0.4 of 255, the noise of two renders).
- **What it adds:** a darker, greyer grade; soot and brick dust patches; damp hollows and small puddles; relief; loose stones; light and dark areas about 25 m wide.
- **Cobbles:** they come from the tile sample alone (the large-scale sample laid 80 cm ghost stones over them, which looked like woven cloth), are 7 m per tile instead of 5, and have their own grade. Dust buries them in ragged patches.
- **Cobble weight:** a second `LandscapeLayerBlend` of 1 / 0 over the same height nodes. A first version carried the weight through the Metallic attribute; it compiled but the weight was 0 on the landscape. The cause was not found.
- **Textures:** `T_Berlin_FilmMask_M`, `T_Berlin_FilmRelief_M`, `T_Berlin_FilmDebris_D`, baked by `Source/Tools/BerlinMap/berlin_film_textures_gen.py`. The mask is read at 72 m and 187 m so patches do not repeat visibly.
- **Beyond the rim:** `M_Berlin_HorizonSkirt` calls the same function; the planes of Ger_Berlin and Coop_Berlin use `MI_Berlin_HorizonSkirt_Film`.
- **Rut decals:** `Berlin/Decals/*_BerlinFilm`, children of the shared `DirtTracks` decals at 0.45 brightness, on 1,685 decal actors of Ger_Berlin and 1,819 of Coop_Berlin. The shared originals are unchanged.
- **Road setts:** `M_BerlinRoad` grades its paving stones to the same grey (`Source/Tools/BerlinMap/roads/README.md`, "Sett colour").

Main controls (group Film Mix; change them on `MI_RTS_Landscape_Berlin_Film`):

| Parameter | Default | Effect |
|---|---|---|
| `Film_Brightness` / `Film_CobbleBrightness` | 0.47 / 0.5 | Brightness of the rubble / of the cobbles |
| `Film_CobbleKeep` | 0.6 | Higher shows more cobbles, lower buries more |
| `Film_Saturation`, `Film_CobbleSaturation`, `Film_Tint`, `Film_CobbleTint` | 0.65, 0.6, near white | Colour |
| `Film_LargeShapes`, `Film_Cavity`, `Film_Relief` | 0.5, 0.65, 1 | Light and dark areas, dark hollows, bump strength |
| `Film_SootCover` / `Amount`, `Film_BrickCover` / `Amount` | 0.26 / 0.72, 0.22 / 0.55 | Patches |
| `Film_DampCover`, `Film_Debris` | 0.09, 1 | Damp and puddles, loose stones |

If you change these on the landscape, set the same values on `MI_Berlin_HorizonSkirt_Film`, or a seam shows at the rim.

Build order: `ls_berlin_film.import_textures()`, `ls_berlin_film.build_function()`, `ls_berlin_build.run()`, `berlin_skirt_material.build_material()`, `ls_berlin_film.dark_decals(names)`. Run it in a commandlet: building the graph in an editor with a map open can run out of memory.

Undo: assign `MI_RTS_Landscape_Berlin`, `MI_Berlin_HorizonSkirt` and the original decals again, or restore `Ger_Berlin_before_film_mix.umap` from `_MapBackups/film_mix_2026-12-22/` as `Ger_Berlin.umap`. The rebuilt shared materials can stay (their switch is off); they are in git, so undoing them takes a revert commit.

## Parameters (defaults)

| Group | Parameter | Default |
|---|---|---|
| Berlin Global | `Berlin_MacroScale` | 0.23 (large-scale sample UV = tile UV x this) |
| | `Berlin_MacroBlendMin` / `Berlin_MacroBlendMax` | 0.2 / 0.6 (share of the large-scale albedo, picked by the noise) |
| | `Berlin_NoiseSize` | 4000 cm (macro-noise tile) |
| | `Berlin_HeightNoise` | 0.3 (noise jitter on the blend heights) |
| per layer `<Layer>` | `<Layer>_TileSize` | 5 (metres per texture tile) |
| | `<Layer>_Tint` | (1, 1, 1) |
| | `<Layer>_RoughnessScale` | 1 |
| | `<Layer>_NormalStrength` | 1 |
| | `<Layer>_HeightContrast`, `<Layer>_HeightOffset`, `<Layer>_HeightLumaMid` | see the layer table |
| Glass | `BerlinGlass_RoughnessMin` | 0.2 (no mirror or sparkle from the RTS camera) |
| | `BerlinGlass_Specular` | 0.6 (other layers 0.5) |
| Mud | `BerlinMud_Wetness` | 0 (0 = dry) |
| | `BerlinMud_WetDarken` | 0.55 (albedo factor when fully wet) |
| | `BerlinMud_WetRoughness` | 0.25 |
| Tank Trails | `LS_TankTrails` (switch) | off in the master, on in the MI |
| | `TankTrailStrength` | 0 in the master, 1 in the MI |
| | `TankTrail_Tint`, `_Roughness`, `_NormalStrength`, `_RutLow`, `_RutHigh` | the function's defaults |

## Rebuilding

```python
import sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Docs/Landscape")
import ls_berlin_build; ls_berlin_build.run()        # run(stats=False) skips the shader stats
```

Headless:

```bash
UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<script calling run()> -unattended -nosplash -AllowCommandletRendering
```

- **What a run keeps:**
  - The master asset is kept. Its expressions are all deleted one by one and rebuilt.
  - The instance and layer infos are only created when missing, so their overrides survive. Tested: an instance override kept its value through a rebuild.
- **Textures:**
  - A missing texture falls back to `/Engine/EngineMaterials/DefaultDiffuse` or `DefaultNormal`. The run lists it in `fallback textures` and the log.
  - Run again after importing the real ones.
- **Report:** `run()` returns layer infos created, instance created, fallback textures, stats and failures. Any failure entry needs looking at; "save failed" means an editor holds the package.

## Shader stats (pixel instructions / samplers / estimated texture samples)

Measured on the instance with all six layers present: every preview weight is above 0, so this is the worst case. A landscape component only compiles the layers painted on it.

| Permutation (real textures, 2026-11-12) | Stats |
|---|---|
| `LS_TankTrails` off (the master's own shader map) | 237 / 2 / 41 |
| `LS_TankTrails` on (`MI_RTS_Landscape_Berlin` as shipped) | 236 / 2 / 41 |
| `LS_FilmMix` on (`MI_RTS_Landscape_Berlin_Film`, 2026-12-22) | 370 / 3 / 80 |

- **Off versus on:** the trail sample sits in a uniform `[branch]`, so the two differ by the compiler's ±1.
- **Texture samples:** the engine's estimate is 41. The graph has 18 layer fetches, 1 macro noise and 3 in the colour variation, so 22 unique; the estimate seems to count code that the normal and the other attributes both emit.
- **Comparisons from the same machine:**
  - `MI_RTS_Landscape_DryCastle_Inst` measures 343 / 5.
  - `MI_RTS_Landscape_DesertPaintable` measures 334 / 4.
  - The sampler counts here read lower than `LandscapeMaster.md`'s table (334 / 6 there), so compare samplers on one machine only.
- **Not a landscape compile:** the stats compile the material on a plain mesh. The landscape's own per-component permutations (weightmap samplers) haven't been compiled yet; check them on the map first.

## Map side (Ger_Berlin)

- **Landscape actor:**
  - Material: `MI_RTS_Landscape_Berlin`.
  - Runtime virtual textures: `RVT_Environment` and `RVT_Height` (`/Game/RTS_Survival/Meshes/RVTs/`).
  - Virtual texture render pass: Always, as `berlin_map_build.py` / `kessel_map_build.py` already do.
- **Layer infos:**
  - Use the six `DATA/<Layer>_LayerInfo`; any order works.
  - `BerlinRubble` is the base fill.
- **No grass output:** there's no `LandscapeGrassOutput`; add one if the scrub should carry grass cards.
- **Ground surface bake:** the layers aren't listed in `URTSGroundSurfaceSettings` (`Environment/GroundSurface`), so the track-smoke surface bake counts them all as Dirt.
  - Cobble and Glass would want Concrete or Rock.
  - Ash and Mud would want Sand or Dirt.

## Gotchas (2026-11-12)

- **Layer info names:**
  - `LandscapeLayerInfoObject.LayerName` is read-only to `set_editor_property`, so the builder sets it with the console `set <object path> LayerName <name>` command.
  - The builder reads the name back and never saves a misnamed info.
- **Instance setters:** `set_material_instance_static_switch_parameter_value` and `_scalar_` return False on a just-created instance even when they apply, so the builder reads the values back.
- **Stats need a renderer:**
  - Under `-nullrhi`, `get_statistics` returns 0 / 0 for every material, and so does a plain commandlet without `-AllowCommandletRendering`.
  - Calibration: `MI_RTS_Landscape_DesertPaintable` gave 334 instructions, matching `LandscapeMaster.md`.
- **Stats per permutation:**
  - Toggling the switch on the saved instance, or on transient children of it, gave numbers that didn't follow the switch.
  - The builder reads the master (off) and the saved instance (on) instead.
- **Second rebuild warning:** a second `run()` in the same editor session logs `LogMaterial: Warning: M_RTS_Landscape_Berlin: Requesting an invalid TextureIndex! (1 / 0)` once, while the old graph is being deleted.
  - The rebuilt material compiles and measures the same afterwards.
  - A fresh process never logs it.
- **Exit code 3:** a headless script that called `get_*_parameter_names` and other stats after `run()` crashed in Python shutdown (exit code 3) after every save had finished. `run()` on its own exits 0.
