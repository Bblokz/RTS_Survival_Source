# Tiger II

## Reference and geometry

The brief combines the late Kgs 73/800/152 dimensions with the earlier double-link combat silhouette. Kgs 73 was a single-link pattern. The alternating main and intermediate castings here follow the earlier Gg 26/800/300 look, with two raised bars on the main casting and a recessed, flat connector with raised pin housings. The period pair pitch was about 30 cm. [Jentz and Doyle, late Kgs 73 and the Bovington Tiger II](https://porschecarshistory.com/wp-content/old/biblio/60/Germany%2Cs%20Tiger%20tanks%20-%20VK45.02%20to%20Tiger%20II.pdf#page=126), [French workshop drawing of the main and intermediate links](https://community.sketchucation.com/topic/133422/tiger-ii-tank-interior/21?page=3), [Saumur Tiger II rear view](https://commons.wikimedia.org/wiki/File:Tiger_II_mg_7802.jpg).

- 92 links per side, 46 of each casting. The rest pitch is 14.90 cm (29.80 cm per pair), 2% below the brief's 15.2 cm. Track thickness is 5.2 cm from the wheel face to the grouser crest. Across the main face it is 80 cm, with 85.8 cm across the drafted edges and pin housings to fit the stock belt envelope.
- The main shoe is 52 triangles and the connector is 60. Both tracks total 10,304 triangles at LOD0. `alternate_link` supplies `link_connector.json`, giving each casting its own bone. The connector noses cover the 0.6 cm shoe seam as the loop bends.
- The export confirms nine staggered road axle pairs on 42.5 cm rims. W_L1/W_R1 and W_L11/W_R11 are the fixed ends at 42.5 and 35.1 cm. The front rim has no distinct tooth-tip geometry to subtract. The road wheels support the return run. Its 4 cm sag setting and 16 cm compression / 9.8 cm droop use the draft values.
- The new underside is at Z 2.7 cm at rest versus 0.7 cm on the old belt. The checker measures 2.1 cm mean deviation on each side. The main difference is the rising upper run near the front, where the old belt cut across the first road wheel's rim. The rendered loop follows the wheel envelope and the alternating profile remains legible from above. [Old and new preview](../../../../../Saved/TrackFleet/codex/TigerII_E100/old-and-new.png).

## Texture and Blueprint audit

The main bars sample the worn metal on `T_PZIV_Tracks_Wheels`. The connector web uses darker recessed steel and the wheel face uses the inner strip. Distant links use the regular atlas repeat. `track_material` sets `MI_PanzerIVTracks` for both track slots so the 1.0x Jagdtiger family uses the matching UV layout. Wheel material is independent.

| Blueprint | Scale | Old material evidence and expected change |
|---|---:|---|
| `Ger_Vehicle_JagdTiger` | 1.0 | Old standing log confirms `MI_T26_Track`. Switches to the Panzer IV steel layout with the new UVs. |
| `Ger_Vehicle_JagdTiger_Scrap128` | 1.0 | No component override in inventory. Shares the JagdTiger base class and track mesh. Its old runtime material is unobserved, so verify how much its finish changes. |
| `Ger_Vehicle_JagdTiger_Festungsbrecher` | 1.0 | Inherits from JagdTiger with no component override. Expected to switch from `MI_T26_Track`, inferred from the parent. |
| `Ger_Vehicle_E50` | 1.1 | Inventory and old standing log confirm `MI_PanzerIVTracks`. Keeps the material family. |
| `Ger_Vehicle_E75` | 1.1 | Inventory assigns `MI_PanzerIVTracks`. Keeps the material family. |
| `Ger_Vehicle_TigerII` | 1.1 | Inventory assigns `MI_PanzerIVTracks`. Keeps the material family. |
| `Ger_Vehicle_TigerII_105` | 1.1 | Inventory assigns `MI_PanzerIVTracks`. Keeps the material family. |
| `Ger_Vehicle_TigerII_Rocketeer` | 1.1 | Inventory assigns `MI_PanzerIVTracks`. Keeps the material family. |
| `Ger_Vehicle_TigerII_Scheibenwalzen` | 1.1 | Inventory assigns `MI_PanzerIVTracks`. Keeps the material family. |

The audit uses `users_by_scale.json`, `inventory.json`, `materials.json` and the `standing` entries in `logs/old_g.txt`. The Jagdtiger family has empty component material arrays, so the mesh defaults alone cannot explain its runtime assignment.

## Verification and game QA

`make_link.py`, `check_gear.py` and `picture.py` exited 0. I reviewed the side, close-up and full-loop renders. No rules were waived. The checker still flags up to 2.0 cm of guide overlap on the staggered solid road discs W_R3/5/7/9 and up to 2.7 cm on the solid end meshes. Shortening the horns preserves the visible twin-guide profile while limiting the overlap.

Check the full-compression upper run under the front mudguards and skirts, especially near the first road wheel. Compare the three 1.0x Jagdtigers with the 1.1x E50, E75 and Tiger II variants in the gallery and on the uneven-ground course. In motion, check guide clipping, end-wheel engagement and the transition to distant LODs, whose plain plates share one UV repeat. Hull clearance, dynamic engagement and runtime material changes still need in-engine verification.
