# Marder1

## Link and fit

- The Lorraine 37L running gear has six 44 cm road wheels in three bogies, a front sprocket, a rear idler and four return rollers. The chassis references report 110 track shoes per side and a 220 mm width, with 230 mm also reported. Historical pitch is unverified. Scaling the exported 49.4 cm road-wheel diameter to 44 cm and dividing the scaled loop by 110 gives roughly 86 mm, which is an estimate based on mesh proportions. The model uses the 100-shoe fleet cap at 10.57 cm and keeps the exported 23.6 cm width. [Panzernet, Lorraine running gear](https://www.panzernet.net/domains/panzernet.net/panzernet/en/stihace/marder1.php), [Tank Encyclopedia, Lorraine 37L](https://tanks-encyclopedia.com/panzer-i-turm-auf-lorraine-schlepperf/)
- The cast shoe has clipped leading shoulders and two low, staggered cleats that taper into the middle. Opposed knuckles bridge the bend. The exact tread casting is an interpretation. A single tapered guide sits on the outboard shoulder because the exported road wheels, end wheels and rollers have solid rims across the centre. The checker reports clear teeth. The period running-gear profile and preserved Saumur vehicle are useful references for the overall silhouette. [Saumur example, World Register of Surviving Historic Armoured Vehicles](https://preservedtanks.com/Profile.aspx?Select=1&UniqueID=278)
- The first end radius is 26.0 cm under the 27.5 cm exported sprocket envelope. The rear idler and road radii follow the rims. Left return-roller bones descend from `W_L12` to `W_L9` while the right bones ascend from `W_R9` to `W_R12`, paired by axle position. All four rollers carry the upper run. Three shallow dips between them follow the old silhouette, while the new ground run makes contact at the six road wheels.
- The underside is at Z −1.5 cm at rest versus −0.1 cm for the old belt. Old-belt corners average 0.7 cm outside the new run, with 90% under 2.1 cm on both sides. The draft's 11.5 cm compression and 6.9 cm droop remain. The Python path leaves at least 23.5 cm between the compressed road-wheel crowns and the upper run, with the separate hull and equipment clearance still to check in gallery.
- **72 triangles per shoe, 14,400 per vehicle, 3.5 cm thickness.** The checker exits 0 with no accepted rules or warnings.

## Materials and Blueprint users

The atlas is `T_PZIV_Tracks_Wheels`. The near shoe uses a dark, worn ground web, polished cleat faces and dark wheel-side steel from that sheet. Far UVs use the standard ten-link MM_NormalTracks layout. Mesh slots 1 and 2 both default to `MI_PanzerIVTracks`, and `track_material` is empty.

All three entries in `users_by_scale.json` use the shared root `TrackMesh` at 1.0 and the same original AnimBP. Their TrackMesh material arrays are empty and the old gallery has no standing material sample for this gear. The inferred sheet for each is the shared mesh default:

- `Ger_Vehicle_Marder` is the base. Verify the track material and front mudguard clearance on a loaded instance. The old gallery logged an incompatible collision/simulation setting and a missing torque curve on this vehicle.
- `Ger_Vehicle_Marder_DualBarrel` inherits from the base. Test the capture scenario too. `BP_SMD_CaptureMarderDual` is a direct mesh referencer in `refs.json`, outside the three vehicle users.
- `Ger_Vehicle_Marder_Raeummarder` also inherits from the base. Its three Crew components have empty mesh entries in inventory. Give its front clearing equipment and mudguards a pass at full suspension travel.
