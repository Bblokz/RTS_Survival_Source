# SM_OreMetal_Blutbarren: resource chunks (2026-12-04)

A pallet stack of ingots on a thin plate with legs, plus loose ingots on the ground around it (not a rock heap).

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks
D=$T/SM_OreMetal_Blutbarren
/d/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P $D/fracture_resource_chunks_planecap.py -- $D/SM_OreMetal_Blutbarren_Source.fbx $D/out SM_OreMetal_Blutbarren '*' chunks=60 seed=1 layer_z=4.0 debris=8
/d/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_OreMetal_Blutbarren.fbx $D/out/preview
```

**Script copy:** `fracture_resource_chunks_planecap.py` in this folder is a changed copy of the shared script. The shared script left most chunks open on all four ore mounds (54-59 of 60). The copy changes four things:
1. **Per-plane caps.** Each plane is capped right after its bisect, with `holes_fill` plus a beauty triangulate. The stock script fills only the edges that bisect reported, at the end; later planes split those edges, so the loops stayed open.
2. **No far-face cull** (`reach_scale=0`). With the cull on, many per-plane caps still stayed open. The likely cause is that the cull removes far faces the cut loop runs through, so the loop is never whole when it is filled. Skin area was unchanged either way. The meshes are small, so the cull is not needed.
3. **Separate cap vertices.** Caps get their own vertices and flat shading, so they don't bend the skin normals along the cuts.
4. **Source normals copied back.** This is the rails agent's normfix, ported from `SM_MetalResource_rails/fracture_resource_chunks_capfix.py`: clear custom normals and auto smooth before the cut, then copy the source normals back (caps flat). Without it, stage 0 had blotchy, striped shading. This was very visible on the flat Gelbguss beams; I diffed and compared it against a cut with the fix. All four finals were re-cut with it.

I also tried the rails agent's whole `capfix` copy on Katzengold 60/1/4. It still left 45 of 60 chunks open, possibly because it keeps the far-face cull (not isolated), so I used only its normfix.

## Result

- **Chunks:** 60. Stump: 20 chunks. Chunks gone per stage: {'0': 0, '25': 12, '50': 23, '75': 31, '90': 37, '100': 60}.
- **Triangles:** 3444 before, 17306 after. Budget: 20,000 (4x = 13,776).
- **Closed:** yes. The source is watertight (0 boundary edges, floor faces present). Welded per chunk, every chunk has 0 open edges. Skin area equals the source area, so no faces were lost or duplicated.
- **Slots:** ['MI_OreMetal_Blutbarren', 'Fracture']. These are the source slot plus `Fracture` last.
- **UV layers:** ['LightMapUV', 'ChunkId']. `chunk_uv_channel` = 1. The source's only UV set (channel 0) is named `LightMapUV`. If Unreal generates lightmap UVs into channel 1 on import, that would overwrite ChunkId. Generate lightmaps to channel 2, or turn generation off.
- **Debris:** 8 pieces, all closed (0 open edges after weld). The pieces are slab-shaped from `layer_z`, with a thickness/length ratio of about 0.1-0.6.
- **report.json `surface_area_m2`:** measured in the Z-stretched cut space, so it does not equal the real area.

## What I tried

- try_1: shared script, chunks=60 seed=1 layer_z=4: 54/60 chunks open (caps missing).
- chunks=60 seed=1 layer_z=4 (picked), 17,306 tris.
- chunks=75 seed=2 layer_z=5: 20,170 tris, similar look.
- chunks=55 seed=3 layer_z=3: 16,584 tris, ragged earlier.
- chunks=70 seed=2 layer_z=5 (final runner-up): 19,430 tris. At 75/90% the pallet breaks into a ragged ring with a hole in the middle; it looks worse than the pick.

## Why this pick

The pick lowers the stack cleanly. The top ingots go first and leave capped stubs. At 50% the pallet is still intact under capped ingots. It also has the fewest triangles of the 60+ chunk runs.

## Doubts

- At 75-90% the thin pallet plate and its legs remain as strips with caps. That is acceptable for the last stages.
- The loose ingots on the ground sit low, so they fall into the stump and stay until the end.
- Debris 0 and 1 are flat slabs (0.15 m x 1.35 m), but not slivers.
