# SM_OreMetal_Gelbguss: resource chunks (2026-12-04)

A pile of hollow pipes, I-beams and a few plates (not a rock heap). The pipe and beam walls are closed thin solids.

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks
D=$T/SM_OreMetal_Gelbguss
/d/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P $D/fracture_resource_chunks_planecap.py -- $D/SM_OreMetal_Gelbguss_Source.fbx $D/out SM_OreMetal_Gelbguss '*' chunks=50 seed=1 layer_z=3.0 debris=8
/d/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_OreMetal_Gelbguss.fbx $D/out/preview
```

**Script copy:** `fracture_resource_chunks_planecap.py` in this folder is a changed copy of the shared script. The shared script left most chunks open on all four ore mounds (54-59 of 60). The copy changes four things:
1. **Per-plane caps.** Each plane is capped right after its bisect, with `holes_fill` plus a beauty triangulate. The stock script fills only the edges that bisect reported, at the end; later planes split those edges, so the loops stayed open.
2. **No far-face cull** (`reach_scale=0`). With the cull on, many per-plane caps still stayed open. The likely cause is that the cull removes far faces the cut loop runs through, so the loop is never whole when it is filled. Skin area was unchanged either way. The meshes are small, so the cull is not needed.
3. **Separate cap vertices.** Caps get their own vertices and flat shading, so they don't bend the skin normals along the cuts.
4. **Source normals copied back.** This is the rails agent's normfix, ported from `SM_MetalResource_rails/fracture_resource_chunks_capfix.py`: clear custom normals and auto smooth before the cut, then copy the source normals back (caps flat). Without it, stage 0 had blotchy, striped shading. This was very visible on the flat Gelbguss beams; I diffed and compared it against a cut with the fix. All four finals were re-cut with it.

I also tried the rails agent's whole `capfix` copy on Katzengold 60/1/4. It still left 45 of 60 chunks open, possibly because it keeps the far-face cull (not isolated), so I used only its normfix.

## Result

- **Chunks:** 50. Stump: 7 chunks. Chunks gone per stage: {'0': 0, '25': 15, '50': 22, '75': 31, '90': 39, '100': 50}.
- **Triangles:** 6844 before, 27206 after. Budget: 27,376 (4x).
- **Closed:** yes. The source is watertight (0 boundary edges, floor faces present). Welded per chunk, every chunk has 0 open edges. Skin area equals the source area, so no faces were lost or duplicated.
- **Slots:** ['MI_OreMetal_Gelbguss', 'Fracture']. These are the source slot plus `Fracture` last.
- **UV layers:** ['LightMapUV', 'ChunkId']. `chunk_uv_channel` = 1. The source's only UV set (channel 0) is named `LightMapUV`. If Unreal generates lightmap UVs into channel 1 on import, that would overwrite ChunkId. Generate lightmaps to channel 2, or turn generation off.
- **Debris:** 8 pieces, all closed (0 open edges after weld). The pieces are slab-shaped from `layer_z`, with a thickness/length ratio of about 0.1-0.6.
- **report.json `surface_area_m2`:** measured in the Z-stretched cut space, so it does not equal the real area.

## What I tried

- try_1: shared script, chunks=60 layer_z=4: 59/60 chunks open.
- chunks=60 seed=1 layer_z=4: 29,714 tris, over budget.
- chunks=75 seed=2 layer_z=5: 33,206 tris, over budget.
- chunks=55 seed=3 layer_z=3: 29,938 tris, over budget.
- chunks=50 seed=1 layer_z=3 (picked): 27,206 tris.
- chunks=55 seed=2 layer_z=4 (runner-up): 28,198 tris, 1 chunk with a small open edge, and 90% looks more ragged.

## Why this pick

The pick is under budget, all chunks are closed, and it lowers top-down. Chunk count is at the low end of the 50-80 guide because the walls are dense and every cut ring adds cap triangles.

## Doubts

- Horizontal layers cut the lying pipes lengthwise, so mid-stages show half-pipe troughs. The pipe wall sections are capped orange, but the pipe interiors stay hollow (that is the source shape).
- Some thin orange slivers show along the cut wall edges at 25-50%.
