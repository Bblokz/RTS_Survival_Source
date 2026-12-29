# Living things of Ger_Velbert

Small moving things that make the night map live: the lies (decoy works), the real workshop, the heath. Motion runs in the vertex
shader, nothing ticks except a train that is being watched.

## Where
| What | Where |
|---|---|
| Assets | `/Game/RTS_Survival/Blueprints/Environment/Velbert/Living/` (`BP_VEL_LIV_<Kind>`, `Meshes`, `Materials`, `Sounds`, `Fx`) |
| Code | `Source/RTS_Survival/Environment/Velbert/Living/` |
| Tools | `Source/Tools/VelbertMap/living/` |
| Working files, pictures, results | `V:/RR_Velbert/living/` |

## Parts
- `AVelbertLivingProp`: parent of all props. The Blueprint only holds values: mesh, loop sound, optional particles and one light, how it falls.
  - `FollowTag`: the mission actor whose state it reads (`VEL_Mill_3`, `VEL_Lie_1`, `VEL_Dummy_1_2`). `LookPerHostState` gives the look per state; -1 = that actor was destroyed.
  - `HangsOn` (instance only): the house or machine that takes the prop down with it.
- `UVelbertLivingSubsystem`: one timer, twice a second. Reads the mission actors, tells the props, starts and stops the sounds near the ear.
  - The mission reports every state it sets (`OnHostStateSet`, called by `AVelbertDirector::SetTaggedState`); at a checkpoint the followers show the end look at once, so no wreck burns anew. A tag without actor is looked for four times. The timer stops when no prop and no train is left.
- `AVelbertDecoyTrain`: tags `VEL_Train_1..3`, states 0 still, 1 running, 2 derailed. Its place follows from the clock; it derails at `DerailDistance`.

## Motion and light
- `motion.py` is the only source: the text goes into the materials, the same text is compiled for the previews, the checks and the sounds. So the hammer is heard when it lands.
- Loop 24 s for picture and sound. Each prop starts at a random second (`PhaseSeconds` below 0), so no two are in step.
- Mesh data: UV 1 = glow program, UV 2 to 6 = kind of motion, pivot, amount, cycles, phase, axis (full precision). Custom primitive data 17 to 23, names in `motion.SLOTS`.
- `M_VEL_LIV` (instances Solid, Cloth, Own), `M_VEL_LIV_Light` (flames, beams, sparks), `M_VEL_LIV_Puff` (smoke, steam). One atlas of 2048.

## Change something
1. Texture: `textures.py`, then `pbr_gate.py V:/RR_Velbert/living/textures/sets.json`. Mesh: `generate.py` (Blender), then `pose.py` (bounds). Sound: `sounds.py`. Look: `preview.py`.
2. Values of a kind (volume, range, who crushes it, lights): `kinds.py`.
3. Assets: `bash run_cmdlet.sh build.py <log> render`; `VEL_ONLY` = steps, `VEL_KINDS` = kinds. It changes Blueprints in place, placed copies stay.
4. Places: `plan.py` writes `plan.json` and prints how many moving things each view of the player's camera shows; `V:/RR_Velbert/living/place.py` puts them on the map.
5. Tests: `bash test.sh logic`, `bash test.sh place` (nothing saved, also checks the winding), pictures `bash pics.sh`, then `python motion_seen.py`: what really moves in the pictures. Cost: `bash cost.sh` (waits for a quiet machine through `terrain/quiet_when_free.py`, holds no slot meanwhile).
   Map tests, map pictures and the cost run work on a copy of the saved map that `oncopy.sh` makes and deletes.
   The editor does not run particles by itself: `pics.py` runs them forward (`smoke()`), and still some are missing in its pictures.

6. A new round: `plan_r7.py` changes the last plan instead of making a new one. It keeps places, checks them against the newest lists of the other packages (houses and camps with their real boxes, 2 m from a house) and fills poor views (`quiet_r7.py`).
   Try new kinds first: `trial_r7.py` builds them to `Velbert/Living_Work`; `VEL_LIV_TRIAL=1` makes `place.py` and the tests use them. `install_r7.sh` puts them into use.
   More quiet things on top of the plan in use, empty views first: `plan_r8.py [how many]`.
7. Look of effects: only in the running game (`bash game_look.sh`). Editor pictures can miss smoke that is there.

## Rules
- The player's camera looks north: show sides are -X.
- Every motion has a cause in the picture. No crows, no green smoke, smoke stays thin.
- The arithmetic of `plan.py` knows neither darkness nor what stands in front. Metal reflects the dark sky: a small thing needs its own glint or a pale colour to be seen. Check with `motion_seen.py`.
- Do not add a second mist to the ravines: terrain's haze cards are there.
- The searchlight, its yoke and the locator horns are copies of `guns`' meshes with motion data; `place.py` hides the still parts. When `guns` changes them, run `generate.py` for `SearchBeam,LocatorHorns` again.

- `NS_VEL_LIV_WreckFire` and `M_VEL_LIV_Puff` are also used by the workshop: keep name, parameters and meaning. The train burns with its own `NS_VEL_LIV_TrainFire`.
- Smoke in moonlight is light grey, paler than the ground (tint 0.13 or more); only the foot of an oil fire is black.
- Crushable things carry a navigation box: rebuild the navigation after `place.py`. Run `place.py` after all other packages.

- An unlit lie stays dark: `place.py` (`dress`) saves every follower in the look of its host's state 0, and the game starts it there. For a picture of another state use `set_states` in `pics.py`; `dark_share.py` counts the bright pixels.
- A fire on a wreck burns down after `BurnDownSeconds` (prop 40, train 45); shown at once (checkpoint) it is out already.

## Kinds
| Kind | Where and why | Motion |
|---|---|---|
| `Train` | ring of each lie, tin and lamps that play a slag train | goes round, runs away and derails when the lie falls |
| `FurnaceDrum` | before a hall's gate | slotted drum turns round a lamp: the furnace seems to breathe |
| `WeldArc` | before a hall's window | clockwork knocks two carbon rods: welding light |
| `FeltFlap`, `CanvasWall` | torn edges of the halls, loose bays of the yard | flap in the wind |
| `SwingLamp` | lies, two at the workshop | swings on its chain, moths; they leave when it is dark |
| `TarFire`, `SparkStack` | foot of a dummy wall, yard | flames, sparks, thin smoke |
| `TripHammer`, `MillWheel` | mill 3 | cams press the helve, 16 blows a loop, wheel on the same shaft |
| `Forge`, `ChainHoist`, `TestEngine`, `Grindstone` | workshop | bellows and coal, hanging load, fan and exhaust, sparks |
| `SearchBeam`, `LocatorHorns`, `Generator` | machines of `guns` | sweep, listen and turn, exhaust |
| `Bats` | bridges | hunt over the ravine |
| `Owl`, `EmberStump` | broken posts, stump hill | turns its head; glows |
| `TelegraphPole`, `DeadLamp`, `WoodShed`, `Shutter`, `FieldGate`, `BirdScarer`, `TarpPile` | roads, village, fields | wind |
| `FlareChute` | round the lies and on the heath: parachutes of the bombers' target flares | fills with every gust |
| `FoilSnag`, `FoilFlat`, `FoilWire` | along the four flight lines of the bombers, in pairs: radar foil hanging in a thorn, lying burst on the ground, hanging in a fence rest | loose ends stir; dull, no light of its own. At most 70 on the map and two in a view (`plan_r7.py`) |
| `ChimneyCowl` | chimney of a house in the village | the tin cowl turns with the wind, thin smoke comes out; falls with its house |
| `WindowLamp` | behind the shutters of one frame house | one leaf stirs, lamplight falls through the gap; falls with its house |
| `TarpCorner` | under stones, logs and carts beside the paths: torn roofing felt | the loose side lifts in the wind |
| `PostRag` | beside fences, walls and stumps | rag on a stake with a loose wire |
| `Reeds` | dry edge of the water | stalks sway, no sound |
| `WarmSteam` | Radixite ground | rises slowly |
| `DriftLeaves`, `DriftFluff`, `DriftAsh` | everywhere, ash on the burnt hill | blow over the ground |
