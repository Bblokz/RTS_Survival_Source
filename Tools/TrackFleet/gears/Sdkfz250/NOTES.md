# Sd.Kfz. 250 track conversion

## Reference and fit

- The Sd.Kfz. 250 used the Zpw 51/240/160, a 240 mm wide shoe with a 160 mm pitch and 38 links on each side. It shares the Sd.Kfz. 251's rubber-padded, interleaved hinge layout. The 250 had its own narrower, longer-pitch shoe. The model uses a chamfered W 102-style pad, two lightening windows, interleaved hinge ends and a single centre guide. The reference profile shows four interleaved road wheels, a raised front sprocket, a rear idler and a separate steering tyre. [Panzer Tracts 15-1 specifications](https://www.scribd.com/document/1054238084/Panzer-Tracts-15-1-Leichter-Schuetzenpanzerwagen-Sd-kfz-250-Ausf-a-B), [Sd.Kfz. 250/1 running-gear profile](https://www.wardrawings.be/WW2/Files/1-Vehicles/Axis/1-Germany/08-Halftracks/Sd.Kfz.250/Data/Sd.Kfz.250-1.htm), [Surviving W 102 pad](https://relicsww2.com/index.php?product_id=939&route=product%2Fproduct).
- Both mesh loops are 653.9 cm at rest. With 38 links, the pitch is 17.21 cm, 7.5% above the historical pitch and within the guide's 10% tolerance. The old belt sets the 23.4 cm width and centres at Y -81.4 and +86.1 cm. The running face to pad crown is 4.0 cm. Each link has 110 triangles, or 8,360 triangles across both tracks.
- Axles 2 and 7 are the fixed ends, 3 through 6 are sprung, and 1 is the steered tyre. There are no return rollers or free wheel bones. The front path radius is 29.0 cm inside a 29.4 cm mesh rim. The other radii follow the measured rims. The upper run sags between the end wheels with the draft's 4.0 cm sag setting. Travel is 12.9 cm up and 7.7 cm down.
- The old-belt overlay puts the new underside at Z -0.2 cm against the old Z 0.0 cm. On both sides, the old belt corners outside the new envelope average 0.9 cm, with 90% under 2.2 cm and a worst offset of 5.1 cm near the rear lower approach. The posed links turn the old band's painted highlights into individual joints and raised pads. I inspected the side overlay, close-up with a bend, full running gear and the [matched old and new render](../../../../../Saved/TrackFleet/codex/Sdkfz250/old-vs-live.png). The historical comparison used published specifications and profile descriptions. The archive photo was unavailable in the browser tools.

## Checker exceptions

| Rule | Reason |
| --- | --- |
| `links` | The generic minimum is 40. The historical 38 links fit the measured loop within the guide's tolerance. |
| `teeth miss the wheels` | The exported wheels are solid at the real guide channel. The steel guide projects 1.85 cm below the running face to retain its silhouette. The checker estimates overlap of 1.8 cm at the road wheels and rear idler and 2.2 cm at the sprocket. |

## Textures and Blueprint audit

The close link uses the existing `T_Sdkfz-250_Tracks_D` atlas. The crossbar steel feeds the shoe, the tyre strip supplies rubber and the exposed hinge ends use the pin detail. The medium and far geometry use one repeat of the existing outside, inside and edge strips. The `MI_Sdkfz-250_Tracks` instance also supplies `T_Sdkfz-250_Tracks_N`. Leave `track_material` empty to keep the runtime material.

All 12 users of `SK_Sdkfz_250_Tracks` use a root `TrackMesh` at scale `[1, 1, 1]`, with `MI_Sdkfz-250_Tracks` explicitly assigned to slots 2 and 3. Both slots agree with the mesh defaults. The base vehicle's legacy standing capture corroborates the material. The other 11 assignments come from the component inventory. All use the legacy `AnimBp_Sdkfz-250_Tracks` in that inventory.

| Blueprint group | Every Blueprint audited |
| --- | --- |
| Base chassis | `Ger_ArmoredCar_Sdkfz250`, `Ger_ArmoredCar_Sdkfz250_AmmoCarrier`, `Ger_ArmoredCar_Sdkfz250_ArmouredAmbulance`, `Ger_ArmoredCar_Sdkfz250_Minenwalze`, `Ger_ArmoredCar_Sdkfz250_Tragenpanzer`, `Ger_ArmoredCar_Sdkfz250_Umspanner` |
| 37 mm chassis | `Ger_ArmoredCar_Sdkfz250_37`, `Ger_ArmoredCar_Sdkfz250_37_Howitzer250`, `Ger_ArmoredCar_Sdkfz250_37_LongBarrel`, `Ger_ArmoredCar_Sdkfz250_37_Pfeilbug`, `Ger_ArmoredCar_Sdkfz250_37_Staukasten`, `Ger_ArmoredCar_Sdkfz250_37_Turmschuerze` |

## In-engine QA

- Render the base 250 and 250/37 at full compression and steering lock to check the upper run and front tyre under the mudguards. Prioritise `Minenwalze` and `37_Pfeilbug` for front attachment clearance. The inventory describes skeletal components and the offline render has no hull geometry, so attachment and mudguard clearance still need the gallery.
- Inspect the guide at the sprocket and idler in motion, and the first LOD transition from raised rubber and open windows to the painted tread. The matched render uses the original exported UVs on the belt and road wheels and a simple tint on the steering tyre. Runtime normal maps, suspension and LODs require the engine.
