# SM_MetalResource_SideTower: chunk notes (2026-12-04)

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks
B=/d/Blender/BlenderSoftware/4.0/blender.exe
D=$T/SM_MetalResource_SideTower
$B -b --factory-startup -P $T/SM_MetalResouce_Tower/fracture_resource_chunks_capfix_loopnormals.py -- $D/SM_MetalResource_SideTower_Source.fbx $D/out SM_MetalResource_SideTower '*' chunks=50 seed=1 layer_z=1.0 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_MetalResource_SideTower.fbx $D/out/preview
```

**This uses a modified copy of the script, not the shared one:**
`../SM_MetalResouce_Tower/fracture_resource_chunks_capfix_loopnormals.py`. It is the rails agent's capfix copy
(which caps every cut and copies the source normals back), plus one more fix: each corner carries its source normal
through the cut. Without that, the capfix nearest-face normal transfer made the thin twisted plates dark in patches.
Now a close-up matches the source. See the tower's NOTES.md.

## Result

- Chunks: 50 (stump 10). Height 14.2 m, about 1.6 m of it below the origin. It is a leaning, mostly flat lattice:
  one lattice column plus long single braces and twisted plates.
- Triangles: 3096 before, 8646 after (2.8x; under 20k).
- **Open shell.** The source has 768 boundary edges and 143 loose parts. Caps are 0.7 m² against 38.6 m², so render it
  two-sided.
- Stage 0: non-Fracture area is the same as the source (38.575 m²). The bounding box is the same.
- `chunk_uv_channel` 2 (UV1 is `LightMapUV`). Slots: `M_RTS_MetalResource`, `Fracture`.
- Debris 0-7: brace and plate pieces 0.5-1.8 m. Most have 2-5 closed parts. Debris 5 and 6 are lattice bits (12-13
  parts, a few open edges from the source).

## What was tried (50-75 chunks, layer_z 1.0-3.5, seeds 1-3)

Floating is scored as for the tower: floating area as a % of the mesh, summed over stages 5-80, averaged over 16
height-noise seeds. Contact tolerance is 14 cm here. Check command:
`blender -b --factory-startup -P ../SM_MetalResouce_Tower/check_floating_islands.py -- out/SM_MetalResource_SideTower.fbx tol=0.01 seeds=7,0,1,2,3,4,5,6,8,9,10,11,12,13,14,15`.
All rows are 16 seeds and tol=0.01 except the starred one. Rows were cut with the stock script; the 55 and 50 rows were
cut with capfix or this copy. Capfix does not change the score: 50/1.0/1 gave the same numbers both ways.

| chunks | layer_z | seed | mid float | late float (85-95) |
|---|---|---|---|---|
| 60 | 2.0 | 1/2/3 | 37.2 / 47.3* / 37.4 | 7.9 / 9.3* / 9.7 |
| 65 | 2.0 | 1 | 31.6 | 10.6 |
| 60 | 1.5 | 1 | 31.6 | 8.2 |
| 60 | 1.0 | 1/2/3 | 28.6 / 29.2 / 27.4 | 8.5 / 9.4 / 9.0 |
| 70 | 1.0 | 1 | 36.4 | 9.5 |
| 55 | 1.0 | 1 | 28.3 | 7.5 |
| **50** | **1.0** | **1** | **24.1** | **8.3** (picked) |

(* 8 seeds, tolerance 0.004 x height = 5.7 cm.) Fewer, rounder cells float less. I stopped at 50: fewer chunks would
make each harvest step a big jump on a 14 m mesh.

## Doubtful

- **Floating is clearly visible on this mesh:** on average about 1.5% of the mesh area per stage, about 4 islands. The
  long single braces cross many layers. When a lower piece of a brace breaks before a higher piece, the higher piece
  hangs. Example: stage_050_rts shows a short bar hanging at the top left. At 90% a brace stub hangs at the right of
  stage_090_side.
- Split measured by scoring the same cut with less ordering noise (mid / late):

  | ordering noise | mid | late |
  |---|---|---|
  | game: jitter_h=0.08, thr_jitter=1 | 24.1 | 8.3 |
  | jitter_h=0.04, thr_jitter=1 | 9.0 | 6.6 |
  | jitter_h=0, thr_jitter=0 | 7.3 | 6.0 |

  About 70% of the mid-stage floating is the game's height noise. Lowering `OrderHeightJitter` to about 0.04 on this
  component removes most of it. The rest (about 0.5% per stage mid, 2% per stage at 85-95%) is pieces hung from above.
  Braces hang off the column, so top-down removal leaves their low ends free whatever the order.
  I did not add a reassign pass, which would give a hung island the ChunkId of its support.
- About 3% of the area (a few braces) does not touch the rest of the source within 14 cm. Those braces already hang
  free in the source model, e.g. the long left brace whose low end stops about 1 m above the ground. Once the column
  around it is harvested, it shows as a free brace at 75-90%. That is the source model, not the cut.
