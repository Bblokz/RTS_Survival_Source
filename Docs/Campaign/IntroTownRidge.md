# Ger_IntroMission ridge town (2026-11-27)

User request: a long, low ridge along the map edge with a small German town of the sanded ruins on it, one sanded-in
StuG (the scavengable buried one), existing decals, stones, craters and paths, so it reads as a real small town.
Two adversarial review rounds were run on in-game shots and their fixes applied.

## Where

The left (-Y) map edge, south of the plain in front of the Soviet gate. The ridge runs along X from about -14300 to
7700, crest y -22600..-19000, about 6.5 m above the plain. The convoy road cut (x -7300..-4300) is left exactly as it
was (the generator asserts zero height change there), so the town has a west half (towards the farm) and an east half.

- **East half:** Wehe + Gerippe facing each other across the street, a small square north of the street at
  (1500,-20500) with a dusty old car, Sattelbruch, then Kakteenhaus + Schieflage as the far pair.
- **West half:** Mauergarten, a second Schieflage (turned 266 deg so another side shows) and a second Kakteenhaus.
- Wehe, Gerippe and Mauergarten are the ruins that were already on the map, moved; the others are `TOWN_House_*`.
- **StuG:** `TOWN_StuG` (BP_BuriedArmour_StuGIII) at (-1950,-21450), the head of the east street, facing the road gap.
- **Paths:** two-track splines `TOWN_Path_EastLane` / `WestLane` (ramp up from the convoy road and along the street)
  and `FarmLane` (west half down to the farm).
- **Dressing:** crest rocks only between and beyond the house groups, rubble heaps at the walls, small flank stones,
  7 placed crater sticks plus 3 on the plain, one telegraph line on the north verge, backyard fences varied per house.
- **Edges:** `TOWN_Edge_West` / `TOWN_Edge_East` blockers (copies of TopBlocker) keep units from walking off the map
  over the ridge.

## Tools (`Source/Tools/IntroMission/town/`)

- `town_terrain_gen.py` (offline numpy): heights + paint for region (350,75)-(600,215), house/StuG/crater/stone plan
  into `Saved/IntroTown/town_plan.json`. Checks: corridor, rim and border unchanged.
- `town_build.py` (exec in a throwaway rendering editor after `rear/rear_lib.py`): re-runnable `step_*` functions, each
  clears its own `TOWN_*` actors (outliner folder `IntroTown/`). `build_all()` runs everything.
- `town_nav_check.py`: every nav agent reaches both tops, the street end, the StuG and the farm lane; no path off the
  map over the ridge. Result at save time: `NAV FAILS 0`.
- `town_ingame_shots.py`: ortho top view + PIE gameplay-camera shots into `Saved/IntroTown/shots/`.
- `town_save.py`: refuses if the umap changed on disk since load or PIE runs, rebuilds nav, saves.
- Backup of the map before the town: `Saved/IntroTown/backup/Ger_IntroMission_before_town.umap`.

## Traps

- This landscape bakes material position offset into collision: saving from a `-nullrhi` editor crashes, and
  `-nullrhi` `spawn_actor_from_class` crashes too (viewport placement divides by zero). Use a rendering editor.
- The dirt scatter decals (`MI_Decal_Dirt_Scatter_0*`) and the Megascans arid debris decal read blue-grey on this sand;
  the footpath spline reads as a bright yellow strip. None are used here.
- The buried StuG BP brings its own drift mesh: sinking the actor shows the drift as a pit wall.
- `DestructibleSplineActor` has no `rerun_construction_scripts` in Python; an in-place `set_actor_location` reruns it.
- The old car takes its paint from custom primitive data 8-10 (wear 11).

## Not done (review items left)

- The house pads still show fairly straight drift edges in the top view; feathering them needs a terrain regen.
- No worn surface between the two-track ruts (the two-track material is ruts only).
- No marked gate where the convoy road cuts the ridge (rocks there would narrow the convoy corridor).
- No crop garden plots behind the houses.
