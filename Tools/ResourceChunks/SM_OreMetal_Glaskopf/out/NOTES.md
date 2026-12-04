# SM_OreMetal_Glaskopf: resource chunks (2026-12-04)

A flat-topped rock slab with sphere nodules (botryoidal ore) sunk into it and a few loose spheres around. The parts are overlapping closed solids.

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks
D=$T/SM_OreMetal_Glaskopf
/d/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P $D/fracture_resource_chunks_planecap.py -- $D/SM_OreMetal_Glaskopf_Source.fbx $D/out SM_OreMetal_Glaskopf '*' chunks=60 seed=1 layer_z=4.0 debris=8
/d/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_OreMetal_Glaskopf.fbx $D/out/preview
```

**Script copy:** `fracture_resource_chunks_planecap.py` in this folder is a changed copy of the shared script. The shared script left most chunks open on all four ore mounds (54-59 of 60). The copy changes four things:
1. **Per-plane caps.** Each plane is capped right after its bisect, with `holes_fill` plus a beauty triangulate. The stock script fills only the edges that bisect reported, at the end; later planes split those edges, so the loops stayed open.
2. **No far-face cull** (`reach_scale=0`). With the cull on, many per-plane caps still stayed open. The likely cause is that the cull removes far faces the cut loop runs through, so the loop is never whole when it is filled. Skin area was unchanged either way. The meshes are small, so the cull is not needed.
3. **Separate cap vertices.** Caps get their own vertices and flat shading, so they don't bend the skin normals along the cuts.
4. **Source normals copied back.** This is the rails agent's normfix, ported from `SM_MetalResource_rails/fracture_resource_chunks_capfix.py`: clear custom normals and auto smooth before the cut, then copy the source normals back (caps flat). Without it, stage 0 had blotchy, striped shading. This was very visible on the flat Gelbguss beams; I diffed and compared it against a cut with the fix. All four finals were re-cut with it.

I also tried the rails agent's whole `capfix` copy on Katzengold 60/1/4. It still left 45 of 60 chunks open, possibly because it keeps the far-face cull (not isolated), so I used only its normfix.

## Result

- **Chunks:** 60. Stump: 10 chunks. Chunks gone per stage: {'0': 0, '25': 11, '50': 23, '75': 37, '90': 45, '100': 60}.
- **Triangles:** 8066 before, 31432 after. Budget: 32,264 (4x).
- **Closed:** yes. The source is watertight (0 boundary edges, floor faces present). Welded per chunk, every chunk has 0 open edges. Skin area equals the source area, so no faces were lost or duplicated.
- **Slots:** ['MI_OreMetal_Glaskopf', 'Fracture']. These are the source slot plus `Fracture` last.
- **UV layers:** ['LightMapUV', 'ChunkId']. `chunk_uv_channel` = 1. The source's only UV set (channel 0) is named `LightMapUV`. If Unreal generates lightmap UVs into channel 1 on import, that would overwrite ChunkId. Generate lightmaps to channel 2, or turn generation off.
- **Debris:** 8 pieces, all closed (0 open edges after weld). The pieces are slab-shaped from `layer_z`, with a thickness/length ratio of about 0.1-0.6.
- **report.json `surface_area_m2`:** measured in the Z-stretched cut space, so it does not equal the real area.

## What I tried

- try_1: shared script, chunks=60 layer_z=4: 59/60 chunks open, with hollow sphere halves and an open slab.
- chunks=60 seed=1 layer_z=4 (picked): 31,432 tris.
- chunks=75 seed=2 layer_z=5: 37,258 tris, over budget.
- chunks=55 seed=3 layer_z=3 (runner-up): 29,184 tris, very similar look.

## Why this pick

The nodules come off first, then the slab is lowered in capped layers. At 25% the side view is visibly lower than with layer_z=3.

## Doubts

- Fracture area (137 m2) is larger than skin area (72 m2). Where nodules sink into the slab, both solids get capped on the same plane. The duplicate caps are coplanar and use the same Fracture material.
- I tried pruning the buried duplicate caps, but it opened visible holes, so I dropped it.
