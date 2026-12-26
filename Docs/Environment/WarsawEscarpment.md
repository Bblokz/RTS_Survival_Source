# Warsaw: escarpment, Praga and palm house (package `Escarpment`)

The 12 m slope between the river town and the upper city on `Ger_Warschau`, its stairs and ramps, and the standing buildings of Praga.
Assets: `/Game/RTS_Survival/Blueprints/Environment/Warsaw/Escarpment/`. Map labels: `WAR_ESC_*`.

## Where things are

| What | Where |
|---|---|
| Geometry of the slope, stairs, ramps, zoo pits | `Source/Tools/WarsawMap/escarpment/esc_line.py` (the only source; terrain and models both read it) |
| Which module stands where, nav boxes, goods yard | `esc_plan.py` writes `Saved/Warsaw/escarpment/placement.json`, `nav_line.json`, `plan.png` and checks overlaps |
| Models | `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawEscarpment/gen_*.py`, `meshes.json` |
| Import and Blueprints | `sh cmdlet.sh ue_build.py build` (`ESC_STAGES`, `ESC_ONLY` pick parts) |
| Test and pictures on the real map, never saved | `esc_test.sh`, `esc_shots.sh`; `check_ramps.py`, `check_zoo.py` and (Blender) `check_hulls.py` need no editor |

Order after a change of the line: `esc_line.py` -> terrain heights -> `gen_*.py` -> `ue_build.py` -> `esc_plan.py` -> placement import.

## Pieces

- **Slope** `BP_WAR_Esc_S01..S31`: 31 pieces made for their place, from `gen_slope.py` (`pieces.json` tells `esc_plan.py` where they go).
  A viaduct wall with dark arches carries the upper street and its broken parapet; below it stepped side walls, terrace walls that follow the
  slope, and in every second bay a gully or slide that fans out on the lower street. Lamps and trees along the top every 8 m.
  Behind the parapet lies a broken slab path, 3 m wide, whose edges sink into the ground. It needs the street at height 1200 from 2 m behind the wall:
  `raise_area.py` writes the polygons for the terrain package.
  Colour goes from the light street through the darker slope to the damp foot: that is what makes the drop readable from above.
  Pivot at the piece's place on the foot line, no rotation. A piece never repeats elsewhere; after a change of the line run `gen_slope.py` again.
- **Spurs**: flank A/B, front, turret A/B. The walls face out of the spur.
- **Stairs** at x -10300, -1500, 8200. The south one turns north at its foot, behind the wall of the power station.
- **Ramps** `BP_WAR_Ramp_Karowa / Mostowa / Ksiazeca`: decks 8 to 10 cm above the carved ground, walls 1.4 m thick on the step. The paving is a mesh of its own (`SM_WAR_Deck_*`). Its stone is `MI_WAR_Esc_Setts`: warm dark grey close to the avenue, no single dark spots, because spots show the repetition from the game camera.
- **Praga**: `BP_WAR_Florian_Church`, `BP_WAR_PragaStation` (shell holes, never collapse), `BP_WAR_Zoo_1..7`.
  Their stone is `MI_WAR_Esc_StoneOld`; soot under the ledges and dirt at the foot are vertex colours from `gen_praga.py`. The ramps keep the paler `MI_WAR_Esc_Stone`; its dust colour makes up about 40 % of what is seen, so a small change of it hardly shows.
- **Goods yard**: sheds, ramp, tower and car bodies are existing meshes in one closed box each. `gen_goods.py` makes the worn tracks
  (`BP_WAR_Goods_Track_*`, on the rail lines of the package Vault, no collision), two coal heaps and the signal bridge, which closes only its two posts.
  The points, the switch hut and the 30 m of track in the target itself belong to `BP_WAR_RailJunction` of Vault.
- **Palm house** `BP_WAR_PalmHouse`, tag `WAR_PalmHouse`: state 0 dark, 1 lit (`AWarsawPalmHouse`, `IWarsawStateful`). Lamps: `PALM_LAMP` in `ue_build.py`, 60 cd in the colour of the pockets; stronger ones burn the pale floor out to white. The state only shows in a running game; for an editor picture switch the parts with the tag `WarsawLit` on directly (`esc_shots.py`, `palm`). What carries the
  component tag `WarsawLit` shows only when lit, `WarsawDark` only when dark. `Bed_01..06` are free places for beds.

## Navigation

`BP_WAR_Esc_NavLine` holds every nav box of the slope in map coordinates. `NavArea_RTSVehicleBlocked` closes the slope for tanks,
`BP_NavArea_WAR_InfantryOnly` keeps the stairs normal ground for infantry and closed for tanks. The same area runs along both parapets of
every ramp and holds tanks to the middle: the heavy navmesh has a radius of 2 m, a Tiger's half diagonal is 3.7 m, and without the margin it
climbs the broken parapet on the inside of Karowa's bends. Two tanks that meet on a ramp have about 5 m for their centres.
One Null box closes the dead end outside the last flight of the south stair, where a soldier could slip past the pier.
Do not add nav boxes on the slope elsewhere. Everything units stand on has the profile `GroundNoBuilding`: movement traces `Landscape`.

## Tanks that turn on the spot at a corner

The engine counts a path point as reached only when its height is within 1.05 half heights of the vehicle's "feet", and those lie one half height
below our vehicles' origin. That leaves 3.6 cm for a Tiger, while the navmesh lies up to 23 cm above the ground. `UWarsawPathHeightSubsystem`
(`Source/RTS_Survival/Environment/Warsaw/Driving/`) allows 25 cm more, on this map only. Switch: `rts.Warsaw.PathPointHeightToleranceCm`, 0 = engine rule.
Measurements: `Saved/Warsaw/escarpment/height_test.md`; test on the real map: `ESC_PROOF=roads` (ramps, wide ford, barge bridge, slipway) and `ESC_PROOF=convoy` (both convoy roads), each switch 0 against `ESC_VALUE` (25), Tiger and Panzer IV, with `esc_test.sh` (`esc_height.py`). These two take the mission director out in memory, so no enemy disturbs the drive.

## Traps

- `esc_plan.py` writes `placement.json` as soon as every Blueprint exists, otherwise `placement_next.json`. The terrain agent may read it at any time.
- A trial map must lie under `/Game`: the editor crashes when it opens a map from `/Temp`.
- `ramp_at()` returns its heading in **radians**, `frame()` its yaw in **degrees**.
- Targowa street cuts the north-east corner of the zoo: no pit beyond its kerb.
- `set_lods_with_notification(mesh, options, False)` sets the LODs up but never builds them; `set_lods` does.
- `Ger_Warschau` belongs to the terrain package. Deliver through `placement.json`; never save the map from here.
