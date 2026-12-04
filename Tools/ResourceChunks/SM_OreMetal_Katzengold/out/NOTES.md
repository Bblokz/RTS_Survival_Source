# SM_OreMetal_Katzengold: resource chunks (2026-12-04)

A lumpy rock mound with pyrite cubes sunk into its top and a few loose cubes around. The parts are overlapping closed solids.

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks
D=$T/SM_OreMetal_Katzengold
/d/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P $D/fracture_resource_chunks_planecap.py -- $D/SM_OreMetal_Katzengold_Source.fbx $D/out SM_OreMetal_Katzengold '*' chunks=50 seed=1 layer_z=4.0 debris=8
/d/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_OreMetal_Katzengold.fbx $D/out/preview
```

**Script copy:** `fracture_resource_chunks_planecap.py` in this folder is a changed copy of the shared script. The shared script left most chunks open on all four ore mounds (54-59 of 60). The copy changes four things:
1. **Per-plane caps.** Each plane is capped right after its bisect, with `holes_fill` plus a beauty triangulate. The stock script fills only the edges that bisect reported, at the end; later planes split those edges, so the loops stayed open.
2. **No far-face cull** (`reach_scale=0`). With the cull on, many per-plane caps still stayed open. The likely cause is that the cull removes far faces the cut loop runs through, so the loop is never whole when it is filled. Skin area was unchanged either way. The meshes are small, so the cull is not needed.
3. **Separate cap vertices.** Caps get their own vertices and flat shading, so they don't bend the skin normals along the cuts.
4. **Source normals copied back.** This is the rails agent's normfix, ported from `SM_MetalResource_rails/fracture_resource_chunks_capfix.py`: clear custom normals and auto smooth before the cut, then copy the source normals back (caps flat). Without it, stage 0 had blotchy, striped shading. This was very visible on the flat Gelbguss beams; I diffed and compared it against a cut with the fix. All four finals were re-cut with it.

I also tried the rails agent's whole `capfix` copy on Katzengold 60/1/4. It still left 45 of 60 chunks open, possibly because it keeps the far-face cull (not isolated), so I used only its normfix.

## Result

- **Chunks:** 50. Stump: 11 chunks. Chunks gone per stage: {'0': 0, '25': 12, '50': 19, '75': 27, '90': 35, '100': 50}.
- **Triangles:** 3348 before, 22332 after. Budget: 20,000 (4x = 13,392).
- **Closed:** yes. The source is watertight (0 boundary edges, floor faces present). Welded per chunk, every chunk has 0 open edges. Skin area equals the source area, so no faces were lost or duplicated.
- **Slots:** ['MI_OreMetal_Katzengold', 'Fracture']. These are the source slot plus `Fracture` last.
- **UV layers:** ['LightMapUV', 'ChunkId']. `chunk_uv_channel` = 1. The source's only UV set (channel 0) is named `LightMapUV`. If Unreal generates lightmap UVs into channel 1 on import, that would overwrite ChunkId. Generate lightmaps to channel 2, or turn generation off.
- **Debris:** 8 pieces, all closed (0 open edges after weld). The pieces are slab-shaped from `layer_z`, with a thickness/length ratio of about 0.1-0.6.
- **report.json `surface_area_m2`:** measured in the Z-stretched cut space, so it does not equal the real area.

## What I tried

- try_1: shared script, chunks=60 layer_z=4: 59/60 chunks open.
- chunks=60 seed=1 layer_z=4: 25,700 tris.
- chunks=75 seed=2 layer_z=5: 29,742 tris.
- chunks=55 seed=3 layer_z=3: 23,004 tris.
- chunks=50 seed=1 layer_z=4 (picked): 22,332 tris.
- chunks=50 seed=2 layer_z=5 (runner-up): 23,816 tris, 1 chunk with a small open edge, slightly flatter top.

## Why this pick

The pick lowers the mound top-down in clean capped layers, all chunks are closed, and it has the fewest triangles among the options at 50+ chunks.

## Doubts

- 22,332 tris is about 12% over the 20k guide. Cap triangles dominate, because the cubes overlap the rock and each solid is capped separately. Going lower means fewer than 50 chunks.
- The same coplanar duplicate caps as in Glaskopf apply here.
