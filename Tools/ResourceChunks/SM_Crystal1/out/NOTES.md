# SM_Crystal1 chunks (crystal agent, 2026-12-04)

0.45 x 0.95 x 1.03 m, single crystal.

## Final command

```bash
T=D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks; B=/d/Blender/BlenderSoftware/4.0/blender.exe; D=$T/SM_Crystal1
$B -b --factory-startup -P $T/SM_Crystals5/fracture_resource_chunks_crystals.py -- $D/SM_Crystal1_Source.fbx $D/out SM_Crystal1 '*' chunks=20 seed=1 layer_z=3.0 debris=8
$B -b --factory-startup -P $T/preview_depletion.py -- $D/out/SM_Crystal1.fbx $D/out/preview
```

(Picked from `try_2`; the run is deterministic, so the same command into `out` gives the same files.)

## Result

- Chunks: 20 (stump 3; hidden chunks at 25/50/75/90%: 5/9/13/15)
- Triangles: 108 -> 1218
- Closed solid: yes. Source open at the base (8 boundary edges, 1 hole), closed by the copy. Every cut has an orange `Fracture` cap.
- Slots: ['MI_Crystal1', 'Fracture'] (source slot + `Fracture` last; fracture_slot 1)
- UV layers: ['UVmap_0', 'LightMapUV', 'ChunkId']; `chunk_uv_channel` = 2 (channel 1 is LightMapUV, untouched)
- Collision: 1 source UCX hull passed through
- Debris: 8 pieces, all closed, from chunks [13, 12, 17, 2, 0, 6, 11, 9]

## Tried

try_1 chunks=16 layer_z=2 (16 chunks; at 50% the top was a ragged pit with a dark slit, slanted cut faces); try_2 chunks=20 layer_z=3 (flat tops, tip goes first at 25%, even steps 0.78/0.56/0.38/0.30 m top height at 25/50/75/90%). Picked try_2.

## Doubtful

Single crystal, so every stage is one cut prism; at 90% a small orange point sticks up on the side view (ragged top, not a floater). Triangles are 11x the source (108 tris) but only 1218 in total, well under the 20k cap. Debris 0.23-0.33 x 0.29-0.56 x 0.15-0.18 m, no slivers.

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
