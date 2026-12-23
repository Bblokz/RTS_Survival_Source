# SK_Kursk landscape material

`M_LS_Kursk` / `MI_LS_Kursk` in `/Game/RTS_Survival/Materials/ground/Landscape/Kursk`, layer infos in `DATA`, three generated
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

## Painting: noise brushes

`ku_terrain_gen.py` `build_layers()` paints the map in two steps: a broad mask says where a ground belongs, then noise brushes
(`ku_brushes.py`) draw its rim and its strays. `python ku_brushes.py` makes a contact sheet of the tips.

| Tip | Looks like | Used for |
|---|---|---|
| `torn` | ragged patch with bays and islands | road shoulders, trench banks, hill foot, fire |
| `bristle` | dry brush, broken threads along the stroke | field rows running out, wheel lines, wind scars, soft stream banks |
| `spatter` | clods thrown from a middle | trench spoil, mine spoil, mud at fords |
| `fingers` | wash running out in tongues | chalk down the hill, stones downstream of a ford |
| `scab` | plates with gaps | chalk crust |

- `stroke` stamps along a line, `border` round a mask's rim, `scatter` at random places; `erase=True` paints the ground away.
- A tip under about 5 m across loses its shape on the 1 m grid. Finer grain comes from the shader's `T_KU_BrushNoise`.
- A weight under about 0.3 does not show as ground: it stains the grass (`KU_Stain_*`: chalk dust, damp, soot, trodden earth).
  Give a hard body a soft halo of about 0.2.
- Lessons from the review: single `torn` stamps standing alone read as blots, so keep them off open ground and HQ yards; turn a
  stroke with its line (streams); scale bites to a field's short side; keep foot soil off tracks and burns.
- Later coats win. Keep chalk and ash rare: the empty blond steppe is the picture.
- Seeds are fixed: the same script gives the same map. Noise and distance fields are cached in `terrain/cache`.

Look before building: `ku_map_preview.py <tag>` (90 m crops) or `--whole` draws the real map's ground without Unreal, in under a minute.

## Values worth tuning (on `MI_LS_Kursk`)

- Colour: `KU_DeadSteppe_Tint`, `KU_DeadSteppe_Desat` (up = ashier), `KU_Chernozem_Tint`, `KU_Chalk_Tint`.
- Large scale: `KU_MacroValue`, `KU_NoiseLarge` (900 m tile = patches of about 110 m), `KU_HighTint`, `KU_LowTint`, `KU_AspectValue`.
- Wind: `KU_WindYaw`, `KU_CombColor`, `KU_CombNormal`, `KU_SteppeLaid_Rough` (sheen in low sun).
- Open soil in the grass: `KU_ThinBias` (overall), `KU_ThinSlope`.
- Brushes: `KU_BrushEdge` (how far each ground's own grain pushes its edge), `KU_BrushTile`, `KU_StainGain`, `KU_Stain_*`.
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

- Textures: 15 with the functions', 2 weight maps, about 21 for the engine: about 38 of 64. The builder prints
  its count. Only a `-game` run proves it ("Shader is using too many SRVs").
- The landscape needs `RVT_Environment` and `RVT_Height` in its Runtime Virtual Textures, and their volumes in the map, or the
  trench banks sample nothing.
- Never call `build_function()` of the `ls_*_build.py` files for this map: it rebuilds a function other landscapes use.
- Layer names are written by a console command that works only in a headless editor. Do not make the infos by hand.

## Old craters and open cuts (2026-12-23)

`Terrain.dig()` in `ku_terrain_gen.py` shapes them after the roads and streams and keeps masks for the paint:

- **Old crater** (`old_crater`): uneven slumped outline, low breached rim, gullies that end in fans on a level silt floor. Paint: soil only in
  the gullies and on slumped lips (`rills`), damp mud on the floor (`silt`), grass elsewhere. No thrown earth and no soot.
- **Crystal crater**: the same shape, less worn, with ash in the bowl.
- **Open cut** (`open_cut`): two chalk benches that vary in width, a haul ramp, spoil heaps. Paint: chalk on `cut_face`, dark soil on `cut_floor`.
- `level_pads()` levels the village plots before the roads are laid, so the road bed wins where they meet.
- A `BP_CrushableScrub_*` actor is a crop field: 20 x 15 m unless it gets its own outline. `Dress.patch()` in `ku_dress.py` gives it one.
