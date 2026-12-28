# SMK

## Historical reference and model

The 1939 SMK used a one-piece steel shoe with one guide horn. The published figures are 700 mm wide, 170 mm pitch and approximately 120 links per side. The running-gear reference gives eight road-wheel stations, four return rollers, a front idler and a rear drive sprocket. The mesh follows that arrangement. The new shoe uses a broad transverse grouser, chamfered shoulders and interlocking pin bosses. The grouser profile and pin proportions are inferred from the early KV-style casting and the existing atlas. Exact prototype casting detail remains uncertain. [SMK technical description](https://war20.ru/article/tyazhelye-dvuhbashennye-tanki-smk-i-t-100/), [Kubinka trial photos and captions](https://tanks-encyclopedia.com/ww2/soviet/smk)

Historical comparison used the documented wheel arrangement, dimensions and trial-photo captions. Direct viewing of the archival photos was unavailable during this pass.

## Mesh fit and review

- 100 links per side, 18.47 cm pitch, 69.0 cm total width and 4.8 cm thickness. The 100-link limit raises the game pitch above the historical 17 cm. The two shaped tracks cost 14,800 triangles at full detail, 74 per shoe.
- The exported left belt is in slot 0 (`M_RightTrack`) and the right belt is in slot 1 (`M_LeftTrack`). Their centres are Y -132.5 and +132.5 cm. The four return rollers support a shallow sag. The drive radius is 37.5 cm against 40.0 cm tooth tips, with a 33 cm rim in the centre channel.
- `side.png` shows a closer wrap around the end wheels with the original slope and eight-wheel stance. The rest envelope sits 3.2 cm above the old belt at the bottom. The old belt's corners differ by an average of 2.0 cm on each side. `link.png` shows the joint overlap through the bend and the central horn. I revised the tread UVs to remove a second, painted crossbar and reduced the plate to 74 triangles. `whole.png` shows all four roller contacts and the uninterrupted top run.
- `teeth miss the wheels` is accepted for the shortened 2.3 cm horn. The legacy road wheels, rollers and front idler have solid running faces at the horn. The rear sprocket has centre clearance in the exported rim profile.

## Blueprint and runtime QA

`Rus_Vehicle_SMK` is the only user in `users_by_scale.json`, at 1.0. The gallery log shows `MI_T34_Tracks` in slots 0 and 1 and `MI_SMK` in slot 2. `materials.json` resolves the track material to `T_Rus_Tracks_Wheels`. The outer, inner and edge UVs use that atlas and `track_material` is empty.

Inventory identifies `TrackMesh` as the root, using `AnimBp_SMK_Tracks`. Render the standing and uneven-ground views. Check the front fender, rear tooth engagement and wheel clearance at 12 cm compression and 8 cm droop. The exports contain the running gear and leave hull clearance to the in-game check.
