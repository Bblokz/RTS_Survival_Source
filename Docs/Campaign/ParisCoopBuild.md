# Paris co-op: build contract

Every agent that works on Coop_Paris reads this first. The game design is [ParisCoopMission.md](ParisCoopMission.md), the
layout is `MapDesigner/ParisCoop/paris_A.layout.json` (picture: `paris_A_look.png`). Started 2026-12-24 on the owner's order:
"fully implement the coop map". The owner is away: do not wait for answers. Take the sensible choice, build it, and write it
under "Decisions" in your own hand-back.

## 1. Rules that prevent damage

- Follow `CLAUDE.md` (Editor use) and, for C++, `Source/AGENTS.md`. For models, `CustomMapItems/AGENTS.md`.
- Before each batch of asset changes run `Source/Tools/AgentEditor/status.ps1` and follow its row.
- **Every heavy process goes through the lock tool**, no exceptions. Hold a slot only while the process works (at most about
  20 minutes), and never while you think or model.

  ```bash
  python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py ue    <you> -- <commandlet or -nullrhi editor ...>
  python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py gpu   <you> -- <anything that renders>
  python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py build <you> -- <UBT build>
  python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py map   <you> --gpu -- <editor that saves Coop_Paris>
  ```

  Exit code 75 means the slot did not come free. Run long ones as a background command.
- **Pictures of the running game: start every run with the console command `scalability 3`.** The settings file of this PC has shadows, post
  process and textures at 0. That removes all cast shadows and the cloud shade of the sun, so the ground looks nearly white. Judge the look at
  Epic. The fixed terrain views come from `Source/Tools/ParisMap/terrain/run_game_shots.sh <tag>` (it takes Epic and low settings in one run).
- To measure frame cost, use `run_locked.py quiet <owner> -- <command>`: it holds the whole PC. Keep it under 8 minutes; the command must not
  call `run_locked.py` itself.
- **End an editor with its own quit command and give it several minutes.** Do not stop the script or task that started it while it works.
  On 12-24 two editors whose script was cut off stayed stuck in Windows: they kept 20 GB and the game DLL until a restart of the PC.
- **Use the DebugGame editor for asset work** (imports, placement, pictures): `UnrealEditor-Win64-DebugGame-Cmd.exe` and
  `UnrealEditor-Win64-DebugGame.exe`. It has its own game DLL and its own 3 slots, so it does not wait for the mission's code
  builds. The lock tool recognises the name; for a wrapper script add `--debuggame` before the `--`. Only jobs that need C++
  written today use the Development editor (plain `UnrealEditor`), and all Paris code builds are Development.
- Unreal runs one code build at a time for the whole engine, also for the other project copies. The `build` kind waits for that
  first and only then closes the editor slots. Never stop another session's build.
- Do not use the uecp MCP tools and do not start the shared editor (`ensure.ps1`): it would lock the game DLL for everybody.
  Use commandlets or a throwaway editor with `-unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate`.
- Close only processes that you started yourself, by process id. Other sessions and the owner use this PC too.
- **No git writes at all** (no add, commit, stash, checkout, reset). The owner did not ask for commits.
- Never delete or overwrite something you did not make. Existing assets are read-only for you: duplicate, then change the copy.
  Exceptions are listed in section 3.
- No engine source changes. C++ builds use `-NoEngineChanges`; if that refuses, add `-NoHotReload -Module=RTS_Survival`.
- D: has about 200 GB free. Keep renders small, delete your own scratch, and stop below 60 GB free.
- No downloads and no paid or outside services (no ElevenLabs runs).
- Never write the owner's name or project into anything that leaves this PC.

## 2. Names and folders

| What | Where |
|---|---|
| Map | `/Game/RTS_Survival/Maps/COOP/Coop_Paris` (git-ignored folder, so back it up yourself, section 4) |
| Environment assets | `/Game/RTS_Survival/Blueprints/Environment/Paris/<Package>/` |
| Mission, stages, data assets | `/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/` |
| Purple Death content | `/Game/RTS_Survival/Environment/PurpleDeathGrowth/` |
| Blender sources | `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Paris<Package>/` |
| Scripts | `Source/Tools/ParisMap/<package>/` |
| Scratch, pictures, logs, hand-backs | `Saved/Paris/<package>/` |
| Docs | `Source/Docs/Environment/Paris<Package>.md`, one page, short; do not edit `Docs/README.md` (the orchestrator does) |

Units are cm, +X north, +Y east, Z 0 = street level. The Seine bed is about -480. Static meshes are modelled in the map's
orientation (yaw 0 = as in the layout), with the pivot at the footprint centre on the ground.

## 3. Who owns what

| Agent | Owns (nobody else edits this) |
|---|---|
| `paris-terrain` | `Coop_Paris.umap`, landscape, layers, city dressing, lighting, navigation, resource fields; `Tools/ParisMap/terrain/` |
| `paris-mission` (own session) | `RTS_Survival/Game/Coop/**`, the lobby's map list, mission Blueprints and data, crowns, the hold, gifts, HUD, Soviet AI behaviour |
| `paris-death` | `RTS_Survival/Environment/PurpleDeathGrowth/**`, its materials, nests, arteries, mother nest logic, `Docs/Environment/PurpleDeathGrowthSystem.md` |
| `paris-cinema` | `Docs/Campaign/ParisCoopCinematics.md`, `ParisCoopVoiceLines.md`, `Tools/ParisMap/cinema/` |
| `paris-living` | `Environment/Paris/Living/`, `Tools/ParisMap/living/`, its sounds |
| asset agents | their own package folder |

Need a change in somebody else's area? Write the request in your hand-back, or message the owner of the area if you can.

C++ compiles as one module: never leave the tree in a state that does not compile. Finish a set of edits quickly, build, and
only then go on. If a build fails in a file you do not own, wait five minutes and build again before you report it.

**Placing things on the map.** Only `paris-terrain` saves the map. Everybody else delivers `Saved/Paris/<package>/placement.json`:

```json
{"package": "Tower", "prefix": "PAR_TOWER_",
 "actors": [{"label": "PAR_TOWER_Stump", "class": "/Game/.../BP_ParisTower_Stump.BP_ParisTower_Stump_C",
             "at": [-8300, -5000, 0], "yaw": 0, "scale": 1, "ground": true, "props": {}}]}
```

`ground: true` seats the actor on the landscape under its pivot. The importer deletes every actor with the package's prefix
first, so a package can be delivered again. A package that needs more than spawning ships a `place.py` with `run(world)`.

## 4. The map file

- Before every save copy the old file to `Saved/Paris/map_backups/` (keep the last 6), and compare the size after the save: a big
  drop means the navmesh was lost. Save only when `is_navigation_being_built` is false.
- `Source/Tools/ParisMap/paris_editor_server.py` and `paris_cmd.py` are the file-driven throwaway editor, as for Berlin. Set the
  environment variable `PARIS_CHANNEL` to your agent name for both.

## 5. Fixed sizes

The layout JSON decides positions and footprints. Heights and extras:

| Object | Size (north-south x east-west x height) | Notes |
|---|---|---|
| Tower stump | 75 x 75 x 35 m, legs 15 x 15 m at (-5300/-11300, -2000/-8000) | at (-8300, -5000). The heart opens in the middle, units drive between the legs. The first floor must have a large hole so the camera sees them |
| Tower wreck | spine in feature `wreck_deck`, about 145 m long | 14 m clear, flat enough to drive (slopes under 20 degrees), foot and head seated on the banks; joins the crown circle at (-4300, -4900) |
| Arc de Triomphe | 27 x 13 x 28 m at (14000, 2500) | long side north-south as in the layout; the passage runs along Y, tanks may pass if it stays 6 m clear |
| Les Invalides | dome block 20 x 26 x 32 m at (-16200, 8000), court walls 30 x 7 x 8 m at (-12200, 4500) and (-12200, 11500) | crown circle in the court at (-13500, 8000) |
| Bir-Hakeim bridge | 94 x 10 m at (-3850, -20000), yaw 7 | deck at street level, all vehicles |
| Concorde bridge | 94 x 7 m at (-140, 25000), yaw 5 | infantry, team weapons, light tanks; damage shows why |
| Seine | 70 m wide, quay walls 4.8 m, bed impassable except the 5 m strip and the stairs | `strip` paths in the layout |
| Ecole Militaire | 20 x 60 x 14 m at (-20900, -2300) | blocks movement |
| Gare d'Orsay, Grand Palais | 26 x 56 m at (-7300, 16500); 26 x 50 m at (8800, 12500) | open ruins with metal fields inside, vehicles drive in |
| Catacomb entrance | about 12 m across | three: (16200, -2700), (-16200, 1600), (-9000, -10300) |
| Metro station | 14 x 14 m, actor at (-2050, 12940) on the bed against the south quay wall, yaw 3.6, open side to +X | infantry only. Squads step out near (-1000, 13050); firm ground at least 5 m wide joins that spot to the south metro stair and the strip. Trigger and spawn come from the actor (`GetRescueExitLocation`), not from the layout point (700, 14000) |

**Light-only bridge:** a nav-only box over the Concorde deck with a `NavAreaMeta_SwitchByAgent` area that is Null for the medium
and heavy agents, as `BP_NavArea_FL_IceNoHeavy` does on Frozen Lake. `paris-terrain` places it.

## 6. Quality rules from the owner

- Everything looks like the 1945-1976 ruined world of this game: worn, sooty, heavy. No neon, no cartoon outlines, no clean plastic.
  The Purple Death is plum-black wet glue and vessels that glow only faintly.
- **Performance:** target 60 FPS on an RTX 3060. Nanite off unless the neighbours use it, LODs on everything above 2,000 triangles,
  no per-object ticking, instanced meshes for repeated props, no new master material where an existing one works.
- **Camera:** the player looks down at about 45-60 degrees from 20-60 m. Check every asset from there, not at eye level.
- Ruins and buildings take shell holes with the existing hole system (`WallChunkDamage.md`, `BerlinRuinKit.md`).
- Text a player reads is short and plain, and never explains the obvious.
- Mission Blueprints: one per stage, flat `Missions[]`, waits through `ScheduleSingleCallback`, readable graphs. Data assets of
  the map live together in one folder.

## 7. Hand-back

End your work with `Saved/Paris/<package>/handback.md` (at most one page) and the same text as your final message:

1. What is built, with asset paths.
2. What you checked and how (numbers, picture paths), and what you did **not** check.
3. Decisions you took for the owner.
4. What others must do (placement, hooks, renders still needed).

Say plainly what failed or is a placeholder. A thing is "done" only when it was loaded or run, not when it was written.

## 8. The seam between the mission and the Purple Death

`paris-death` writes `Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h` first, with these calls and a stub that
compiles, then creates `Saved/Paris/death/interface_ready.txt`. After that the signatures only change by agreement.

```cpp
// Host only. Ids: Nest_Arc, Nest_Invalides, Nest_Tower, Heart, Artery_Arc, Artery_Invalides, Artery_Tower.
void WarnNest(FName Id, const FVector& Location, float Seconds);             // shaking ground, purple light
bool OpenNest(FName Id, const FVector& Location, float ReachCm, float FrontCmPerSecond);
bool OpenArtery(FName Id, const TArray<FVector>& Spine, const FVector& WeakSpot);
bool OpenHeart(FName Id, const FVector& Location, float ReachCm, float SurgeStepCm, float SurgeCapCm, float SurgeSeconds);
void SetHeartVulnerable(FName Id, bool bVulnerable);
void KillGrowth(FName Id);                                                   // wither, also used by the mission
// Both sides.
bool IsCovered(const FVector& Location) const;
float GetCoveredFraction(const FVector& Centre, float RadiusCm) const;       // 0..1, for swallowed crowns
FOnPurpleDeathKilled OnKilled;                                               // (FName Id, int32 KillerPlayer), host
// Network: the mission session carries these bytes, the growth code never opens its own channel.
FOnPurpleDeathHostEvent OnHostEvent;                                         // small byte rows, host
bool ApplyHostEvent(TConstArrayView<uint8> Row);                             // guest
void CaptureState(TArray<uint8>& Out) const;                                 // rejoin
bool ApplyState(TConstArrayView<uint8> State);
```

Damage to nests, arteries and the heart uses the normal damage path, so every weapon works on them. The mission decides when
things open and what a kill means; the growth code decides how they look, spread, hurt and die.

## 9. Reaching each other

Agents are not reachable by name, only by id (SendMessage, `to` = id). Keep messages short; write details in a file.

| Agent | id |
|---|---|
| terrain | `aae5e6d80e9ece364` |
| death | `a5fe9b6eeb9dcd2d0` |
| organisms | `a985d375fd45c0671` |
| cinema | `a3db39a72f861809d` |
| living | `a88960faa25e29b44` |
| tower | `a749ab776fd71af31` |
| arcinvalides | `ad1ed6ed4f07a1e06` |
| haussmann | `a5d7eafb8357e3ec1` |
| seine | `aa1911712cfae2691` |
| catacombs | `af867032237b78f2a` |
| streets | `a040a9c9f43e4a01a` |
| landmarks | `a1fbaf0fe1f8e164c` |

The mission session is separate: ask `main` to pass a message on. Tell `main` too when a change touches the layout or section 5.
