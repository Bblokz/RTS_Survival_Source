# T-34 running gear

## Link and fit

- The reference is the wartime cast waffle track with alternating plain and guided shoes. The model uses a broad transverse bar and tapered ribs to cast the two waffle rows into the silhouette. The plain casting has a centre rib, and the guided casting has a broader centre pocket. Interleaving hinge tongues bridge the opening at a bend. [T-34 service dimensions](https://www.valka.cz/attachments/78/T-34-manual.pdf#page=10) · [Australian War Memorial 550 mm waffle track](https://collection.awm.gov.au/C110416) · [Waffle link comparison](https://www.clubhyper.com/reference/t3485bg_2.html)
- The 55.0 cm chassis width falls at the wide end of the historical 50–55 cm range. The loop takes 72 links per side at 17.28 cm left and 17.31 cm right. Both castings are 5.2 cm thick and use 108 triangles, for 15,552 LOD0 track triangles per vehicle. `alternate_link` assigns the plain casting to every second track bone.
- The front idler is `W_L1/W_R1` at 27.6 cm and the rear drive position is `W_L7/W_R7` at 29.0 cm. Five 43.0 cm road wheels carry each side. The upper run rides on the road wheels, with visible sag in the spans and less hanging than the old belt. Its old-belt corner error averages 1.5 cm on each side, with 90% within 5.6 cm. In the static path the underside is 2.1 cm above the old belt. Wheel centres, belt centres and slot assignment follow the exported facts.
- The 3.2 cm horn is slightly inboard of the belt centre for the existing offset road rims. The checker finds no road-wheel horn overlap and estimates up to 3.2 cm at each solid end wheel. The T-34 used rollers in the rear drive wheel. The exported end mesh is a solid disc, so realistic roller engagement needs a separate wheel-art pass. [T-34 service manual](https://www.allworldwars.com/T-34%20Tank%20Service%20Manual.html?level=1)
- The compression limit is 12.0 cm with 9.8 cm droop. Hull clearance at these limits requires runtime verification. All three offline tools ran successfully, all three previews were inspected, and no check rules were overridden.

## Texture and Blueprint audit

Slots 1 and 2 resolve to `MI_T34_Tracks` for all 34 root `TrackMesh` users in `inventory.json` and `users_by_scale.json`. All are at 1.0× with no chassis physics override. The old gallery log confirms the SU-85 at runtime. `materials.json` maps the instance to `T_Rus_Tracks_Wheels` through `MM_NormalTracks`. The two far UVs use the matching `v`-along layout and the high-detail shoes sample steel on that atlas. `track_material` is empty to preserve the Blueprint material selection.

The 23 component assignments explicitly supply the instance:

- `Rus_Vehicle_T34E`, `Rus_Vehicle_T34E_Soviet`, `Rus_Vehicle_T34E_Harvest`, `Rus_Vehicle_T34L`, `Rus_Vehicle_T3476`, `Rus_Vehicle_T3476_Soviet`, `Rus_Vehicle_T3476_Soviet_FieldKit`, `Rus_Vehicle_T3476_Soviet_UrbanAssault`, `Rus_Vehicle_T34_76_Pastukh`.
- `Rus_Vehicle_T3485`, `Rus_Vehicle_T3485_Soviet`, `Rus_Vehicle_T3485_Harvest_Karusel`, `Rus_Vehicle_T3485_Harvest_Rubin`, `Rus_Vehicle_T3485_Harvest_Yozh`.
- `Rus_Vehicle_T34100`, `Rus_Vehicle_T34100_Soviet`, `Rus_Vehicle_T34100_Harvest_Nakal`, `Rus_Vehicle_T34100_Harvest_Yozh`, `Rus_Vehicle_T34AA`, `Rus_Vehicle_T34AA_Soviet`, `Rus_Harvester_T34Breaker`, `Rus_Vehicle_T44_100L`, `Rus_Vehicle_T44_155`.

The 11 remaining assignments use the mesh defaults:

- `Rus_Vehicle_Su85`, `Rus_Vehicle_Su85_Soviet`, `Rus_Vehicle_Su85_Harvest`.
- `Rus_Vehicle_Su100`, `Rus_Vehicle_Su100_Soviet`, `Rus_Vehicle_Su100_Harvest_RedSickle`, `Rus_Vehicle_Su100_Harvest_Thresher`.
- `Rus_Vehicle_Su122`, `Rus_Vehicle_Su122_Harvest`, `Rus_Vehicle_Su122_Kovsh`, `Rus_Vehicle_Su122_Rezak`.

## In-engine review

- Prioritise full compression and articulation on the skirted T-34E variants, the Forge T-34/76, T-34/85, T-34/100 and T-34AA Soviet hulls, `Rus_Vehicle_T3476_Soviet_UrbanAssault`, and both Harvest Yozh variants. Check upper-run clearance under their skirt lips and mudguards during turns and on uneven ground.
- Check the T-44 hulls which share this wheelbase, and cycle the Breaker harvest arm alongside the moving front run. Include a stock T-34 and the SU-85 in the gallery and check guide overlap at the ends and the LOD transition from the waffle geometry to the shared atlas.
