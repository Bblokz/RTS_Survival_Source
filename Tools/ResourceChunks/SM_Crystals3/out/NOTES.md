# SM_Crystals3 chunks (crystal agent, 2026-12-04)

1.41 x 1.47 x 1.07 m, cluster of 5 crystals.

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks; B=/d/Blender/BlenderSoftware/4.0/blender.exe; D=$T/SM_Crystals3
$B -b --factory-startup -P $T/SM_Crystals5/fracture_resource_chunks_crystals.py -- $D/SM_Crystals3_Source.fbx $D/out SM_Crystals3 '*' chunks=24 seed=1 layer_z=3.0 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_Crystals3.fbx $D/out/preview
```

(Picked from `try_2`; the run is deterministic, so the same command into `out` gives the same files.)

## Result

- Chunks: 24 (stump 5; hidden chunks at 25/50/75/90%: 5/10/15/17)
- Triangles: 540 -> 2770
- Closed solid: yes. Source open at the base (40 boundary edges, 5 holes), closed by the copy. Every cut has an orange `Fracture` cap.
- Slots: ['MI_Crystal1', 'Fracture'] (source slot + `Fracture` last; fracture_slot 1)
- UV layers: ['UVmap_0', 'LightMapUV', 'ChunkId']; `chunk_uv_channel` = 2 (channel 1 is LightMapUV, untouched)
- Collision: 1 source UCX hull passed through
- Debris: 8 pieces, all closed, from chunks [1, 8, 19, 10, 16, 0, 22, 23]

## Tried

try_1 chunks=20 layer_z=2 (the left crystal lost its tip on a slant while its head stayed up to 75%); try_2 chunks=24 layer_z=3 (cleaner horizontal layers; per-crystal tops at 50%: 0.44/0.43/0.48 m, at 75%: 0.39/0.25/0.25 m). Picked try_2.

## Doubtful

The small front crystal (0.33 m) and the 0.24 m one stay whole to 90%: they are below the layer front, so this is correct. The 0.95 m crystal leans hard toward the RTS camera, so its cut face reads as a long orange strip in the 75-90% RTS pictures.

## Script

Cut with `SM_Crystals5/fracture_resource_chunks_crystals.py`, a patched copy of the shared
`fracture_resource_chunks.py` (shared script unchanged). Changes, all in that copy's docstrings/comments:
1. **Caps per plane.** Each Voronoi plane's cut loop is filled right after that bisect (the shared script fills once
   at the end, when the loops are broken at plane corners: the smoke output had 6 cap faces and 1084 open edges).
   Far faces are no longer pre-deleted, and every cell is clipped against all other seeds (not the nearest 20).
2. **Open bases closed first.** The crystals' bases are open in the source (they sit in the ground); those holes are
   filled before cutting, in the `Fracture` slot. They face down (normal z -0.24..-0.77), top edge at most ~7 cm
   above the pivot, so they are hidden at stage 0 and only show on the stump when it flies off.
3. **Normals carried through the cut.** The shared script's output has scrambled normals (custom normals decode
   wrong after the topology change: smoke output up to 115 deg off the source, caps random). The copy stores the
   source split normals as a corner attribute, lets bisect interpolate them, and writes them back as custom normals;
   `Fracture` faces get their flat face normal. Debris pieces get the same.

Checks on the delivered FBX (scripts in the agent's scratchpad, not kept): every chunk and every debris piece is
closed (0 boundary edges after merging by 0.5 mm); crystal-face normals match the source to under 1 deg at every
corner (old and new vertices); cap normals are flat (0 deg); crystal surface area equals the source exactly (no
overlap or loss). Note: `surface_area_m2` in the report is measured on the Z-stretched copy (layer_z), so it is
larger than the real area.

Not re-cut with the rails agent's `SM_MetalResource_rails/fracture_resource_chunks_capfix.py`: that copy fixes the
same two bugs (per-plane caps, normals), but it does not close the crystals' open bases first. (Clipping against all
seeds is only a safety margin: the 20-neighbour smoke output also matched the source area.) Without the base closing, cuts that cross a base opening stay open (in the first fix pass here, before the bases were closed:
3 of 24 Crystals5 chunks, 254 open edges). The delivered files pass the closedness, normal and area checks above.
