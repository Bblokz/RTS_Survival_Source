# Warsaw: seed vault, weigh station, ammunition dump, rail junction, grain

Assets: `/Game/RTS_Survival/Blueprints/Environment/Warsaw/Vault/`. C++: `RTS_Survival/Environment/Warsaw/Vault/`.
The Blueprints hold meshes and numbers only; the behaviour is in the classes.

## The calls

`SetWarsawState(State, bInstant)` and `GetWarsawState()` of `IWarsawStateful`, on every player's machine. The actors send nothing.
Repeating a call does nothing. `bInstant` jumps to the end look. A call before BeginPlay does the same.

| Blueprint | Tag | States |
|---|---|---|
| `BP_WAR_Silo` | `WAR_Silo_1`..`4` | 0 whole, 1 burning, 2 burnt |
| `BP_WAR_WeighStation` | `WAR_Weigh` | 0 Harvest, 1 captured, 2 next convoy south road, 3 next convoy river road |
| `BP_WAR_AmmoDump` | `WAR_Dump` | 0 whole (health), 1 destroyed |
| `BP_WAR_RailJunction` | `WAR_Junction` | 0 whole (health), 1 destroyed |

- **Silo:** call `SetBurnSeconds` before state 1. Fire climbs the shell in that time and then keeps burning until state 2.
  `SiloNumber` picks the number plate. Weapons do not harm a silo.
- **Dump and junction** set state 1 themselves when their health is gone. State 0 brings back the look, not a dead target's health.
- **Dump blast:** `BlastRadius` and `BlastDamage` hurt everybody near, `SwapDelay` seconds after the first explosion.
- **Weigh station:** the raised arm and the lit road on the board show the next convoy road. Upper arm = south road, lower arm = river road.

## Other pieces

- `BP_WAR_VaultBase`: plinth, seed store, elevator, gallery. The four silos stand on it: same height, positions in `make_placement.py`.
- `BP_WAR_SackPile`, `_SackWall`, `_SeedPallet`, `_GrainCrate`, `_GrainCrateOpen`, `_GrainHeap_L`, `_GrainHeap_M`: any tank crushes them.
- `BP_WAR_Spill_Fan`, `_Streak`, `_Scatter`, `_Scorch`: ground decals. Place them with **pitch -90**: with yaw only they lie on edge and smear.
- `BP_WAR_RailTracks`: the Praga tracks as instances of one 6 m piece, from `Lines`. It leaves 30 m open for the junction.
  Escarpment's `BP_WAR_Goods_Track_*` replace it on the map.
- **Junction:** sleepers, ballast and rails have Escarpment's goods-yard colours (`track(..., old=True)` in `gen_vault.py`).
- **Truck parts** `SM_WAR_Truck_GrainLoad`, `_SackLoad`, `_HarvestDress`: attach to the Zil truck's `Hull` component at zero offset.

## Rules

- **Navigation:** only `NavBlocks` count. The wreck keeps the boxes of the whole target, so a destruction costs no rebuild.
- **Material** `M_WAR_Vault`: custom primitive data 0 = height of the burn line in cm, 1 = glow of the grain (0 to 1).
  The glow lies in a few fine patches near the rim and the foot of the spilled heap; it is computed for the shape of `SM_WAR_Silo_Burnt`.
  `CharCol` is the look of the rusty parts of a silo that burnt out. Dark enough for soot, light enough to show the torn shape.
  Vertex colour: R soot, G ochre or grey-green, B dust, A ambient occlusion.
- **Smoke columns** are Living City's `NS_WAR_ATM_*`: grey and black. Never use Berlin's or Paris's here, they take their colour from those maps.
- **Flames, dust and blasts** are the vault's own `Effects/NS_WAR_Vault_*`, built by `vault_fx.py`. The silo flames have fixed places on the
  wall and the roof: use them at offset 0 and scale 1. `RoofDust` has no ground cloud, so it can start in the air.
  `CollapseSmoke` ends by itself about 13 s after the roof fell; then only `FireWisp` stays, so a burnt silo never hides a burning one.
  Explosions made for the ground (`NS_Ground_1`) show a cut-off bottom above it.
- **Smoke colours in `vault_fx.py`** are one fixed hue per layer. A colour range picks red, green and blue apart from each other and gives green puffs.
- **Scorched ground:** `ScorchMaterial`, `ScorchCenter` and `ScorchHalfSize` of `AWarsawDemolitionTarget`, a decal that comes with the wreck.
  The wreck itself takes no decals. The earth material cuts its lowest 10 cm in a ragged line (masked).
- **Harvest's mark** is an ochre and white stencil on grey-green sacking, drawn by `harvest_flag()` of the package Pockets. Never on a red field.
- **Placement:** the fort wall stands 5 m west of the plinth. Run `python check_citadel.py` after every change of the positions: findings must be 0.

## Building it again

Kit: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawVault/`. Tools: `Source/Tools/WarsawMap/vault/`.

1. `python make_textures.py`, Blender 5: `gen_vault.py`, `validate.py`, `preview.py` (preview lane).
2. `python make_placement.py`: `placement.json` and the rail lines, from the layout.
3. `sh cmdlet_dev.sh vault_build.py build [textures materials meshes effects blueprints]`.
   Only part of it: `sh update_when_free.sh "<files>" vault_update.py arguments`, for example `textures=Signs_D blueprints=BP_WAR_Silo`.
4. `sh vault_test.sh logic` (states, health, navigation), `sh vault_test.sh pics` (game camera, test map),
   `sh vault_test.sh map` (burnt silos, dump and junction on a private copy of Ger_Warschau).
   In `map` the two targets take no damage, and the script stops when a prop is not in the state the picture asks for.
