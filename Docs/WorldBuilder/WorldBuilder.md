# World builder

An in-game map editor for players: shape and paint the ground, choose a landscape, place the game's objects, set start
positions and play the map in a skirmish. It is opened from the main menu.

Work happens in the worktree `D:/UE5Projects/RTS_WorldBuilder` (branch `world-builder` in the outer and the Source
repository). All code sits in `Source/RTS_Survival/WorldBuilder/`, all scripts in `Source/Tools/WorldBuilder/`, all new
assets in `/Game/RTS_Survival/WorldBuilder/`.

## Milestones

| | Goal | State |
|---|---|---|
| M0 | Prove in a packaged game that a landscape can be sculpted, painted, collided with and walked on at runtime | packaged run on Highlands passed 2026-12-22 06:40: collision (6084 traces, largest error 0.38 cm) and navmesh of all four agents follow the ground, 1008 x 1008 quads changed in 163 ms. A second run at 07:12 with pictures shows the sculpted ground and the painted layers (`Saved/WorldBuilder/shots/packaged_Highlands`). **Done.** |
| M1 | Main menu entry, builder level, camera, new / save / load | built; editor run 2026-12-22 08:09 passed: the WORLD BUILDER button of the start menu opens the builder, and the function behind Exit returns to the menu (the Exit button itself is not clicked by a test). Found and fixed there: leaving the builder crashed, because the hidden world that reads the models was still alive. Packaged run passed in the 09:02-09:26 round |
| M2 | Sculpt and paint tools, choice of landscape shader, undo | built; editor test passes at 1080p and 720p; passes in the packaged game, and all five landscapes pass there with correct pictures (09:26) |
| M3 | Object palette with pictures, place / move / rotate / delete | built; 361 catalog entries, 54 enemy units with pictures; editor test passes; an older package passed with 316 objects (07:13). "Ghosts of Stalingrad" is left out: the game spawns the ordinary PTRS squad for it. SU-152 has no class in the spawner |
| M4 | Start positions, resources, map checks | built; editor test passes; passes in the packaged game (07:13) |
| M5 | Custom maps in the skirmish lobby | editor run 08:17 passed: map, ground, objects, AI builds (0 -> 66 actors), paths between the bases for all four agents. Found and fixed there: only changed ground got a navmesh, so units could not move elsewhere; the whole navmesh is now built behind the loading screen (43264 tiles, 7-10 s). Packaged run passed 09:30 with the camera over the battlefield |
| M5.5 | Mission editor (owner, 2026-12-22): simple missions with objectives to destroy chosen buildings or groups of units; place enemy AI waves, drop ship reinforcements, patrols and attack-move waves | editor run passed: guards, patrol, both attack waves (marched up to 257 m) and the air drop arrive, again at 09:02 with the review fixes, objectives complete, victory screen shows. Packaged run passed 09:36, pictures of the base, the match and the victory scene checked. Found there: the victory and defeat scene of every mission was black in Shipping (see the merge notes) |
| M5.6 | Co-op maps (owner, 2026-12-22): option to make a map a co-op map, with a settings panel that defines the enemy AI's behaviour | two games in the editor passed 2026-12-22, victory and defeat, on host and guest; pictures of the victory checked. Before that the start was refused because no player start had the tag of a seat (`SpawnPlayerStarts`). In the package the lobby passed with the host alone; two games were refused there because `StandaloneTurrets` was not cooked (folder added). **Two games in the new package: open** |
| M5.7 | Screen in the layout of the StarCraft II editor with own icons; "New map" first asks for the kind of map, and tools that do not fit it are hidden (owner, 2026-12-22) | built after `UILayout.md`: picture toolbar, column with minimap, status bar, search in the palette, two-step dialog, 47 own icons. Editor test passes at 1080p and 720p with all pictures checked. **Packaged run open** |
| M5.8 | Skirmish maps between two PCs: up to four players, at most two of them people (owner, 2026-12-22) | two games in the editor passed 2026-12-22 on host and guest: two people against two AI players, one against one, and mixed teams with a defeat of the host; the co-op victory passes again after it. **Packaged run open.** See "Skirmish between two PCs" in `MissionsAndCoop.md` |
| M5.9 | Mirror options in a dialog of their own, and points for enemy forces (owner, 2026-12-22) | editor tests pass at 1080p and 720p, and the mission test plays a map whose attack wave, patrol and air drop use points; one review done (`Saved/WorldBuilder/agents/review5`): nine findings fixed. The tenth, a report for a missing editor in the drawing code of the names, is left out: it would repeat every frame. **Packaged run open.** See "Mirror" below and "Points" in `MissionsAndCoop.md` |
| M5.10 | Regions, more kinds of objectives, player settings and a difficulty per force (owner, 2026-12-22) | done; unit tests, builder, skirmish, mission won and lost pass in the editor and in the package (2026-12-22); the two-player co-op match passes in the editor (2026-12-23); **the five packaged two-player matches still to run** |
| M5.11 | Triggers and messages with a portrait (owner, 2026-12-22) | done; unit tests, builder, mission won and lost, skirmish and the two-player co-op match pass in the editor (2026-12-23); not in a package yet. See "Triggers" in `MissionsAndCoop.md` |
| M6 | Review, full test pass, merge notes | fourth review done 2026-12-22 (`Saved/WorldBuilder/agents/review4`): nine findings fixed, the tenth (Berlin lobby text) matches the main game; test pass on the new package open |

## Design

**A map is a data file**, not a level: terrain, paint, objects and starts, applied to a template level when it opens.
A packaged game cannot save levels.

**Template levels** (`Maps/WB_Template_<Landscape>`, made by `wb_template_maps.py`) hold one flat landscape per landscape
shader, with its light. Choosing another landscape opens another template and keeps the document.

**Terrain** (`Terrain/`): `FWorldBuilderTerrainData` is the truth on the CPU. `UWorldBuilderTerrain` swaps the landscape
components' textures for own ones that can change, gives them dynamic materials, and rebuilds collision when a stroke
ends. The engine's own landscape editing exists only in the editor.
- Every component must already hold every paint layer: a packaged game cannot add one.
- The template's navmeshes have `RuntimeGeneration = Dynamic`; the project default only takes modifiers.
- Nanite must stay off on the template landscapes.

**Document** (`Document/`): `FWorldBuilderDocument` is everything a map holds. File: magic, version, header with starts
and picture, the flag `bIsPlayable` (passed the map check when saved), then a zlib body with a checksum. Every count and number is checked on load, because players share these files. Files
are `Saved/CustomMaps/*.rwbmap`. `UWorldBuilderSession` keeps the document while levels change.

**Objects** (`Catalog/`, `Objects/`): the palette is `DA_WorldBuilderCatalog`, made by `wb_catalog_build.py`. The builder
shows only the meshes of a Blueprint, read from a hidden world that never begins play; no gameplay runs in the builder.
The match spawns the real Blueprint with the same `WorldBuilderPlacement::GetObjectTransform`.

**Editor** (`Editor/`, `UI/`): `UWorldBuilderEditor` holds the tools and is the only one that changes the document; the
controller turns mouse and keys into calls, the widget shows panels. Undo keeps the changed rectangle or objects.

**Mirror** (`Editor/WorldBuilderMirror`, dialog in `UI/W_WorldBuilder_Mirror.cpp`): "Mirror the map" in the terrain panel copies
one part of the map onto the rest with the options of the dialog beside it: turn or flip, one half or one quarter, which side,
what to copy (ground, paint, objects, starts, and enemy forces with points on mission and co-op maps), whether the other side is
cleared first, and how wide the ground blends at the seam. The dialog shows the part and the map after mirroring.
- Vertices that belong together get one blended value, so the ground is exactly equal on all sides.
- What already stands where a copy goes stays, with its key, so objectives keep their targets and mirroring twice changes nothing.
- The points that a route uses outside the part are copied too.
- A plan is made first; `FindProblem` checks it against the limits, and nothing changes when it does not fit.
- Usual options: south half, turned, everything; on mission and co-op maps without starts and enemy forces. They last until
  another map or kind of map is chosen and are not saved in the file.

**Play** (`Play/`): custom maps join the skirmish lobby's list through `UWorldBuilderCustomMaps`. When the match level
opens, `UWorldBuilderPlaySubsystem` applies terrain, light and objects before play begins and waits for the navmesh.

## Tests

- `wb_test.sh editor|packaged builder`: drives every tool and saves the map "WB automatic test".
- `wb_test.sh editor|packaged play`: starts a skirmish on that map.
- `wb_test.sh editor|packaged mission`: plays the map "WB automatic mission", which the builder test also saves, and
  destroys its targets; the match must end in a victory.
- `wb_test.sh editor|packaged menu`: clicks the WORLD BUILDER button of the start menu and comes back.
- `wb_coop_test.sh editor|packaged victory|defeat`: two games on this PC play the co-op map "WBCoopTest" that the builder
  test saves.
- The same with `WB_MAP=WBSkirmishTest WB_CASE=<name>` plays the skirmish map with four starts, for example
  `wb_coop_test.sh editor victory -RTSSkirmishTeams=1122 -RTSSkirmishAI=Soviet+StrikeDivision`; victory and defeat are those
  of the host. Without the switches: both people against one Soviet AI.
- `wb_unit_tests.sh`: the unit tests of the network and player code, without graphics; `RTS.Net.Lobby.Skirmish*` covers teams, starts, colours and what the lobby sends.
- `wb_terrain_test.sh editor|packaged <Theme>`: the terrain on its own (milestone 0).
- The engine writes no screenshot files in a Shipping build. Take pictures with `WorldBuilderTestChecks::RequestPicture`.

## Assets, in the order to rebuild them

`wb_template_maps.py`, `wb_guide_material.py`, `wb_catalog_build.py` (`build()`, then `write_unit_models()`),
`wb_icons.sh objects` and `units`, `wb_icon_gamma.py` (once over all, or once per name prefix), `wb_import_icons.py`,
`wb_catalog_build.py` again (links the pictures), `wb_menu_button.py`. The pictures of the builder's own buttons:
`EditorIcons/wb_icons_make.sh`, then `wb_import_icons.build_buttons()`; the widget loads them by name from
`/Game/RTS_Survival/WorldBuilder/EditorIcons`.

## Packaging trap

Cooked assets are unversioned: a game executable reads a cooked `DA_WorldBuilderCatalog` correctly only when both come from
the same C++ properties. After a change to the catalog's structs: build the editor target, run `wb_catalog_build.py`,
cook again, and only then use a newer executable.

Package of 2026-12-22 08:55: `E:/RR_WorldBuilder/StagedBuilds/Windows/RTS_SurvivalWorldBuilder`, with the catalog of 08:06 and the
executable of 08:55 (review fixes). `wb_packaged_all.sh` runs every single-player test in it. The first staging pass ends with
code 25 on errors that the cook reports; the script then stages anyway. The cook can hang after its last manifest with no
processor use: stop that process, and the script goes on.

## Merge notes

Every change outside the WorldBuilder folders:

- `Source/RTS_Survival/Skirmish/SkirmishLauncher.cpp`: one include and `UWorldBuilderCustomMaps::AppendSkirmishMaps(Maps)`
  at the end of `GetSkirmishMaps()`.
- `Source/RTS_Survival/Skirmish/SkirmishMapDefinition.h`: virtual `GetUsesSkirmishAI()`.
- `Source/RTS_Survival/Skirmish/SkirmishMatchSubsystem.h/.cpp`: `StartSkirmishAI()`, split from `ApplySetup` and only
  called when the map uses the skirmish AI.
- `Source/RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h`: `ApplyDifficultyBonus` is virtual, new virtual
  `GetMayAttack()`; `SkirmishScoutingComponent.cpp` and `SkirmishColdMortarComponent.cpp` ask it before they attack.
- `Config/DefaultGame.ini`: the block after `Coop_Berlin` in the packaging settings (five template maps, two folders) and the folder
  `Blueprints/Missions/COOP`: co-op on custom maps loads `DA_CoopBerlin_Arrival` from it by path. Main has the same line.
  The folders after it (StandaloneTurrets and others) were copied from main on 2026-12-22: keep main's lines.
- `Missions/MissionDebrief/MissionDebriefStage.cpp`: a fix for the whole game. It hid the fog of war with
  `EngineShowFlags.SetPostProcessMaterial(false)`, which a Shipping build compiles to nothing, so the scene was black.
  It now sets `r.PostProcessing.DisableMaterials`. Seen in a custom mission; campaign missions share the code.
- `StartGameUI` (binary): do not merge the file; run `wb_menu_button.py` on the target branch.
- `Skirmish/SkirmishMatchSubsystem.h/.cpp`: also `ShareStarts()`, used by co-op matches on custom maps.
- `Game/Net/Lobby/`: `RTSCoopMatchSetup.h/.cpp` (`ERTSCoopMap::Custom`, `FRTSCoopShared::Custom`, `Installed()`; the bytes
  and hash of Berlin stay the same), `RTSLobbyContent.cpp` and `RTSCoopLobby.cpp` (use `Installed()`),
  `Online/RTSLanSession.cpp` (accepts the label "Custom map"), `UI/W_CoopScreen.h/.cpp` (button kind `SetMap`),
  `UI/W_CoopLobby.h/.cpp` (map dropdown and the picture of a custom map). New files: `RTSCoopCustomMap.h/.cpp`,
  `UI/W_CoopLobbyCustomMaps.cpp`.
- `GameUI/SteelSkin/RTSSteelSkin.h/.cpp`: `MakeMapFrame` takes an optional picture size; the default is as before.
- `Content/RTS_Survival/Maps/COOP/` is in `.gitignore`: a new checkout has no `Coop_Lobby.umap`, and co-op then does not open.
- `Game/Net/Start/RTSMapInventory.h/.cpp`: `IncludeCustomMap()` adds the classes of a custom match to the list both PCs load.
- `Game/Coop/Players/Arrival/CoopArrivalDirector.h/.cpp`: the placing half of `Prepare` is now the public static `MakeSlots`;
  Berlin's arrival works as before.
- `Game/Net/Smoke/Coop/Berlin/BerlinLobby.cpp` (tests only): `-RTSCustomCoopMap=<name>` picks a custom map.
- `Game/Net/Start/RTSCustomCoopMatch.h` (new) with `CustomCoop` and `GetIsCoopMatch()` in `RTSMatchStart.h/.cpp`: the net
  layer's view of a custom co-op match. Used by one line each in `RTSStartupAssets.cpp` (loads the enemy base),
  `Game/Coop/Contracts/CoopMatchContext.cpp` and `Game/Net/Resume/RTSResumeSession.cpp` (match over),
  `Game/Net/Players/RTSOwnerLoadout.cpp` (starting resources), and in place of a test on `Coop` in
  `Game/Net/State/RTSNetHostUnits.cpp`, `RTSNetHostSquads.cpp`, `RTSNetClientUnits.cpp`, `RTSNetClientSquads.cpp` and
  `Units/Tanks/TankMaster.cpp`. Main has uncommitted edits in `TankMaster.cpp`.

For skirmish between two PCs (M5.8):
- `Game/Players/RTSPlayers.h/.cpp`: `FRTSMatchSides` (team per player); `InstallMatchRoles` takes it. Its default is the
  co-op of today, so Berlin and single player keep their teams.
- `Game/Players/RTSMatchSlots.h/.cpp`, `RTSMatchRegistration.cpp`, `RTSComponents/RTSComponent.cpp`,
  `GameUI/Healthbar/MatchBarColors.h`: a row for player 4, teams from the setup, no takeover between rivals.
- `Game/Net/Vision/`: the wire carries players 1 to 4 (`RTSVision::Last`), so both PCs need the same version.
- `Game/Net/Lobby/`: new `RTSCoopSkirmish.h/.cpp` and `UI/W_CoopLobbySkirmish.cpp`; `RTSCoopMatchSetup` is schema 4.
- `Game/Net/Resume/`: `Grant.bRivals`. When a rival's connection is gone for good, the host does not take over its army.
- `Skirmish/SkirmishOutcomeSubsystem.h/.cpp`: `StartWatchingForNetwork()` and `Forfeit()`; `SkirmishMatchSubsystem`:
  `StartSharedAI()`; `SkirmishSetupTypes`: `ResolveAIFaction()` is public.
- About 40 other files ask for the owner, the local viewer or the team instead of "human against AI": trenches, supply points,
  cargo, building placement, health bars, spies, capture and salvage bars, harvester texts, AI placement actors. List and
  reasons: `Saved/WorldBuilder/agents/rivals_a` and `rivals_b`. `FRTSPlayers::IsStandardCoop()` keeps the old behaviour
  for two people against one AI player.
- Known gaps: walls and gates let only their own player's side through for pathfinding, so an allied AI may walk around a
  wall; the host does not check a guest's building place against the host's moving units.

Changes in main by the Kursk map work (reported 2026-12-22, uncommitted there) that meet these:
- `Skirmish/SkirmishSetupTypes.h`: new `FSkirmishStartPosition.DefaultTeam` (0 = every player for himself), and
  `SkirmishMapDefinition.cpp`. Custom maps fill start positions in `WorldBuilderCustomMaps.cpp`; check the lobby's teams there.
- One more `+DirectoriesToAlwaysCook` line in `Config/DefaultGame.ini`: keep both.
- A third trench kit in `Buildings/FieldTrench/FieldTrenchLayout.h/.cpp`, and SK_Kursk in `DA_SkirmishMaps`: no overlap known.
