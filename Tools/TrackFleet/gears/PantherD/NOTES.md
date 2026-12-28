# PantherD

The early Kgs 64/660/150 uses the shared Panther casting with two smooth transverse bars, a recessed overlapping hinge land and paired guide horns. The real shoe was 66 cm wide with a 15 cm pitch and a nominal 86 links per side. [Panther1944 track specifications and early/late references](https://www.panther1944.de/index.php/en/sdkfz-171-pzkpfwg-panther/technology/kette)

## Fit and review

- 86 per side at 15.56 cm rest pitch, 3.8% above the real pitch. The 68.6 cm full width and centers at ±132.4 cm follow the exported belt. Its apparent left/right material slot names are reversed. The belt triangles at negative Y are in slot 2 and the triangles at positive Y are in slot 1.
- Verified ten axle pairs by position. The front sprocket and rear idler are raised fixed wheels. The eight staggered road wheels use their measured 47.5 cm radius, with 4 cm nominal upper-run sag and no return rollers. The front sprocket is a plain disc in the export, so the loop uses its 37.7 cm rim radius.
- Set compression and droop to 12 and 8 cm. The new underside is at 6.2 cm versus 5.3 cm on the old belt. The new loop follows both belts to a 1.1 cm mean and 2.6 cm at the 90th percentile. The largest difference is on the sloping run below the front sprocket. No rules accepted.
- Reviewed the side, six-link and assembled views. The new tread keeps the old wheel envelope with two smooth bars and separated shoes. The hinge overlap backs the seams on the bends. The 2.5 cm horns clear the road wheels, with up to 2.5 cm of buried overlap at each solid rear idler. Check the rear wrap and the front mudguards in motion.
- 5.2 cm tread thickness, with 66 triangles per shoe and 11,352 for both tracks. The far UVs use the existing baked atlas repeat. The two bars are modelled in the near LOD.

## Texture and Blueprint audit

Used `T_PZIV_Tracks_Wheels`, with separate steel samples for the casting and bars. Left `track_material` empty to keep the runtime `MI_PanzerIVTracks`. Inventory shows the same track slot override on all four users. The base PantherD runtime log verifies that the Blueprint passes it to both sides, including the slot whose mesh fallback is `Tracks_Wheels_psd`.

| Blueprint | Scale | Material and QA |
|---|---:|---|
| `Ger_Vehicle_PantherD` | 1.00 | Logged `MI_PanzerIVTracks`. Check the upper run under the skirts and front mudguards, and the rear idler. |
| `Ger_Vehicle_PantherD_Donnerkorb` | 1.00 | Inventory `MI_PanzerIVTracks`. Check its separate hull setup and side panels. Inventory shows two loader components. |
| `Ger_Vehicle_PantherD_Infernus` | 1.00 | Inventory `MI_PanzerIVTracks`. Check variant skirt clearance on uneven ground. |
| `Ger_Vehicle_PanzerV_III` | 1.00 | Inventory `MI_PanzerIVTracks`. Check the shared PantherD chassis under the alternate hull. |
