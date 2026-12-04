# SM_MetalResource_broken_water_tank: chunk notes (2026-12-04)

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks; D=$T/SM_MetalResource_broken_water_tank
B=/d/Blender/BlenderSoftware/4.0/blender.exe
$B -b --factory-startup -P $D/fracture_resource_chunks_normcap.py -- $D/SM_MetalResource_broken_water_tank_Source.fbx $D/out SM_MetalResource_broken_water_tank '*' chunks=70 seed=1 layer_z=3.0 debris=8 solidify_cm=0.8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_MetalResource_broken_water_tank.fbx $D/out/preview
```

This uses a **local copy** of the script, not the shared one. See "Script changes" below.

## Result

- Chunks: 70. The stump is 8 chunks. The median chunk is 45 cm tall, about one eighth of the 3.78 m height.
- Triangles: 682 before, 3310 after (4.9x the source). The result is still far under the 20k limit.
- Slots: `M_RTS_MetalResource`, `Fracture`. `chunk_uv_channel` = 2. The UV layers are UVmap_0, LightMapUV, ChunkId.
- Collision: the source UCX is passed through as 1 hull.
- Shell type: the tank is a closed, thin-walled shell. Its wall is 0.4-4 cm thick (median 1.6 cm). The source has only 4 boundary edges and is one island.
  - The tank lies on its side and is broken open.
  - Cuts get thin orange strips across the wall thickness, 0.28 m2 in total. They hardly show, so treat the tank as an **open shell**: render it two-sided.
- Stage 0 has no gaps:
  - Every sample of the source surface lies within 0.04 cm of the chunked surface, and the reverse holds within 0.1 cm.
  - Renders at 16 angles (8 yaws x pitch 55/20) show no cap pixels.
  - Normals match the source: the median deviation is 0.2 degrees. The 2% of samples above 10 degrees match what the source shows against itself, because some wall faces coincide with flipped normals.
- Layers: top of the remaining mesh at 25/50/75/90% is 304/237/135/98 cm. The top stays ragged but mostly horizontal. No chunk is left floating or hanging at any stage.
- Debris: there are 8 pieces, from mid-sized chunks with the most compact shapes.
  - They are solidified by 0.8 cm and are closed (0 boundary edges).
  - Without solidify they stay open, because the strip caps do not close every wall cut.
  - 0.8 cm is thicker than the wall's thinnest fifth, so a few inner faces may poke through there by a few mm.
  - Each is about 40-60 x 70-100 x 75-160 cm. None is a sliver.

## What I tried

1. `chunks=50 layer_z=2`: median chunk 64 cm tall, which is too coarse.
2. `chunks=70 layer_z=3`: median chunk 45 cm tall, with flatter layers. **Picked.**

The cuts in the final output match try 2. Only the normals and caps differ (see below).

## Script changes (fracture_resource_chunks_normcap.py, a local copy in this folder)

The same file is in the Ruin1 folder.

1. **Normals.** The shared script loses the source's custom normals at the cut. The stage 0 shading then had faceted bands: the median deviation was 14 degrees, and 60% of samples were off by more than 10 degrees.
   - The copy gives every non-Fracture loop the source's split normal at the nearest source point. The query point is nudged toward the face centre, so hard edges keep their side.
   - Fracture faces stay flat.
   - Debris pieces get the same normals. The rails agent's copy fixes only the joined mesh.
2. **Capfix.** This is the rails agent's `cut_cell`: each cut is capped right after its bisect.
3. **Hollow-cap filter.** Capfix on its own filled the loops that run around the tank's hollow. That made orange discs over empty space, up to 3 m2 in one chunk, at 75-90%.
   - `drop_hollow_caps()` deletes each connected cap region whose area lies mostly outside the source solid.
   - "Outside" is decided by a 14-ray first-hit vote: a ray whose first hit is a back face started inside a solid.
   - On the tank this leaves only the wall-thickness strips.
4. **Debris pick.** Among the mid-sized chunks, the copy prefers chunks with few loose islands and a low bounding-box aspect.

The cut layout (seeds and cells) is the same as in the shared script.

## Doubtful

- The cut edges show as very thin wall sections. The tank needs a two-sided material.
- The tank is tilted and lies on its side. The 55-degree RTS view mostly looks into the open end, so check the depletion in game.
