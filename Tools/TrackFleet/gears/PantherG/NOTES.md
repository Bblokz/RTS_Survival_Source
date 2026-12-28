# PantherG

The late Kgs 64/660/150 was a dry-pin cast shoe with six raised cleats. The shared Panther shoe models a pair of tapered transverse bars, three chevrons per bar, a recessed overlapping hinge land and two shallow guide horns. The near mesh uses solid, shortened horns and simplified drive-pin detail. [Panther1944 track specifications and early/late references](https://www.panther1944.de/index.php/en/sdkfz-171-pzkpfwg-panther/technology/kette)

## Fit and review

- 86 per side at 15.22 cm rest pitch, 1.5% above the real 15 cm. The 72.0 cm full width and centers at −124.3 and +130.5 cm follow the exported belts, so the mesh retains its existing asymmetric placement.
- Verified ten axle pairs by position. The eight interleaved road wheels and rear idler use measured rim radii. The front track seats at 41.0 cm, between the roughly 39 cm tooth roots and the 44.8 cm tooth tips. The upper run sits on the wheels it reaches, with 4 cm nominal sag and no return rollers.
- Set compression and droop to 12 and 8 cm. At rest the new ground plane is at −4.0 cm versus the old −5.7 cm. At full compression the local upper run can rise into the skirt or fender area. The hull and track need to be seen together during suspension QA.
- Reviewed all three previews. The side view shows the new loop following the wheels through a shorter, rounder front wrap. The six-link preview shows the clip at the pin seam, the overlap around the bend and the three raised chevrons on each bar. Both bars are visible on the whole gear.
- **Accepted `follows old belt left` and `follows old belt right`.** The fixed belt bulges around the front sprocket and has a lower inner edge where its upper run rises toward the front. Seating the links on the wheel radii produces a 3.8 / 3.7 cm mean difference and 10.4 cm at the 90th percentile on both sides. The worst 18.8 cm is at the old upper-front transition.
- The wheel meshes have no common guide channel for both horns. Moving the 2.15 cm horns toward the center clears the front sprocket and the double road-wheel rims in the profile check, with up to 2.2 cm of buried overlap at the single road-wheel rims and rear idler. Inspect that area in motion for visible clipping.
- 5.2 cm from running face to cleat crest, with 90 triangles per shoe and 15,480 for both tracks. The far UVs retain the atlas's baked tread repeat, so the six chevrons are geometry detail at the near LOD.

## Texture and Blueprint audit

The first render used `Tank_t26_track_01_BaseColor`. Its strong lengthwise wear stripes produced bright streaks on the grousers and obscured the chevrons. The existing `T_PZIV_Tracks_Wheels` steel, with separate UVs for the plate, wheel face, bar and cleat, gives a clearer cast shoe. Set the gear override to `MI_PanzerIVTracks` for both track slots. All seven users below move from the dark/rust T-26 tread to the steel Panzer IV material. The old gallery verifies the PantherG and PantherII runtime assignments. The JagdPanther parent export has the same T-26 assignment, while its variants have empty component overrides and the same mesh defaults in inventory. Their individual runtime draws are still to be checked.

| Blueprint | Scale | Old material basis and QA |
|---|---:|---|
| `Ger_Vehicle_PantherG` | 1.00 | Logged `MI_T26_Track`. Check the upper run under the skirts and front mudguards. |
| `Ger_Vehicle_PantherII` | 1.15 | Logged `MI_T26_Track`. Check scaled travel, skirt clearance and its front/rear mudguards. |
| `Ger_Vehicle_JagdPanther` | 1.00 | T-26 assignment in the saved Blueprint export. Check the JagdPanther hull, side skirts and mudguards. |
| `Ger_Vehicle_JagdPanther_Bollwerk` | 1.00 | T-26 mesh default and inherited setup. Check its alternate hull and lower side panels. |
| `Ger_Vehicle_JagdPanther_Flamer` | 1.00 | T-26 mesh default. Check the JagdPanther fenders and skirts with the live suspension. |
| `Ger_Vehicle_JagdPanther_Pfeil` | 1.00 | T-26 mesh default and inherited setup. Check its alternate hull and side panels. |
| `Ger_Vehicle_JagdPanther_Sturmtor` | 1.00 | T-26 mesh default and inherited setup. Check around the separate gate in both positions. |
