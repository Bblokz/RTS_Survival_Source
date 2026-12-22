# SK_Kursk landscape material

`M_LS_Kursk` / `MI_LS_Kursk` in `/Game/RTS_Survival/Materials/ground/Landscape/Kursk`, layer infos in `DATA`, two generated
textures in `Textures`. An own master: no shared material or function is changed, the shared `MF_RTS_LS_*` functions are called.

- Builder: `Source/Tools/SkirmishMaps/Kursk/Landscape/ku_landscape_build.py` (headless editor; every number is in its table `P`).
- Preview: `ku_landscape_preview.py` beside it (no editor). Try a value there first: `render <tag>`. A change to the graph in
  `build()` must also go into the preview's `material()`.

## Layers (weight-blended, height blend)

| Layer | Ground | Texture |
|---|---|---|
| `KU_DeadSteppe` | base: ash-blond thatch, a paler laid mat in wind swaths, dark soil where it thins | `T_Grass_b` (MilitaryAirport), `T_Dried_Grass_wjcpehl` |
| `KU_Chernozem` | black torn earth, clod tops drier | `T_brown_mud` (MillitaryBase) |
| `KU_Stubble` | drill rows (0.75 m), burnt in tongues along the rows | generated `T_KU_Stubble`; char from the ash texture |
| `KU_Chalk` | pale rubble, dark soil in the seams | `T_Ground_Desert_Near_01` (CastleGrassDesertDry), desaturated |
| `KU_WetMud` | river banks and fords; hollows darker and smoother | `T_brown_mud`, other size and tint |
| `KU_Ash` | scorched ground, faint radixite stain | `T_Burnt_Forest_Floor_uhwpehcdy` 4K |

All variation comes from `T_RTS_PackedNoise` and the relief. Order: blend, radixite blight, macro colour, RVT output
(colour, roughness, specular, normal, height), then main pass only: tank trails, furrows, wet ruts.

There is no camera distance in the graph, because the RVT caches it. The tiling breaks with distance by itself: up close the tile
sample shows, far away it averages out and the larger, turned copy (`KU_MacroScale`) is what is left.

## Painting guide

Weights are paint strength over the steppe. Fill everything with `KU_DeadSteppe` 1.0, then paint in this order; later paint wins.
Slope is the tangent (0.17 = 10 degrees). Let every border wander by 1-2 m; the shader frays it below that.

| Order | Feature | Layer and weight | Fade |
|---|---|---|---|
| 1 | Stubble fields | `KU_Stubble` 1.0 inside the outline | 1.5 m each side |
| 2 | Steep flanks, slope over 0.17 | `KU_Chalk` 0.85 at 0.27 and up, in patches of about 25 m covering half the flank | slope 0.17-0.27 |
| 3 | Broken ring round a hill's crown | `KU_Chalk` 0.6, patches of about 18 m, never a closed ring | 1.5-5 m |
| 4 | Tracks and tank ground | `KU_Chernozem` 0.75 | 2-7 m from the centre line |
| 5 | Trench spoil, gun pits | `KU_Chernozem` 0.95 | 2.5-6.5 m |
| 6 | River banks, fords | `KU_WetMud` 1.0 | 5.5-11 m from the stream's centre line |
| 7 | Craters | `KU_Ash` 1.0 to 0.75 of the radius | to 1.55 radius |
| 8 | Burnt ground without a crater | `KU_Ash` 0.6, patchy | a third of the radius |

Keep chalk and ash rare: the empty blond steppe is the picture. Avoid even noise at 3-4 m in the paint; it reads as camouflage.

## Values worth tuning (on `MI_LS_Kursk`)

- Colour: `KU_DeadSteppe_Tint`, `KU_DeadSteppe_Desat` (up = ashier), `KU_Chernozem_Tint`, `KU_Chalk_Tint`.
- Large scale: `KU_MacroValue`, `KU_NoiseLarge` (900 m tile = patches of about 110 m), `KU_HighTint`, `KU_LowTint`, `KU_AspectValue`.
- Wind: `KU_WindYaw`, `KU_CombColor`, `KU_CombNormal`, `KU_SteppeLaid_Rough` (sheen in low sun).
- Open soil in the grass: `KU_ThinBias` (overall), `KU_ThinSlope`.
- Layer edges: `KU_EdgeNoiseMid`, `KU_EdgeNoiseFine`; compare `sweep_edges.png`. Lower is an airbrushed edge, higher breaks up.
- Stubble: `KU_BurnMin` (lower = more burnt).
- `KU_HighStart/End`, `KU_LowStart/End` are world heights in metres and assume the open field lies at Z = 0.

## Fields, trails, grass

- `KU_StubbleField0..2` = field centre x, y (m) and row yaw. The nearest one, or its half-turn twin, sets the row direction. They
  come from `STUBBLE` in `gen_kursk.py` and assume layout metres = world metres; update them if a field moves.
- `write_fields([(four corners in m, yaw, spacing or None)])` puts old plough furrows (1.1 m) on at most 10 fields. None by default.
- Tank trails, furrows, wet ruts and the blight are on in the instance. Mud fills ruts only on `KU_WetMud`.
- `enable_grass()` turns on dry tufts (`LGT_Trains_Dry`) on the steppe. Off by default. It needs Build Grass Maps in an editor with a
  GPU, then a map save.

## Budget and traps

- Textures: 12 in the graph, about 2 more in the functions, 2 weight maps, about 21 for the engine: about 37 of 64. The builder prints
  its count. Only a `-game` run proves it ("Shader is using too many SRVs").
- The landscape needs `RVT_Environment` and `RVT_Height` in its Runtime Virtual Textures, and their volumes in the map, or the
  trench banks sample nothing.
- Never call `build_function()` of the `ls_*_build.py` files for this map: it rebuilds a function other landscapes use.
- Layer names are written by a console command that works only in a headless editor. Do not make the infos by hand.
