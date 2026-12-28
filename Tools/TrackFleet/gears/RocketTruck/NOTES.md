# RocketTruck

## Shoe and running gear

- The two return rollers and four small road wheels fit the Somua MCL / S303(f) reference. The heavier MCL is described with metal track links carrying rubber pads. This rendition uses a chamfered steel carrier, interleaved hinges, a broad dark tread divided by a shallow groove, and a short inboard guide. The exact MCL shoe width, pitch, link count and pad tooling remain unverified. The tread detail is an interpretation fitted to this chassis. [Somua MCL technical description](https://www.kegresse.dk/assets/les-autochenilles-kegresse.pdf#page=33), [MCL and MCG track construction](https://panzernet.net/domains/panzernet.net/panzernet/en/polopasy/reihenwerfer.php), [1939 Somua MCL photograph](https://commons.wikimedia.org/wiki/File:Somua_MCL_5.jpg).
- Each 632.6 cm export loop has 45 shoes at 14.06 cm rest pitch. The model preserves the 38.2 cm belt width and centres at Y ±87.0 cm. Each shoe uses 94 triangles, 8,460 across both tracks, and measures 6.0 cm from wheel face to tread crown.
- `W_L/R2` and `W_L/R7` are the fixed end wheels. Their 32.5 and 30.2 cm radii follow the exported rims. The end meshes are plain low-poly drums. `W_L/R3–6` are the 16 cm road wheels in the two bogie pairs and use +7/−5 cm of travel. `W_L/R8` and `W_L/R9` support the upper run at 13.7 and 14.9 cm radius. `W_L/R1` are the separate steering tyres. Every wheel bone is assigned. Both exported rim profiles clear the 2.3 cm inboard guide.
- The new outsole meets the old Z 9.4 cm baseline. Legacy belt corners average 0.5 cm outside the new envelope, with 90% within 1.7 cm. The largest displacement is 4.3 cm between the return rollers. The matched views show the broad dark rubber replacing the bright Panzer crossbars while preserving the low paired-bogie silhouette. [Old and new](../../../../../Saved/TrackFleet/codex/Sdkfz7_RocketTruck/RocketTruck-old-vs-new.png), [drive and idler wraps](../../../../../Saved/TrackFleet/codex/Sdkfz7_RocketTruck/RocketTruck-wraps.png).

## Textures and Blueprint audit

The near UVs use neutral rubber and steel areas on `T_PZIV_Tracks_Wheels`. The far UVs use one repeat of the standard outer and inner strips along V plus an edge strip. `track_material` is empty and both vehicles retain `MI_PanzerIVTracks`. Check the first LOD transition because the far strip carries the legacy brighter crossbars.

| Blueprint | Effective track material | Post-build check |
| --- | --- | --- |
| `BF_MechanizedDepot_Truck` | `MI_PanzerIVTracks` on slots 1 and 2, corroborated by `old_g.txt` | Deployment, forward fender clearance at full steering lock, upper return clearance during bogie travel |
| `Ger_MechanizedDepot_Truck` | `MI_PanzerIVTracks` mesh defaults in both slots | Same checks on the standard depot truck body |

Both use the unit-scale root `Chasis` component, with `AnimBp_RocketTruck` and empty material override arrays in `inventory.json`. The offline wheel preview shows the rig at rest. Verify the small rollers and drums, and the fit to each body through suspension travel, using the in-engine gallery.

## Offline validation

`make_link.py`, `check_gear.py` and `picture.py` completed with Python `-B`. The three stock previews and actual wraps were inspected. No rule exceptions. Sampling both sides at rest and at the combinations of configured road-wheel travel limits gave 14.04–14.24 cm effective pitch and joint angles up to 40.6° across four track phases.
