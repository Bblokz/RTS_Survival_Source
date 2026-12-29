# Warsaw living city and atmosphere

Small things of the upper city that still move and sound, and the smoke, fires and birds of the whole of `Ger_Warschau`.
The river bed, the island, Praga's bank and the Citadel have their own set (`LivingRiver`).

Assets: `/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/` (`BP_WAR_LCT_*`, `Atmosphere/`). Labels: `WAR_LCT_*`, `WAR_ATM_*`.

| Object | Where and why | Motion | Dies by |
|---|---|---|---|
| `FoodBell` | each pocket: an 88 mm shell case on a gallows, rung when there is soup | swings, once the pocket has joined | tank, fire |
| `Flywheel` | power station: the last steam engine | turns, double speed and a turbine run-up when joined | heavy tank, fire |
| `SteamValve` | power station: a leaking pipe | wheel trembles, steam; tightened when joined | tank, fire |
| `Chimney`, `ChimneyBrewery` | brewery and power station chimneys | no smoke hungry, grey joined, black fallen; the brewery whistles once | - |
| `StackWind` | power station | wind in the stacks (sound only) | - |
| `ArmbandLine`, `WashingLine` | between two houses that face each other | cloth; a line inside a pocket's yard is torn down when that pocket falls (on this map none hangs inside one) | its house |
| `WashingYard`, `SoupKitchen` | back yards; a kitchen in Praga with its queue of bowls | cloth; ladle, lid, steam | tank, fire |
| `GrainHoist` | wall of a Praga corn dealer | sack goes up and down on its chain | its house |
| `SignBoot`, `SignKey` | Old Town guild signs | squeak on their rods | their house |
| `StreetClock` | near Napoleon Square, stopped | the hand trembles on one minute | tank, fire |
| `TrolleyArc` | a toppled tram | its pole taps the wire and sparks | heavy tank, fire |
| `TheatreCurtain` | Theatre Square | the last velvet and its counterweights | tank, fire |
| `WindPiano` | thrown out of a flat | the wind plays loose strings | tank (a last chord), fire |
| `LeafWhirl` | dry fountain, station, Castle Square | leaves turn | - |
| `Scarecrow`, `FieldCabbage`, `FieldBean`, `FieldNettle` | allotments in the Saxon Garden and Praga, weeds in the lots | lids clatter, plants sway | tanks crush every plant |
| `Flock*`, `Roost*` | swifts (20 each) over the Citadel, the Old Town and the brewery, pigeons (22) over two places in the city and the player's start, gulls (16) over the ford and the river | wing clips; roosts fly up from units and shots | roost birds can be shot |

Smoke and fire: `Atmosphere/Threads/NS_WAR_ATM_Smoulder_Wisp/Shell/Heavy/Dark`, `Column_*`, `Chimney_*`; `Atmosphere/NS_WAR_ATM_Steam_*`, `Flames`, and `BP_WAR_ATM_Fire` (flames, light
without shadows, own sound). `MPC_WarsawAtmosphere` turns all of it up or down: `RuinSmoke`, `FireSmoke`, `Steam`.

**Where smoke stands:** only on something that burnt (house, collapsed plot, crater, heap, wreck, cellar, arcade in the slope) or on a chimney that people heat; the plan notes the
`cause` of each. Of all such places `place.py` takes those that bring smoke into the most pictures of the widest zoom (arm 52 m) that have none yet, and keeps off roads,
bases, resources and posts. `python coverage.py` shows the share of the map with smoke in view. Where nothing burnt stands, it places a burnt-out cellar with its smoke.
`Smoulder_Dark` columns (44) go where the outer part of a picture still has fewer than two; none goes where three already stand.
**Shape:** a source is a thread of many small puffs that rises 15-25 m past the house, snakes in the wind and thins out (`thread()` in `atmo_build.py`: each puff's alpha follows from
how many lie over each other, so nothing clots into a ball). Every system is warmed up, and Berlin's distance sleep inside the emitter is off, because it restarts smoke from nothing.
**Reach:** the 14 columns over fires run up to 1,200 m (`NET_WAR_ATM_Column`) and carry a 60 m plume that exists only when the camera is more than 140 m away: for films and
overviews, never over units. All else pauses beyond 150 m and has faded out before.

**Fires:** first the wished houses (`FIRES`), then `MORE_FIRES` further ones, each where the most pictures have no fire yet. Two barrels (`BARRELS`) burn in each pocket for its
people: warm light, no smoke. They are plain meshes without collision.
**Width and rule belong together:** who widens a smoke in `atmo_build.py` also widens its `plume` in `place.py` (`SIZE`, `SMOULDER`), or it may stand over units.

## How it works

- **Loops of 24 s, picture and sound from the same curves** (`motion.py`). `BP_WAR_LCT_Base` draws a phase, writes it to custom primitive data 17 and starts
  the loop at that second; coming back into range starts it in step again. Slots 18 speed, 19 stillness, 20 soot. Nothing ticks.
- **Two materials:** `M_WAR_LCT_Shader` (bones in UV 2-6) and `M_WAR_LCT_VAT` (simulated cloth, pole, leaves). An LOD or merge that drops UVs freezes a mesh.
- **Voices:** at most 6 of the set at once (`SC_WAR_LCT_All`, farthest stops first), 1-2 per kind. Silent beyond 23, 35 or 50 m.
- **Birds in the air** use their own `M_WAR_LCT_Bird` (`build.py steps=air`): each bird gets its own lane, heading and wing beat. They are instanced meshes, not particles, and
  larger than life. The scale of a bird is stored with its flock on the map; to change the size without a map save, change the last number in `AIR` (material setting `Size`).
  Their shadow on the ground is on in the flock Blueprints.
- **Dust** of what falls or is crushed is the Warsaw houses' dust (`NS_DestructionSmoke_Dusty`), small. The plain `NS_DestructionSmoke` is nearly white here. `build.py steps=dust` sets it in the base Blueprint.
- **Test pictures:** the engine writes each large picture twice. The first shows the editor's map, which does not play; only the second shows the game. `test_city.py` keeps the second one of the birds and both of a falling object.
- **Pockets:** `SetWarsawState(0 hungry, 1 joined, 2 fallen)`. The objects carry the yard's `WAR_Parts_*` tag and the yard passes its state on. Do not give them the `WAR_Pocket_*` tag.
- **Houses:** a fire, sign or line has `SpotOf_WARATM_*`, its house `SpotHost_WARATM_*`; when the house dies the fire goes out, its flames in the same moment (`flame_end.py`), and what hangs there falls (`HangsOnHouse`: those
  few look twice a second for the life span that the spot gives them, because no Blueprint event tells of a house's death).
- **Ambience and battle music** are two settings of the mission manager: `Ambience Type = Ruined City`, `Use Dynamic Battle Music = on` with the profile of `Ger_Berlin`.

## Changing it (`Source/Tools/WarsawMap/livingcity/`)

1. `textures.py`, `sims.py` (vertex animation), `sounds.py` (prints level and seam), Blender `WarsawLivingCity/generate_living_city.py`.
   Then `pbr_bake.py`: `T_WAR_LCT_Atlas_ORM` and `_N` from the same seeds as the atlas (run it after every change of the atlas).
   `../pbr_material.py` (called by `build.py`) wires them behind the static switch `UsePbrMaps`, on in the `_Solid` instances only;
   cloth, crops, glow, birds and the flag keep their constant roughness. `M_WAR_LCT_VAT` gets no normal map.
2. `run_headless.sh .../build_all.py build_all` makes every asset. `atmo_build.py only=threads,reach,warm` (or `import_smoke.sh`) and `build.py steps=...` make parts of it.
   After `atmo_build.py` step `systems` run `flame_end.py` again: it sets the flames to end with their house. `flame_end.py check` reads the saved systems.
   `place.py` sets the birds per flock (`BIRDS`) and the chimney smoke on the placed actors, so both can change while an editor holds the Blueprints.
   The base Blueprint may not be rebuilt while its children stand on the map: patch it like `steps=hang` does.
3. `place.py` puts everything on the map; the terrain's importer calls it. Its tables are wishes: it looks for free ground beside the roads, for wall tops of the
   real houses and for walls the right way apart, and writes what found no place to `Saved/Warsaw/livingcity/placed.json`. Run it again when houses move.
   `place_preview.py` draws the plan without Unreal; `dry_run.sh` places on a private copy of the map.
   **Freeze:** `FROZEN = True` in `Saved/Warsaw/livingcity/place.py` (or in the importer's `SWITCHES`) stops the search. The positions of the last plan on the real map
   (`placed_map.json`) are used again: x and y stay, heights follow the ground or the house, and what belonged to a house that is gone is left out and named.
   Trees, logs and ore get another mesh, turn and size each time the map loads, so the plan sees a fixed block there (`RANDOM`); otherwise each run would give another plan.
4. `test.sh logic` (crushing, hits, states, sound in step, voices), `test.sh map` (yards pass their state on, houses take their fires and signs along) and `test.sh city` (short: pictures, birds,
   frame time on a copy of the newest map; `pics.py city` makes the sheets; `WAR_LCT_SHORT=1`: two flocks, a burning house that dies and a crushed kitchen, nothing else). `test.sh look` also shows every object in a studio and takes half an hour of the graphics card.

Traps: signs and cloth face the camera, which looks west (yaw -90). Smoke may not hide ground that people fight or build on (`sites.py smoke_hides`).
No combat event reaches a Blueprint, so the tram sparks in its loop and not because of a fight nearby.
