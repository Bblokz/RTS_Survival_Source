# Sd.Kfz. 9 FAMO

## Shoe and running gear

The shoe follows the brief's 440 mm width, 260 mm pitch and two rubber pads. The Parola museum FAMO and the walkaround show the independent steering tires, interleaved road wheels and narrow track behind the front axle. The shoe models two tapered rubber blocks, an open center, clipped steel shoulders and alternating hinge knuckles. The 47-shoe count is from a scale reference. [Parola Tank Museum](https://www.panssarimuseo.fi/tapahtumat/node/famo-saapui-panssarimuseolle) · [FAMO walkaround](https://www.net-maquettes.com/pictures/sdkfz-9-famo-vol2-walkaround/) · [FAMO kit review](https://finescale.com/product-info/kit-reviews/1999/12/tamiya-1-35-scale-schwerer-zugkraftwagen-18t-sdkfz9-famo-2/)

- The exported loop is 1053.4 cm on the left and 1053.5 cm on the right. Forty-seven shoes would give 22.41 cm pitch, 13.8% below the brief. Forty-one give 25.69 cm. The 41.2 cm width follows the old belt and the hull fit.
- `W_L8/W_R9` is the rear idler. The `W_L9/W_R8` road-wheel pair ahead of it is offset by 4.71 cm longitudinally in the source. `W_L0/W_R0` carries the 51 cm steering tires outside the track. Every exported wheel has a role. There are no separate return rollers.
- The 38.1 cm drive-sprocket radius follows the outer running rim and sits inside the 39.2 cm inner flange. The 37.4 cm road and idler radii follow the rims. The track thickness is 5.8 cm and gives a nominal underside at z = -0.3 cm, level with the original belt on both sides. Sag is 2 cm at the reference span. Suspension travel is set conservatively to +8/-6 cm pending clearance checks with the separate body meshes.
- The 2.5 cm guide fin is shifted outboard into the shared lane between the inner and outer rims. The road-wheel check is clean. The checker estimates up to 3.0 cm of intrusion at the front drive sprocket. The coarse sprocket mesh lacks resolved tooth pockets, so inspect the wrap in motion.
- Each shoe is 108 triangles, or 8,856 across the two tracks. The main plate ends 0.30 cm short of pitch at each end. The hinge overlap keeps the seam closed through the bend apart from the outer corner relief and the intentional window. Offline samples at rest and at the configured road-wheel travel limits gave 25.69–25.75 cm of pitch and joint angles up to 38.1°.

## Textures and Blueprint audit

`gear.json` assigns `MI_PanzerIVTracks` on `T_PZIV_Tracks_Wheels` to both track slots. This is the Flak truck's observed runtime material. The near links use plain worn-steel and dark pad swatches within that sheet. The distant LODs use the repeating outer and inner track strips and a narrow steel edge strip. The distant strips approximate the new tread with the sheet's baked pattern.

The source is `SK_Sd_Kfz_9`. `users.json` and `users_by_scale.json` list the ten below, all at scale 1.0. The nomadic `Chasis` entries use mesh defaults for slots 1 and 2. The Flak `TrackMesh` has a serialized T26 override which its runtime setup replaces. `old_g.txt` records the Armory and Flak slots directly. The other eight material assignments are inferred from the inventory and mesh defaults.

| Blueprint | Previous track material | Follow-up after asset rebuild |
| --- | --- | --- |
| `BF_Airbase_Truck` | `MI_T26_Track` (mesh default) | Color change, body clearance and deployment |
| `BF_Armory_Truck` | `MI_T26_Track` (mesh default) | Color change, body clearance and deployment |
| `BF_CommCenter_Truck` | `MI_T26_Track` (mesh default) | Color change, body clearance and deployment |
| `BF_ExperimentalFactory_Truck` | `MI_T26_Track` (mesh default) | Color change, body clearance and deployment |
| `Ger_Airbase_Truck` | `MI_T26_Track` (mesh default) | Color change, body clearance and deployment |
| `Ger_Armory_Truck` | `MI_T26_Track` (runtime log) | Color change, body clearance and deployment |
| `Ger_CommunicationCenter_Truck` | `MI_T26_Track` (mesh default) | Color change, body clearance and deployment |
| `Ger_MedFactory_Truck` | `MI_T26_Track` (mesh default) | Color change, body clearance and deployment |
| `Ger_Experimental_Truck` | `MI_T26_Track` (mesh default) | Color change, body clearance and deployment |
| `Ger_Vehicle_Sdkfz_9_37` | `MI_PanzerIVTracks` (runtime log) | Check static hull and fender clearance, full steering, and track appearance through the LOD transition |

The nine nomadic trucks share an independently animated `SK_Sdkfz_9_Frame` on `Armor`. Check fenders with the steering axle turned and the road wheels compressed. Check deployment and return to driving with the material override active. All ten previously referenced `AnimBp_Sdkfz9` on the chassis, so include front-wheel steering in runtime coverage.

## Offline validation and tool feedback

- Ran `make_link.py`, `check_gear.py` and `picture.py` with Python `-B`. The checker exited 0 with one `links` acceptance. Its fixed 24 cm pitch ceiling conflicts with the specified FAMO shoe. The measurements support keeping 25.69 cm.
- Reviewed `side.png`, `link.png`, `whole.png` and the [old-versus-new render](../../../../../Saved/TrackFleet/codex/Sdkfz9/comparison.png). The old belt's corners differ from the new envelope by an average of 0.8 cm on both sides and at most 2.6 cm near the drive-wheel wrap. The belt preview shows a continuous textured strip. The rebuilt preview shows the pad rhythm and wheel spacing seen on the reference vehicle.
- `picture.py` draws generic boxes in `side.png`. The assembled render shows one side at rest and omits the body and LODs. For long-pitch tracks, the checker compares the continuous path with the rim. It does not measure chord intrusion of the posed rigid shoes. The guide-fin checker samples the right rim in 1 cm bins, so the narrow lane was also checked against the exported left and right geometry.
- Section 5 points to `old_g.txt`, which samples two of this gear's ten users. Document the fallback to component overrides and mesh defaults in `inventory.json`, then `materials.json` for the sheet. Runtime logs take precedence when both sources exist. Section 3 omits the optional `far_uv.edge` strip supported by the builder.
- The local editor status script printed `AWAY` after its CIM process query returned access denied. That status is inconclusive in this sandbox. All modelling and previewing were offline.
