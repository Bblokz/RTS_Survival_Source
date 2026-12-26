# Roundhouse and armoured train (Director of Shield)

Built from design 3 of `ShieldRailTrainDepot.md`. Code: `Source/RTS_Survival/Buildings/ShieldRail/Roundhouse/`.
Assets: `Blueprints/Buildings/ShieldRail/Roundhouse/` and `RusBuildings/RailRoundhouse/`. Numbers: project settings,
"Shield Rail Train", all unreviewed.

## For the player
- Depot menu, tab Rail: **Roundhouse** (800 Radixite, 400 metal). It needs a Factory. One for each player, on a free plate of 40 x 40 m.
- It has two ways out. The second one is laid only where the loop runs along that side. If one is cut, the train takes the other.
- It cannot be bought where a train of four could not drive out (rocks leave a gap in the loop).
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
- The train never drives through a car. After 30 s behind one it turns back.
- A car that has to wait for the train for 180 s makes it go home.
- Wagons in the stalls exist only as data; they are made when the train leaves.

## Tests
- `RTS.ShieldRail.Train.*`: line, way out of every building place, driving, coming home, cuts, orders, coupling, damage, right of way.
- Match: `Source/Tools/ShieldRail/run_shield_rail_train_test.ps1`. It buys everything through the menu and plays the whole cycle. Log: `RTS_SHIELD_TRAIN RESULT`. `-Shots <folder>` takes pictures (needs the graphics card).

## Assets again
`_AssetSource/ShieldRail/`: `build_train.py`, `build_roundhouse.py` (Blender), `ue_import_train.py`,
`ue_make_roundhouse.py`, `ue_render_round_icons.sh`, `ue_add_round_rows.py`.

## Not there yet
- The troop wagon carries no squad.
- The enemy AI does not buy it, and it is not made for co-op.
- Design rule left out: when the table is hit, nothing comes out.
