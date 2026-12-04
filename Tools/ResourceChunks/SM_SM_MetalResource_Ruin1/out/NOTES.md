# SM_SM_MetalResource_Ruin1: chunk notes (2026-12-04)

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks; D=$T/SM_SM_MetalResource_Ruin1
B=/d/Blender/BlenderSoftware/4.0/blender.exe
$B -b --factory-startup -P $D/fracture_resource_chunks_normcap.py -- $D/SM_SM_MetalResource_Ruin1_Source.fbx $D/out SM_SM_MetalResource_Ruin1 '*' chunks=75 seed=1 layer_z=2.5 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_SM_MetalResource_Ruin1.fbx $D/out/preview
```

This uses a **local copy** of the script, the same file as in the water tank folder. See "Script changes" below.

## Result

- Chunks: 75. The stump is 20 chunks. The median chunk is 93 cm tall, about one seventh of the 6.33 m height.
- Triangles: 8348 before (the script's count; the task said 8437), 21653 after (2.6x the source).
- Slots: `M_RTS_MetalResource`, `M_ScorchAtlas`, `Fracture`. This is the source order with Fracture last. `chunk_uv_channel` = 2. The UV layers are UVmap_0, LightMapUV, ChunkId.
- Collision: the source UCX is passed through as 1 hull. It is a single 2728-poly object, larger than the mesh (9.3 x 12.0 x 7.2 m).
- Shell type: **mixed, mostly open.** The source is 354 loose parts with 1184 boundary edges out of 11876. Parts of the scrap pile are closed solids, from 2 to 40 cm thick (median 17 cm).
  - Cuts through the closed parts get orange caps: 45.6 m2 in 626 regions.
  - Open plates stay open. Render the ruin two-sided.
- Stage 0:
  - No gaps: source and chunked surfaces agree within 0.01 cm.
  - Normals match the source: the median deviation is 0.2 degrees, and 1% of samples are above 10 degrees.
  - Renders at 16 angles (8 yaws x pitch 55/20) show at most 22 cap pixels per 900x700 image. These are single slivers of a cap seen through crevices in the open source.
- Layers: top of the remaining mesh at 25/50/75/90% is 412/374/349/301 cm. The tall diagonal beam and the post go first.
  - The ruin has no clean horizontal layers. It is a scatter of junk at several heights, but each stage clearly removes the top.
  - At 90%, two small remnants are left hanging after what held them is gone (see `stage_090_side.png`).
    - Chunk 14: 0.37% of the surface, 1.4 m up, 1.1 m from other geometry. This is the end of the left curved arm.
    - Chunk 35: 0.74% of the surface, 1.7 m up, upper right.
  - Nothing hangs at 25, 50 or 75%. Loose pieces that float in the source itself stay as they are.
- Chunk sizes: the median is 5.5 m2. The five largest are 22-30 m2, each 4-5% of the total weight. They are breakable chunks of the dense debris layer at about 3 m, so a few stages remove more at once. From 25% to 50% the silhouette changes little, because that layer is heavy.
- Debris: there are 8 pieces from mid-sized chunks, picked for few islands and a compact shape.
  - Each has 1-3 islands and is 40-100 x 80-180 x 150-300 cm.
  - They are open, as the source is. I did not solidify them: the source parts are already 2-40 cm thick.

## What I tried

1. `chunks=60 layer_z=2`: median chunk 112 cm, which is too coarse.
2. `chunks=85 layer_z=3`: a 24 m2 chunk is left floating at 50%.
3. `chunks=85 layer_z=3 seed=2`: small floating chunks at 50% and 90%.
4. `chunks=75 layer_z=2.5`: median chunk 93 cm, and nothing is left hanging before 90%. **Picked.**

## Script changes (fracture_resource_chunks_normcap.py, a local copy in this folder)

1. **Normals.** The shared script lost the source's custom normals at the cut: the median deviation was 11 degrees, with visible facet bands.
   - The copy gives every non-Fracture loop the source's split normal at the nearest source point. Fracture faces stay flat.
   - Debris pieces get the same normals.
2. **Capfix.** This is the rails agent's `cut_cell`: each cut is capped right after its bisect. With the stock script only about 18 m2 of cut faces were capped.
3. **Hollow-cap filter.** `drop_hollow_caps()` deletes each connected cap region whose area lies mostly outside the source solid.
   - "Outside" is decided by a 14-ray first-hit vote.
   - It matters for hollow meshes such as the water tank. On the ruin it removes little.
4. **Debris pick.** The copy prefers mid-sized chunks with few islands and a low aspect.

## Doubtful

- From 50% on, one large orange cap of 3.9 m2 shows on the central rubble mound (chunk 44).
  - I checked it: its whole rim lies on one source piece, a 217-face lump with only 10 boundary edges. The ray vote also places it inside that solid.
  - So it is a real cross-section of a solid lump, not a fill over a hollow. It may still read as a large fresh-cut face rather than broken scrap.
  - If it looks wrong in game, re-run the same command with `cap=0`. That gives the same cuts with no caps, and the ruin is two-sided anyway.
