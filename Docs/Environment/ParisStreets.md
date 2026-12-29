# Paris streets and the last metro station

Street furniture for `Coop_Paris` and the station of the Burrowers bonus. One atlas, one material slot, no ticking, Nanite off.

Assets: `/Game/RTS_Survival/Blueprints/Environment/Paris/Streets/`
Models: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisStreets/`
Scripts: `Source/Tools/ParisMap/streets/`

## Pieces
| Group | Blueprints (`BP_Paris_...`) | Crushed by |
|---|---|---|
| Lamps | `LampCluster`, `LampCluster_Fallen`, `LampSingle`, `LampSingle_Bent` | any vehicle |
| Seats and small things | `Bench`, `Bench_Broken`, `CafeSet`, `CafeSet_Tumbled`, `BollardChain`, `BollardChain_Broken`, `AwningFrame`, `AdHoarding`, `AdPanelWall_A`, `AdPanelWall_B` | any vehicle |
| Larger things | `AdColumn`, `AdColumn_Fallen`, `Kiosk`, `Kiosk_Burnt`, `Fountain`, `TramStop`, `TreeDead`, `TreeStump`, `MetroEntrance`, `MetroEntrance_Broken` | medium and heavy |
| Cover | `CarSaloon`, `CarSmall`, `CarVan`, `PavingBarricade`, `PavingBarricade_Short` | medium and heavy |
| Cover | `BusFallen` | heavy |

- Light props are children of `BP_BerlinFurniture_Base`, cover pieces of `BP_BerlinCover_Base` (sockets on the mesh). No own graphs.
- Health, crush rule, cover sockets, spacing and places: `streets_table.py`. After a change run `run_script.sh streets_import.py`, then `make_kit_table.py`.
- `Saved/Paris/streets/kit_table.json` tells the terrain generator what goes where. Place actors, not mesh instances. Cover pieces must be on the map before play: the cover system reads their sockets once at map start.

## Station
`BP_ParisMetroStation` (C++ `AParisMetroStation`), on the river bed against the south quay wall, open towards +X.

| Call | Does |
|---|---|
| `SetOpened(bool)` | pulls the barricade aside in 2.6 s, frees the way, lamp from amber to green, sound. Local: call it on both machines. Repeats do nothing. |
| `GetIsOpened()` | state |
| `GetRescueExitLocation()` | clear ground in front, 10.5 m from the centre |
| `GetRescueInsideLocation()` | behind the barricade, reachable once opened |

The inside is for infantry only. The actor ticks only while the barricade moves. It cannot be destroyed.

## Changing a model
1. Edit `generate_streets.py` or `generate_station.py`, run `gen.sh streets [Name]` or `gen.sh station`, look with `prev.sh`, run `validate_fbx.py`.
2. Give the mesh a new suffix in `revision.json` (`{"SM_Paris_Bench": "_r2"}`); an FBX is never imported over an existing mesh.
   Exception for a change of UVs only: `../ruinlook/kiosk_import.py` (burnt kiosk) replaces in place and saves only if bounds, slots, hulls, navigation and every LOD are the same.
3. `run_script.sh streets_import.py` (it builds the Blueprints as well). It uses the Development editor, because a DLL without `AParisMetroStation` cannot save the station.
4. The atlas stays fully loaded (`Never Stream`, 11 MB), so posters and signs are never blurred.
5. Atlas: `compose_atlas.py`, then the import with `STREETS_FORCE=1`.

Test: `test.sh logic furniture`, `test.sh logic cover`, `test.sh logic station` (crushing, cover, station access), `test.sh pics furniture|station` (pictures from the game camera).
