# German flak half-track dig-in wall

The four German flak half-tracks (SdKfz 7 Flakvierling, SdKfz 7 Flak 36, SdKfz 7 searchlight truck and SdKfz 9 37 mm)
dig in behind a chamfered octagon of German camo sandbags around the whole truck. The design was picked from a concept
round of six options on 2026-12-01 (`Docs/Concepts/FlakTruckDigIn/v01`, option D). Before this the trucks used
`BP_DiginWall_GerLight`, which covered only part of the truck.

| | |
|---|---|
| Dig-in type | `EDigInType::GerFlakTruckRingWall`: 900 HP and 14 s to build, the same as the GAZ-MM ring (`AATruckRingDigInWallHealth`, `AATruckRingDigInWallBuildingTime`) |
| Wall Blueprints | `BP_DiginWall_GerFlakTruck_Sdkfz7Flak` (the three SdKfz 7 trucks), `BP_DiginWall_GerFlakTruck_Sdkfz9` (wider ring) |
| Meshes | `Meshes/Props/SandBags/TankWalls/GerFlakTruck/SM_GerDigIn_<Hull>_Wall{,At66,At33}`, material `M_GerSandBagScaffold_Atlas` (one slot: `ADigInWall` swaps slot 0 for the construction material) |
| Size | 2 rows, 7 courses (125 cm). SdKfz 7: 10.8 x 6.0 m. SdKfz 9: 10.8 x 7.2 m. The 33 % mesh is 2 courses lower and breached |
| Placement | The truck's DigIn component spawns the wall at the actor origin: offset 0, scale 1 |
| Collision | One box per wall run (8, yawed), simple used as complex |

Sources: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/FlakTruckDigIn` (`generate_flaktruck_digin_walls.py`
builds the meshes and `Exports/flaktruck_digin_layout.json`; `preview_flaktruck_digin_walls.py` renders previews;
`Concepts/` holds the concept round). The Unreal import job is
`Saved/AgentScripts/FlakTruckDigIn/job_digin_wall.py`. Until the editor is rebuilt with `GerFlakTruckRingWall`, it
sets `RusAATruckRingWall`, which has the same values.
