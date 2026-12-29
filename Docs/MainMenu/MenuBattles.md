# Main menu battles

The start map (`/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame`) is a copy of the Berlin mission map
(`Ger_Berlin`) with the mission taken out. Behind the menu UI it stages endless random German versus Soviet battles
round the Reichstag, in the Tiergarten, at the Friedrichshain ruins and in the ruined streets. A camera owned by the
director films them and now and then cuts away to a slow move past a landmark elsewhere in the city. The player only
interacts with the UI (`RTS_BP_StartController` sets UI-only input).

The old desert, steppe, meadow, winter and farm landscapes and their dressing are gone (replaced 2026-12-21). A backup
of the old map, if one is needed, is in git history (`StartGame.umap` before that date).

## How a battle plays

1. **Travel.** Every battle goes to a region (arena `Region`) picked at random among the ones the last battle was not
   in, each equally likely: `Reichstag` (forecourt, Brandenburg Gate square), `Tiergarten` (Victory Column square,
   woods), `Friedrichshain` (the crater by the flak tower, the ruins west of it) and `Streets` (Alexanderplatz, the
   central and southern lanes). Within the region the arena is a `PickWeight` pick.
2. **Flavour.** Each battle is combined arms, armoured, infantry or an air raid, which weights what the waves bring.
3. **Establishing shot.** The camera opens on a landmark move (an `ARTSMenuBattleVista`) of the battle's region while
   the opening skirmish drives `ApproachDistance` up to its lines. When the menu starts, the director already films
   the opening arena's region while the first roster loads. Whenever no unit is alive to film, the camera plays
   landmark moves (`shot=Waiting`), alternating between the battle's site and the others, never an empty square.
4. **Escalation.** Three to five reinforcement waves arrive every ~15 s from further back (`ReinforcementDepth`) and
   drive into the fight, up to `MaxGroundUnitsPerSide`; aircraft join from the second wave on. A side that is wiped
   out pulls the next wave forward.
5. **End.** After the last wave, the battle is decided when one side has no living ground units (or
   `MaxBattleSeconds` after that wave), the camera holds on the victors, fades out, and the next battle starts.

Vehicles and squads are drawn from the base pools, or at `VariantChance` (35%) from the variant pools, which the setup
harvests from `DA_UnitVariants` (combat variants only; all of them are German today). Ground units spawn on the navmesh
near their slot (`GetGroundedSpawnLocation`), never on a roof.

## Camera

Battle shots are 6.5 to 10 s, eased in and out: orbit, flank dolly, behind-a-line and high overview round the eased
centre of the living ground units. Chase and column shots exist but are not picked in Berlin: the ruins hide the one
unit they follow within a second or two.

Before a shot starts, its pose at the start, middle and end must stand free (no wall within 1.5 m of the camera) and
see the fighting: at least two of three sight lines (to the aim, beside it and above it) clear. The first of up to
eight picks that passes is played; else the high overview. A running shot whose view stays blocked for 1 s is cut.

After three or more battle shots, each next shot has a 35% chance to be a cutaway: a vista of another region (regions
equally likely, never the vista just shown). `RTS_MENU_BATTLE_SHOT` and `RTS_MENU_BATTLE_SHOT_BLOCKED` log every
shot and every forced cut.

## Pieces

| Class | Role |
| --- | --- |
| `ARTSMainMenuGameMode` (`MainMenu/`) | Parent of `BP_GM_StartGame`. Primes the game instance's player faction and spawns the start controller flagged as the main menu controller. |
| `ACPPController::bM_IsMainMenuController` | Set by that game mode. Skips the in-game controller setup the menu has no data for. |
| `ARTSMenuBattleArena` (`MainMenu/MenuBattles/`) | Placed per battle spot. Germans line up behind the origin facing along the arrow, Soviets face them `LineSeparation` away. Settings: spacing, approach and reinforcement depth, opening and wave sizes, unit cap, camera distance/height, region, pick weight. |
| `ARTSMenuBattleVista` | Placed per landmark move: camera start and end, look-at start and end (widgets in the viewport), field of view, duration, region, and whether it may open a battle (`bUseAsEstablishingShot`) and be cut to from another region (`bUseAsCutaway`). |
| `ARTSMenuBattleDirector` | Placed once. Holds the German and Soviet unit pools, collects the vistas, picks arenas and rosters, async loads the next roster, spawns, orders the attacks, decides, cleans up and starts the next battle. |
| `ARTSMenuBattleCamera` | Spawned by the director; the shots above. |
| `FRTSUnitOwnerSpawning` (`Utils/UnitSpawning/`) | Shipping-safe spawn of any unit Blueprint for a chosen player. |

Battle units leave the fog of war and are kept visible (`bKeepBattleUnitsOutOfFog`). `RTS_MENU_BATTLE_END` logs
`hiddenShownAgain`: above zero means something still hides units that left the fog. `-MenuBattleGameplayFog` plays
the battles in the fog instead. The placed `RTS_BP_EnemyController` is quieted (thinking starts only on a mission
trigger, no training, building or direct control) so it never takes the Soviet units over.

## Rebuilding the map

The tools are in `Source/Tools/MainMenu/BerlinBackdrop/`. They run in a throwaway DebugGame editor (the menu classes
must be in the loaded DLL) driven through a file command loop:

```
UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame_Berlin -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/MainMenu/BerlinBackdrop/menu_editor_server.py" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
python menu_cmd.py step2_strip.py
```

| Step | What it does |
| --- | --- |
| `step1_copy.py` | Opens `Ger_Berlin` and saves it as `StartGame_Berlin`. Never saves `Ger_Berlin` itself (skip-worktree; the mission map). |
| `step2_strip.py` | Deletes the mission manager, player start, enemy placements, objectives, supply points and every actor with an RTS component; sets `BP_GM_StartGame`; quiets the enemy controller. |
| `step3_menu.py` | Places the nine arenas (`MenuArena_*`), searches and places the vistas (`MenuVista_*`) and the director with its pools (`menu_pools.py`). Re-runnable. |
| `step4_sky.py` | Overcast sky atmosphere (no height fog: owner rule for the Berlin map) and the menu's player start. |
| `step5_horizon.py` | Rubble planes from the landscape edge to the horizon (`MenuHorizon_*`), so low shots see no black band. |
| `nav_rebuild.py` | Rebuilds the navmesh; prepend `SAVE_AFTER = True` to save. |
| `step6_swap.py` | Deletes the old `StartGame`, saves the open copy as `StartGame`. Delete `StartGame_Berlin` afterwards. |
| `step7_shadows.py` | Sun shadows up to 600 m in six cascades. The copy keeps Ger_Berlin's 70 m otherwise, and the menu's 50 to 200 m shots look flat. |
| `step8_edges.py` | The city past the map's edge: blocks of ruins (`MenuEdge_Ruin_*`) and two belts of fog (`MenuEdge_Fog_*`), see below. `EDGE_PARTS = ("fog",)` prepended redoes only the fog. |

`arena_search.py` scores arena candidates (slots on the heavy tank navmesh with nothing built on them, the lines
joined by a medium tank path). `capture_sites.py`, `overlay_sites.py` and `capture_vistas.py` render check sheets.

To change the map in place, open `StartGame` in the throwaway editor and run the step you need: steps 3 to 5, 7 and 8 work on
the open map; step 2 needs `MENU_COPY = "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame"` prepended. Save
with `nav_rebuild.py` (`SAVE_AFTER = True`). The map must stay under 100 MB
(GitHub's file limit); it is about 81 MB.

### The edges

- **Ruins:** about 2,000 pieces of the Berlin ruin kit in street blocks, 330 m out from the city on every side, one instanced
  component per mesh and tint. No collision and no navigation: units and the camera's clear-view test ignore them, so
  the step keeps them 26 m off the vista cameras itself. Past 130 m they cast no shadow.
- **Fog:** engine Local Fog Volumes in two belts, 18 volumes: middle (covers 95 %) and bank (closed). They need no height fog,
  which the owner does not want on Berlin. `BELTS` in the step holds distance, radius, optical depth and height.
- **At most 32 fog volumes in the whole map.** The engine keeps only the nearest 32 in a view
  (`r.LocalFogVolume.TileMaxInstanceCount`); with 51 the far bank vanished. The step stops above that.
- `capture_edges.py` renders check views over every side; `edge_survey.py` lists what stands where.

## Testing headlessly

```
UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject /Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame -game -windowed -resx=1280 -resy=720 -RenderOffscreen -unattended -nosound -MenuBattleShots=5 -MenuBattleQuitAfter=330
```

From Git Bash, set `MSYS_NO_PATHCONV=1` first, or the map path is rewritten. `-MenuBattleShots=<s>` saves screenshots
to `Saved/MenuBattleShots`, `-MenuBattleQuitAfter=<s>` exits. The log prints `RTS_MENU_BATTLE_*` lines for every
roster, spawn, shot, decision and end.
