# SM_Crystals5 chunks (crystal agent, 2026-12-04)

1.89 x 1.51 x 2.06 m, cluster: one 1.9 m crystal and four of 0.46-0.95 m.

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks; B=/d/Blender/BlenderSoftware/4.0/blender.exe; D=$T/SM_Crystals5
$B -b --factory-startup -P $T/SM_Crystals5/fracture_resource_chunks_crystals.py -- $D/SM_Crystals5_Source.fbx $D/out SM_Crystals5 '*' chunks=32 seed=2 layer_z=3.0 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_Crystals5.fbx $D/out/preview
```

(Picked from `try_4`; the run is deterministic, so the same command into `out` gives the same files.)

## Result

- Chunks: 32 (stump 2; hidden chunks at 25/50/75/90%: 8/16/23/28)
- Triangles: 540 -> 3858
- Closed solid: yes. Source open at the base (40 boundary edges, 5 holes), closed by the copy. Every cut has an orange `Fracture` cap.
- Slots: ['MI_Crystal1', 'Fracture'] (source slot + `Fracture` last; fracture_slot 1)
- UV layers: ['UVmap_0', 'LightMapUV', 'ChunkId']; `chunk_uv_channel` = 2 (channel 1 is LightMapUV, untouched)
- Collision: 1 source UCX hull passed through
- Debris: 8 pieces, all closed, from chunks [27, 7, 2, 4, 3, 21, 14, 26]

## Tried

smoke (main session, shared script, 24 chunks layer_z 2): caps missing, normals broken. try_1 24 lz2 (even but big steps: 5 chunks take the top 0.6 m at 25%); try_2 32 lz2.5 (thin right crystal stays 0.95 m at 50% and stands at 90%); try_3 40 lz3 (uneven at 90%, a lifted slab on the side view); try_5 40 lz4 (a 0.95 m crystal whole at 50%); try_6 28 seed3 lz3 (fine, a little ragged at 75%); try_4 32 seed2 lz3 (most even: per-crystal tops 0.65-0.84 m at 50%, 0.46-0.54 m at 75%, 0.17-0.40 m at 90%). Picked try_4.

## Doubtful

The slim right crystal leans toward the RTS camera, so at 75% it still looks upright in the RTS picture, but it is cut to 0.49 m like the rest. Only 2 stump chunks (the stump is by weight).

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
