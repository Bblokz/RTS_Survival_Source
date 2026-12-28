# Sd.Kfz. 7

## Shoe and running gear

- The KM m 11 reference lists Zgw 50/360/180 shoes at 360 mm wide, 180 mm pitch and 54 links per track. The conversion models a chamfered central rubber pad, open cast shoulders, interleaved hinge knuckles and a tapered guide horn. The large overlapping wheel rows and raised forward sprocket distinguish this chassis from the compact Somua gear. [KM m 11 specifications and wartime photographs](https://www.worldwarphotos.info/gallery/germany/halftracks/sdkfz-7/), [surviving cast shoes](https://fahrzeuge-der-wehrmacht.de/Kettengl.html), [restored Sd.Kfz. 7](https://www.oorlogsmuseum.nl/en/events/militracks/participating-vehicles/mittlerer-zugkraftwagen-8-t/).
- The exported loops measure 1,151.9 cm left and 1,150.5 cm right. Fifty-four links would give about 21.3 cm pitch, 18% longer than the reference. Sixty-four give 18.00 cm left and 17.98 cm right. The original belt width of 38.0 cm and centres at Y −128.0/+111.4 cm preserve coverage of both wheel rows. Each shoe is 106 triangles and 5.8 cm thick. Both tracks together use 13,568 triangles.
- `WL/WR_2` are the fixed drive sprockets. The 39.5 cm path radius sits inside the 40.5/41.1 cm measured teeth. `WL/WR_3–8` use their measured road rims and `WL/WR_9` are fixed idlers. The shared 35.5 cm idler radius follows the left rim. The right rim reaches 38.3 cm around its offset pivot. `WL/WR_1` are the separate steering tyres. Every exported wheel has a role.
- The lower run follows the wheel tangents. The 6 cm sag setting brings the upper run onto the next supporting road wheel behind the forward rise. Travel is +10/−7 cm pending hull clearance. A 2.45 cm guide horn sits 3.4 cm inboard of the link centre in the common lane between wheel rows and the sprocket shoulders. Both exported rim profiles were checked for this lane. The close wrap preview shows some drive teeth entering the casting. Check engagement and the asymmetric rear idler while rolling.
- The former belt kinks ahead of the first road wheel and carries its flat lower run farther forward. The new outsole sits at Z 7.1 cm versus the old Z 6.0 cm, with old-belt corners averaging 3.1 cm outside the new envelope on each side. The largest displacement is about 19 cm on the lower approach to the sprocket. The matched renders also show how the raised rubber pads and holes replace the old painted pattern. [Old and new](../../../../../Saved/TrackFleet/codex/Sdkfz7_RocketTruck/Sdkfz7-old-vs-new.png), [sprocket and idler wraps](../../../../../Saved/TrackFleet/codex/Sdkfz7_RocketTruck/Sdkfz7-wraps.png).

## Textures and Blueprint audit

Both track slots resolve to `MI_T26_Track` on `Tank_t26_track_01_BaseColor`. The near UVs sample worn steel and a neutral dark strip for rubber. The far UVs follow one pitch of the T-26 track bands along U. The far LOD uses the painted tread from the existing sheet. `track_material` is empty so the Blueprint material is retained.

All seven chassis are unit scale, use `AnimBp_SKDFZ-7` in the inventory, and have empty component overrides with `MI_T26_Track` in both mesh slots. `old_g.txt` corroborates the HQ and base Flak slots at runtime. The other five assignments come from the serialized component and mesh defaults.

| Blueprint | Component | Post-build check |
| --- | --- | --- |
| `Ger_HQ_Truck` | `Chasis` | Deployment and steering under the independently animated `SK_SKDFZ_SideArmor`, scaled `[0.95, 1.15, 1.0]` |
| `Ger_HQ_Truck_Breakthrough` | `Chasis` | Same scaled `Armor` mesh. Check its skirts throughout deployment and return to driving. |
| `Ger_Vehicle_Sdkfz7Flak` | `TrackMesh` | Fender and deck clearance at full compression and steering lock |
| `Ger_Vehicle_Sdkfz7Flak_Flak36` | `TrackMesh` | variant fenders and hull clearance |
| `Ger_Vehicle_Sdkfz7Flak_Kranwagen` | `TrackMesh` | crane truck body skirts and rear wrap |
| `Ger_Vehicle_Sdkfz7Flak_SearchlightTruck` | `TrackMesh` | searchlight truck body skirts and rear wrap |
| `Ger_Vehicle_Sdkfz7Flak_Doppelscheinwerfer` | `TrackMesh` | twin-searchlight truck body skirts and rear wrap |

## Offline validation

`make_link.py`, `check_gear.py` and `picture.py` completed with Python `-B`. The three stock previews and actual wraps were inspected. No rule exceptions. Sampling both sides at rest and at the combinations of configured road-wheel travel limits gave 17.89–18.28 cm pitch and joint angles up to 45.7° across four track phases. `side.png` shows generic boxes, and the stock assembled image shows the right side at rest. The hull, moving clearance and LOD transition need the in-engine gallery. The stock guide checker samples only the right track, so the left sprocket shoulder was checked separately against the export.
