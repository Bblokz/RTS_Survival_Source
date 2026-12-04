# SM_MetalResource_rails chunks (2026-12-04)

Pile of 9 I-profile rails, 12 x 2 x 0.4 m.

```bash
$B -b --factory-startup -P $T/SM_MetalResource_rails/fracture_resource_chunks_capfix.py -- $D/SM_MetalResource_rails_Source.fbx $D/out SM_MetalResource_rails '*' chunks=50 seed=3 layer_z=0.8 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_MetalResource_rails.fbx $D/out/preview
```

- Chunks: 50. Triangles 468 -> 17308 (37x, but under the 20k ceiling). The rails are long prisms; every cut adds a
  capped I-section on each rail it crosses, so the count is mostly caps. 40 chunks would be about 13.8k.
- Slots: MI_MetalResource_Rails, Fracture. chunk_uv_channel 2 (UV0 UVmap_0, UV1 LightMapUV, UV2 ChunkId).
- **Closed** (solid rails); all 190 pieces closed, orange I-section caps on every cut.
- Debris: 8 closed pieces, 0.8-1.0 m long, each 3-6 short rail stubs; no slivers.

**layer_z = 0.8 (below 1).** The pile is only 0.4 m high, so flat layers (tried 6 and 10) slice each rail along its
length into thin strips: the footprint does not shrink and you see lengthwise orange strips, which looks wrong for steel
rails. With layer_z below 1 the cells are taller than wide, so every cut goes across the rails and they break into
segments. Note the game orders chunks by height (plus 8% noise); on a flat pile the order is close to random, so the
pile thins as gaps along its length, not from one end to the other. 0.5 with 30-40 chunks gave big patchy jumps (a
whole middle section gone at 25%); 0.8 with 50 chunks thins evenly, upper crossing rails tend to go first.

Tried: stock 0.5/40 and 1.0/50; fixed script 6/40, 10/50, 0.5/40, 0.5/30 seed 2, 0.8/50 seed 3 (picked).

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

