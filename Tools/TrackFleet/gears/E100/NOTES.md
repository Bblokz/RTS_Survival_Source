# E-100

## Reference and geometry

The observed prototype and its staggered wheels establish the reference for the running gear. The 1,000 mm combat track is the planned width. The alternating twin-bar shoe and flat connector are a Tiger II-style interpretation for this project. The link count and pitch fit the exported chassis. [Prototype photographs and combat track width](https://panzernet.net/domains/panzernet.net/panzernet/en/eserie/e100.php).

- 100 links per side, 50 of each casting. At rest the pitch is 16.94 cm and the thickness is 5.6 cm. There are 52 triangles per shoe and 60 per connector, for 11,200 track triangles per vehicle at LOD0. The connector has its own bone through `alternate_link` and its noses cover the joints as the links bend.
- The main face is 100 cm wide. The mirrored outer envelope measures 113.6 cm at the pin housings and drafted edges. It uses the midpoint of the exported 111.4 cm left and 115.6 cm right belt widths with their centres held at -161.7 and +163.4 cm. The wider shoulders preserve the old chassis fit.
- There are eight road axle pairs at 48.6 cm, a 46.3 cm front end and a 37.8 cm rear end. Bone pairing is `W_L1` to `W_R0` through `W_L10` to `W_R9`. The measured solid end rims define the wrap. The staggered wheel lanes sit between the guide horns and support the upper run. The setup retains 4 cm of sag, 16 cm compression and 9.8 cm droop.
- The belt section with material slot 0 lies on the right, despite its `M_TracksLeft` name. Slot 1 is the left belt, and slot 0 also contains one legacy triangle on the left. The slot mapping is based on the exported faces.
- The live rest path is tighter around both end rims and sits slightly above the old belt along the floor. The checker gives mean differences of 3.3 cm left and 3.2 cm right, with the largest differences around the rear idler. The new underside is at Z 9.0 cm against the old left/right minima of 5.1/6.8 cm. [Old and new preview](../../../../../Saved/TrackFleet/codex/TigerII_E100/old-and-new.png).

## Texture and Blueprint audit

The UVs use the `T_PZIV_Tracks_Wheels` layout with worn steel on the grousers and darker steel across the flat connector. `track_material` is empty to preserve each Blueprint's material assignment. Both use `SK_E100_Tracks` with `AnimBp_E100` at scale 1.0.

| Blueprint | Old material evidence and QA |
|---|---|
| `Ger_Vehicle_E100` | `MI_PanzerIVTracks` on both slots in inventory and `logs/old_g.txt`. Check the moving return run under the skirt and around both end wheels. |
| `Ger_Vehicle_JagdE100` | Inventory shows no track component override, so both slots resolve to mesh-default `MI_PanzerIVTracks` in the export. It inherits from JagdPanther, making a runtime material check worthwhile because the saved standing log only covers the standard E-100. Check its distinct casemate/fender fit at full compression. |

## Verification and game QA

`make_link.py`, `check_gear.py` and `picture.py` exited 0. I reviewed the side, close-up and full-loop renders. No check was waived and the guide horns cleared the exported wheel profiles. In the gallery and course, check skirt clearance on both hulls, the visibly tighter rear-idler wrap under motion, and the distant LOD transition to the common atlas repeat. Runtime material on JagdE100 and dynamic clearances still need in-engine verification.
