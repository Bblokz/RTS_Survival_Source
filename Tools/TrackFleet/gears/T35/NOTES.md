# T-35

## Historical reference and model

The production T-35A used 135 steel shoes per side at 526 mm wide and 160 mm pitch. Its eight road wheels sit in four bogies. Six rollers support the upper run and the small raised front guide supports the sloping run behind the front idler. The rear drive wheel is a sprocket on the vehicle and a solid textured drum in the game mesh. The link models swept traction shoulders, a recessed centre, alternating pin bosses at each joint and a short central guide horn. The casting profile is an interpretation informed by the interlocking shoe reference and shared steel atlas. Exact tread detail remains uncertain. [T-35 running gear and dimensions](https://military.wikireading.ru/5358), [T-35A factory running-gear reference](https://tanks-encyclopedia.com/ww2/soviet/soviet_t-35.php), [Interlocking-shoe illustration](https://www.fotosklad.ru/upload/iblock/446/446cab4f80b8460292226b52b1057849.pdf#page=6)

Historical comparison used the documented wheel arrangement, dimensions and period-photo captions. Direct viewing of the reference photos was unavailable during this pass.

## Mesh fit and review

- 100 links per side, 23.37 cm pitch, 67.4 cm total width and 5.2 cm thickness in mesh space. At both Blueprint instances' 0.9 scale the pitch is 21.03 cm and belt width is 60.66 cm. The longer pitch follows the 100-link limit and the width follows the existing belt and wheel gauge. The two shaped tracks cost 15,200 triangles at full detail, 76 per shoe.
- Negative Y is `W_R*` and positive Y is `W_L*`. `W_R2` / `W_L2` is the fixed raised guide immediately behind the idler. `W_R1_001` / `W_L3` and `W_R2_001` / `W_L4` are the first two road-wheel stations. All six return rollers remain in contact with the upper path. The rear drive radius follows the 60.1 cm export envelope because its teeth are painted on the drum.
- `side.png` shows the smaller, rounder wraps and the raised guide in contact on the sloping front run. The old belt sagged sharply between some rollers. `follows old belt left` and `follows old belt right` are accepted. Each side averages 4.3 cm outside the new profile, with a 10.1 cm 90th percentile and a 15.9 cm worst corner near the rear transition. The new lower run is 2.2 cm higher at rest than the old belt.
- `link.png` shows the staggered pin overlap at the bend. The revised UVs move the cast shoulders onto the worn steel strip and remove the ghost crossbar from the plate. `whole.png` shows the long level wheel run, all six upper contacts and the fixed guide at the nose. `teeth miss the wheels` is accepted for the 2.15 cm guide horn where it overlaps the legacy solid wheel centres.

## Blueprints and runtime QA

| Blueprint | Scale | Track material evidence | Clearance to check |
| --- | --- | --- | --- |
| `Rus_Vehicle_T-35` | 0.9 | Gallery log and inventory, `MI_T34_Tracks` in slots 1 and 2 | Side skirts, front guide and fender, rear wrap |
| `Rus_Vehicle_T-35_Soviet` | 0.9 | Child of `Rus_Vehicle_T-35`. Inventory gives `MI_T34_Tracks` in both slots | Same clearances. Confirm the child's material in the gallery |

`materials.json` resolves both tracks to `T_Rus_Tracks_Wheels`, so `track_material` is empty. Both Blueprints list the tracked mesh as root with `AnimBp_T35`. The base uses wheel material `MI_T34_Wheels` in slot 0, as does the child in inventory. The standing log covers the base. Render both variants and check clearances at 10 cm compression and 6.5 cm droop in mesh space, especially beside the skirt during suspension movement and at the far LOD.
