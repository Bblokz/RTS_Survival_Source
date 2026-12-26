# Paris catacomb entrances and containment stations

Three sealed shafts of the Director of Harvest and the sedative plant round the three crowns of Coop_Paris.
Assets: `/Game/RTS_Survival/Blueprints/Environment/Paris/Catacombs/`. C++: `RTS_Survival/Environment/ParisCatacombs/`.

## The two calls

Call both on every player's machine. The actors send nothing over the network. Repeating a call does nothing.

| Blueprint | Call | What happens |
|---|---|---|
| `BP_ParisCatacomb_Quarry` / `_Street` / `_Pavilion` | `SetBurst(bool)` | swaps the sealed for the burst mesh, with dust and a blast sound |
| `BP_ParisStation_Tower` / `_Arc` / `_Invalides` | `SetRunning(bool)` | lamps, gauges, beacon, lights and pump sound on or off |

- `GetNestTransform()` gives the spot for the nest: middle of the opening, street level.
- A call before BeginPlay sets the state silently. `bStartsBurst` and `bStartsRunning` set the state at map start.

| Crown | Station | Entrance (nest) |
|---|---|---|
| Tower | cooler, two upright tanks | `Quarry`: shaft with a broken headframe, at (-9000, -10300) |
| Arc | grain silo, lying tank | `Street`: fallen-in avenue, at (16200, -2700) |
| Invalides | rack of drip bottles, lying tank | `Pavilion`: old stair pavilion, at (-16200, 1600) |

## Rules

- **Opening:** a burst entrance keeps a circle of 4 m radius free from street level up. The nest fills it.
- **Pit:** the landscape lies 6 m lower within 580 cm of the entrance. The mesh covers the edge out to about 7 m.
- **Circle:** nothing stands within 12 m of a crown.
- **Direction:** the front of every mesh is -X. On the map entrances and station parts look east, to the game camera (yaw -90).
- **Navigation:** only hidden boxes count, never the meshes. Both states of an entrance share the same boxes, so a burst costs no rebuild.
- **Loose pieces:** `BP_ParisCata_Sandbags`, `_Drums`, `_Pipe`, `_PipeValve`, `_PipeDive`, `_PipeBlock`, `_Marker`. Every tank crushes them;
  shots destroy them. Infantry walks round, or through the gaps where the pipe goes underground. The arrows on the markers point to the shaft.
- **Material:** `M_ParisCatacombs`, parameter `Running` = custom primitive data slot 0. The alpha of the colour texture marks lamps (1) and the blinking beacon (0.5).

## Building it again

Sources: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisCatacombs/`. Tools: `Source/Tools/ParisMap/catacombs/`.

1. `python compose_textures.py`, `python cata_layout.py` (positions and clearances), Blender 4.0: `generate.py`, then `validate.py`.
2. `round.sh`: import, Blueprints, pictures. It waits while another editor holds the files. A changed mesh deletes and remakes the Blueprints,
   so nobody may save Coop_Paris meanwhile.
3. `python write_placement.py`; the terrain package places `Saved/Paris/catacombs/placement.json` and runs `place.py`.
4. Checks: `cata_play_test.py` (both calls, crush, damage), `cata_shots.py` (pictures from the game camera).
