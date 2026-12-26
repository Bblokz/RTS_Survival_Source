# Paris: the destroyed Eiffel Tower

Landmark of Coop_Paris, built 2026-12-24. The stump stands on the south bank; the upper tower lies over the dry Seine and is
the southern crossing for heavy tanks. Not destructible. Mission text: [ParisCoopMission.md](../Campaign/ParisCoopMission.md).

## Assets (`/Game/RTS_Survival/Blueprints/Environment/Paris/Tower/`)

| Blueprint | At (cm) | Meshes |
|---|---|---|
| `BP_ParisTower_Stump` | (-8300, -5000, 0) | `LegNE`, `LegNW` (buckled), `LegSE`, `LegSW`, `Arches`, `Floor`, `Hanging` |
| `BP_ParisTower_Wreck` | (2950, -4100, 0) | `DeckA`, `DeckB` (the lane), `WreckA`, `WreckB` (side lattice), `Top` |
| `BP_ParisTower_GirderA`, `_GirderB`, `_Tangle`, `_Plates`, `_LiftCabin`, `_SpiralStair` | loose props | one mesh each |

- Placement: `Saved/Paris/tower/placement.json`. Stump and wreck use `ground: false` with z 0, because the wreck's pivot is
  over the river bed. Yaw is always 0.
- Materials: four instances (iron, rust, soot, plates) of `M_ParisTower_Iron`, and `MI_A4_Granite` for the feet. The project's
  small rust material repeats every 2 m, which looked like camouflage on pieces this large. The new master mixes rust, soot and
  ash in patches of 3 to 10 m, darkens each bar below its upper joint and uses only two small textures the game already had
  (1K sheet, 512 noise). Tune it with `Bias` (rust, soot, streaks), `AshAmount`, `Paint`, `RustDark`, `RustLight`, `Soot`.
- Vertex colour: R rust, G soot, B tone of the part, A height inside a steep face (start of the streaks).
- Every mesh has LOD1 and LOD2 made in Blender by leaving out lacing bars. Automatic reduction tears lattice apart. Nanite is off.

## Shape and sizes

- Scale 0.6 of the real tower: base 75 m, first floor at 33 m, torn stubs to about 38 m.
- The hole in the first floor is free for 30 m around the middle, for the two film shots that look straight down.
- The game camera sees the last fight through that hole. With the pivot on the heart (-8300, -5000), 30 m arm and 70 degrees
  down, the camera hangs just under the floor and the 25 m ground circle is free in every direction. At the widest zoom (52 m)
  77 to 100% of it is free. Zoomed out and also tilted fully (52 degrees) the floor hides more than half in most directions.
  A search of the game code found no system that fades high things near the camera.
- The spine is the layout's `wreck_deck`, 146 m. The lane is the first 97 m of it (to x 5300, the north quay road), as drawn in
  the layout. North of a 10 m gap for the road, the tower is narrower than a lane, so the last 39 m is a solid piece that
  vehicles drive around.
- The deck sags to -1.46 m at 49 m along the spine, where the side lattice is broken. The infantry strip passes under it with
  about 2.9 m of headroom.

## Collision and navigation

- `DeckA/B`: convex slabs, profile `GroundNoBuilding`, so units and the cursor treat them as ground.
- Side lattice: kerbs up to 1.15 m above the lane, `BlockAll`. Shells and sight pass through the lattice above them.
- Legs: one box per masonry foot, 15 x 15 x 2.4 m. The iron above has no collision, and neither do arches, floor and
  hanging girders, so nothing over the mother nest catches the cursor, the camera or shells.

## Rebuild

1. `Blender5.0.exe -b --factory-startup --python generate_paris_tower.py -- --export` in
   `CustomMapItems/Environment/ParisTower`, then `validate_paris_tower.py`. `check_hole.py` measures the hole,
   `check_view.py` how much of the heart's circle the game camera sees, and
   `preview_paris_tower.py` renders the game and film cameras.
2. `sh Source/Tools/ParisMap/tower/run_ue.sh D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/tower/tower_import.py`
   (`PT_STAGES=inst` = only the colours; `PT_RHI=-AllowCommandletRendering` also reports shader errors)
3. Test in a throwaway editor (`editor.sh ue` or `editor.sh gpu`), driven through `paris_cmd.py`: `tower_test.py` checks paths
   and deck on a test bench, `tower_map_shots.py` takes the game and film pictures on `Coop_Paris` without saving it.
