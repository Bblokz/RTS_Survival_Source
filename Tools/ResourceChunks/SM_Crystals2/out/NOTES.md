# SM_Crystals2 chunks (2026-12-04)

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks; D=$T/SM_Crystals2
blender -b --factory-startup -P $D/fracture_resource_chunks_capfix_fillholes.py -- $D/SM_Crystals2_Source.fbx $D/out SM_Crystals2 '*' chunks=80 seed=3 layer_z=1.0 debris=8 fill_holes=1 reach_mult=4
blender -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_Crystals2.fbx $D/out/preview
```

This uses a **local copy of the fracture script**, not the shared one:
`../fracture_resource_chunks_capfix_fillholes.py`. It is the rails agent's `fracture_resource_chunks_capfix.py`
(cap each cut right after its bisect, and the normal fix) with three changes of mine:

1. **`reach_mult=4`**: the script deletes every face farther than `reach` from the seed before cutting, to save
   time. On this spiky mesh, a crystal's cross-section often runs past `reach`. Its cap loop then passes through the
   deleted faces, stays open and is never filled. With the capfix script, 43 of 80 chunks were still open shells
   (247 m of open edges), and they showed see-through holes with backface culling on. With `reach_mult=4`, 6 chunks
   are open with 3.8 m of open edges in all, and those are the source's own holes. The run time did not change
   (about 4 s). **The capfix copy probably has the same problem on other spiky meshes.**
2. **Normal transfer `NEAREST_POLYNOR`** in place of `POLYINTERP_NEAREST`: the interpolated transfer blended normals
   across the hard crystal edges, and stage 0 came out rounded and blobby. `NEAREST_POLYNOR` matches the source
   render almost exactly.
3. **`fill_holes=1`**: fills the source's small holes (boundary loops of 8 edges or fewer; 5 faces were added) before
   cutting. Without it, caps inside the crystals can be seen through those holes at stage 0. The added faces close
   missing triangles in the source, so the intact look does not change.

## Numbers

- The crystal surface area of the cut is the same as the source's (124.53 m², plus 0.009 m² of filled holes):
  nothing lost, nothing doubled.
- Chunks: 80 (11 of them are stump). Triangles: 2961 before, 13595 after (4.6x the source, under the 20k limit).
- **Closed solid**: caps on all cuts, except 6 small open spots at the source's own holes (non-manifold or open
  edges in the source mesh).
- `chunk_uv_channel` = 2 (`UVmap_0`, `LightMapUV`, `ChunkId`). The lightmap channel is untouched.
- Slots: `MI_Crystals2`, `Fracture`.
- Debris: 8 pieces, about 0.6 to 1.4 m, aspect ratio 1.2 to 1.7, no slivers. Seven are closed. `Debris_0` has 4 open
  edges at a source hole.

## What I tried

- Shared script, 75 chunks, `layer_z` 2 and 3: caps were mostly missing (66 of 75 chunks open). Stage 0 showed
  orange where a cap filled one ngon over two or three cut planes and stuck out of the crystal. `layer_z=3` also
  gave more floating pieces.
- A sweep over `layer_z` 1.0, 1.25, 1.5 and 2.0, 75 to 90 chunks, and seeds 1 to 4. I scored each cut with a
  floating-island check that mirrors the game's ordering over 8 jitter seeds. A remaining chunk island counts as
  floating when it does not touch the ground or the stump through other remaining islands. `layer_z=1.0`
  (no flattening) gave the fewest floating pieces on this mesh. Flatter cells span several separate crystal
  spikes and leave tips hanging.
- Picked: 80 chunks, seed 3, `layer_z` 1.0, the lowest floating score. On average 1.0 small island floats per
  stage, about 0.1% of the surface, with at most 5. The 90-chunk seed 3 cut was close (1.15).

## Doubtful / for the owner

- About half the height goes in the first 25% harvested. The tall spire has little surface, and the weight is
  surface area. Cut settings can't change that; only the weighting can.
- Long, low, leaning crystals keep their far tip until late, because the order goes by height. A small tip
  sometimes hangs alone for a stage (see the left tip in `stage_050_side.png`).
- `layer_z=1.0` means the chunks are not flattened. The layers still come out roughly horizontal because the order
  is by height. Flatter cells made more floaters on this spiky mesh.
- Stage 0: no orange shows in `preview/stage_000_rts.png` or `stage_000_side.png`. In close renders (1400 px,
  4 yaws plus top) I saw no specks on this final cut. A ray test still finds about 0.16 m² of cap, out of 107 m² in
  all, that rays reach from outside. That area is spread as tiny bits deep in the base crevices, and some of it may
  be the test's own noise at cap edges. The cause is unknown; an earlier cut showed 1 to 2 tiny specks there.
- At 90%, `stage_090_side.png` shows the tip of the low left crystal sitting on its own, apart from the rest. The
  floating check counts it as supported (it touches a stump island or lies in the ground band), but from the side
  it reads as a loose piece.
