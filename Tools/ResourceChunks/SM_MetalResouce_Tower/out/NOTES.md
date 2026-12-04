# SM_MetalResouce_Tower: chunk notes (2026-12-04)

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks
B=/d/Blender/BlenderSoftware/4.0/blender.exe
D=$T/SM_MetalResouce_Tower
$B -b --factory-startup -P $D/fracture_resource_chunks_capfix_loopnormals.py -- $D/SM_MetalResouce_Tower_Source.fbx $D/out SM_MetalResouce_Tower '*' chunks=95 seed=2 layer_z=1.0 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_MetalResouce_Tower.fbx $D/out/preview
```

**This uses a modified copy of the script, not the shared one.**
`fracture_resource_chunks_capfix_loopnormals.py` is the rails agent's `SM_MetalResource_rails/fracture_resource_chunks_capfix.py`
(which caps every cut and copies the source normals back) plus one more fix. Each corner keeps the source normal it was
cut from in a `SourceNormal` attribute, so normals are not looked up by nearest face. The capfix nearest-face
transfer picks the wrong side of thin plates and leaves dark patches. With the stock script, stage 0 had striped,
faceted shading. With capfix it was mostly fixed but still showed facets on the columns. With this copy, a close-up
render matches the source.

## Result

- Chunks: 95 (stump 12). Height 16.7 m, of which about 2.1 m is below the origin (the base is sunk into the ground).
- Triangles: 11612 before, 24858 after (2.1x).
- **Open shell.** The source has 3072 boundary edges and 550 loose parts: beams are open tubes and plates. The caps
  (`Fracture`) are only 1.3 m² against 114.6 m² of surface, so render it two-sided.
- Stage 0: non-Fracture area is the same as the source (114.58 m²). The bounding box is the same.
- `chunk_uv_channel` 2 (UV0 `UVmap_0`, UV1 `LightMapUV`, UV2 `ChunkId`). Slots: `M_RTS_MetalResource`, `Fracture`.
- Debris 0-7: beam segments 0.5-2.2 m long. 0-3 are single closed pieces. 4, 5 and 7 are lattice bits with 12-23
  loose parts and a few open edges (from the source). Debris 6 has 2 parts.

## What was tried (95-100 chunks, layer_z 1.0-3.5, seeds 1-3)

I scored floating with my own check, `../check_floating_islands.py`. It splits every chunk into connected islands.
For each stage from 5 to 95%, it floods outward from islands that reach the ground (z=0) through islands that touch.
It mirrors the game's order over 16 height-noise seeds. In game the seed comes from the actor location.
Score = floating area as a % of the mesh, summed over stages 5-80 per seed. Rows marked (8) were cut with the stock
script and scored over 8 seeds. The others were cut with capfix or this copy and scored over 16 seeds. Capfix does not
change the floating score; a capfix re-cut of 50/1.0/1 on the side tower gave the same numbers as the stock cut.
Check command: `blender -b --factory-startup -P ../check_floating_islands.py -- out/SM_MetalResouce_Tower.fbx seeds=7,0,1,2,3,4,5,6,8,9,10,11,12,13,14,15`
(tol defaults to 0.004 x height = 6.7 cm).

| chunks | layer_z | seed | mid float | late float (85-95) |
|---|---|---|---|---|
| 95 | 3.5 | 1 | 18.2 (8) | 2.8 |
| 95 | 2.5 | 1 | 11.1 (8) | 2.5 |
| 95 | 2.0 | 1/2/3 | 12.7 / 9.0 / 12.1 (8) | 1.8 / 1.1 / 2.1 |
| 100 | 2.0 | 1 | 11.8 (8) | 2.4 |
| 95 | 1.5 | 1/2/3 | 8.9 / 9.4 / 6.6 (8) | 0.7 / 1.9 / 0.9 |
| 95 | 1.25 | 1 | 7.1 (16, capfix) | 0.5 |
| **95** | **1.0** | **2** | **4.2** | **0.4** (picked, capfix + normals) |
| 95 | 1.0 | 3 | 4.0 | 0.8 |

Flatter cells (a higher layer_z) cut each vertical beam into more pieces, so a lower piece more often goes before
the piece above it. Round cells (layer_z 1.0) halve the floating. The silhouette still drops in rough layers in the
side pictures: at 25/50/75% it is clearly lower, with a ragged top of beam ends.

## Doubtful

- Some floating is left: on average about 0.26% of the mesh area per stage, about 3 small islands (brace stubs and
  plate bits just above the ragged top, gone a stage later). **It is almost all the game's ordering noise:** the
  same cut with `jitter_h=0 thr_jitter=0` scores 0.24 mid / 0.0 late (against 4.2 / 0.4). With `jitter_h=0.04`
  it scores 0.9 / 0.0. If it shows in game, lowering `OrderHeightJitter` on this component to about 0.04 fixes it.
- The curled wire hanging from the mid crossbeam can stay a moment after the crossbeam goes.
- At 90% the stump keeps one tall column on the right side (stump = lowest 15% of the weight, with noise).
