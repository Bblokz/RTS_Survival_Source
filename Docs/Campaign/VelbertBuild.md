# Ger_Velbert: build contract

Every agent on this map reads this first, then [VelbertMission.md](VelbertMission.md). The owner's order (2026-12-28): fully implement layout C,
"Three lies in a row". The bar: at least as good as `Ger_Berlin`. **Do not wait for answers from the owner.** Take the sensible choice,
build it, list it under "Decisions" in your hand-back.

**Warsaw was built the same way three days ago. Learn from it, do not reinvent it:** `Source/Tools/WarsawMap/`, `Source/Docs/Campaign/WarsawBuild.md`,
`Saved/Warsaw/<package>/handback.md`. Copy method and code, not the look. Where this page differs from Warsaw's, this page wins.

**Built by 2026-12-29.** What is left for the owner: [VelbertHandOver.md](VelbertHandOver.md). The trial folders that this page and the tools name
(`*Trial*`, `*_Work`, the copies in `Death/Tests`, the map folder's `Scratch`) were moved to `V:/RR_Velbert/trial_archive/`; the tools make their own again.
The flat map for runs without a graphics card lies in `Maps/GerMissions/Ger_Velbert_Test/`, because everything in `Ger_Velbert/` is packaged.

Layout, positions and footprints: `MapDesigner/MissionIdeas/decoy/decoy_C.layout.json` (already Unreal order: x = north, y = east, cm), picture
`decoy/out_C/look.png`, generator function `C()` in `MapDesigner/MissionIdeas/gen_decoy.py` (there: metres, (east, north)). Read-only.

## 1. Rules that prevent damage

- Follow `CLAUDE.md` (Editor use): run `Source/Tools/AgentEditor/status.ps1` before each batch of asset changes and follow its row. For C++ also
  `Source/AGENTS.md`.
- **Disk: D: has about 21 GB free, V: 210 GB.** Everything that is not a project asset, source file or doc goes to **`V:/RR_Velbert/<package>/`**:
  scratch, pictures, bakes, logs, Blender files (`V:/RR_Velbert/blender/<package>/`), map backups. Give editors
  `-abslog=V:/RR_Velbert/<package>/logs/...`. Textures at most 2048, props 1024 or less; share atlases. Your package may add at most
  **300 MB** to `Content`, terrain 1 GB. Under 10 GB free on D: nothing may be saved or built: tell `main`.
- **Every heavy process goes through the queue.** It is shared with four other working sessions. Never wait or think inside a slot.

  ```bash
  python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/run_locked.py ue      vel-<you> -- <commandlet or -nullrhi editor ...>
  python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/run_locked.py gpu     vel-<you> -- <anything that renders in Unreal, Cycles, bakes>
  python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/run_locked.py preview vel-<you> -- <small Blender preview, 1280 px, 2 minutes>
  python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/run_locked.py map     vel-terrain --gpu -- <editor that saves Ger_Velbert>
  python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/shared_build.py dev|dbg vel-<you>        # the only way to build C++
  ```

  Exit 75: no slot or memory, queue again. 76: disk. Run long ones as background commands. An error in another session's source file during a
  build: wait five minutes, call again, do not edit it.
- **Source is shared: a file that does not compile stops every session.** Draft C++ in `V:/RR_Velbert/<package>/src/`, copy it into `Source/` only right before your own
  build (check every call against the real header first), and take it out again at once when the build fails on it and the repair takes longer than a few minutes.
- **The graphics card is the bottleneck.** Judge models in small Blender previews. Ask for one Unreal picture batch per round, never one per asset.
- Editors: throwaway ones with `-unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate`. For asset work the DebugGame editor
  (`UnrealEditor-Win64-DebugGame-Cmd.exe`), so that Development builds are not blocked; Development only for code written today. The shared
  editor (`ensure.ps1`) may be used for short Blueprint wiring; never close it, never leave dirty packages in it, never open our map in it.
- **The queue is long: one waiting job per agent.** Collect imports, Blueprints and tests into one run. Take back tickets that you no longer need. `terrain` may use the
  Development editor when that queue is shorter, because the others wait for the map.
- End an editor with its own quit command and give it minutes. Close only processes that you started, by process id.
- After every import search the log for `Error saving` (error 32 = file held by a running game) and check dates on disk.
- **No git writes.** Never delete or overwrite what you did not make; existing assets are read-only: duplicate, change the copy. Warsaw, Paris and
  Berlin content belongs to others. Never "save all". No engine changes. No downloads, no outside services (no ElevenLabs).
- Never use the console command `set` on a component class in a running game.
- Files: at most 95 MB each (GitHub).

## 2. Names and folders

| What | Where |
|---|---|
| Map | `/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert` |
| Data assets of this map | `/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/` |
| Environment assets | `/Game/RTS_Survival/Blueprints/Environment/Velbert/<Package>/` |
| Mission Blueprints | `/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Velbert/` |
| Mission C++ | `Source/RTS_Survival/Missions/Velbert/` |
| Scripts | `Source/Tools/VelbertMap/<package>/` |
| Blender, scratch, pictures, logs, hand-backs | `V:/RR_Velbert/...` |
| Docs | `Source/Docs/Environment/Velbert<Package>.md`, one page; `main` edits `Docs/README.md` and this file |

Prefix `VEL_` (`SM_VEL_`, `BP_VEL_`, `MI_VEL_`, `T_VEL_`). Units cm, +X north, +Y east, origin = map centre. Model in the map's orientation (yaw 0 =
as in the layout), pivot at the footprint centre on the ground.
**Heights:** valley 0. Hilltops 1, 2, 3 = +900. Ravine beds = -800. Stump hill +1000, spurs +900. Bridge decks 0. Play area x -30000..30000, y -37500..37500.

## 3. Who owns what

| Agent | Owns |
|---|---|
| `terrain` | the map file, landscape, layers, roads, dressing, **light rig**, fog, navigation, resource fields; `Tools/VelbertMap/terrain/` |
| `mission` (own session) | `Missions/Velbert/**`, stage Blueprints, data assets, units and guns, tactical map, checkpoints |
| `decoy` | the three lies: dummy halls (four types), felt gasometer, chimneys, ring track with its still parts, light strings, switch post |
| `workshop` | the real mills: three mill buildings, tail race and wheel, yard, tanks under repair, blackout covers, evacuation trucks, Prinz-Wilhelm railway with wagons and shed |
| `guns` | control bunker with its panel room, observation post tower, three howitzer places, sound locators and searchlights, ammunition stacks, bomb graveyard duds, Shield road signs |
| `bridges` | high bridge 1, north bridges 1 and 2, broken bridge with both states, two girder footbridges, four stone stairs, ravine revetments, weir |
| `heath` | cliff and ravine wall kit (Ruhr sandstone and slate), burnt spruce stumps, heather, dry grass, thorn, boulders, stream bed stones, field edges |
| `village` | slate-clad and half-timbered houses of the Bergisches Land as ruins and empty shells, farm, walls, fences, poles and wires, wayside details, the houses of the layout |
| `living` | moving things with small VAT animation and sound when the camera is near; section 6 |
| `death` | the Purple Death of this map; section 6 |
| `cinema` | `Docs/Campaign/VelbertCinematics.md`, `VelbertVoiceLines.md`, film data; `Tools/VelbertMap/cinema/` |

**Placing.** Only `terrain` saves the map. Everybody else delivers `V:/RR_Velbert/<package>/placement.json` (format in `WarsawBuild.md` section 3, prefix
`VEL_<PKG>_`) or `place.py` with `run(world)`, then writes `V:/RR_Velbert/<package>/READY.txt` and tells `main`.

**Looking at the map:** the `map` lane is only for `terrain`. For pictures and tests, open your own copy of Ger_Velbert in the `gpu` or `ue` lane and delete the copy afterwards.

**Changing assets that already stand on the map:** every program that has Ger_Velbert open, or a copy of it, holds those files, and Unreal cannot save them (error 32).
So build and test the change in your own trial folder, which no map uses, and prepare one script that installs all of it within a few minutes. Then write "install ready" to `main`.
`main` opens an installation window: `run_locked.py` then starts only the jobs of the owners named in `V:/RR_Velbert/locks/install_window.txt`, and all others wait by themselves.
Keep jobs that open the map short, and close them at once when they are done.

**Measuring frame cost:** never queue a `quiet` job directly. It takes the graphics card first and then waits for every editor to finish, and all picture jobs stand behind it.
Start it through `terrain/quiet_when_free.py`: that waits without holding anything and takes all slots in one go.

**Face direction:** Blender draws both sides of a face, the game only the front. A model with faces turned inwards looks right in a preview and is seen from the inside in the game. Run `Source/Tools/VelbertMap/check_winding.py` over your mesh sources before every import.

**Reimporting a mesh:** over an existing mesh Unreal keeps the old material slot names and materials. A trial in an empty folder does not show it. After every import compare each slot of each mesh with the material you meant, not only with "one of ours", and test the import once over the old files.

**Placing Blueprints:** place a package only in an editor process that was started after its Blueprints were saved. Made and placed in one process, the flat map was saved with an empty director.
After placing, compare the values of the placed objects with their Blueprints, and stop with an error if they differ.
Before a save `terrain` copies the map to `V:/RR_Velbert/map_backups/` (keep 6), compares sizes, and saves only when navigation is not being built.

## 4. The light rig

This is a **night map**: a clear moon, blue-grey, low haze in the ravines; islands of warm amber where the player lights the lies; the workshop dim. The
player must still read every unit without effort: mean picture brightness 45 to 70 of 255 in play views, no black areas on ground that can be
walked on. `terrain` fixes sun or moon, sky light, fog and exposure in **round 1** and writes them to `V:/RR_Velbert/terrain/light_rig.json` (values for Unreal, and
a matching Blender set-up `light_rig.py`). Everybody previews in that light and once in neutral daylight.
**The camera looks NORTH on this map** (decided 2026-12-29). Berlin, Warsaw and Paris open looking west (yaw -90); here the headquarters is in the south-west and
everything happens north and east of it. `RTS_PLayerStart_C` and `PlayerStart` get yaw 0, the minimap start direction is `South` (= player in the south, north up;
`RTSControllerBinding.cpp:54`). So **show sides face south**, picture views use yaw 0, and the light rig stays: the moon stands behind the player's left
shoulder. `terrain` turns the start and proves it with one picture from a running game; `mission` proves that camera and minimap agree.
Lamps: emissive surfaces first; real lights few, no shadows, short reach, off when their object is off.

## 5. Surfaces: the owner's hard rule

*"PBR with good metallic and normal maps so they do not look flat. And it is very important that they are not a single color."*

- Every custom surface has base colour, normal, and ORM (occlusion, roughness, metallic). No plain-colour material anywhere, not on a small part either.
- Every object shows at least three clearly different materials or ages of material: paint over primer over rust, soot, moss on the north side, wet slate, new
  boards beside old ones, tar runs, repairs. Metal is metallic where it is bare and not where it is painted, rusty or dirty.
- Relief is in the normal map **and** in the geometry: planks, joints, slates, bolts, sagging felt. Edges are chamfered or worn.
- **Gate:** `python Source/Tools/VelbertMap/pbr_gate.py <sets.json> --sheet <out.jpg>` for every texture set you make. All must pass; put the output into your
  hand-back. A set without any metal says `"has_metal": false`. Existing tileable materials of the project may be used as they are.
- Then judge it at the game camera (45-60 degrees, 20-60 m away) under the night light. If it reads as one grey block there, it is not finished.
- Budget: 60 FPS on an RTX 3060. Nanite off unless the neighbours use it, LODs above 2,000 triangles, no per-object ticking, instances for repeated
  props, no new master material where an existing one works.
- Buildings take shell holes with the existing system (`WallChunkDamage.md`, `BerlinRuinKit.md`). Never seat props by actor bounds.
- Defences are grouped and drawn by hand like Berlin's, never scattered by a script.

## 6. The three single agents

**living:** a map as alive as Berlin: at least eight kinds. Look at Berlin's fires (`BerlinAmbientMotion.md`), `Warsaw/LivingRiver`, `LivingCity`. Ideas that belong here:
the decoy train that runs its ring while a lie is lit, felt and canvas that flap on the dummies, blinking welding light and fake furnace glow, tar fires that lick up a dummy
wall, the trip hammer and the wheel in the mill, lamps that swing, bats at the bridges, an owl, moths round lamps, a loose slate roof, telegraph wires, steam from warm Radixite ground.
Small sound for each when the camera is close, silent when far. Nothing ticks when it is out of view.

**death:** design first, one page: how the Purple Death comes onto this map and **which act of the player or of Shield sets it free**. Weigh at least five ideas. It should grow out of the
rule of the map (glow, and where the guns shoot), be read at a glance, be useful and dangerous for both sides, and never block the mission. A seed to beat: a 1945 *Project Demeter*
canister among the duds; whoever makes the howitzers hit it frees it, so the player can lure a salvo there. Mind the guns' range of 300 m. Then build it with the growth
code in `Environment/PurpleDeathGrowth/`. That code belongs to the Paris session: read it, do not change it; ask `main`.

**cinema:** intro film and tour, one short film per stage change (lie falls, guns move, column arrives), victory and defeat, all voice lines as script. Style and pipeline of Warsaw.
No new recordings: silent placeholders with subtitles.

## 7. Objects that the mission switches

All implement `IVelbertStateful`, a copy of `IWarsawStateful` (rules: `Saved/Warsaw/mission/interface_ready.txt`): `SetVelbertState(int32 State, bool bInstant)`,
`GetVelbertState()`. `mission` publishes it first and writes `V:/RR_Velbert/mission/interface_ready.txt`; until then build the looks, not the switch.

| Tag | Package | States |
|---|---|---|
| `VEL_Mill_1`..`3` | workshop | 0 lit, 1 dark, 2 destroyed (has health) |
| `VEL_Evacuation` | workshop | 0 tanks under repair, 1 ready, 2 gone |
| `VEL_Lie_1`..`3` (ring, light strings, switch post, chimneys) | decoy | 0 dark, 1 lit, 2 fallen |
| `VEL_Dummy_<lie>_<1..4>` (three halls and the gasometer; 1 and 4 stand at the start) | decoy | 0 empty plot, 1 standing, 2 standing and lit, 3 burnt (has health) |
| `VEL_Train_1`..`3` | living | 0 still, 1 running, 2 derailed |
| `VEL_ControlBunker` (yaw 110, not the 40 of the layout), `VEL_ObservationPost` | guns | 0 Shield, 1 ours |
| `VEL_GunPlace_1`..`3` (emplacement only; the guns are units) | guns | 0 empty, 1 in use, 2 destroyed |
| `VEL_BrokenBridge` | bridges | 0 broken, 7 m wide; 1 mended, 12 m wide, open for all tanks (navigation switches too) |
| `VEL_Demeter_1` (22400,-12400), `_2` (22400,8200), `_3` (24600,30800) | death | 0 cold, 1 basket lit, 2 growth lives, 3 dead husk |
| `VEL_OpeningLamp` | decoy | one lamp on a pole at (400,-21600), only for the opening film: 0 dark, 1 lit, 2 gone |
| `VEL_HQ` | mission | anchor of the headquarters lines, no states |

**Navigation that opens in play:** a way that is shut for a unit class when the map is built can never open for it in play, because empty navigation tiles are not saved.
Build the map with the way open and shut it at BeginPlay. So hb2 is open in the editor for all classes, and shut for medium and heavy tanks only in a running game.

A dummy must be worth looking at in all four states: from 40 m a real hall, from 15 m painted canvas on poles.

## 8. Order and hand-back

1. `mission` publishes the interface; `terrain` rounds 1-2 with stand-in boxes; asset agents model and preview.
2. Terrain does **8 rounds**. After 2, 4, 6 and 8 a fresh critic measures and `main` passes the points on. Packages go in from round 3 on.
3. Everything placed by round 6; rounds 7-8 only improve. Then the mission is tested on the real map through its checkpoints.

End with `V:/RR_Velbert/<package>/handback.md` (one page) and the same text as your final message: what is built (paths); what you checked and how (numbers, picture
paths); what you did **not** check; decisions; what others must do. Say plainly what failed or is a stand-in. "Done" means loaded or run, not written. Keep
`notes.md` so that work can go on after a break. Messages to `main`: short, details in a file.
