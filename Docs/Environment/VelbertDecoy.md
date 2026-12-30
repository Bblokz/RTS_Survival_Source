# Velbert: the three fake steelworks

Canvas, roofing felt and boards on telegraph poles: twelve dummies and everything around them on the decoy hills of `Ger_Velbert`. From the
bomber and from the player's usual height they are works; from 15 m they are a stage set.

| Blueprint (`/Game/RTS_Survival/Blueprints/Environment/Velbert/Decoy/`) | Tag | States |
|---|---|---|
| `BP_VEL_Dummy_<lie>_<1..4>` (`AVelbertDummy`) | `VEL_Dummy_<lie>_<n>` | 0 empty plot, 1 standing, 2 lit, 3 burnt |
| `BP_VEL_Lie_<1..3>` (`AVelbertLie`) | `VEL_Lie_<n>` | 0 dark, 1 lit, 2 fallen |
| `BP_VEL_OpeningLamp` (`AVelbertOpeningLamp`) | `VEL_OpeningLamp` | 0 dark, 1 lit, 2 gone |

Dummies 1 to 3 are a saw-tooth shed, a rolling hall and a crane bay, in another order in each lie; 4 is the 23 m gasometer. Lie 1 is four
winters old, lie 2 is new timber under army tarpaulins, lie 3 is patched from scraps and smaller.

## How it works
- States come through `IVelbertStateful`. `bInstant` shows the end look at once; the same state twice does nothing. Only a checkpoint raises
  a burnt dummy again (health and shell holes are reset too).
- A dummy takes normal damage in states 1 and 2 and burns by itself at zero health; `GetVelbertState` is 3 from the first flame. Halls burn
  for about 14 s, the gasometer 24 s. Do not send 3 to a plot that is still empty unless the burnt frame should lie there.
- One master, `M_VEL_Decoy` (and its `_WallHoles` copy for shell holes), does raising, wind, the climbing fire line, embers, lamps and the
  fold. Its custom primitive data 0 to 7 are listed in `VelbertDecoyTypes.h`; 8 to 34 belong to the shell holes.
- Vertex colour of the meshes: R how free the cloth is, G phase, B tone of the piece, A soot: 1 clean to 0.5 black, baked by distance
  to the halls on tracks, roads and yard (seen only when the lie has fallen); 0 on the burnt meshes allows ash and rust there.
- Lamps off means cold: the master takes the warm colour out of glass, brick and canvas while `Glow` is 0.
- Lit ground: each standing mesh has a card in slot `Pool` (`MI_VEL_Decoy_Pool`, parent `M_VEL_Decoy_Haze`). It reads the base colour of the ground
  below from the frame and lights it, so it needs no wide lamp; while the hall burns it carries the light of the fire
  (`FireLight`, `FireSoft`). Cards beside a hall have U + 2 and give a third of the light. The real lamps
  (27 on three lies) reach 1200 cm at most. `Haze_<n>` is the faint glow over a lit works. `measure.py` compares lit and unlit pictures.
- Flames: `Effects/NS_VEL_Decoy_FlamesHall` (3 to 6 m) and `_FlamesDrum` (5 to 9 m), endless, built by step `effects`; the same with `_Top` burn 9 s and end, for
  roofs and the top ring, so that no fire hangs in the air when the frame falls. Own unlit material `M_VEL_Decoy_Flame` (colours `TipCol`, `BodyCol`,
  `RootCol`; particle red = brightness, alpha = life): the project's fire material is lit, and blue moonlight turns its reds pink. The project's own fire systems are
  1.5 to 3 m tall, and their scale only spreads them. Some stand on the roofs and on the top ring of the gasometer, so the fire shows from above.
  Wrecks keep small `NS_WAR_ATM_Flames`.
- The navigation boxes are the same in all states, so raising or losing a dummy never rebuilds the navmesh.
- Ring 2 crosses the notch of stair `s2` on a timber trestle (part of `BP_VEL_Lie_2`, no navigation of its own). It is modelled on
  `V:/RR_Velbert/terrain/gen/height.npy`: if the ground there or the ring moves, run `trestle_kit.py` and export it again.
- No object ticks except the opening lamp. Changes run on a 20 Hz timer that ends with the change.

## Sources
`Source/Tools/VelbertMap/decoy/`: `decoy_layout.py` (all positions), `tex_*.py` + `sets.py` (textures), `decoy_kit.py` and `lie_kit.py`
(Blender models), `trestle_kit.py` (the trestle), `clearance.py` (nothing on the ring track), `winding.py` (faces point outwards; the exporter refuses otherwise),
`export.py` (FBX), `decoy_build.py` through `ue.sh` (Unreal), `make_placement.py`, `anchors.py`.
Tests (`MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall`): `gpu.sh decoy_play.py test KIND=ue MODE=logic MAP=...`; pictures:
`gpu.sh decoy_pics.py pics REAL=1` (on an own copy of `Ger_Velbert`, never saved), `gpu.sh decoy_play.py film MODE=film MAP=...`, the fires on the real ground
`gpu.sh decoy_play.py film MODE=film REAL=1`.
What happens in the first seconds after a change: `first_game.sh`, a real `-game` run on an own map copy, a picture every 0.25 s with camera and
neighbours in the log. The editor's high resolution screenshots sometimes take the wrong view when they follow each other closely.
`chain.sh <round> [mesh regex]` runs build, test, pictures and film in turn (`DO=build,test,pics,film`, `SHOTS=...`).
Models, textures and pictures: `V:/RR_Velbert/decoy/` and `V:/RR_Velbert/blender/decoy/`.

## Traps
- `VelbertDecoySlots` and the parameters in `decoy_build.py` must keep the same numbers.
- After a change of `M_VEL_Decoy` run the step `materials`: it builds the `_WallHoles` copy again.
- `make_holes_instance` (WallChunks) copies the wall's material only once and then keeps the old values. The step `materials` therefore sets
  textures and numbers of every `_WallHoles` instance again, and step `slots` compares them with the wall. With other textures than the wall,
  a dummy is blurred for about 7 s after its first hit.
- Mesh bounds include the guy ropes. Collision is the hulls from `export.py`, navigation the boxes in the Blueprint.
- A running game or editor that shows these actors keeps their files open and saving fails; `held.ps1` names it.
- A reimport over an existing mesh keeps old slot names and materials. Step `slots` compares every slot and section with `meshes.json`; the installer runs it.
- So never build into the live folder directly: `SUFFIX=_Work bash chain.sh ...` builds and tests in `Decoy_Work`, `install.sh` then puts the
  tested state into `Decoy` (5 minutes, no graphics card, keeps a copy of the old state in `V:/RR_Velbert/decoy/before_install`). A failed DebugGame link deletes the library of the project: `EXE=UnrealEditor-Cmd.exe` installs with the Development editor.
- `decoy_build.py` refuses the live folder unless `install.sh` started it, and compares write time and size of every live file at the end of
  each run. Before 2026-12-29 12:00 a trial build still wrote its textures live.
- The splinters of a hit are Niagara mesh particles that wear Timber, Felt and Metal: `M_VEL_Decoy` needs the usage flag for them, else they
  are the grey stand-in for good in a packaged game. Step `slots` checks the flags too.
- A material that is drawn for the first time shows the grey stand-in until the driver is ready. `UVelbertDecoyWarmUp` starts the tool of the
  ruins (`URuinLookWarmUp`) on every map with dummies. In the log: `RTS_RUINFALL LOOKS ready`. It takes in all walls with shell holes.
- `Failed to compile Material` (about 84 times in a quarter of a second) in a build log is the half wired graph of `M_VEL_Decoy`; what counts is `DECOY STATS` after it.
