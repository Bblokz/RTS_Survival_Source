# BT-7 running gear

## Link and fit

- The late BT-7 short-pitch track used 70 steel links per side at 16.7 cm pitch and 26 cm width. The plain and guided shoes alternate, with three hinge eyes interleaving with four and the traction shoulders raised at the joints. The model uses that silhouette with low, sloped crowns and a clear plate deck between joints. [1941 BT-7 service manual](https://ru.djvu.online/file/xghHHczDJfr2i) · [Hinge and tread reference](https://xn--80aaxgqbdi.xn--p1ai/publ/1/1/1-1-0-302)
- The existing chassis belt is 42.0 cm wide. Both shapes keep that span for the BT-7 and T-50 hulls. The loop takes 70 links per side at 16.33 cm rest pitch and is 3.8 cm thick. The guided and plain shapes use 106 and 96 triangles respectively, for 14,140 LOD0 track triangles per vehicle. `alternate_link` assigns the plain shoe to every second bone.
- The front idler is `W_L1/W_R1` at 26.4 cm and the rear drive position is `W_L6/W_R6` at 29.6 cm. Four 43.2 cm road wheels support the lower and upper runs. The position and slot mapping follow the exported geometry. The legacy belt bone named `RightTrack` is physically at negative Y in slot 1 and `LeftTrack` is physically at positive Y in slot 2.
- The checker averages 1.3 cm old-belt corner error on both sides, with 90% within 3.5 cm. The lower run sits 0.7 cm below the old belt at rest. The upper run has a shallow sag over the two wider spans and remains a little higher than the old belt. Compression is 12.0 cm with 9.8 cm droop.
- The central guide stands 1.65 cm above the wheeling face. The solid legacy road wheels have no centre slot. The checker warns of up to 1.5 cm horn overlap on the right road rims and estimates 1.6 cm at the end wheels. All three offline tools ran successfully, all three previews were inspected, and no check rules were overridden.

## Texture and Blueprint audit

`Rus_Vehicle_BT-7`, `Rus_Vehicle_BT-7-4`, `Rus_Vehicle_BT-7_Soviet`, `Rus_Vehicle_BT-7-4_Soviet`, `Rus_Vehicle_T50` and `Rus_Vehicle_T50_Soviet` each supply `MI_T34_Tracks` in slots 1 and 2. They use the root `TrackMesh` at 1.0× with no chassis physics override. The old gallery log confirms the T-50 at runtime. `T_Rus_Tracks_Wheels` supplies the steel and the far UVs use its shared `v`-along layout. `track_material` is empty to preserve the Blueprint material selection.

## In-engine review

- Test both BT-7 Soviet Forge skirt sets at full compression. The side skirts are close to the legacy belt edge. Check the T-50 and T-50 Soviet hulls over a crest and while turning, since the four-wheel chassis and 42 cm BT-7 belt sit under a different hull.
- Look for tyre clipping at the shortened guides, rear drive articulation and the transition from raised hinge geometry to the textured LODs. The BT-7 Runner uses its own wheel-only mesh.
