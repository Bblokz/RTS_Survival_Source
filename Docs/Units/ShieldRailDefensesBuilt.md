# The four heavy rail defenses in the game

Built 2026-12-25 from sketches 1A, 2C, 5A and 10B (`ShieldRailDefenses.md`). Sold in the HQ's Defenses tab of *Shield (Rails)*.
**All prices, building times, spread, fire damage and rocket reloads are proposals.** From the owner: 180 mm, strong damage, medium artillery
range, 10 s reload, the B-4 mound cheaper than its pit, fire barrels thrown together.

| Building | Weapon | Magazine | Reload after the car is back | Radixite / metal / time |
|---|---|---|---|---|
| 180 mm Rail Turret | `Rail_180MM` | 2, one per barrel | 10 s | 1000 / 500 / 50 s |
| 203 mm Gun Mound | `B4_203MM_Pit`, unchanged | 1 | 12 s | 900 / 500 / 45 s |
| Katyusha Turret | `Rail_Katyusha_M13` | 48 | 35 s | 900 / 450 / 45 s |
| Barrel Thrower | `Rail_FireBarrel` | 4, thrown at once | 10 s | 500 / 300 / 35 s |

## How ammunition works (`UShieldRailAmmoComponent`)
Magazine empty -> the reload is blocked -> the building's own car drives to the HQ, loads and comes back -> the normal reload starts,
also without a target. The load leaves the car 1.5 s later (`AmmoLiftSeconds`). No track to the HQ = no ammunition.
The car parks on a spur: a dead-end track into the plate (`ShieldRailSpur`), so it never blocks the loop.
The car is a flat car of its own (`RailDefenses/AmmoCar`, `AmmoCar.Chassis` in the settings) and carries only the load mesh of its building.
A car never turns round. When it arrives the other way (the Katyusha in the test match), its load is turned 180 degrees within 5 m of
the gun, so that the hoist always finds it in the same place (`SetIsLoadTurned`).
Not sent to guests of a network game yet: whether a car is loaded.

## Hit box
The guns stand off the middle of their plate. `bIsAroundWeapon` in `M_CollisionSettings` of the pit defense component puts the hit box around
the gun, 3 m to each side at most. It is off for all other buildings.

## Moving parts
`URailGunMotionComponent` on the turret plays named motions ("Fire", "Reload") on parts it finds by tag, on the turret or the building.
A part stays where its last motion left it. `LoadingPosition` turns the turret to its loading place and back.
Parts of the building that belong to the gun hang on the component `Howitzer`: it is hidden while the building goes up.
Hide parts with `bHiddenInGame` only, the building uses the visible flag itself.

## Emblems
Use a copy of `MI_Emblem_DirectorOfShield` with the five wind and wrinkle values at 0: the shared one is a waving banner.
The emblem fills only x 478-1062, y 127-898 of the 1536 x 1024 picture; cut the mesh along `EMBLEM_PX`.

## Colours
The kit's wall and concrete materials (`MI_ShieldRail_ShedCamo`, `MI_ShieldRail_ShedConcrete`) add a reddish sand layer and a metal shine:
brown camo turns red like the Forge's, concrete turns pink. Own materials here set `SandStrength` and `Metallic_Multiplier` to 0;
the parents stay as they are. (Since 2026-12-29 the materials here have the parent `M_RailMag_Paint` instead, see *Look* below.) After importing any mesh again run `ue_finish.py`: it puts `MI_RailDefense_Concrete` back on.
Judge colours in neutral light with `ue_pictures.py`; the menu picture scene has a deep yellow sun.

## Files
- Models and scripts: `_AssetSource/ShieldRail/Defenses/<name>/`, `CONTRACT.md` (axes, car lane), `rail_bp.py` (shared Blueprint steps), `ue_rows.py`.
- Assets: `.../RusBuildings/RailDefenses/<name>/`.
- Numbers: `ShieldRailWeaponData.h`, `DeveloperSettings.h` and `ShieldRailSettings.cpp` (prices).

## Texts and pictures
- `ue_menu_rows.py`: names, texts and pictures in the Depot menu (`DT_ShieldRailTrainingOptions`).
- `ue_rows.py`: four rows in `DT_Items`, three in `WeaponUI_Data` (the B-4 uses the row of its pit). The three weapon pictures are those of existing weapons; own pictures are not rendered yet.
- The shared editor holds both tables open, so only it can save them. Ask the owner before saving through it.

## Tests
- `_AssetSource/ShieldRail/Defenses/ue_check.py`: loads all four buildings and checks parts, turret class and start-up wiring; changes nothing.
- `Source/Tools/ShieldRail/run_shield_rail_tests.ps1`: rules, spur, motions, weapon numbers.
- `Source/Tools/SkirmishAI/run_skirmish_ai.ps1 -Suite ShieldRailPlayer -RailGuns`: a match that builds all four; each must get two loads and fire two magazines.

## Look (2026-12-29)

Materials, edge data and how to rebuild: see *Look* in [ShieldRailMagazine](ShieldRailMagazine.md). Run its three steps after `ue_finish.py` or any import. Here:

- `*_Camo` is the camouflage on concrete, `*_CamoArmor` the one on steel (welded plates, chips down to metal). `MI_RailTurret180_Cradle` is armour too.
- `MI_RailTurret180_Guns` is bare gun steel. It no longer uses the veteran paint of the IS-3 (grey, white, yellow and red).
- The gun of the 203 mm mound (`MI_B4_*_Shield`) and the launcher (`MI_KatyushaTurret_BM13`) have maps of their own from `bakes.py`: steel barrel, breech and rails,
  worn camouflage elsewhere. The B-4 also got a normal map. The shared materials of the B-4 and the BM-13 were not changed.
- `M_RailDefense_Steel` (`deck.hlsl`, numbers in `STEELS`) is bare steel with few, large rust patches. Its instances: `MI_KatyushaTurret_Rails_NoEdges` (the launcher's rails,
  bright where the rocket slides), `MI_KatyushaTurret_Floor` and `MI_BarrelThrower_Floor` (steel slot of `SM_KatyushaTurret_Platform` and `SM_BarrelThrower_Frame`).
  On the plate itself, found by its height `DeckZ` in mesh axes, `T_*_Floor_M` from `floors.py` adds rust areas, crew paths and the polished ring. `MI_ShieldRail_Steel` was not changed.
  The other parts in that slot (axle heads, winch pads, launcher pads, shields, ladders) get a branch of their own in the shader, switched on with `Parts`: dark painted plates with
  welds and bolts (`PartTiling`), rust and bare steel along the edges, and metal rubbed bare round the axle at height `AxleZ`. They are in one slot with the floor, so they cannot have
  a separate instance. The edges need the edge data of the two meshes (`ue_edges.py`), so run it again after an import. Do not lighten `Steel` or lower `Metal` of the floors: they turn into pale concrete.
- The rockets wear `M_KatyushaRocket` (`rocket.hlsl`, pictures from `rocket.py`): `MI_KatyushaTurret_Rocket` on the single rocket, a random tone per instance;
  `MI_KatyushaTurret_RocketSet` on the eight in one mesh, a tone by their place (limits in `rocket.hlsl`, they follow the rails' spacing). The master also allows Niagara meshes, because the
  projectile shows the rocket that way. The load on the railway car keeps the gun's atlas, with the same painted rocket but one tone.
- Floor and shell racks of the 203 mm mound are shared pit meshes with the engine's sample pine. `Rus_Turret_RailB4Mound` gives its own components
  `MI_B4Mound_Floor` and `MI_B4Mound_Rack` (material overrides, boards from `planks.py`, set by the step `override` of `ue_look.py`). After
  `B4Mound/ue_bp.py` has made the turret again, run that step again. The normal B-4 pit keeps the pine.
