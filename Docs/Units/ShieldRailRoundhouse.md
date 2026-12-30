# Roundhouse and armoured train (Director of Shield)

Built from design 3 of `ShieldRailTrainDepot.md`. Code: `Source/RTS_Survival/Buildings/ShieldRail/Roundhouse/`.
Assets: `Blueprints/Buildings/ShieldRail/Roundhouse/` and `RusBuildings/RailRoundhouse/`. Numbers: project settings,
"Shield Rail Train", all unreviewed.

## For the player
- Depot menu, tab Rail: **Roundhouse** (800 Radixite, 400 metal). It needs a Factory. One for each player, on a free plate of 40 x 40 m.
- It has two ways out. The second one is laid only where the loop runs along that side. If one is cut, the train takes the other.
- It cannot be bought where a train of four could not drive out (rocks leave a gap in the loop). Turning the plate often helps.
- The roundhouse sells four wagons (120 Radixite, 250 metal, 25 s each). The motor wagon comes first.

| Wagon | Hull | Guns | Health |
|---|---|---|---|
| Motor | Soviet locomotive, shorter | T-34-85 turret | 2000 |
| Rocket | fuel car, flat deck | BM-13 launcher, turns all round | 1500 |
| Flak | cargo car | two T-34 AA turrets | 1500 |
| Troop | locomotive body, closed roof | ZPTU-2 of the BTR-152A | 2000 |

- **Send / Call Train** sends the train out or calls it home. It may leave with fewer than four wagons.
- Orders of the train: Move (to the nearest place on the track; onto the roundhouse means home), Patrol, Stop.
- On a closed loop it goes round. On cut or open track it drives up and down, and a text says why.
- One health bar. Wagons burn out from the back at fixed steps and lose their guns. Below 35 % it goes home.
- At home it is repaired (30 s and 60 metal a wagon). A burnt wagon has to be bought again, at half price.
- No roundhouse: the train drives on and a new roundhouse takes it over. No HQ: it stands still but shoots.
- A lost train blocks the track for 20 s.

## How it works
| Class | Does |
|---|---|
| `UShieldRailRoundhouseComponent` | on the building: stalls, table, doors, repair |
| `FShieldRailRoundhouseYard` | what is in the four stalls (plain data) |
| `FShieldRailShunter` | moves table, doors and loose wagons (plain data) |
| `AShieldRailTrain` | the unit, a child of `ATrainUnit`; hulls, bogies, turrets, orders |
| `FShieldRailTrainLine`, `FShieldRailTrainMotion` | the line over the track, and the wagons on it; each stands on two bogies |
| `UShieldRailLauncherMount` | lets the launcher of the BM-13 truck turn on a wagon |
| `FShieldRailTrainPilot` | patrol, go to, go home, turn back |
| `ShieldRailTrainRightOfWay` | what cars do for the train |

Rules of the traffic:
- The train is never planned round. A car on its way goes to the nearest place where the train does not come; if there is none it drives ahead.
- The way home may need more than one change of direction. It stops only behind the bend of a junction, never in it.
- No car stops on an exit of a finished roundhouse, also where that exit is a long link. An idle crane that made way stays there.
- The train never drives through a car. After 30 s behind one it turns back.
- A car that is kept back for 45 s is let by: the train stops where its way is free, for up to 30 s.
- A car that has to wait for the train for 180 s makes it go home.
- Wagons in the stalls exist only as data; they are made when the train leaves.

## Tests
- `run_shield_rail_train_test.ps1 -FactoryTry 55` or `56`: the match on one of two layouts of the base. Without it a match may get either one.
- `RTS.ShieldRail.Train.*`: line, way out of every building place, driving, coming home, cuts, orders, coupling, damage, right of way.
- Match: `Source/Tools/ShieldRail/run_shield_rail_train_test.ps1`. It buys everything through the menu and plays the whole cycle. Log: `RTS_SHIELD_TRAIN RESULT`. `-Shots <folder>` takes pictures (needs the graphics card).

## Assets again
`_AssetSource/ShieldRail/`: `build_train.py`, `build_roundhouse.py` (Blender), `ue_import_train.py`,
`ue_make_roundhouse.py`, `ue_render_round_icons.sh`, `ue_add_round_rows.py`.

## Look (2026-12-29)
The building, its wreck, the rim of the pit and the shutters use the materials of the HQ: `ShieldRailRotunda.md`, section Look.
After `ue_make_roundhouse.py`, run `_AssetSource/ShieldRail/Look/buildings/ue_apply.py`. The wreck gets its soot from vertex colour green (.8 = clean).

### The train
Baked sets, one for each wagon type and one for the bogie, as for the ore cart: `T_ShieldTrain_<Motor|Rocket|Flak|Troop|Bogie>_BC/_N/_ORM`
(wagons 4096, ORM 2048; bogie 2048) on `M_ShieldTrain_Hull`, instances `MI_ShieldTrain_<name>_Hull`. All in `Roundhouse/Materials`.
- The first UV set of the five meshes was laid out again: the old one shares its texture places, so nothing could be baked on it. Triangles,
  normals, slots, collision and LODs are the same. The second UV set is still the camouflage in metres.
  The team stripe lies in centimetres now, like the parts of the track kit; the old place smeared one flake of the team paint over it.
- Guns: `M_ShieldTrain_GunSteel` (camouflage as before, worn paint, barrel of dark steel from `BarrelStart`, worn muzzle), in the old instances
  `MI_ShieldTrain_Gun*`. `GreenSign` is -1 for the troop wagon only: the worn normal map of the Zil has green up, those of the tanks have green down
  (test a map with `green_sign.py`). Those textures are shared: not changed.
- Troop wagon: the ZPTU-2 has its stand (`SM_BTR152A_Mount`) hidden in its Blueprint, because the BTR hull has one of its own. `bShowGunStand` in
  the wagon design shows it on the train; without it the gun hangs 45 cm above the ring.
- Rocket launcher: `MI_ShieldTrain_GunRocket` (master of the BM-13 truck, own atlas `T_ShieldTrain_Launcher_BC/_MR`): frame from the worn camouflage atlas
  of the Katyusha plate gun, rails of bare steel. `launcher.py`, run again when that atlas changes. The launcher shows no rockets on the train.
- Emblem on the wagons: `MI_ShieldTrain_Emblem_Wagon` (chipped). `MI_ShieldTrain_Emblem` stays, it hangs on the roundhouse.
- Burnt wagons: `MI_ShieldTrain_Burnt`, laid on in centimetres of the wagon. The shared `MI_RTS_Destroyed_Metal` showed violet flakes here.
- `M_ShieldTrain`, `M_ShieldTrain_Gun`, `M_ShieldTrain_Emblem` and their old hull instances are no longer used by the wagons.

Build again (`_AssetSource/ShieldRail/Look/units/`; Unreal and the graphics card only through `run_locked.py`):
1. `ue_run.sh dump`: triangles of the meshes. Only from meshes that still have the old UVs.
2. `blender -b --factory-startup -P bake.py -- do=unfold`, then `do=bake`. `do=look` gives a quick picture. `emblem.py`, `burnt.py`: the other textures.
3. `apply_all.sh Motor,Rocket,Flak,Troop,Bogie`: textures, materials, meshes, and a check of every triangle against the state before.
   Then `UNITS_STEPS=guns,burnt ue_run.sh apply` for the guns and the wrecks, and `apply_cars.sh` for the gun cars, crane car and burnt tile.
4. `ue_pictures.sh <folder>`, `measure.py`, `sheet.py`.

Which files belong to the assets (all of 2026-12-30): the pictures in `_AssetSource/ShieldRail/Look/units/Tex/T_ShieldTrain_<name>_*.png` and the layouts
`Saved/ShieldRailPbr/units/work/uv_<name>.json`. Picture and layout are a pair: `do=unfold` alone makes a new layout, and then the old pictures no longer fit.
To change the wagons use `new_wagons.sh` (a complete new set in `work/wagon_new`, nothing else touched), then `apply_wagons.sh` through `run_locked.py ue`: it
puts pictures and UVs in together, checks them, and puts the set in `backup/wagon_set` back if anything stops. That backup is the layout of 2026-12-29, which left
part of the floors in one flat colour: replace it by the current set first. `places.py` shows faces without a place in the texture.

After `ue_import_train.py` with `TRAIN_REDO` the wagons, guns and wrecks have their old UVs and materials: do all of step 3 again (steps 1 and 2 too if the shape changed).
GeometryScript drops faces that share all three corners with another (37 on the motor wagon): never write these meshes back with it.
It also reads the OLD first UV set of the five meshes, from the list of shared UVs that nothing else uses. Read `get_static_mesh_description` instead.

## Not there yet
- The troop wagon carries no squad.
- The enemy AI does not buy it, and it is not made for co-op.
- Design rule left out: when the table is hit, nothing comes out.
