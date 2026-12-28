# Panzer III running gear

## Reference and fit

The late Panzer III uses the Kgs 61/400/120 family shared with the Panzer IV. The reference shoe is 38 cm wide, 40 cm over pins, with a 12 cm pitch and 93 links per side. The Panzer IV generator supplied the plain transverse grouser, chamfered cast shoe and alternating hinge knuckles. I narrowed the casting to 40.0 cm at the shoe body and 41.8 cm over the pin ends, matching the old belt at Y ±124.9 cm. The single central guide horn represents the guide between the historical wheel discs. [Ausf. L track dimensions and count](https://www.wardrawings.be/WW2/Files/1-Vehicles/Axis/1-Germany/02-mPanzers/PzKpfw3/Data/PzKpfw-3L.htm) · [Surviving Panzer III and IV shoes](https://www.questmasters.us/panzer_parts.html) · [Bovington running-gear reference](https://www.historyofwar.org/Pictures/pictures_panzer_III_ausf_L_tracks.html)

The 1,131.3 cm loop gives 12.16 cm at 93 links per side, 1.4% longer than the historical pitch. Each link has 78 triangles, for 14,508 across the two tracks. The 4.4 cm thickness is measured from the running face to the grouser. The front drive wheel, six road positions, three rollers and rear idler match the Panzer III layout.

Axles `W_L/R1` and `W_L/R8` are the fixed ends. The 37.9 cm front path radius leaves 2.0 cm for engagement with the 39.9 cm export rim. The rear stays at the measured 39.1 cm. Road wheels `W_L/R2–7` retain the measured 28.6 cm radius. The 15.9 cm rollers pair L11/R9, L10/R10 and L9/R11 by position. The travel is 12 cm up and 8 cm down, reduced from the draft for mudguard clearance. Sag is 8 cm at the tool's 170 cm reference span to follow the dips in the old belt. All three rollers support the upper run in the sampled rest, full compression, full droop and alternating-travel poses on both sides. Every wheel bone with geometry is assigned.

The old belt has larger painted repeats, deeper dips in the return run and a flatter outer edge. The new shoe bar and pin ends read through the wraps. Old belt corners outside the new envelope average 1.7 cm on each side, with 90% under 4.5 cm. The new underside is 1.4 cm higher in chassis space. I inspected the side overlay, all four views in the link preview, the whole right track and the matched old/new render with the original wheel art. The historical comparison used published running-gear descriptions and surviving-link descriptions. The browser image host was unavailable for opening the museum photographs at full size. [Old and live tracks with wrap details](../../../../../Saved/TrackFleet/codex/PanzerIII_Panzerwerfer/PanzerIII-old-vs-live.png)

The checker exits 0 without accepted rules. Its warning shows the 2 cm central horn intersecting the solid road-wheel and roller proxies radially. The front and rear End estimates are 4.0 cm and 2.0 cm respectively. The front estimate includes its 2.0 cm inset. Check visibility of the horn and track engagement against both installed ends in motion.

## Blueprint and material audit

The ground and wheel faces sample the common atlas layout on `T_PZIV_Tracks_Wheels`. The two distant faces and edge use strips from that atlas. Both track slots resolve to `MI_PanzerIVTracks` for all 22 users, so `track_material` is empty. The audit matched `users.json`, `users_by_scale.json`, `inventory.json`, `materials.json` and `refs.json`. All 22 use a root `TrackMesh` at scale 1.0 and inventory lists `AnimBp_PzIII_Tracks`. Right is slot 1 and left is slot 2. The Jaguar standing captures corroborate both slots at runtime.

| Blueprint group | Users checked | Assignment |
|---|---|---|
| `Ger_Vehicle_PanzerIII_AA*` | AA, AA_Bluetenturm, AA_Drilling, AA_Flak41, AA_Moebelwagen | Both slots explicit |
| `Ger_Vehicle_PanzerIII_Flamm*` | Flamm, Flamm_Fasswerfer | Both slots explicit |
| `Ger_Vehicle_PanzerIII_J*` | J, J_Commander, J_RadixiteCannon, J_RocketLauncher, J_Sturmsteg | Both slots explicit |
| `Ger_Vehicle_PanzerIII_M*` | M, M_Fluegelpanzer, M_Kanzel, M_Overcharged, M_SpacedArmor, M_Thumbnail | Both slots explicit |
| `Ger_Vehicle_Jaguar*` | Jaguar, Jaguar_Flanker, Jaguar_Mortar | Right uses mesh default, left explicit |
| `Ger_Vehicle_StugIII` | StugIII | Both slots use mesh defaults |

Prioritize cycling the suspension on skirted `M_SpacedArmor`, the fenced J, AA, AA_Drilling, AA_Flak41, J_Commander and J_RocketLauncher, and the separately plated J_RadixiteCannon. Check the AA_Moebelwagen's separate skeletal `Walls` component in its deployed positions. The StuG III and Jaguar family use different hulls over this running gear, so check their guards too. Include the M_Thumbnail variant if updating portrait renders. The wheel-and-belt export supports offline track positioning. Installed hull, mudguard, skirt and LOD clearance still need the in-engine gallery. [Project armor panel inventory](../../../../Docs/Units/Vehicles/AddOnArmorPanels.md)
