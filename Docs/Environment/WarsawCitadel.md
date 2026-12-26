# Warsaw Citadel

The star fort of `Ger_Warschau`, the goal of the mission: brick curtains with stone quoins, an earth bank behind the parapet, war
damage, Harvest repairs in concrete, steel and timber. Contract: `Source/Docs/Campaign/WarsawBuild.md`, section 5.

## Parts

| What | Where |
|---|---|
| Blueprints `BP_WAR_CIT_*`, meshes, materials, textures | `/Game/RTS_Survival/Blueprints/Environment/Warsaw/Citadel/` |
| C++ `AWarsawCitadelWall`, `AWarsawCitadelOpening` | `Source/RTS_Survival/Environment/Warsaw/Citadel/` |
| Import, placement, tests | `Source/Tools/WarsawMap/citadel/` |
| Models and generators | `CustomMapItems/Environment/WarsawCitadel/` in the Blender projects folder |
| Placement (70 actors, prefix `WAR_CIT_`) | `Saved/Warsaw/citadel/placement.json` |

The ring is 40 pieces, 489 m long, all at the fixed height 1200. The wall body reaches 3.15 m out of the layout's wall line and 5.45 m
into the court. Inside: inner wall with an open gateway of 12 m, barracks, three gun pits, watch posts, sandbags, wire.

## Openings

`AWarsawCitadelOpening` implements `IWarsawStateful`. State 0 is shut, state 1 is open for good.

| Actor (tag) | Opens by | Clear width | State 1 looks like |
|---|---|---|---|
| `BP_WAR_CIT_MainGate` (`WAR_MainGate`) | normal damage (health 14000) or the mission | 14 m (at least 10 m free after the break) | one door flat in the court, one on its hinge, the beam hangs down outside |
| `BP_WAR_CIT_SecondWay` (`WAR_SecondWay`) | the mission only | about 9 m | a hole in the wall, bricks and wall pieces in a fan on both sides |

- `SetWarsawState(1, true)` shows the end at once, without effects or sound. A call with the state it already has does nothing.
- `SetDoorsOpen(bOpen, bInstant)` swings the gate leaves for Harvest's own vehicles. The state stays 0, but while the doors stand open
  the way is open to **everybody**.
- `GetIsPassable()` and `OnOpeningOpened` tell others when units can drive through.

### The moment of the break (not in the instant form)

1. At 0 s: dust clouds over the whole opening, the explosion sound, a camera shake (only when the opening is on screen).
2. After `SwapDelaySeconds` (0.35 s) the shut look goes, inside the dust. Brick pieces fly from the wall. The gate leaves
   throw no pieces (they fell in one lumpy row across the way); the stones there come from the dust effects.
   At the second way the masonry also sinks for 1.6 s.
3. The wreckage and the blast mark appear with the change. The way is passable after 0.35 s (gate) or 1.95 s (second way).

Everything is set in the two Blueprints (`Bursts`, `Sounds`, `BreakShakeStrength`). The blast mark is a decal component: our atlas
`T_WAR_CIT_Scorch_*` (`make_scorch.py`) in Berlin's rubble decal material. The meshes of the openings take no decals.

## Walls

Walls have health and take shell holes, but they never open: at zero health they stay, stay solid and keep their holes. They have no
breach component on purpose. Each piece blocks navigation with boxes; the two openings switch one box of their own.
The rubble in the openings is not in the navmesh and only partly solid. `validate_citadel.py` fails when a piece in the lane (10.2 m in
the gate, 8.4 m in the second way) is higher than 15 cm.

## Look

Dirt is vertex colour: red = soot, green = brick or stone, blue = dust. Harvest parts and earth use the brewery glaze, which shows soot
much weaker than the ruin brick: give it values of 0.6 to 0.95 for something dark. `preview.py` uses the formulas of both materials.

## Rules for the map

- The ground under the wall line and the court must stay at 1200. Build navigation after placing.
- Guns stand on the actors with the tag `WAR_CIT_GunSpot`. The pits come without guns.
- The model names and shows nothing of the real prison or its memorials. Keep it that way.

## Change something

1. Edit `gen_citadel.py`, run `go.sh`, then `validate_citadel.py` (last line `OK`).
2. `make_placement.py` writes the placement and checks that the ring is closed.
3. `run_locked.py ue citadel -- sh Source/Tools/WarsawMap/citadel/ue.sh <log>`: last line `RESULT OK`.
4. `cit_test.sh <log>` in the `ue` slot tests states, health, holes and navigation; with `CIT_PICS=1` in the `gpu` slot it takes pictures of both
   breaches (before, during, after); `CIT_MAP=<map>` adds pictures of that map, which it never saves. `chain.sh` runs all steps.
5. On the real map: `gpu_pictures.sh` (both breaches, `gpu` slot) and `drive_test.sh` (Tiger and Panzer IV through both ways, `ue` slot).
   The project builds the navigation again after every load of a map in the editor. Start a game only when that has ended, or units stand still.
