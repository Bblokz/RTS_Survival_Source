# Paris atmosphere: burning houses, smoke round the ruins, ground fog

Map: `Coop_Paris`. All actors have the label prefix `PAR_ATMO_` and lie in the outliner folder `Paris/Atmosphere`.
Assets: `/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/`. Tools: `Source/Tools/ParisMap/atmosphere/`.

## What is there

| Thing | Asset | Notes |
|---|---|---|
| Burning house, 14 (4 big, 5 medium, 5 small) | `BP_PAR_ATMO_Fire` + extra `NS_ParisAtmo_Flames` | flames along the real broken wall top and in real windows; one light without shadows that flickers, big fires have a second one above the roof |
| Dark leaning smoke of a fire | `NS_ParisAtmo_Column_Big / _Mid / _Thin` | the big and medium ones also throw sparks |
| Smoke from heaps and shells | `NS_ParisAtmo_Smoulder_Heavy / _Shell / _Wisp` | starts on the rubble inside a ruin |
| Drifting ground fog, 2 cloths | `SM_ParisAtmo_Fog_Low / _High` with `M_ParisAtmo_Fog` | about 3 m and 6.5 m over the ground, they sink over the quays into the river bed and stay under the bridge decks |

Knobs for the whole map: `MPC_ParisAtmosphere` (`RuinSmoke`, `FireSmoke`, `GroundFog`: 1 = as built, 0 = off; and the colours. `GroundFogColorLow` is used at the lowest effect setting, `GroundFogColor` at all others, `NestFogColor` is the tint at the nests).

## Rules it follows

- **Wind:** yaw 35, the project's `WindYawDegrees`. The flags on the map stream the same way.
- **View:** `keep_clear()` in `atmo_place.py` lists the crowns, nests, bridges, bases and fields. No plume may lie over them, seen from the game camera; heavy smoke may not drift over a road.
- **Seen from above:** both players look west and down. So a fire burns on a wall top, not only in a window. Smoke places that a wall hides from the camera are left out.
- **Ground fog:** the mesh says where the fog is (U = how thick, V = how violet), the material makes the drifting clouds. Thick in the bed, the quays and the ruined blocks; thin in the bases, crowns, nests, main roads and along the path in the bed. No engine fog. Outside the bed the fog has only `FOG_CITY` (58 %, lowest settings 52 %) of the bed's density, so that units in a court are easy to see. The edges fade over 20 to 50 m; shorter fades showed a rim.
- **Fog of war:** the smoke, spark and ground fog materials are drawn in the pass "Before DOF". The fog of war runs in the pass "After DOF". A material with the default pass shines through unexplored ground.
- **House dies, fire dies:** the house has the tag `SpotHost_PARATMO_<name>`, everything of its fire has `SpotOf_PARATMO_<name>`. `URTSHostBoundSpotSubsystem` ends them. Smoke that rises from rubble has no house and stays. The flames and sparks end at once (`ends_at_once()` in `atmo_build.py`), the smoke fades. The fire actor and its lights are attached to the house, so the glow sinks with it.
- **Sound:** `S_BerlinSpot_BusFire` with another pitch and start per fire. Big fires are heard to 70 m, medium to 50 m, small to 34 m. At most 3 at once (`SC_ParisAtmo_Fire`). The place script reads these settings back and stops when one did not arrive: a write to a Blueprint actor can make its components new, so fetch the component again before each write.
- **Cost:** effect type `NET_BerlinAtmosphere` pauses every effect beyond 150 m. No collision, no navigation, no tick, no shadows.
- The houses do not take decals, so there are no soot marks on the walls.
- Low smoke banks in the courts were tried and left out: they looked like any other smoke.
- Berlin's smoke materials read a colour mask of Berlin's map. Paris therefore has its own three materials. No Berlin asset was changed.

## Change something

- **Put it on the map:** `bash Source/Tools/ParisMap/atmosphere/apply_to_map.sh`: backup, place, navmesh, save, fresh load, count. The last line is PASS or FAIL. With the word `rehearse` it does the same on a private copy.
- **What is placed:** `atmo_spots.json` holds every fire and smoke with the house it needs (model, place, turn; never the label). Move one by hand there. If a house leaves the map, take its entries out, or the next run stops. The checks count against this list.
- The rules of the first choice (`FIRES`, `SMOKE_TARGET`, `SMOKE_APART` in `atmo_place.py`) only serve `atmo_preview.py` and `atmo_replan.py` now.
- Where the ground fog lies: `fields()` in `atmo_fog_gen.py`. Then `python atmo_fog_gen.py` and `atmo_build.py` with `only=fog`. Its look: `FOG_CODE`, `FOG_OPACITY` and the knobs in `atmo_build.py`.
- How open the ground fog is between the ruins: `FOG_COURT` in `atmo_build.py`, then `only=fogmat`. To compare first: `only=fogtry` builds `TMP_` versions, `run_new_places.sh` takes the pictures.
- Look of the ruin smoke: `torn_smoke()` in `atmo_build.py`. Draw it first with `python atmo_smoke_sim.py` (no editor). Few wide puffs over a wide source leave gaps, so units inside can be seen; many thick ones make a white ball.
  After a change take pictures with squads inside (`run_new_look.sh`) and measure them with `atmo_inside.py`. Set the new reach in `PLUME` in `atmo_place.py`.
- Look of fire smoke or flames: `recipe()` in `atmo_build.py`, then
  `bash run_cmdlet.sh <full path>/atmo_build.py build "only=materials,systems"` with no editor open.
- See the plan without an editor: `python atmo_preview.py` draws `Saved/Paris/atmo/plan.png`.
- Test maps: `bash run_prepare.sh <steps>` builds the assets and three private copies (everything, without ground fog, nothing).
- Then: pictures, units in the fog and house death in one turn with `run_turn.sh`; house death alone with `bash run_death_test.sh`; without the graphics card `bash run_death_dry.sh` (sound settings and actors only, no effect runs there); cost with `bash run_cost.sh` on a quiet PC.
- The material switches its fog colour by `r.MaterialQualityLevel`, which belongs to the effect quality setting.

## After the houses were built again

A terrain build keeps the `PAR_ATMO_` actors but makes new houses, and the tags on the houses are lost. Then a dead house would leave its fire in the air. So after every terrain build:

1. `python atmo_replan.py <old gen folder> <new gen folder>` (for example `gen_r6 gen_r7a`). It keeps every place whose house stays, moves it along with a moved house, and finds a near house for the others by the same rules. The table old -> new is `Saved/Paris/atmo/replan.md`.
2. `bash run_cmdlet.sh <full path>/atmo_round_test.py round_test` rehearses this in memory on a private copy and saves nothing.
   Small things without collision (court pieces, fallen roofs) are checked by `atmo_trial_test.py` on a copy of the terrain team's trial map.
3. `apply_to_map.sh`. It stops before saving, and names each one, when a house is missing or stands more than 30 cm or 2 degrees beside the plan. Run it before the script of the living things, which keeps clear of the smoke.

When the ground **heights** changed (compare `Coop_Paris_height.raw`), set `GEN` in `atmo_fog_gen.py` to the new folder and build the fog again: `python atmo_fog_gen.py`, then `only=fog`. The fog follows the ground it was built from.

Ruin smoke starts at most 2 m over the ground and goes on from the rubble when its house falls.
When a house **model** changed or is new, run `atmo_dump.py` and `atmo_mounts.py` first: they find the windows, wall tops and heaps in the mesh.

A change of the fog or the ruin smoke only: `bash go_live_assets.sh`. It waits until no run on a Paris map (also a copy) has the 8 files open, saves them and counts them. The map is not saved.
Paris has no dust devils: `ExcludedMaps` in the section `RTSAmbientFxSettings` of `Config/DefaultGame.ini`.

Do not save `Coop_Paris` from a commandlet. The load starts a navmesh rebuild that never runs there, and the map is saved without navmesh.
Use a normal editor and save only when the navmesh is ready.

## Light: "Violet dusk"

The owner chose it on 26 December 2026 from three designs. Tools: `Source/Tools/ParisMap/light3/`. All numbers: design `B` in `light_plan.py`; A and C stay there only as a record.

- **Sun:** 12 degrees over the ground, amber, with long shadows. **Sky light:** violet; it fills the shade so that units in it can be seen. It must never change while a match runs.
- **Haze:** `MI_ParisLight_Haze_Dusk`, a post-process material of the map's volume, drawn before the fog of war. It is not engine fog. It starts 95 m from the camera, lies in the river bed and is heavier round the Tower.
- **Sky dome** (`SKIRT_Sky`): `MI_ParisLight_Sky_Dusk`. **Cloud shade:** `MI_ParisLight_Clouds_Dusk`, the light function of the sun.
- **Shaft glow:** `PAR_ATMO_Omen_Tower`, `_Arc`, `_Invalides`: a hint before a nest opens. It must stay weaker than an open nest.
- **Fire lights:** 1.6 times as strong (tag `LightDusk` on the actor, so it is never done twice). Smoke and fog colours: `MPC_ParisAtmosphere`.
- **Growth:** its shine is made for a sun below 14 degrees. Change the angle of the sun only together with the growth materials.
- The minimap takes its light from the scene and is about half as bright as before. Accepted.

Change it: numbers in `light_plan.py`, then `run_cmdlet.sh <full path>/light_build.py light_build final` for the materials, then `go_live_dusk.sh rehearse`, then `go_live_dusk.sh map-is-free <md5>` for the map.
Pictures: `run_light_shots.sh` (plans: `light_plan`, `light_check_plan` for the whole map). Can units be seen: `light_read.py`; for enemies with their red circle `light_read_enemy.py`. Cost: `run_light_cost.sh` on a quiet PC.
A build that makes the map new keeps this light: `step_light()` in `terrain/paris_map_build.py` calls `light_apply.apply()` at its end. `apply_to_map.sh` also puts it on again when the map had it before.
Dry check of both, nothing is saved: `run_cmdlet.sh <full path>/step_light_check.py step_light_check`.
On the map since 26 December, 20:39. The old map is in `Saved/Paris/map_backups/`, the old smoke and fog colours in `Saved/Paris/light3/MPC_ParisAtmosphere_before.uasset`.
