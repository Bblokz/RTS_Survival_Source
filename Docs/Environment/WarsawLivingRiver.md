# Warsaw living river

Small things along the dry Vistula, in Praga and in the Citadel on `Ger_Warschau` that still move and make a sound when the camera is
near. All motion is in the vertex shader, nothing ticks. Shells destroy them and tanks crush them.

Assets: `/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver/` (`BP_WAR_LRV_*`, `Meshes`, `Materials`, `Sounds`).
The upper city, the pockets, fires, smoke and birds belong to `LivingCity`.

| Object | Where and why | Motion | Sound (silent beyond) | Crushed by |
|---|---|---|---|---|
| `HatchCover` | in the sand barge's hold, in the sand beside four other wrecks | gusts lift the loose cover and drop it | bang in the empty hold, chain (35 m) | medium |
| `Gangway` | side of the stranded steamer, on its chains | sways over the sand | creak, foot scraping (45 m) | any tank |
| `FerryCable` | over both channels, where the ferries crossed | 26 m of slack cable swings with its floats | wire hum, dry pulley (45 m) | any tank (posts) |
| `BellBuoy` | fairway, aground beside the channel | rocks in the mud | cracked bell (45 m) | medium |
| `RiverGauge` | near the crossings | float hangs in the air where the water was, the needle twitches | hollow copper, ratchet (35 m) | any tank |
| `ReedBed` | banks and island shore | wind | dry rustle (24 m) | any tank, plant by plant |
| `SludgeHeave` | sludge channels | gas lifts the skin, an oil drum and a plank drop back | deep glug, drum (35 m) | any tank |
| `DustStreak` | open river bed | sand-coloured veils run with the wind; hardly seen in a still picture, on purpose | - | - |
| `MarshFog` | over the sludge, never at a crossing | a sheet of cold gas slides along the channel at knee height, at most a third opaque | - | - |
| `SteamerAwning` | on the bare hoops of the steamer's promenade deck | one half breathes on its lashings, the torn half streams over the rail | heavy canvas (35 m) | any tank |
| `SandBoat` | open bed, where the river left it | the patched sail of a sand digger's boat beats | canvas, mast, block (35 m) | medium |
| `FairwayWisps` | beside the channels | the pilots' poles with straw and rags sway | straw, rags (24 m) | any tank |
| `SignalArm` | Praga goods yard | the arm falls on its stop and is dragged up again | clank, singing wire (35 m) | any tank |
| `WagonTarp` | sidings | the torn tarpaulin beats | heavy canvas (35 m) | heavy |
| `ApeCage` | Praga zoo | the door swings shut, a tyre swings inside | clang, rope (45 m) | medium |
| `PragaShrine` | yards, near St Florian's | ribbons, a lamp somebody still fills | silk, glass ticks (24 m) | medium |
| `BathingCabins` | Praga beach | a door bangs, the windbreak streams | thin boards (35 m) | any tank |
| `GrainConveyor` | seed vault; grain yard in Praga | cleats climb, grain falls on the heap | engine, cleats, grain (35 m) | medium |
| `ChaffCyclone` | behind the grain store | the vent turns, chaff drifts 9 m down the wind | fan (45 m) | medium |
| `HarvestBanner` | gates, battery, Harvest post in Praga | the cloth waves; ochre and white stencil on grey-green sacking, never a red field on this map | cloth, halyard (35 m) | any tank |

Reused as they are: four `BP_CrushableScrub_Thistle` on the island, and Living City's `NS_WAR_ATM_Smoulder_Shell` over the tug at the
island and the lighter in the north, whose coal still glows.

## How it works

- **One master, `M_WAR_LivingRiver`.** Each vertex carries its motion type, pivot, axis, amount and speed in UV channels 2-6 (full
  precision UVs). `Source/Tools/WarsawMap/living_river/lrv_motion.py` holds the shader code. `NormalFromMotion` takes the normal
  from the moved surface, so doors and cloth change their light as they turn.
- **Every motion and every sound repeats after 24 s**; the sounds are synthesized from the same curves. `BP_WAR_LRV_Base` (parent
  C++ `ADestructableEnvActor`) draws a random phase, writes it to custom primitive data 17 and starts the loop at the same second,
  again whenever the camera comes back into range. The objects are children with values only.
- **Voices:** `SC_WAR_LRV` allows 5 at once (farthest stops first), plus 1 or 2 for each kind.
- **Crushing:** the class default `CrushDestructionType` says from which tank on. Infantry walk round the `NavBlock` box.
  `CrushTipSpeedScale` is tiny for long things: the ferry cable must sink, not swing a post through the air.
- **LODs are own meshes** without the smallest parts. An engine reduction merges vertices of parts with different pivots and tears them.
- **Every picture over the bed must show movement.** `lrv_coverage.py` holds the game camera (52 m and 30 m arm, a grid over the bed, and
  terrain's river pictures) and counts only parts that are 40 pixels wide and move 4 pixels within 4 seconds. `fill()` in `lrv_place.py`
  puts boats, wisps, fog, buoys and hatch covers where a view has nothing. After a changed mesh: `lrv_pose.py`, then `lrv_coverage.py sizes`.
- `SoundVolume` 0 = silent copy; `PhaseSeconds` 0 or more = fixed phase.

## Changing it (`Source/Tools/WarsawMap/living_river/`)

1. `lrv_textures.py`, `lrv_sounds.py` (prints level and seam).
   Then `lrv_pbr_bake.py`: `T_WAR_LRV_Atlas_ORM` from the same seeds as the atlas (run it after every change of the atlas).
   `../pbr_material.py` (called by `lrv_build.py`) wires it behind the static switch `UsePbrMaps`, on in `MI_WAR_LRV_Solid` and `_Turn` only;
   cloth and sludge are unchanged. `lrv_atlas.sh` re-imports the atlas only: after it run `lrv_build.py build` with the materials step (or `pbr_material.apply_river()`).
2. `CustomMapItems/Environment/WarsawLivingRiver/generate_warsaw_living_river.py` in Blender with `-- nopreview`; then `lrv_pose.py` (seams, bounds
   growth) and `lrv_preview.py` (pictures in motion without a graphics card).
3. `run_headless.sh .../lrv_build.py build` (`LRV_ONLY` picks steps, `LRV_KEYS` objects; `base` deletes the children, so run `blueprints` with it).
   A new drawing of the atlas alone: `lrv_textures.py`, then `lrv_atlas.sh` (waits until no other editor holds the texture; `lrv_atlas.sh dustlook` does the same for the dust).
4. `lrv_test.sh logic` (crushing, damage, sound against motion). `lrv_test.sh look`: three moments of every object on the small test map.
   `lrv_pictures.sh gpu`: picture pairs and frame time in play on a private copy of the newest map, with a squad and a tank in the fog, at most
   10 minutes; `lrv_map_sheet.py` measures them (the script calls it). `lrv_pictures.sh ue` rehearses it without a graphics card.
5. Placement: `lrv_place.py` by rule, called through `Saved/Warsaw/living_river/place.py`, **after** all other packages.
   `python lrv_place.py` tries the rules on the layout, `lrv_dry_run.sh` on a private copy of the map. Reasons for what was left out:
   `Saved/Warsaw/living_river/placed.json`.

Traps: River's ships have plain boxes as collision, so the gangway and the barge hatch get their places from the ship's model (`hulls()` in
`lrv_place.py`) and must follow when a ship changes; Blender moves UV layers in memory when another layer is added, so fetch them after all exist; V is stored as 1 - v and Y is mirrored in
Unreal; the sludge surface (z -340) has no collision, so `SludgeHeave` is set to that height and not traced.
