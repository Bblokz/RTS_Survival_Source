# SM_MetalResource_BarrelSet1 chunks (2026-12-04)

Heap of 6 oil drums (3 upright, 3 lying or tilted), 4.0 x 3.4 x 1.2 m.

```bash
$B -b --factory-startup -P $T/SM_MetalResource_rails/fracture_resource_chunks_capfix.py -- $D/SM_MetalResource_BarrelSet1_Source.fbx $D/out SM_MetalResource_BarrelSet1 '*' chunks=70 seed=1 layer_z=3.0 cap=0 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_MetalResource_BarrelSet1.fbx $D/out/preview
```

- Chunks: 70 (stump 15% of weight). Triangles 3348 -> 7452 (2.2x).
- Slots: MI_MetalResource_Barrels, Fracture. chunk_uv_channel 2 (UV0 UVmap_0, UV1 LightMapUV, UV2 ChunkId).
- **Open shell, cap=0.** The source is half closed (6 closed drum bodies, 6 open pieces with 108 open edges). Capping the
  closed drums puts a flat orange disc across a cut drum, which reads as a solid block; uncapped they read as hollow
  drums (inside and the bottom lid visible), which is right for drums. Render two-sided in game.
- **Fracture slot is unused here** (no faces): check Unreal keeps it as slot 1 on import; if it drops it, the slot
  list is one short. Add a dummy or reimport with the slot as needed.
- Debris: 8 curved sheet pieces, 0.5-1.0 m, open (shell), not slivers. Debris normals are auto smooth (30 deg), not the
  transferred source normals (debris is written before the join).

Tried: stock script chunks=50 layer_z=2 and chunks=70 layer_z=3 (blotchy normals, random partial caps), then cap=0 on
the fixed script at 50/2 and 70/3. Picked 70/3: flatter layers, at 25% only drum tops and lids go, at 50% all upright
drums are cut to the same height, at 75% low rings and lying-drum bottoms. No floating pieces seen.

Doubtful: a few thin wall flaps stand up at 75% side (edges of lying drums); minor.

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

