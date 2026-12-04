# SM_RadixiteCore_1 chunks (2026-12-04)

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks; D=$T/SM_RadixiteCore_1
blender -b --factory-startup -P $D/fracture_resource_chunks_capfix_fillholes.py -- $D/SM_RadixiteCore_1_Source.fbx $D/out SM_RadixiteCore_1 '*' chunks=16 seed=1 layer_z=1.5 debris=7 fill_holes=1 reach_mult=4
blender -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_RadixiteCore_1.fbx $D/out/preview
```

The local script `../fracture_resource_chunks_capfix_fillholes.py` (in `SM_RadixiteCore_1/`) is the same file as
`../../SM_Crystals2/fracture_resource_chunks_capfix_fillholes.py`: the rails agent's capfix and normal fix, plus
`reach_mult`, the `NEAREST_POLYNOR` normal transfer and `fill_holes`. `../../SM_Crystals2/out/NOTES.md` explains why.
The source has 2 open boundary edges, but they don't form a closed hole of 8 edges or fewer, so `fill_holes` added
no faces here. Those edges are probably the cause of the 2 slightly open chunks.

## Numbers

- The crystal surface area of the cut is the same as the source's (1.2574 m²): nothing lost, nothing doubled.
- Chunks: 16, one of them the stump. Triangles: 2180 before, 6524 after (3.0x).
- **Closed solid**: 2 chunks have tiny open spots, 6 cm of edge in all.
- `chunk_uv_channel` = 2 (`UVmap_0`, `LightMapUV`, `ChunkId`). Slots: `MI_Crystals2`, `Fracture`.
- Debris: 7 pieces, 12 to 24 cm, aspect ratio 1.2 to 1.5, all closed. Each piece is a bundle of 1 to 6 small shards,
  because one chunk holds several separate crystals.

## What I tried

- Shared script, 14 chunks, `layer_z` 2 and 2.5: caps were mostly missing (10 of 14 chunks open), and a few shards
  floated.
- A sweep over 14 and 16 chunks, `layer_z` 1.5 and 2.0, and seeds 1 to 4, scored with the same floating-island
  check as for SM_Crystals2 (8 jitter seeds). Picked 16 chunks, seed 1, `layer_z` 1.5: on average 0.16 tiny islands
  float per stage, at most 2, with almost no area. The preview's seed floats nothing at any stage.

## Doubtful

- The stump is a single chunk. 16 chunks give about 6% steps, so 6 chunks are gone by 25%. That is a visible step
  per harvest trip, but coarse.
- The core is a starburst: the long, low, leaning arms are the lowest parts, so they stay until the end while the
  centre is broken away (see `stage_075_side.png`). This is correct for top-down order, but the last stages read as
  two arms and no centre.
