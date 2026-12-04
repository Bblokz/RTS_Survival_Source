# SM_MetalResource_barrelset2 chunks (2026-12-04)

Row of 14 lying drums (two rows stacked), 1.25 x 7.1 x 1.6 m.

```bash
$B -b --factory-startup -P $T/SM_MetalResource_rails/fracture_resource_chunks_capfix.py -- $D/SM_MetalResource_barrelset2_Source.fbx $D/out SM_MetalResource_barrelset2 '*' chunks=70 seed=1 layer_z=3.0 cap=0 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_MetalResource_barrelset2.fbx $D/out/preview
```

- Chunks: 70. Triangles 3672 -> 8734 (2.4x).
- Slots: MI_MetalResource_Barrels, Fracture. chunk_uv_channel 2 (UV0 UVmap_0, UV1 LightMapUV, UV2 ChunkId).
- **Geometrically closed source** (14 closed drums, 0 open edges), but **cut uncapped (cap=0) on purpose:** with caps a
  horizontally sliced lying drum gets a flat orange slab across it and reads as solid; uncapped it reads as a hollow
  drum. Treat as open shell, render two-sided. If the owner wants caps, rerun with cap=1 (the fixed script closes them).
- **Fracture slot is unused here** (no faces): check Unreal keeps it on import.
- Debris: 8 curved sheet pieces, 0.5-1.3 m, open, not slivers; auto smooth normals.

Tried: stock 50/2 and 70/3 (blotchy normals, random partial caps), fixed script cap=0 50/2 and 70/3, and the final settings with cap=1 (70/3): every cut drum gets a
flat orange slab across it (50% rts, 75% side), so the row reads as solid blocks; kept cap=0. Picked 70/3: at 50% every drum along the row is peeled to a similar height;
50/2 left the end drums whole while the other end was already cut down.

## Checks

- Stage 0: summed area of the non-Fracture faces equals the source exactly (no lost or doubled faces), and the
  reimported FBX has the slots in source order plus Fracture last.
- Looked at every preview picture, 0-90%: no floating chunks.

## Script

Cut with a local copy of the shared cutter, `SM_MetalResource_rails/fracture_resource_chunks_capfix.py` (the shared
`fracture_resource_chunks.py` is untouched). Two fixes, both worth porting to the shared script:

1. **normfix:** the stock cutter keeps the source custom split normals through bmesh. They are stored relative to each
   loop normal space, so after bisect they decode to garbage: stage 0 shaded blotchy/striped, clearly unlike the source
   (checked by rendering the untouched source with the same preview setup). The copy clears them before the cut and, after
   the join, transfers the source normals back (Data Transfer, nearest face interpolated); Fracture faces get flat normals.
   Stage 0 now matches the source render.
2. **capfix:** the stock cutter fills the cut loops once after all bisects, but later bisects split earlier cut edges into
   edges not in its set, so many loops stay open (stock rails run at layer_z 0.5, 40 chunks: 64 of 154 pieces open; barrels got random partial discs).
   The copy caps after every bisect (the next bisect then cuts the cap too) and triangulates caps with polyfill.
   Rails final: 0 open edges in 190 pieces.

