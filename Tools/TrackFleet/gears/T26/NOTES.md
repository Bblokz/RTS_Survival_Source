# T-26 track conversion

The 1940 T-26 service manual specifies a 260 mm wide steel shoe, a 90 mm pitch, and 108–109 shoes per side. Figure 320 and its accompanying description identify one central guide horn and two openings for the front sprocket. The running gear has eight twin road wheels per side in four visible pairs, carried by two main suspension assemblies per side, and four return rollers. The front drive wheel and rear idler positions match the service layout. [1940 T-26 service manual, specifications and “Гусеничная лента”](https://djvu.online/file/eCSdnwamlltjf)

## Link and fit

- The shoe has two open drive windows, one tapered guide horn, and a shallow raised hinge land with diagonal shoulders. The long part of the hinge land nearly closes the seam on straight runs while the shoulders leave room for the links to turn. A pin, its retainer, and fine casting details are below the detail level of this model.
- The new loop is 973.9 cm per side. The guide's cap of 100 links gives a 9.74 cm rest pitch, about 8.2% longer than the historical shoe. The 31.8 cm modeled width and track centers at ±102.9 cm follow the old belt to fit the stock hull and fenders. These are mesh-space dimensions. All five Blueprint users apply a uniform 1.10 scale.
- Both end wheels in the exports have smooth 31.0 cm rims, including the front wheel. The windows are visible but there is no modeled sprocket tooth engagement. The eight road rims are 16.4 cm and the four return-roller rims are 13.6 cm. All four rollers support the upper run at rest.
- Thickness is 4.2 cm from wheel face to tread crest. The rests have the same underside height as the old belt, z ≈ 0 cm. Relative to the new loop, old belt vertices differ by 2.2 cm on average after subtracting the track half-thickness, with 90% within 6.5 cm on each side. The old belt's stronger dips between the upper rollers are replaced by shallow sag. The wheel-only and fitted comparisons show the tread wrapping both ends and seating on the eight wheels.
- Suspension travel is +7/−5 cm for the small road wheels. A first pass with a 2.32 cm guide horn had about 0.4 cm of guide-tip intrusion in an extreme pose. With the final 1.80 cm horn, an offline test of rest and all 256 combinations of travel endpoints per side, across 16 track phases, found 0.12 cm minimum sampled tip clearance from the measured center channels. This samples guide-tip clearance in the Python path model. Fender, skirt and bogie-arm clearance still needs runtime inspection.
- The link is 78 triangles, or 15,600 track triangles per vehicle at LOD0. The supplied 6,000/3,000 mid/far chassis targets account for the turret, hull and bogie geometry in slot 0. The builder simplifies that whole slot along with the wheels. Inspect the stock hull and turret at both LOD transitions in QA.

## Materials and Blueprint users

All four exported meshes have identical wheel triangles and axle facts for all 28 bones. They use the same old belt geometry and UVs, with 384 belt triangles each in left slot 2 and right slot 1. Slot 0 carries the remaining geometry. The standard mesh contains the rigid hull and the bogie arms, while the three parts meshes expose the animated portions of their assemblies.

Both LOD UV patches and the detailed shoe use the native `Tank_t26_track_01_BaseColor` atlas, with U along the track. The tread samples the same dark steel band as the old upper run, and the wheel face samples the adjacent inner band. The old gallery verifies `MI_T26_Track` on both slots for four users. The spaced-armor child has the same material on both slots in inventory and uses the same Soviet animated mesh. It has no standing sample in `old_g.txt`. The empty `track_material` lets all five keep their Blueprint material.

| Blueprint | Mesh | Slot 0 material | Runtime QA |
|---|---|---|---|
| `Rus_Vehicle_T26` | `Tank_t26_TrackedSim` | `M_T26_Frame_Wood` | Check the stock fenders, bogie arms and body LODs. |
| `Rus_Vehicle_T26_Soviet` | `SK_T26_Soviet_AnimatedParts` | `M_T26_Frame_Soviet` | Check the clipped end skirts and the upper run with the armor intact and with the plates lost. |
| `Rus_Vehicle_T26_Soviet_SpacedArmor` | `SK_T26_Soviet_AnimatedParts` | `M_T26_Frame_Soviet` | Include this child in the drive and gallery. Its static skirts are on the `Collision` component outside the tracked mesh. |
| `Rus_Vehicle_T26_Ox_Harvest` | `SK_T26_Harvest_OxParts` | `MI_T26_Frame_Harvest` | Check the fitted harvester hull at full bump and in turns. |
| `Rus_Vehicle_T26_Weevils_Harvest` | `SK_T26_Harvest_WeevilParts` | `MI_T26_Frame_Harvest` | Check the fitted harvester hull at full bump and in turns. |

Both Soviet users use the baked skirt assembly. The project armor notes record 3.86 cm lateral clearance from the stock mesh at rest. The new shoes keep the belt's lateral envelope. Their upper run occupies a higher profile between some rollers. [T-26 spaced-armor notes](/D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/_HullVariants/T26/README.md)

## Verification and tool feedback

- `make_link.py`, `check_gear.py T26`, and `picture.py T26` ran successfully. No rules were waived and the guide-to-wheel check reported no warnings. Reviewed all three generated PNGs and the like-for-like old/new views for all four exports.
- The checker and preview use only `meshes[0]`. The supplemental offline audit compares axle facts, belt vertices and UVs, and wheel triangles across every mesh on both sides. The regular checker permits up to 110 links, while the guide sets a production cap of 100.
- `side.png` draws rectangular link proxies. `whole.png` omits slot 0 body geometry and shows one side. `link.png` uses a synthetic bend and clips part of the ground-view panel for the narrow T-26 shoe. The separate comparison and actual end-wheel wraps use the real rest path.
- The guide omits the chassis simplification settings and gives no procedure to check `roof`. The checker only echoes that field. Inventory was needed to identify the fifth Blueprint and its material because the old gallery omits it.
- The project status script's process query was denied in the sandbox before it printed `AWAY`. Only the offline tools were used. A scoped approval let Python write the generated files in the requested gear folder after sandboxed writes were denied.
