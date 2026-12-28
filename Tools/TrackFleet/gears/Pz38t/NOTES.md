# Pz38t

## Link and fit

- The LT vz. 38 reference has four large road wheels, two return rollers, a high front sprocket and a lower rear idler. The usual count is 93 links per side at a 104 mm pitch and a 293 mm width. Some records list 94. The shared game mesh keeps its 24.2 cm belt width and 93 shoes at 11.06 cm over the 1,028.6 cm loop. [Panzernet, running gear and track variants](https://panzernet.net/domains/panzernet.net/panzernet/en/tanky/pz38tverze.php)
- The narrow cast shoe has clipped shoulders, a single transverse grouser and three interleaving knuckles. The brief specifies one central guide. The historical references describe two guides straddling a wheel, and some derivatives used wider tracks. This shoe is a shared game-mesh compromise. [Panzernet, Panzer 38(t) track variants](https://panzernet.net/domains/panzernet.net/panzernet/en/tanky/pz38tverze.php), [Hetzer 350 mm shoe example](https://relicsww2.com/index.php?product_id=706&route=product%2Fproduct)
- The front pitch-circle contact radius is 32.4 cm inside the exported 34.2 cm sprocket envelope. The other radii follow the exported rims. The rest-pose underside is at Z 0.1 cm versus 0.3 cm on the old belt. On either side, old-belt corners average 1.5 cm outside the new run, with 90% under 4.6 cm. Most of the visible difference is the tighter upper run above the rear road wheels.
- Compression and droop are 6 and 7 cm. The reduced sag keeps both return rollers engaged and leaves about 3.1 cm between the rearmost tire crown and the inside face of the upper run at rest. The path model predicts roughly 1.8 cm of interference there at full compression, before the tooth allowance. Check the last road wheel and nearby mudguard on a crest.
- **78 triangles per shoe, 14,508 per vehicle, 3.8 cm thickness.** The bent preview shows the knuckles bridging the gaps across the tread. The checker exits 0 with no accepted rules. Its tooth warning is retained because the centre tooth extends 2.0 cm into the solid road-wheel and roller profiles. The corresponding values at the sprocket and idler are 3.8 and 2.0 cm.

## Materials and Blueprint users

The atlas is `T_PZIV_Tracks_Wheels`. The close shoe samples worn solid steel for the deck, the polished band for the bar and the dark web for the wheel face. Both far UV bands retain the standard ten-link MM_NormalTracks layout. `track_material` is empty to retain the vehicle's choice within this layout.

All 31 entries in `users_by_scale.json` are at 1.0, with `TrackMesh` as root and the same original animation class. The exported mesh track slots 0 and 1 both default to `MI_PanzerIVTracks`. Inventory entries with explicitly listed TrackMesh materials use that same instance:

- `MissionVehicle` in the Mechanics Tutorial.
- `Ger_Vehicle_Panzer38T`, `Ger_Vehicle_Panzer38T_R`, `Ger_Vehicle_Panzer38T_R_Foehn`, `Ger_Vehicle_Panzer38T_Rocketeer`, `Ger_Vehicle_Panzer38T_ATAmmoStock`, `Ger_Vehicle_Panzer38T_R_IncendiarySalvo`, `Ger_Vehicle_Panzer38T_R_PrecisionMissile`.
- `Ger_Vehicle_Panzer38_RAIL`, `Ger_Vehicle_Panzer38_RAIL_Sniper`, `Ger_Vehicle_Panzer38_RAIL_Langrohr`, `Ger_Vehicle_Panzer38_RAIL_Overcharge`, `Ger_Vehicle_Panzer38_RAIL_HeckSpulenbrecher`.
- `Ger_Vehicle_SDKFZ-140`, `Ger_Vehicle_SDKFZ-140_AA`, `Ger_Vehicle_SDKFZ-140_Bunker`, `Ger_Vehicle_SDKFZ-140_Rockets`, `Ger_Vehicle_SDKFZ-140_LongGun`, `Ger_Vehicle_SDKFZ-140_Adlerauge`, `Ger_Vehicle_SDKFZ-140_Katzenwurf`.
- `Ger_Vehicle_Pz38t_KleinerNashorn`.

The other ten have empty TrackMesh material arrays in the inventory:

- `Ger_Vehicle_Hetzer` is confirmed at runtime by `logs/old_g.txt`. `Ger_Vehicle_Hetzer_Flame`, `Ger_Vehicle_Hetzer_Mortar` and `Ger_Vehicle_Hetzer_Bulwark` trace to that parent and are expected on the same sheet.
- `Ger_Vehicle_Pz1_15CM`, `Ger_Vehicle_Pz1_15CM_DirectFire`, `Ger_Vehicle_Pz1_15CM_IndirectFire`, `Ger_Vehicle_Pz1_15CM_Gusskuppel`, `Ger_Vehicle_Pz1_15CM_ChargeLayer` and `Ger_Vehicle_Pz1_15CM_Schuerzen` resolve to the shared mesh defaults in the export. Their initialization materials are unconfirmed by a standing log.

For in-game QA, start with the skirted `Ger_Vehicle_Pz1_15CM_Schuerzen`, the low-skirt `Ger_Vehicle_Hetzer` family and the base `Ger_Vehicle_Panzer38T` mudguards, especially over the rear wheels. Confirm the Bison family's inherited material on a live instance and exercise `MissionVehicle` through the tutorial.
