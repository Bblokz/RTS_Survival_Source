# Kursk destructible props (SK_Kursk)

Five small prop families for the steppe map: a pillbox wall fragment, the memorial stele, chalk boulders, a wattle
fence and a wind pump. Assets: `/Game/RTS_Survival/Blueprints/Environment/Kursk/`. State on 22 Dec 2026: models,
textures and scripts are finished; imported 2026-12-22. `ku_prop_test.py` passes (wattle: light
vehicles crush it, chalk: heavy tanks only, concrete: nothing does; stele and pump topple and stay). Nobody has listened to the sounds yet.

## Pieces

| Blueprint | Size (L x W x H above ground, m) | LOD 0 tris | Hulls | Health / DR | Crushed by | Death |
|---|---|---|---|---|---|---|
| `BP_KU_ConcreteBeltBlock` | 4.2 x 1.6 x 1.3 | 2333 | 4 | 1800 / 15 | nobody | sinks, rubble heap stays, gap opens |
| `BP_KU_MonumentStele` | 2.2 x 2.5 x 8.9 | 3076 | 5 | 2600 / 15 | nobody | topples in 1.9 s, shaft stays |
| `BP_KU_ChalkBoulder_A` | 2.5 x 1.7 x 1.2 | 799 | 1 | 700 / 8 | heavy only | crushed: sinks into grit; shot: falls into pieces |
| `BP_KU_ChalkBoulder_B` | 1.8 x 1.5 x 1.0 | 520 | 1 | 500 / 8 | heavy only | same |
| `BP_KU_ChalkBoulder_C` | 3.2 x 1.8 x 1.2 | 997 | 2 | 900 / 8 | heavy only | same |
| `BP_KU_WattleFence` | 3.0 x 0.5 x 1.3 | 1738 | 1 | 130 / 0 | any vehicle | crushed: falls flat, broken panel stays; shot: splinters |
| `BP_KU_WindPump` | 4.2 x 3.9 x 10.6 | 2372 | 12 | 700 / 5 | nobody | topples in 1.7 s, wreck stays |

- **Cover** (rays at 30 / 90 / 144 cm over the long side, on the exported mesh): fence, slab and chalk give crouch cover
  and never reach 144 cm. The stele is standing cover on its shaft. The pump's
  lattice stops 15-27 % of the rays: whether the cover finder publishes stray points there is unverified.
- **Shell holes** on every piece: `WallHoleDamage`, NoGrid, up to 6 holes, own debris. Radii are kept small on the stele
  (42 cm) and the pump (30 cm), so holes rarely leave an unsupported top.
- **Leftovers**: a crush of chalk or fence and the death of the slab end with `VerticalCollapseRemnantClass` (C++ field of
  `ADestructableEnvActor`): rubble or a flattened panel without collision or navigation. A prop killed by fire falls into
  pieces and leaves nothing; only a crush leaves the flattened remains.
- **Topple** (stele, pump): the ruin base's sink with a tilt of 91-92 degrees. The graph splits it over pitch and roll in
  a random direction, so the shaft ends 79-92 degrees from upright: after a
  diagonal fall its tip can hang about 1 m above the ground. The fall has a constant speed. The base stays blocked
  for navigation; the fallen shaft is not, so units walk through it.

## Second set (2026-12-23): village and mine

| `BP_KU_` | Size, m | Crushed by | Health | Crush cue |
|---|---|---|---|---|
| StoveChimney | 2.4 x 1.9 x 5.5 | medium, heavy | 900 | Rock |
| BurntLogFrame | 8.0 x 6.2 x 1.2 | medium, heavy | 600 | Stump |
| OreTub | 2.6 x 1.4 x 1.3 | medium, heavy | 600 | ScrapMetal |
| Telega | 3.5 x 1.7 x 1.2 | any | 180 | FenceWood |
| WoodPile | 2.7 x 0.9 x 1.2 | any | 350 | FenceWood |
| HayStack | 3.4 x 3.1 x 2.8 | any | 220 | Wheat |
| BeeHives | 3.1 x 1.0 x 1.1 | any | 130 | FenceWood |
| Outhouse | 1.3 x 1.4 x 2.3 | any | 180 | FenceWood |
| ShoringFrame | 4.0 x 0.7 x 2.3 | any | 260 | FenceWood |

- `ku_prop_test.py` drives a real tank at each one: 14 of 14 lanes as expected, and every crush left its remnant.
- Health is a first guess. The log frame has one navigation box per wall, so soldiers can walk in through the door.
- Material `M_KU_DestructibleR2` with its own atlas: the first material's textures are not parameters.
- Same three editor steps with `_r2` names. The Blender folder has `generate_kursk_props_r2.py`, `compose_atlas_r2.py`,
  `validate_fbx_r2.py`, `render_preview_r2.py`. Every run of the first changes all FBX files, and the import then refuses
  them until `REVISION` in `ku_dest_import_r2.py` gets a suffix.
- `ku_dest_check_r2.py` says `FAIL ... uses []` in a `-nullrhi` editor. That is only the texture list, which is empty there for
  the first set's material as well.

## How they are built

- Graph-less children of `BP_BerlinFurniture_Base` (crushables) and `BP_BerlinRuin_Base` (obstacles). No new graphs. A
  change to those bases also changes these props.
- One 2048 atlas and one material, `M_KU_Destructible` (parameter `Tint`), with a masked `_WallHoles` copy.
- Crush cues: `Sounds/Environment/KurskCrush/Cue_KU_Crush_{Rock,FenceWood}`, with an existing cue as fallback. The
  variable is `CrushSound` on each crushable.

## Rebuild

Blender sources: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/`
(`generate_kursk_destructibles.py`, `compose_atlas.py`, `validate_fbx.py`, `render_preview.py`, in that order; CPU only).

Editor, from `Source/Tools/SkirmishMaps/Kursk/Destructibles/`: `ku_dest_import.py`, `ku_dest_blueprints.py`,
`ku_dest_check.py`. Each ends with a `RESULT` line and can be run again. A changed FBX is refused on purpose
(reimporting over a mesh can save empty LODs): add a suffix to `REVISION` in `ku_dest_import.py`, then run all three.

## Placing

- Pivot on the ground; every piece goes 30-60 cm into the ground, so gentle slopes need no tilt. Fence panels are 3.0 m
  along X. The stele's front is +X.
- Rebuild navigation after placing. Give the stele and the pump 10 m of free ground: the fall direction is random.
