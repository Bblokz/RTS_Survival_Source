# Warsaw pockets (brewery, power station, Old Town)

The three yards of `Ger_Warschau` where Polish survivors have held out for 32 years. Contract: `Docs/Campaign/WarsawBuild.md` section 5.

## What it is made of
- **Three yard actors** `BP_WAR_Pocket_Brewery / _PowerStation / _OldTown` (C++ parent `AWarsawPocketYard`, `Environment/WarsawPockets/`). Everything that changes is a component of the yard: food store, kitchen, lookout, tables, lit windows, flags, tunnel, fires, sounds, points.
- **32 houses and halls** `BP_WAR_BR_* / PW_* / OT_*`, children of `BP_BerlinRuin_Base`: shell holes, own health. Rows sink to a stump that still closes the wall. The four halls and the gun platform (`PW_E1`) take holes but never fall.
- Assets: `/Game/RTS_Survival/Blueprints/Environment/Warsaw/Pockets/`. Positions: `Saved/Warsaw/pockets/placement.json` (41 actors, labels `WAR_POC_*`).

## Using a yard
| Call | Effect |
|---|---|
| `SetWarsawState(0/1/2, bInstant)` | hungry / joined / fallen (burnt, Harvest flag). `bInstant`: end look, no burst |
| `SetFoodStage(0-4)` or `SetFoodShare(0-1)` | filled bays of the food store; any food at all shows one bay |
| `SetDigStage(0-3, bInstant)` | Old Town tunnel: boarded, begun, half way, through |
| `GetPoints(Tag)` | world transforms, +X = facing: `Delivery` (truck stop), `GunMount` (2, power station roof, facing the river), `Defender` (6 per yard), `Dig`, `SmokeTop`, `Burst` |

A component shows by its **component tags**: `Hungry` `Joined` `Fallen` (any of the named looks), `Food1`-`Food4`, `Dig0`-`Dig3`. `Solid` = stops shells only while it shows. No tag = always there. To add a prop: add a mesh component to the yard Blueprint and tag it.

The houses carry the actor tag in `PartsTag` (`WAR_Parts_Brewery`, `_Power`, `_OldTown`). When the pocket falls the yard darkens their brick (custom primitive data 0-3) and swaps the materials in `BurntMaterials`. An actor with that tag that is `IWarsawStateful` itself gets the yard's state instead.

## Rules
- Gates are the layout's: 14 m for trucks, 4.5 m for infantry. The navigation boxes are the layout's footprints, in the Old Town also the well, wagon, stalls and old barricade at the edge of the square. They do not change with the state, so digging or joining never moves a path.
- The turbine hall and boiler house of the power station end at y = +3.5 m; the rest of their layout footprint is flat floor, because it lies in the 14 m gate lane.
- Read from the game camera (it looks west): east rows stay below 4.5 m, west rows carry the height and the names.
- **Harvest flag:** the Warsaw version only, an ochre and white stencil on grey-green sacking (`harvest_flag()` in `pockets_textures_gen.py`). Never the official red field here: a red cloth with a dark emblem over burnt Warsaw houses looks like something else. The official asset is unchanged.
- **Smoke and fire** come from `Warsaw/LivingCity/Atmosphere/NS_WAR_ATM_*`. Do not use Berlin's `NS_BerlinAtmo_*` here: they take a district colour from Berlin's map and turn green elsewhere.
- Scorched ground in the fallen look is Berlin's ash and charcoal decals (`SCORCH` in `pockets_layout.py`), shown by the tag `Fallen`.
- The gun platform (`PW_E1`) has its own roof picture `T_WAR_Pocket_Tar_D` (old tar paper, mapped once over 28.35 x 8 m; the lower rows are its sandbags). Its shell holes are listed twice: `ROOF_HOLES` in `generate_houses.py` and in `tar()`; change both. The two timber beds in sandbag horseshoes sit exactly on the `GunMount` points.
- Cloth (flags, bunting, washing) has its normals turned to the sky, because the sun stands behind it for the game camera and white turned black.
- Rubble uses `MI_WAR_Pocket_Rubble`, a darker copy of `MI_BerlinRuin_Rubble`.
- The Kotwica sign is not used; whether it appears at all is the owner's decision. If it is wanted: one mesh component per yard with `SM_WAR_POL_BannerSign` (package Poles) and the tags `Hungry` and `Joined`, never `Fallen`, never damaged, never near a Harvest flag. `SM_WAR_POL_BannerPlain` has no sign and is safe everywhere. No figures here: people belong to the package Poles (`Defender` points).

- **Upper floors:** `slab()` in `pocketlib.py` keeps a floor cell only if its group touches a wall that reaches the floor and has at least 3 cells. Open ends are broken. Before, single cells hung in the air in `OT_E2` and `OT_E3`.

## Rebuild
```
Blender: cd CustomMapItems/Environment/WarsawPockets; sh go.sh gen generate_houses.py; sh go.sh gen generate_yards.py
         sh go.sh look BR joined game           (small EEVEE preview under the lock: BR PW OT / bare hungry joined fallen)
python Source/Tools/WarsawMap/pockets/pockets_textures_gen.py
bash   Source/Tools/WarsawMap/pockets/ue.sh <log> [POC_STEPS=textures,materials,meshes,parts,yards] [POC_ONLY=name]
python Source/Tools/WarsawMap/pockets/pockets_placement.py
bash   Source/Tools/WarsawMap/pockets/test.sh <log>              states, gates, truck, holes (no graphics card)
bash   Source/Tools/WarsawMap/pockets/test.sh <log> POC_PICS=1   pictures on a private copy of Ger_Warschau, deleted afterwards
bash   Source/Tools/WarsawMap/pockets/ue.sh <log> POC_SCRIPT=pockets_points.py POC_POINTS=import|read   only the Defender points
```
`pockets_layout.py` holds lights, effects, sounds, points and gates of each yard. The yards step makes the components of the three yard Blueprints again from that table: hand edits in them are lost.
The yards placed on the map keep no copies of the points: they follow the Blueprint, the map needs no new save.
In the mission the director owns the state of the yards and sets it back every 0.25 s. To see a state there use the console: `Warsaw Feed <Brewery|Power|OldTown> 4` (joined), `Warsaw Kill <...>` (fallen).
An asset that another editor holds cannot be saved: `pockets_build.py` waits up to 25 minutes and tries again. `who.py` names the process that holds one.
