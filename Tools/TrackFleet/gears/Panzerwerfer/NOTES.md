# Panzerwerfer running gear

## Reference and fit

The Opel Maultier under the Sd.Kfz. 4/1 had a Carden-Loyd-style tracked bogie assembly, with two pairs of road wheels behind the steering tyre. The 26 cm Kgs 67/280/90 was a small steel single-pin link with a nominal pitch of 9 cm. The link uses a shallow chevron, two open windows between the interleaved hinge fingers and two guide horns straddling the narrow wheel row. The largest parts are the transverse web and the outer eyes. The casting is 29.3 cm across the web and 37.0 cm over the eyes to retain the exported belt envelope at Y ±85.8 cm. [Sd.Kfz. 4/1 running gear and 82-link count](https://tanks-encyclopedia.com/ww2/germany/15-cm-nebelwerfer-zehnling-42-auf-panzerwerfer-sd-kfz-4-1/) · [Kgs 67/280/90 surviving link](https://modellundoriginal.de/panzerkampfwagen-i-kettenglied-walkaround-am-00611/) · [Late Maultier chevron link](https://relicsww2.com/index.php?product_id=1052&route=product%2Fproduct)

The 772.7 cm rest loop yields 9.42 cm pitch at 82 links per side, 4.7% above nominal. Another compilation lists 93 links for the Sd.Kfz. 4/1. Eighty-two matches the vehicle-specific reference above and gives a closer match to nominal pitch on this chassis. Each link uses 94 triangles, or 15,416 across both tracks, with 4.2 cm thickness to the top of the chevron. [Alternate 93-link listing](https://www.valka.cz/Prehlad-clankov-belts-of-the-German-armoured-and-unarmoured-technique-t217282)

`W_L/R1` is a 47.6 cm steered wheel outside the loop. `W_L/R2` and `W_L/R7` are fixed ends, with a 25.7 cm working radius at the front for 1.8 cm of engagement and a measured 25.1 cm radius at the rear. `W_L/R3–6` are four 27.5 cm sprung road wheels. The 11.9 cm rollers pair L8/R9 and L9/R8 by position. All wheel geometry belongs to an axle. Road travel remains 11.5 cm up and 6.9 cm down. I used 8 cm sag at the tool's 170 cm reference span to follow the upper dips of the old belt. Both rollers stay engaged through the rest, full compression, full droop and alternating-travel Python samples on both sides.

The old belt is a continuous strip with broad painted bars. The new narrower chevrons, thinner centre web and open casting resolve into small individual shoes even over the short sprocket and idler wraps. On the left and right, old corners outside the envelope average 1.1 and 1.2 cm, with 90% under 4.2 and 4.5 cm. The new underside sits 0.3 cm higher in chassis space. I reviewed the three previews and the matched old/new render. The historical comparison used published running-gear descriptions and surviving-link descriptions. The browser image host was unavailable for opening the museum photographs at full size. [Old and live tracks with wrap details](../../../../../Saved/TrackFleet/codex/PanzerIII_Panzerwerfer/Panzerwerfer-old-vs-live.png) · [Saumur vehicle reference](https://commons.wikimedia.org/wiki/File:Sd.Kfz.4_1_Panzerwerfer_at_Mus%C3%A9e_des_Blind%C3%A9s,_Saumur,_France_(53288149624).jpg)

The checker exits 0 without accepted rules. Both guide horns clear the measured road wheels and rollers. The outboard horn overlaps the solid front sprocket proxy by up to 4.0 cm in the checker's radial estimate, including the 1.8 cm inset. Check the visible engagement in motion. The first LOD transition should also be reviewed because the simplified strip carries the atlas's painted tread pattern.

## Blueprint and material audit

The link uses `T_PanzerWerfer_TracksWheels_D`. The chevron uses the atlas's polished bar, the walls use plain blue-gray steel and the side bosses use the pin detail. The distant faces and edge use strips from the same sheet. Both track slots resolve to `MI_PanzerWerfer_Tracks` through the mesh defaults, so `track_material` is empty. Left is slot 0 and right is slot 1. The base standing captures corroborate these slots at runtime. All three inventory users have root `TrackMesh` at scale 1.0 with `AnimBp_PanzerWerfer_Tracks`. The scale and user lists agree, and the reference export has no additional Blueprint users.

| Blueprint | Attention in the vehicle gallery |
|---|---|
| `Ger_Vehicle_Panzerwerfer` | Cycle the bogie suspension against the rear guards and steer the front tyres to full lock under the front fenders. |
| `Ger_Vehicle_Panzerwerfer_Nebelzug` | Repeat with its hull setup. Inventory lists it directly under the tracked vehicle master. |
| `Ger_Vehicle_Panzerwerfer_Trommel21` | Repeat with the separate skeletal `Crane` in its operating positions. |
