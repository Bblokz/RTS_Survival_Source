# Paris living objects

Small things on `Coop_Paris` that still move and make a sound: wind in what is left of the city, and the machines Harvest left
running at the quarantine. All motion is in the vertex shader. Nothing ticks, collides or touches navigation.

Assets: `/Game/RTS_Survival/Blueprints/Environment/Paris/Living/` (`BP_PAR_LIV_*`, `Meshes`, `Materials`, `Sounds`).

| Object | Where and why | Motion | Sound (heard to) |
|---|---|---|---|
| `TowerGirder` | hole edge of the Tower's first floor: torn loose in the fall | swings on two cables | steel groan (58 m) |
| `TowerCables` | same edge: lift cables, one with a dead floodlight | swing | - |
| `Carousel` | Champ de Mars, west of the Tower legs | the deck slips round 26 degrees and back | creak and broken organ notes (58 m) |
| `Awning` | shop fronts on the avenues | cloth breathes, the torn third flaps | cloth snaps (36 m) |
| `TerraceCanopy` | cafe terraces on the kerb | cloth | same loop (36 m) |
| `ShutterPair` | windows in the ruins | one leaf blows open and slams, one hangs askew | creak and bang (36 m) |
| `LampCluster` | kerbs | two lanterns swing, one by its wire | squeak, glass ticks (24 m) |
| `MetroSign` | head of the south Metro stair | rocks on one hinge | hinge, dull sheet (36 m) |
| `StopBell` | tram stops | the bell swings | rings only on the big swings (24 m) |
| `QuarantineFlag` | crowns and shafts | streams | cloth, rope on the pole (24 m) |
| `PennantLine` | cordons round the shafts | flutter | - |
| `VentFan` | at each shaft, hose down it | slow fan, tape on the grille | motor, worn bearing (36 m) |
| `SedativePump` | at each shaft, hose down it | rocker beam and two plungers | clunk, wet hiss (36 m) |
| `SludgeBubbles` | the two closed ends of the Seine bed, beyond the infantry strip | small black domes swell and burst, rings run out | pops in time (36 m) |
| `FireBarrel` | sentry posts | project fire (`NS_BerlinAtmo_Fire_Ruin`), shadowless light | crackle (36 m) |
| `PigeonRow` | ledge of the Arc | heads turn, birds peck | cooing (36 m) |

Reused as they are: `NS_BerlinStreetLitter_B` along the avenues and one circling `BP_BirdFlock_Dove` over the Arc.

## How it works

- **One master, `M_ParisLiving`.** Each vertex carries its motion type, pivot, axis, amount and speed in UV channels 2-6 (full
  precision UVs). `Source/Tools/ParisMap/living/living_motion.py` holds the shader code and the layout of the channels.
- **Every motion and every sound repeats after 24 s**, and the sounds are synthesized from the same curves. The Blueprint draws a
  random phase, writes it to custom primitive data 17 and starts the loop at the matching second. When the camera comes back into
  range, `OnAudioVirtualizationChanged` stops the loop and starts it in step again 0.1 s later (`RestartInStep`). Two traps:
  `Play` inside that event finds no free voice, and stopping a parked loop reports "back" as well, so `Restarting` must be
  checked or every distant prop restarts five times a second.
- **Voices:** `SC_ParisLiving` allows 5 at once (farthest stops first), plus 1 or 2 for each kind.
- Set `SoundVolume` to 0 for a silent copy and `PhaseSeconds` to 0 or more for a fixed phase.

## Changing it

1. `living_textures.py` (atlas) and `living_sounds.py` (loops, prints level and seam).
2. `CustomMapItems/Environment/ParisLiving/generate_paris_living.py` in Blender (meshes and FBX).
3. `run_headless.sh .../living_build.py build` (all assets; `LIV_ONLY` picks steps).
4. `living_place.py` puts them on the map by rule, not by fixed index. It must run **after** all other Paris packages and the
   dressing. A prop on the ground keeps 3 m from everything that stands higher than 30 cm (measured on the meshes, not on their
   collision), moves along its street to find that, and is left out when there is no room. The result, the nearest neighbour of
   each prop and the reasons for what was left out are in `Saved/Paris/living/placed.json`.
   `living_dry_run.sh` tries it on a private copy of `Coop_Paris` and saves nothing.
5. `living_gpu_batch.sh`: pictures on such a copy, then motion and frame time on a test map. `living_sound_test.sh`: do the loops
   follow their meshes (no graphics card needed).
6. An editor that has the map open holds these files. `wait_free.py` waits for it; the build stops by itself when one is held.

Traps: the game camera looks west (yaw -90), so signs face yaw 90; the Tower's floor and the sludge sheets have no collision, so
their places are read from the mesh; V is stored as 1 - v by the FBX importer, Unreal mirrors Y, and an LOD or a merge that drops UV channels freezes the mesh.

# The second set

More moving parts, birds and sound, so that every usual view has something in motion. Assets in `.../Paris/Living2/`, actors
`PAR_LIV2_*`, scripts in `Source/Tools/ParisMap/living2/`. Nothing collides, touches navigation or ticks, except the flocks (`ABirdFlock`).

| Kind | Made with | What it is |
|---|---|---|
| `BigTarp`, `WallBanner`, `Curtain`, `Parachute`, `FieldPost` | VAT | large cloth on bridges, facades and squares |
| `LiftCage`, `LiveCable` | VAT | hanging cage of the Tower, loose power cable |
| `MetroBreath`, `PigeonsGround`, `StorkNest` | VAT | breathing Metro grille, sitting pigeons, nest |
| `Searchlight`, `RedMill`, `StationClock` | vertex shader | only turn or twitch |
| `FlockPigeons`, `FlockRiver`, `FlockStork` | our VAT birds | 10 flocks of 22, 3 of 18, 2 pairs |
| `TowerIron`, `NaveWind`, `BridgeWind`, `MetroEmpty` | sound only | wind and echo at silent places |

- **Real VAT:** 24 s loop, 480 rows at 20 frames per second, one column for each moving vertex. UV channel 2 finds the column.
- **Sound:** no virtual voices and no restarts. Twice a second each loop asks if the ear is in range, starts in step with the motion,
  or stops. `SC_ParisLiving2` allows 6 voices, 1 or 2 for each kind; the farthest stops first.
- **Birds at the lowest settings:** the game renders at half size there, and the shared see-through birds break into dots. The flocks use solid
  materials with flight speed and "Has Pixel Animation" (`MI_PAR_LIV2_PigeonFlight`, `RiverFlight`, `StorkParis`). Pigeons and river birds keep the shared colours.
- **Own stork** (`SM_PAR_LIV2_StorkFlight`, made by `ParisLiving2/generate_paris_stork.py`, imported by step `stork` of `living2_build.py`): the shared stork has straight
  wings 3.2 m wide, and its beat only goes up and down, which our camera cannot see. This one is 2.3 m wide, folds the hand on each upstroke (4 beats, then 3.6 s glide).
- **Lamps and cables:** never in a ruined court (walls of 2 m on three of four sides within 16 m), at the kerb where there is room, 1.3 and 1.25 times as big.
  Real rays check that the sun reaches them and that the camera sees foot and top; the 2 m height grid alone misses thin walls. Pennant lines and parachutes must be seen by the camera from side to side.
- **Soviet base:** ground pieces stay out of the places where the enemy builds (`SOVIET_YARDS`), and birds fly over or past the finished buildings (`yard_heights.json`).
- **Trap:** a material set on `BirdInstances` of a flock Blueprint's default object looks right in the editor but was not in the saved file: the engine drops the materials of a component without a mesh. Set `static_mesh` first.
  `living2_build.py` (`dress`) now reads the saved file back.
- **Falling houses:** a `CITY_` house that dies sinks, but the host tag removes its pieces only 8 s later. `ParisMap/tie_to_houses.py` attaches the pieces
  of both sets to such houses, so they sink too. `BACK_` walls and landmarks cannot fall and go first when a wall is chosen.
- **Nothing in the air:** `living2_air.py` measures the wall, ground or iron at every piece of both sets. `place_real.sh` does not save when it finds a fault.
- **Settings file:** "scalability N" also sets the render size and saves it for all games on this PC. Start test runs with `own_settings.sh`.
- **Fog of war:** a see-through material must be drawn in the pass "Before DOF", otherwise it shines through never-seen ground.
  `fogproof_build.py` makes such copies of the street litter and of the barrel fire, and the placement puts them on the
  `PAR_LIVING_Litter` and `PAR_LIVING_FireBarrel` actors. After a new terrain build, place this set again.
- The blown paper in `NS_PAR_LIV2_StreetLitter` is old grey-beige newspaper and its ash flakes are dark (`litter_colour.py`, 26 Dec 21:57);
  Berlin's white paper shone in the dusk light. `fogproof_build.py` sets the same colours when it makes the copy again.

Build: `living2_build.py` and `fogproof_build.py` through `run_headless.sh`. Try on a copy: `round.sh`, or `place_real.sh rehearse`.
Real map: `place_real.sh map-is-free`; it replaces only `PAR_LIV2_*` and makes a backup first. Pictures: `both_shots.sh`.
Trap: `HighResShot` draws its own clean frame and hides faults of the lowest settings; use `Shot` for the real frame.
