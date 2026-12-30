# Gun Works and Guards House

Built 2026-12-30. Two buildings the Depot menu of Shield (Rails) lacked: one for artillery and assault guns, one for the elite
infantry. Not played by the owner yet. Prices, times, sounds and smoke are proposals.

| Building | Needs | Price | Trains |
|---|---|---|---|
| Gun Works | Factory | 700 Radixite, 450 metal, 45 s | 120 mm mortar, BS-3, M-30, ML-20*, B-4*; BM-13, KV-2*, ISU-152*, ISU-130* |
| Guards House | Research centre | 600 Radixite, 300 metal, 40 s | Armoured Mosin, Guards PTRS, Red Hammer PTRS, Hazmat Bazooka, Tucha-12T, Kvarc-77, Cortex Officer |

\* Also needs the research centre. The barracks got the Maxim. The repair bay and the med bay moved to a new tab, Support.

**Not sold:** SU-152 (no Blueprint), KS-30 (its entry spawns the M-30) and Ghosts of Stalingrad (its entry spawns the Okhotnik
squad). Test `RTS.ShieldRail.Works.Units` finds units that cannot be spawned, not entries that spawn another unit.

## What moves

| Loop | Runs | Parts |
|---|---|---|
| Gun Works `LoopFans`, 8 s | always | Roof fans |
| Gun Works `LoopMachines`, 24 s | while it trains | Steam hammer (a blow every 2 s), lathe with a barrel, flywheel, gantry crane |
| Guards House `LoopIdle`, 16 s | always | Radar, fans, searchlights, banners |
| Guards House `LoopDrill`, 12 s | while it trains | Radixite engine with three rings, targets that fall, gate |

A loop is a mesh with a vertex animation texture. The tag `VatLoop` lets the building start it; `VatWork` as well leaves it to
`UShieldRailWorksComponent`, which stops it where it is and goes on from there. The sound of the work is as long as the loop
and starts at the same moment, so each blow of the hammer is heard when it falls. A cut track stops the machines.

## Parts

| File | Does |
|---|---|
| `Buildings/ShieldRail/Works/ShieldRailWorksComponent` | Machines, sound, smoke and light; leaves the wreck |
| `.../ShieldRailWorksSettings` | All of that per building. Project Settings > RTS Shield Rail Works |
| `.../ShieldRailWorksClock` | Stops and starts a loop without a jump |
| `.../ShieldRailWorksWreck` | Ruins for 40 s, or until something is built there |
| `Player/ShieldRailMenus` | What they sell and need |

## Models and material (`_AssetSource/ShieldRail/Works/`)

1. `tiles.py` makes the normal maps, roughness and height of brick, corrugated iron, rivets, tread plate, timber and cast iron.
2. `build_gun_works.py`, `build_guards_house.py` (Blender, with `works_kit.py`) make the models, wrecks, loops and collision.
   `look.sh` takes quick pictures.
3. `ue_works.py` (through `ue.sh`) makes the textures, `M_ShieldWorks`, its instances and the meshes.
4. `mix_sounds.py`, then `ue_sounds.py` with `SOUNDS=import`. All sounds are mixed from sounds of the project.
5. `ue_works_bp.py` makes the Blueprints: `UECP=" " CFG=DebugGame sh ue.sh ue_works_bp.py`.
6. `render_menu_pictures.sh`, `../depot_portraits.py`, `ue_menu_rows.py`: pictures and texts of the menus.
7. `shots.sh <folder> <views>` takes pictures in Unreal in neutral light.

`palette.py` has the paints. A vertex colour picks one, so one draw call can have many colours, each with its own roughness,
bare metal at the edges, rust and dust. Metal shows only where paint is gone; painted steel is not metallic.

## Tests

- Rules: `RTS.ShieldRail.Works` (clock, menus, units, assets).
- Match: `Tools/SkirmishAI/run_skirmish_ai.ps1 -Suite ShieldRailPlayer -RailWorks`. Both buildings train; the machines have to
  run then and only then; both have to leave a wreck. `-RailShots <folder>` takes pictures. `-SilentAudio` works the sound out
  without playing it, so that the log shows whether it runs (`heard=1`).
- The match test stops on a sold unit that cannot spawn. `-RailMayMissUnits Train_Tank_A+...` allows names; none needs it now.
- `UShieldRailSettings::ExtraVehicles` adds the five half-tracks to the spawn list for the match, only where the spawner's
  Blueprint does not list them.

## Not there yet

- The enemy AI and co-op do not build them.
- The info panel reads `DT_Items`; the rows of the rail buildings come from `UI/DT_ShieldRailItems` and are added in memory
  at match start. Change them in `../ue_item_rows.py`, then run `../ue_item_table.py`.

## BM-13

Its launcher and exhaust hung twice as far out as they should, since the truck was made: the socket on the hull and the
Blueprint both had the offset. `ue_fix_bm13.py` set the offset in `Rus_ArmoredCar_BM13` to zero. This also moves the launcher
of the Forge version and of the enemy's BM-13 onto the truck.
