# Ger_Warschau: build contract

Every agent that works on the Warsaw campaign map reads this first. Mission design: [WarsawMission.md](WarsawMission.md). Layout and
clock: `MapDesigner/Warsaw/BRIEF.md`, `MapDesigner/Warsaw/warsaw_C.layout.json` (picture `warsaw_C_look.png`, generator `variant_c()` in
`gen_warsaw.py`). Started 2026-12-25 on the owner's order: "fully implement MAP C". The bar: at least as good as `Ger_Berlin`.
Do not wait for answers from the owner. Take the sensible choice, build it, and list it under "Decisions" in your hand-back.

**Learn from Paris first.** `Coop_Paris` was built the same way one day earlier. Before you make a tool, read the matching one in
`Source/Tools/ParisMap/` and the hand-back in `Saved/Paris/<package>/handback.md`; copy the method, not the look.

## 1. Rules that prevent damage

- Follow `CLAUDE.md` (Editor use) and, for C++, `Source/AGENTS.md`. For models, `CustomMapItems/AGENTS.md`.
- Before each batch of asset changes run `Source/Tools/AgentEditor/status.ps1` and follow its row.
- **Every heavy process goes through the lock tool**, no exceptions. The queue is shared with the Paris team and other sessions. Hold a
  slot only while the process works (at most about 20 minutes), never while you think or model.

  ```bash
  python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/run_locked.py ue    <you> -- <commandlet or -nullrhi editor ...>
  python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/run_locked.py gpu   <you> -- <anything that renders, Blender renders too>
  python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/run_locked.py build <you> -- <UBT build>
  python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/run_locked.py map   <you> --gpu -- <editor that saves Ger_Warschau>
  ```

  Exit code 75 = the slot did not come free. Run long ones as a background command. Batch: one import run and one picture run for
  everything you have, never one asset at a time.
- **C++ builds: only through the shared tool.** Builds asked for at the same time run once; exit 0 = your code is in the DLL.
  Finish and save your set of edits first, then:

  ```bash
  python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/shared_build.py dev <you>     # or dbg
  ```

  Single-file compiles (`Build.bat -SingleFile`): run `shared_build.py yield` first, or use `mission/check.sh <file.cpp>`, which does.
  An error in somebody else's file: wait five minutes and call it again. Do not start `Build.bat` or `run_locked.py build` yourself.
- **Small Blender previews** (EEVEE or Workbench, at most 1280 px, about 2 minutes) have their own lane and do not wait behind the Unreal
  picture jobs: `run_locked.py preview <you> -- <Blender command>`. Baking and Cycles still need `gpu`.
- **Never use the console command `set` on a component class in a running game** (`set SkeletalMeshComponent ...`). Every unit on the map
  lost components after it, and the game crashed when a tank moved (25 December, 08:07). Set the value in the test's own code instead.
- **Memory is short** (64 GB, often 10 GB free). One Blender process per agent. Model in background Blender without a lock.
- "Unable to allocate" errors mean Windows cannot reserve more memory, even when RAM is free. The lock tool now waits for that before a job
  starts (exit 75 after 8 minutes: try again later). Keep light scripts light: load big files in parts, no numpy pools with many workers.
- **Use the DebugGame editor for asset work**: `UnrealEditor-Win64-DebugGame-Cmd.exe` / `UnrealEditor-Win64-DebugGame.exe`. Only jobs that
  need C++ written today use the Development editor. Warsaw code builds are Development.
- No shared editor (`ensure.ps1`) and no uecp MCP tools: they lock the game DLL for everybody. Use commandlets or a throwaway editor with
  `-unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate`.
- **End an editor with its own quit command and give it several minutes.** Editors that were cut off stay stuck in Windows and hold
  memory and files until a restart of the PC. Two such dead editors (pid 30984, 23712) exist now; leave them.
- Close only processes that you started yourself, by process id.
- **No git writes at all.** The owner did not ask for commits.
- Never delete or overwrite something you did not make. Existing assets are read-only: duplicate, then change the copy. Coop_Paris and its
  files belong to a team that is still working: read, never write.
- No engine source changes. C++ builds use `-NoEngineChanges`; if that refuses, add `-NoHotReload -Module=RTS_Survival`.
- D: has about 165 GB free. Keep renders small, delete your own scratch, stop below 60 GB free.
- No downloads, no paid or outside services (no ElevenLabs). Never write the owner's name or project into anything that leaves this PC.
- Pictures of the running game: start with the console command `scalability 3`. This PC's settings have shadows and post process at 0.

## 2. Names and folders

| What | Where |
|---|---|
| Map | `/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau` |
| Data assets of this map | `/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/` |
| Environment assets | `/Game/RTS_Survival/Blueprints/Environment/Warsaw/<Package>/` |
| Stage and mission Blueprints | `/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Warsaw/` |
| Mission C++ | `Source/RTS_Survival/Missions/Warsaw/` |
| Blender sources | `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Warsaw<Package>/` |
| Scripts | `Source/Tools/WarsawMap/<package>/` |
| Scratch, pictures, logs, hand-backs | `Saved/Warsaw/<package>/` |
| Docs | `Source/Docs/Environment/Warsaw<Package>.md`, one page; the orchestrator edits `Docs/README.md` and this file |

Asset prefix `WAR_` (`SM_WAR_...`, `BP_WAR_...`, `MI_WAR_...`). Units cm, +X north, +Y east, origin = map centre. Meshes are modelled in the
map's orientation (yaw 0 = as in the layout), pivot at the footprint centre on the ground.

**Heights:** river road, Powisle and Praga = 0. Upper city = +1200. River bed = -300. Island top = -100. Escarpment face 26 m wide.
Play area x -31000..31000, y -37500..37500.

## 3. Who owns what

| Agent | Owns (nobody else edits this) |
|---|---|
| `terrain` | `Ger_Warschau.umap`, landscape, layers, dressing, lighting, navigation, resource fields; `Tools/WarsawMap/terrain/` |
| `mission` (own session) | `Source/RTS_Survival/Missions/Warsaw/**`, stage Blueprints, data assets, enemy placement, HUD, skip-forward |
| `death` | the Purple Death of this map: `WarsawPurpleDeath.md`, `Environment/Warsaw/Death/`. The shared code in `Environment/PurpleDeathGrowth/` belongs to the Paris team until they are done: extend it by asking the orchestrator |
| `cinema` | `Docs/Campaign/WarsawCinematics.md`, `WarsawVoiceLines.md`, `Tools/WarsawMap/cinema/` |
| `living-river`, `living-city` | `Environment/Warsaw/LivingRiver/`, `LivingCity/`, their sounds |
| eight asset agents | section 5, each its own package folder |

**Placing things on the map.** Only `terrain` saves the map. Everybody else delivers `Saved/Warsaw/<package>/placement.json`:

```json
{"package": "Citadel", "prefix": "WAR_CIT_",
 "actors": [{"label": "WAR_CIT_MainGate", "class": "/Game/.../BP_WAR_MainGate.BP_WAR_MainGate_C",
             "at": [25800, -20000, 1200], "yaw": 0, "scale": 1, "ground": true, "tags": ["WAR_MainGate"], "props": {}}]}
```

`ground: true` seats the actor on the landscape under its pivot. The importer deletes every actor with the package's prefix first, so a
package can be delivered again. A package that needs more than spawning ships `place.py` with `run(world)`.

## 4. The map file

- Before every save copy the old file to `Saved/Warsaw/map_backups/` (one folder per save, keep the last 6) and compare sizes: a big drop
  means the navmesh was lost. Save only when `is_navigation_being_built` is false. Keep the umap under 95 MB (GitHub limit 100).
- The file-driven editor (`warsaw_editor_server.py`, `warsaw_cmd.py`) is a copy of the Paris one; environment variable `WARSAW_CHANNEL` =
  your agent name.

## 5. Asset packages

The layout decides positions and footprints. Reuse existing kits where the look allows it (Berlin ruin kit, Haussmann walls, Berlin
harbour, rail yard, Greenhouse, Oder-Warthe Werke) and spend the work on what makes this Warsaw.

| Package | Contents |
|---|---|
| `Citadel` | Star fort in dark red brick: wall kit with battered face, earth bank and parapet along the layout's wall line, main gate (north) with doors that can be shot, inner wall and inner gate, second way in (sealed postern, dug open from the Old Town), barracks block, battery position, watch posts |
| `Vault` | Seed vault: four grain silos on one plinth that burn one after another, conveyor and seed store; ammo dump; weigh station with a sign that shows the next convoy road; rail junction points; grain heaps, sacks, crates; Harvest dressing for grain trucks |
| `River` | The five crossings and slipways, quay wall, stranded steamer, barge wrecks, Berling's boats, pier stumps of the two bridges, sludge surface for both channels, cracked bed details |
| `Pockets` | The three yards: Haberbusch brewery (kettles, chimney, malt floor), Powisle power station (boiler halls, stacks, gun platform on the roof), Old Town yard (cellars, tunnel mouth). Each with gates for trucks, a visible food store and barricades |
| `Landmarks` | Royal Castle ruin, toppled Sigismund's column, theatre ruin on Theatre Square, Prudential tower ruin, Central Station hall, Saxon Garden colonnade remains with fountain |
| `Tenements` | Warsaw house ruins that take shell holes: four to five storey tenements with courtyards, narrow gabled Old Town houses, low Praga houses with intact plaster; rubble heaps, 1944 barricades of paving slabs, toppled tram, kiosks |
| `Escarpment` | Retaining walls and brick arcades for the slope, stone steps (three, infantry), the Karowa ramp's curved viaduct walls, parapets for Mostowa and Ksiazeca; Praga: St Florian's, station, zoo enclosures; palm house (from the Greenhouse kit, can be lit) |
| `Poles` | Polish fighters: one squad with its own look (rifle, support weapon), defenders for the pockets, portrait look for the leader, flags and armbands. Template: the Berlin Burrowers squad |

**Switchable objects.** Everything the mission changes implements the interface `IWarsawStateful`. It exists in the Development
and the DebugGame editor; rules for an implementation: `Saved/Warsaw/mission/interface_ready.txt`.
`SetWarsawState(int32 State, bool bInstant)`. `bInstant` = true is the skip-forward: jump to the end look without effects or sound.

| Actor (tag) | States |
|---|---|
| Silo 1-4 (`WAR_Silo_1`..`4`) | 0 whole, 1 burning, 2 burnt |
| Main gate (`WAR_MainGate`) | 0 shut (has health, normal damage opens it), 1 broken |
| Second way (`WAR_SecondWay`) | 0 sealed for everyone, 1 dug open (5 m or wider, medium tanks) |
| Pocket yards (`WAR_Pocket_Brewery`, `_Power`, `_OldTown`) | 0 hungry, 1 joined, 2 fallen (burnt, Harvest flag) |
| Weigh station (`WAR_Weigh`) | 0 Harvest, 1 captured, 2 next convoy south road, 3 next convoy river road |
| Ammo dump, rail junction (`WAR_Dump`, `WAR_Junction`) | 0 whole (has health), 1 destroyed |
| Palm house (`WAR_PalmHouse`) | 0 dark, 1 lit |

Blocking objects that open (gates, second way) also switch their navigation.

## 6. The mission in one table (numbers live in one data asset, `DA_Warschau_Tuning`)

| Stage | Starts | Ends |
|---|---|---|
| Praga | begin play: location intro, short tour of the river and the Citadel, base | HQ deployed and grain truck captured or 5 min |
| The dry Vistula | after Praga | a landing on the west bank is held |
| The hungry pockets | after the landing: food, convoys, raids | the player breaches the Citadel (any time) |
| The Citadel | at the breach: vault burns | vault reached with seed left = victory; vault burnt or HQ lost = defeat |

Side stages: grain truck, weigh station, ammo dump, rail junction, palm house, Berling's boats, keep the HQ. Clock, food, convoys, raids and
gifts exactly as in `BRIEF.md`. Two rules there still need the owner's OK, so they are plain numbers in the data asset: 3 trucks
until a pocket joins; the vault burns 120 s plus 120 s per joined, living pocket.

**Skip-forward (owner's demand):** every stage and every side event can be started alone within seconds: console commands, a start-at option
for the editor, and a time-lapse for the clocks. `mission` designs it, writes `Docs/Campaign/WarsawTesting.md`, and every stage is tested
through it.

## 7. Quality rules from the owner

- 1976, 32 years after the city was razed: worn, sooty, overgrown, heavy. No neon, no cartoon outlines, no clean plastic.
- **Tone, hard rule:** the Poles are equal partners. The Ghetto, Muranow, the Umschlagplatz, Wola and Pavilion X are never a location, label,
  line or set piece; the ground between brewery and Citadel stays nameless rubble. No Sturmtiger. No German column from the west.
- **A living map:** the owner found Paris too dead beside Berlin. Ambience, battle music, fog of war, smoke round ruins, fires at houses,
  birds with fitting sounds and moving parts with sound are part of "done".
- **Performance:** 60 FPS on an RTX 3060. Nanite off unless the neighbours use it, LODs above 2,000 triangles, no per-object ticking,
  instances for repeated props, no new master material where an existing one works.
- **Camera:** the player looks down at 45-60 degrees from 20-60 m. Judge every asset from there.
- Buildings take shell holes with the existing system (`WallChunkDamage.md`, `BerlinRuinKit.md`). Never seat props by actor bounds.
- Text a player reads is short and plain and never explains the obvious.
- Stage Blueprints: one per stage, flat `Missions[]`, waits through `ScheduleSingleCallback`, readable graphs.

## 8. Hand-back

End with `Saved/Warsaw/<package>/handback.md` (at most one page) and the same text as your final message: what is built (paths); what you
checked and how (numbers, picture paths); what you did **not** check; decisions you took; what others must do. Say plainly what failed or is a
placeholder. "Done" means loaded or run, not written. Keep working notes in `Saved/Warsaw/<package>/notes.md`, so the work can go on after a
break. Need something from another area? Write it in the hand-back or message `main`.

## 9. Reaching each other

SendMessage works by id only. Keep messages short; put details in a file. The mission session is separate: ask `main` to pass a message on.

| Agent | id | Agent | id |
|---|---|---|---|
| terrain | `aa107635e4ae4fc08` | vault | `a7a70c03463b468d4` |
| death | `a96dc7d6787a61080` | river | `a863abb36a4089f24` |
| cinema | `a0f6f2f04f0f445e8` | pockets | `a71256d8bc1f02b5d` |
| living-river | `a98a0bbc1ef287fd9` | landmarks | `aca52ce261c1c6539` |
| living-city | `ab6d327e5c9689890` | tenements | `abec0681276b24a49` |
| citadel | `a32aea5e8838dfdc2` | escarpment | `a003b359db1334e1f` |
| poles | `a9aa61e325299b6ee` | | |

## Look and tone rules (added after the first pictures)
- No Harvest emblem on a red field on this map (flags, banners, posters). Use grey-green sacking or bare concrete with an ochre or white stencil;
  the drawing is `harvest_flag()` in `Source/Tools/WarsawMap/pockets/pockets_textures_gen.py`. Official Harvest assets stay unchanged.
- No green smoke or steam: it reads as poison gas over houses. `NS_BerlinAtmo_*` takes its colour from Berlin's map and turns green elsewhere;
  use `NS_WAR_ATM_*` of Living City.
- Judge every picture for tone at the player's zoom: flags, smoke colour, signs.

## Waiting without load
`python Source/Tools/WarsawMap/wait_pid.py <name>=<pid> [<name>=<pid>]` ends as soon as one of the processes ends and starts nothing itself.
Use it instead of loops that start `powershell`, `grep` or `sleep` every few seconds: with about 1,000 processes on this PC a shell sometimes
cannot start any more ("fork: Resource temporarily unavailable"), and then a command fails without a message. Repeat such a command once.

### Never wait inside an editor

An editor that is open only to wait still holds a slot, and a C++ build waits until every editor of its configuration has closed. On 12-25 one
texture job blocked the mission's build this way from 06:05 on. So: test with a small Python loop whether all files can be opened for writing,
then ask for the slot, start the editor, test once more, import, save, close. If a file is held again, close the editor and wait outside.

Withdraw a queued picture job when it would show an old state. One job per package in the graphics queue.

## Imports and games on the map
A game or editor that has Ger_Warschau open holds the files of every asset it loaded; an import then fails with "Error Code 32" after minutes of
retries and leaves a mix of old and new assets (on 2026-12-25: 78 assets not saved). So:
- do not import into a folder the map uses while your own test or picture job has the map open; if another package's job has it open, wait for it;
- after every import, search the log for `Error saving`. For each file named there, check by its date on disk that a later try saved it
  (Escarpment's script tries again at the end); if not, repeat the import, and tell `terrain` before it builds.

`run_locked.py` starts our jobs at least 20 s apart and only when 13 GB stay free after young editors have grown (Windows ran out at 04:30).
Exit code 75 means "no memory within 10 minutes": queue the job again.

### Import window
The orchestrator can hold back new games for up to 20 minutes, so that waiting imports get through: `open_import_window.py <minutes>` (0 ends it).
`run_locked.py` and `mission/limit.py` obey it by themselves:
- running games are not stopped, they end normally; commandlets (`-run=...`), automated tests inside `mission/job.sh` and C++ builds always start;
- a game or editor that is not queued yet, and terrain's map build, waits in front of the queue; a picture job that gets the card waits in its slot;
- any other game that gets its slot during the window ends with **exit code 75** and the text "import window, start this again in N s". That is no
  fault of your work: start it again.
A new shell script that opens a map itself belongs in `MAP_SCRIPTS` in `run_locked.py`. With `WARSAW_PASS_WINDOW=1` one command passes the window;
only when the orchestrator said so for that command. Berlin and Paris games do not take part.

### Pictures first
While a Warsaw picture job waits, Warsaw tests without pictures use at most two Development slots together. A further test waits in front of the
queue, at most 20 minutes, and then queues as usual. That is no fault. Terrain is exempt.

Settings: `scalability N` saves into the one `GameUserSettings.ini` of this PC, the owner's. `run_locked.py` therefore gives every job a file of its own
(`Saved/Warsaw/settings/<pid>.ini`, through the environment variable `UE-CmdLineArgs`). Never start an engine program with `scalability` outside of it.

In a fresh editor, wait for "Shaders left to compile 0" in the log before the first picture. Until then Unreal draws stand-in materials: a soil decal of the wheat fields looked like a black strip with a hard edge (12-25, 08:55), and the same view was right at 08:24. A fault that is in one picture only is checked in the running game first.

### Swapping a place in the queue
The orchestrator can give the place of one waiting job to a more urgent one:
`swap_place.py <text in the giver's command> <asker> -- <command>`.
- The giver and the asker need the same editor configuration (Development or DebugGame). One swap at a time.
- The asker's command starts in the giver's slot, in the asker's folder and with its `WARSAW_*` variables.
- The giver's job ends with **exit code 77**. That is no fault of your work: queue it again.
- Only the orchestrator swaps places. Berlin and Paris jobs never give theirs away.

- **Trap (26 December):** the build scripts copy `MI_ParisRuin_*` when one of our own instances is missing. Paris gets new masters with relief, so such a copy would show the Paris look. Never delete our instances under `Environment/Warsaw`; copy a missing one from another Warsaw instance.
