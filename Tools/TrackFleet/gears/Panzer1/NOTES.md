# Panzer I running gear

The five road wheels, four return rollers and lifted rear idler match the Ausf. B layout. The Kgs 67/280/90 reference gives 28 cm nominal width and 100 links per side, with the brief giving 9.1 cm pitch. The model uses twin outside guide teeth, a low split hinge and short tread ribs flanking a recessed center. The real outside guides are more upright. The game mesh needs a tapered inner guide out of the rollers' path and a canted outer guide around the outboard sprocket. [Spanish Army museum specifications](https://ejercito.defensa.gob.es/unidades/Madrid/rac61/Enlaces/CARRO_LIGERO_PANZERKAMPFWAGEN_I_AUSF_B.pdf), [Kgs 67/280/90 shoe walkaround](https://modellundoriginal.de/panzerkampfwagen-i-kettenglied-walkaround-am-00611/), [Ausf. B track designation and count](https://www.valka.cz/Pz-Kpfw-I-Ausf-B-t6386).

## Fit and finish

- 100 links per side at 9.50 cm pitch on the 949.5 cm loop, with 4.0 cm plate-to-rib thickness. There are 78 triangles per link and 15,600 triangles per vehicle for the tracks.
- Kept the shared belt width of 30.2 cm and its measured centers. The old-belt points outside the new track average 0.4 cm on each side and 90% are within 1.1 cm. The lower run is 0.8 cm higher at rest. The model follows the five equal road wheel rims and the four slightly staggered return rollers. Travel is 10 cm up and 7 cm down pending hull-clearance QA.
- Two shallow, widely spaced guides retain the outside-guide silhouette. The small staggered lips cover the joint between shoes as the path bends. The checker reports clear tooth vertices at every wheel, with no rule waivers. Check the outer guide flank at the wide front sprocket on uneven ground. The static exported rims and the checker give only a rest-fit comparison.

## Texture decision

The archived runtime and the component overrides disagree for the base T-70. The harvester and some German variants also start from the dedicated Panzer I material. The dedicated diffuse has 12 repeats along V, while its assigned `Tracks_Wheels_N` has 10, so it would put normal detail in a different place from the diffuse. Use the complete `MI_PanzerIVTracks` pair on `T_PZIV_Tracks_Wheels` and force it for both sides. Slots 1 and 2 are the belts and slot 0 is the wheels. The UVs use plain steel for the close plate and worn steel on the raised tread. The far UVs retain the standard ten-repeat track layout.

## Blueprint audit

The material column is the declared component setup unless a runtime capture is cited. Every row receives `MI_PanzerIVTracks` for the live links. German common-family overrides keep that track atlas. The dedicated Panzer I and Soviet track looks change wherever they were active.

| Blueprints | Existing track assignment | QA |
|---|---|---|
| `Ger_Vehicle_PanzerII_F`, `Ger_Vehicle_PanzerII_F_Strike`, `Ger_Vehicle_PanzerII_HFire`, `Ger_Vehicle_PanzerII_F_RadixiteAutocannon` | `MI_PanzerIVTracks` in slot 1, `MI_PanzerIV_Wheels` in slot 2. | Verify both track sections take the runtime override. |
| `Ger_Vehicle_PanzerII_F_SpacedArmor`, `Ger_Vehicle_PanzerII_F_TurretSkirt` | Same Panzer IV component assignments. | Check fixed body plates and mudguards at full travel. |
| `Ger_Vehicle_PanzerII_Luchs`, `Ger_Vehicle_PanzerIILuchs_Jagdluchs`, `Ger_Vehicle_PanzerII_Luchs_FlakLuchs`, `Ger_Vehicle_PanzerII_Luchs_SpacedArmor` | Same Panzer IV component assignments. | Check clearance on the Luchs hull variants, especially `SpacedArmor`. |
| `Ger_Vehicle_Wespe`, `Ger_Vehicle_Wespe_RocketRack`, `Ger_Vehicle_Wespe_CamouflagedNest`, `Ger_Vehicle_Wespe_RadixiteHowitzer` | Same Panzer IV component assignments. | Check upper-run clearance under the Wespe fenders. |
| `SquadOptim_Damagedtank` | Same Panzer IV component assignments. Listed under the Optimize map. | Check the damaged display mesh for track pose and material. |
| `Ger_Vehicle_PanzerJager1`, `Ger_Vehicle_PanzerJager_Laser`, `Ger_Vehicle_PanzerJager1_Bugklappe`, `Ger_Vehicle_PanzerJager1_Drehkranz`, `Ger_Vehicle_PanzerJager1_AmbushShield`, `Ger_Vehicle_PanzerJager1_MobileBattery` | No component track overrides. Mesh slots default to `MI_Panzer1_Tracks`. Runtime material unobserved, so verify the changed finish on a representative. | Compare the variants with different bodywork, especially Bugklappe and AmbushShield. |
| `Ger_Harvester_Panzer1` | `MI_Panzer1_Tracks` in the component and `old_a.txt`. | This variant changes from the dedicated Panzer I atlas. |
| `Rus_Vehicle_SU76`, `Rus_Vehicle_SU76_Soviet`, `Rus_Vehicle_SU76_Harvest_Stork`, `Rus_Vehicle_SU76_Harvest_Burdock` | `MI_T34_Tracks` on both slots in the inventory. | Compare finish against the Russian atlas on a normal and a harvester hull. |
| `Rus_Vehicle_T-70`, `Rus_Vehicle_T-70Flame`, `Rus_Vehicle_T-70_Soviet`, `Rus_Vehicle_T-70_SeedDrill`, `Rus_Vehicle_T-70_CropDuster` | `MI_T34_Tracks` in the inventory. The base T-70 actually shows `MI_Panzer1_Tracks` in `old_a.txt`. | All five stretch the component 1.2× across Y, despite being in the `@1.0` group. Check the approximately 36.2 cm wide tread, both wheel arches, and the change of atlas across the variants. |

Audit covers all 31 mesh users from `users_by_scale.json`. Component scale and material assignments come from `inventory.json`, atlas bindings come from `materials.json`, and runtime captures take precedence where available.
