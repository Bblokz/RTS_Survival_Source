# E-25 running gear

## Reference and shoe

The Argus proposal called for 700 mm tracks, overlapping 1 m road wheels, a front idler and a rear drive sprocket. The references describe five road wheels per side. The game chassis has six, and its old belt is 79.2 cm wide. The new shoe fits that chassis at the original track center of ±151.4 cm. The plain double grousers follow the brief. The 140 mm nominal pitch and 87 shoes per side are reconstruction choices, since the references give no production shoe dimensions or count. [E-25 design history](https://panzernet.net/domains/panzernet.net/panzernet/en/eserie/e25.php), [E-25 running gear study](https://www.tankarchives.com/2024/10/a-paper-alternative-to-panzer-iv70.html), [scale-model running gear comparison](https://www.mojehobby.pl/products/Entwicklungfahrzeug-E-25-Tracks-And-Correct-Drive-Wheels.html).

The link has a 0.30 cm plate setback at each joint, alternating-width hinge knuckles across each joint, and a single guide horn set inboard of the overlapping solid discs. The plain steel UVs keep the two modeled grousers legible. The far UV repeats two donor bars per shoe. The finished link has 88 triangles, 15,312 across both tracks, and is 5.4 cm thick. Rest pitches are 14.04 cm left and 14.02 cm right.

## Fit and check

The upper run rests on the large road wheels. The smaller end wheels use their measured radii because the export has no modeled sprocket teeth. The checker found no horn contact. I set spring travel to 10 cm up and 8 cm down to limit upper-run motion beneath the skirts. The new tread sits 3.5 cm higher at the lowest point and wraps closer to both end wheels than the old belt.

Accepted `pair` for `W_L8` and `W_R8`. The right rear center is 5.0 cm lower and 4.01 cm farther forward in the original skeleton. Each track follows its measured wheel. Both loops pass the length and old-belt fit checks.

## Materials and Blueprints

The atlas is `T_PZIV_Tracks_Wheels`. The base Blueprint's standing log shows `MI_PanzerIVTracks` in slots 1 and 2, with `MI_PanzerIV_Wheels` in slot 0. The three children inherit the same chassis and animation class at scale 1.0, with empty component material override arrays. The runtime log covers the base only, so the children’s track material is inferred from that inheritance and the mesh defaults. `track_material` is empty to preserve those assignments.

| Scale 1.0 Blueprint | Next gallery check |
|---|---|
| `Ger_Vehicle_E25` | Upper run against the baked skirts under compression. Check both ends, especially the offset right rear. |
| `Ger_Vehicle_E25_Hunter` | Upper run and Hunter's baked skirts. |
| `Ger_Vehicle_E25_Assault` | Upper run beside the Assault hull's add-on panels. |
| `Ger_Vehicle_E25_HeavyHowitzer` | Confirm track material inheritance and clearance on the HeavyHowitzer hull. |

`make_link.py`, `check_gear.py` and `picture.py` passed. Reviewed the link, side and whole previews and the [old belt comparison](../../../../../Saved/TrackFleet/codex/E25_Kettenkrad/E25-old-and-new.png). The in-game gallery and suspension course remain for QA.
