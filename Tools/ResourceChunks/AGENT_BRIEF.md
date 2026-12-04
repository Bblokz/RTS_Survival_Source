# Resource chunk modelling: shared brief for agents (2026-12-04)

The owner wants radixite crystals and metal resources to **visibly break apart from the top down while they are
harvested**: after every harvest trip the resource is smaller, roughly in proportion to what was taken and what is left.
The picked technique is **baked chunks**: each resource mesh is cut once into Voronoi chunks baked into one mesh; in game,
`UResourceDepletionComponent` hides chunks top down through a masked material and throws them as debris. When the field
is empty, the stump (the lowest ~15% of the chunks by size) flies off as debris and the actor goes.

**Your job is only the Blender modelling and its checks.** Unreal import, materials and Blueprints are done by the main
session. Do not open, start, build or talk to the Unreal editor. Commit nothing.

## How the game picks chunks (mirrored by preview_depletion.py)

- Chunk weight = its surface area. Chunks are ordered by centre height (with height noise of 8% of the span).
- The lowest chunks up to 15% of the weight are the stump; they never break during harvest.
- The others break top down: chunk threshold = its cumulative weight share from the top, +-half its own share.
  At harvested share H, every chunk with threshold <= H is gone.
- All chunks of a mesh form one pool. A Blueprint may use several meshes; you don't need to care.

So what matters for the look: **chunks should form rough horizontal layers** (each stage removes a top layer, not a
random hole in the side), **similar sizes** (a giant chunk makes a sudden jump), and **closed caps** where cuts go
through solid volume, so a cut crystal shows a broken face, not a hollow shell.

## Tools (do not edit the shared scripts; copy into your folder if you must change one, and say so)

Blender 4.0: `D:/Blender/BlenderSoftware/4.0/blender.exe` (headless `-b --factory-startup`).

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks
B=/d/Blender/BlenderSoftware/4.0/blender.exe
D=$T/<Mesh>                       # already exists, holds <Mesh>_Source.fbx (exported from Unreal, cm)
$B -b --factory-startup -P $T/fracture_resource_chunks.py -- $D/<Mesh>_Source.fbx $D/out <Mesh> '*' chunks=40 seed=1 layer_z=2.0 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/<Mesh>.fbx $D/out/preview
```

- `fracture_resource_chunks.py` options: `chunks` (max 100), `seed`, `layer_z` (Voronoi cells flattened in Z by this
  factor; higher = flatter layers), `cap=1` (fill closed cuts with the new last slot `Fracture`), `debris` (pieces
  exported as `<Mesh>_Debris_<n>.fbx`), `solidify_cm` (0 = keep pieces as cut). Read its docstring.
- `preview_depletion.py` renders `stage_<pct>_rts.png` (camera 55 degrees down, the game's view) and `_side.png` for
  harvested 0/25/50/75/90%, with fracture faces in **orange**, and writes `stages.json`. Look at every picture with
  the Read tool.
- Work in `$D/out`; try variants in `$D/try_<n>` folders and copy the winner to `$D/out` at the end.

## What to aim for

- **Chunk count:** chunks of roughly a tenth to a sixth of the mesh height, at most 100. Guides: small crystals
  (about 1 m) 14-24, a 2 m crystal cluster 24-40, the 7.6 m large crystal 60-90, flat ore mounds (5 m wide, 1.5-2.2 m
  tall) 50-80 with a high `layer_z` (3-5) so layers stay horizontal, 4-10 m scrap 50-90, the 16.7 m tower 90-100.
- **Layers:** at 25/50/75% the silhouette must be lower, with a ragged but mostly horizontal top. No floating chunks
  (a chunk left hanging with everything under it gone) and no big see-through holes in the side.
- **Intact = unchanged:** stage 0 must look exactly like the source (same silhouette, no visible seams or gaps).
- **Caps:** solid parts (crystals, ore) must show orange caps on cuts. Thin-shell scrap (barrel walls, tank plates)
  can't cap; that's fine, the game renders those two-sided. Report which meshes are open shells.
- **Triangles:** keep the result under about 4x the source triangles, or under 20k, whichever is larger.
- **Slots:** the report's `slots` must be the source slots in the same order plus `Fracture` last. Note
  `chunk_uv_channel` (the ChunkId UV index) and check it is not 1 if channel 1 is `LightMapUV`.
- **Debris:** 6-8 pieces from mid-sized chunks; check they are closed and not slivers.
- Try at least two settings per mesh (chunk count and/or `layer_z`, or a second seed) and pick by the pictures.

## Deliver, per mesh, in `$D/out`

`<Mesh>.fbx`, `<Mesh>_Debris_<n>.fbx`, `<Mesh>_report.json`, `preview/` pictures, and `NOTES.md` with: the final
command line, chunk count, triangles before/after, open shell or closed, what you tried and why you picked this, and
anything doubtful. Delete the `try_*` folders you didn't pick, and the `smoke` folder if your mesh has one.

## Report back (final message)

Per mesh: the final command, chunks, triangles before/after, closed/open, `chunk_uv_channel`, slots, the paths of 2
representative pictures (50% rts and 75% side), and problems. Keep it short.
