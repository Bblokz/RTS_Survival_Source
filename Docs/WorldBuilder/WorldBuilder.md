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
| M3 | Object palette with pictures, place / move / rotate / delete | built; 361 catalog entries, 54 enemy units with pictures; editor test passes; an older package passed with 316 objects (07:13). "Ghosts of Stalingrad" is left out: the game spawns the ordinary PTRS squad for it. SU-152 is left out since 2026-12-23: the game has no Blueprint for it |
| M4 | Start positions, resources, map checks | built; editor test passes; passes in the packaged game (07:13) |
| M5 | Custom maps in the skirmish lobby | editor run 08:17 passed: map, ground, objects, AI builds (0 -> 66 actors), paths between the bases for all four agents. Found and fixed there: only changed ground got a navmesh, so units could not move elsewhere; the whole navmesh is now built behind the loading screen (43264 tiles, 7-10 s). Packaged run passed 09:30 with the camera over the battlefield |
| M5.5 | Mission editor (owner, 2026-12-22): simple missions with objectives to destroy chosen buildings or groups of units; place enemy AI waves, drop ship reinforcements, patrols and attack-move waves | editor run passed: guards, patrol, both attack waves (marched up to 257 m) and the air drop arrive, again at 09:02 with the review fixes, objectives complete, victory screen shows. Packaged run passed 09:36, pictures of the base, the match and the victory scene checked. Found there: the victory and defeat scene of every mission was black in Shipping (see the merge notes) |
| M5.6 | Co-op maps (owner, 2026-12-22): option to make a map a co-op map, with a settings panel that defines the enemy AI's behaviour | two games in the editor passed 2026-12-22, victory and defeat, on host and guest; pictures of the victory checked. Before that the start was refused because no player start had the tag of a seat (`SpawnPlayerStarts`). In the package the lobby passed with the host alone; two games were refused there because `StandaloneTurrets` was not cooked (folder added). **Two games in the new package: open** |
| M5.7 | Screen in the layout of the StarCraft II editor with own icons; "New map" first asks for the kind of map, and tools that do not fit it are hidden (owner, 2026-12-22) | built after `UILayout.md`: picture toolbar, column with minimap, status bar, search in the palette, two-step dialog, 47 own icons. Editor test passes at 1080p and 720p with all pictures checked. **Packaged run open** |
| M5.8 | Skirmish maps between two PCs: up to four players, at most two of them people (owner, 2026-12-22) | two games in the editor passed 2026-12-22 on host and guest: two people against two AI players, one against one, and mixed teams with a defeat of the host; the co-op victory passes again after it. **Packaged run open.** See "Skirmish between two PCs" in `MissionsAndCoop.md` |
| M5.9 | Mirror options in a dialog of their own, and points for enemy forces (owner, 2026-12-22) | editor tests pass at 1080p and 720p, and the mission test plays a map whose attack wave, patrol and air drop use points; one review done (`Saved/WorldBuilder/agents/review5`): nine findings fixed. The tenth, a report for a missing editor in the drawing code of the names, is left out: it would repeat every frame. **Packaged run open.** See "Mirror" below and "Points" in `MissionsAndCoop.md` |
| M5.10 | Regions, more kinds of objectives, player settings and a difficulty per force (owner, 2026-12-22) | done; unit tests, builder, skirmish, mission won and lost pass in the editor and in the package (2026-12-22); the two-player co-op match passes in the editor (2026-12-23); the five packaged two-player matches pass (2026-12-23 15:36, without drawing) |
| M5.11 | Triggers and messages with a portrait (owner, 2026-12-22) | done; unit tests, builder, mission won and lost, skirmish and the two-player co-op match pass in the editor (2026-12-23); passes in the package. See "Triggers" in `MissionsAndCoop.md` |
| M5.12 | Roads and a cliff brush (2026-12-22) | built; unit tests, builder at 1080p and 720p, mission won and lost, and skirmish pass in the editor, pictures checked (2026-12-23); the two-player co-op match and the package pass too. See "Roads" and "Cliffs" below |
| M5.13 | Intro of a mission: shots that the camera shows before the match begins (2026-12-23) | built; one review done (`Saved/WorldBuilder/agents/review_intro`): nine of eleven findings fixed. Unit tests, builder and mission won pass in the editor, pictures checked (2026-12-23). The runs that lose and the package pass too. **Open: a picture without fog at the edge of a moving shot.** See "Intro" in `MissionsAndCoop.md` |
| M5.14 | Units of the player: at the start, as reinforcements, sent by a trigger, or to be protected (2026-12-23) | built, catalog rebuilt; one review done (`Saved/WorldBuilder/agents/review_own_forces`), all eight findings fixed; mission won and lost pass in the editor without a graphics card (2026-12-23). See "Player units" in `MissionsAndCoop.md` |
| M5.15 | Trigger editor in a screen of its own, ordered as in StarCraft II: events, conditions, actions, folders, templates (list item 14, 2026-12-23) | built; unit tests, builder and mission tests pass without a graphics card (2026-12-23); pictures of the screen checked the same day. See "Triggers" in `MissionsAndCoop.md` and "Trigger screen" in `UILayout.md` |
| M5.16 | The other parts of the owner's list of 2026-12-23: mirror switch, ramp points, bucket, marquee, gizmo, local fog, names on starts, units of every owner, decals and doodads | built; 1017 catalog entries; state per part in `OwnerList_2026-12-23.md`; every entry has a picture and the screens were checked (drawn by the processor); the package of 2026-12-23 15:12 passes every test |
| M5.17 | The owner's second list of 2026-12-23: gizmo with arcs and blocks, rows, lights, light functions, objectives decided by a trigger, unit limit, badges, fewer texts, new keys | built; two reviews done (`Saved/WorldBuilder/agents/review2_editor`, `review2_match`), 21 of 22 findings fixed, the last left out on purpose; 454 unit tests, builder and all matches pass in the editor and in the package of 2026-12-23 19:52, without a graphics card; screens checked at 720p; state per part in `OwnerList2_2026-12-23.md` |
| M5.18 | The owner's third list of 2026-12-23: pathing overlay, layers, grid and snapping, camera views, autosave, mixed brushes, select alike, replace, trigger variables, If/Then/Else, the unit that set a trigger off | built; review done (`Saved/WorldBuilder/agents/l3_review`), all 7 findings fixed; unit tests, builder and all matches pass in the editor; screens checked at 720p; the package of 2026-12-24 01:29 passes every test; state per part in `OwnerList3_2026-12-23.md` |
| M5.19 | Twenty new trigger statements: strikes, units by air, delivered buildings, retreat, dig in, countdown, music, blocked units, unit counts, health and more | built; one review done, its findings fixed; 487 unit tests, builder and all matches pass in the editor and in the package of 2026-12-24 01:29, without a graphics card; screens checked at 720p; state per part in `OwnerList4_2026-12-23.md` |
| M5.20 | More trigger statements: light, lamps, fog, sounds, explosions, fire, a held camera, promote, repair, stop, freeze strike, ore that runs out, energy, buried vehicles | built; one review done, 7 of its 8 findings fixed and one accepted (a guest who joins during a light change sees another light until it ends); 494 unit tests, builder and all matches pass in the editor and in the package of 2026-12-24 02:07; light and screens checked on the graphics card; headquarters lost in the first half second of a mission with a held camera did not pause, fixed after that package; not made: units to another side; state per part in `OwnerList5_2026-12-23.md` |
| M5.21 | Night of 2026-12-24: flights and titles in a match, own end text, crates, four more strikes, strikes for the player, landed units on patrol, capture events, 56 more objects, search and uses in the trigger list, triggers to other maps, four templates, log of the last match, play from a chosen trigger | built; two reviews done, 16 of 17 findings fixed, one accepted (a capture shorter than half a second is missed); 516 unit tests, builder and matches pass in the editor; package of 2026-12-24 passes all packaged tests, including `tryout`; state per part in `NightList6_2026-12-24.md` |
| M5.22 | List of 2026-12-24: copy and paste for lights and fog, 2048 triggers and 512 variables, (!) on objectives without a trigger, films with names and a way back to the trigger, "New ..." in every field of a trigger, square brush outline, icon on the map check, two tutorials | built; state of the tests in `OwnerList6_2026-12-24.md` |
| M5.23 | Cutting room (2026-12-26): films on a timeline of their own with titles, voices, music, sounds, explosions, light and fog, a library with search, magnet, flags and a blade | built; design, keys and tests in `CuttingRoom.md` |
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
and picture, the flag `bIsPlayable` (enough starts, none of them blocked), then a zlib body with a checksum. Every count and number is checked on load, because players share these files. Files
are `Saved/CustomMaps/*.rwbmap`. `UWorldBuilderSession` keeps the document while levels change.

**Objects** (`Catalog/`, `Objects/`): the palette is `DA_WorldBuilderCatalog`, made by `wb_catalog_build.py`. The builder
shows only the meshes of a Blueprint, read from a hidden world that never begins play; no gameplay runs in the builder.
The match spawns the real Blueprint with the same `WorldBuilderPlacement::GetObjectTransform`.
The badges on the Objects tiles (destructible, lightest tank that crushes it, cover, continuous sound, sound when destroyed or crushed) are bits in the catalog, `ObjectFacts`.
`wb_catalog_facts.py` reads them from the Blueprint graphs and defaults during `build()`, and repeats the scan of the cover
finder on flat ground. `write_table()` lists them: run it after a change to health, crushing or collision, then build again.

**Editor** (`Editor/`, `UI/`): `UWorldBuilderEditor` holds the tools and is the only one that changes the document; the
controller turns mouse and keys into calls, the widget shows panels. Undo keeps the changed rectangle or objects.

**Mirror** (`Editor/WorldBuilderMirror`, dialog in `UI/W_WorldBuilder_Mirror.cpp`): "Mirror the map" in the terrain panel copies
one part of the map onto the rest with the options of the dialog beside it: turn or flip, one half or one quarter, which side,
what to copy (ground, paint, objects, starts, and enemy forces with points on mission and co-op maps), whether the other side is
cleared first, and how wide the ground blends at the seam. The dialog shows the part and the map after mirroring.
- Vertices that belong together get one blended value, so the ground is exactly equal on all sides.
- What already stands where a copy goes keeps its key and becomes equal to the copy, so objectives and triggers keep what they name
  and mirroring twice changes nothing. Without clearing it stays as it is.
- The points that a route uses outside the part are copied too.
- A plan is made first; `FindProblem` checks it against the limits, and nothing changes when it does not fit.
- Usual options: south half, turned, everything; on mission and co-op maps without starts and enemy forces. They last until
  another map or kind of map is chosen and are not saved in the file.

**Cliffs** (`WorldBuilderBrush::LayCliff`): lifts or sinks the ground one step at once, measured from where the stroke started,
with a wall that no vehicle climbs. The same stroke again changes nothing; a stroke that starts on top makes the next level.
Shift reverses the direction.

**Roads** (`Document/WorldBuilderRoad`, `Editor/WorldBuilderRoadEditor`, `Objects/WorldBuilderRoadMeshes`): points with a smooth line
through them, shown as a ribbon just above the ground with the road materials of the game, in the builder and in a match.
- Roads are only a look: no collision, no change of the navmesh, and units are not faster on them.
- An end that is laid on another road snaps to its middle; Shift + click starts a new road on top of one.
- "Level the ground" makes the ground flat across the selected road. It is one step for undo and does not follow later changes.
- The mirror copies roads together with the objects and cuts them at the seam. Where the map is turned, a road that crosses the seam
  within 1.5 widths of the middle is led through the middle, so it meets its own copy without a step.
- Limits: 60 roads with 64 points each, 1.5 to 15 m wide. They are section 9 of the map file.

**Object models** (`Objects/WorldBuilderObjectModel`): the builder shows meshes, not actors. It reads them once from the Blueprint in a
hidden world without physics.
- `AWorldBuilderController` opens the map one frame after the level began play. During that call the engine also begins play for
  actors spawned in the hidden world, and a tank crashes there: a saved map with a tank could not be opened from the menu.
- Models stand in their reference pose. The gun of the KV-5 was imported about twelve times too large and its animations shrink it at
  the first bone, so a model takes over the size of that bone (`GetAnimatedScale`).
- Pawns get no AI controller there, and errors are only logged: before, an editor build opened a window for every unit it read.

**Mirroring as a switch** (`Editor/WorldBuilderAutoMirror`, `Editor/WorldBuilderEditor_Mirror.cpp`): turning it on mirrors the map
once. From then on `AddEdit` copies every change:
- Each changed thing finds its own twins by kind and place, as they were before the change, and only those are changed, added or
  removed. Nothing else is touched, also on a map whose sides differ. A twin keeps its key, so an objective keeps its target.
- When a thing and its twin change in one step, the one on the side where most of the step happened counts.
- Ground: at each vertex the largest change of the places that belong together wins, so a stroke across a seam counts on both sides.
- A road that crosses a seam is cut there; the part around its middle point stays and is copied.
- The copies are edits of their own with `bFollowsPrevious`, so one undo takes all of them back. The history drops whole steps only.
- The sun, the light function, objectives and triggers are never copied. Other options turn it off, because the map only fits the old ones; undoing the
  step that turned it on does so too. The first time it is turned on, the dialog opens.

**View** (`Editor/WorldBuilderEditor_View.cpp`, `WorldBuilderViewOptions`, `WorldBuilderCameraViews`): pathing, grid, snapping and layers are how the
player looks at the map. They are no part of the map file and no undo step; they last through a test play, not into another map.
- Overlay (`Objects/WorldBuilderGroundOverlay`): one decal over the whole map with `M_WB_Overlay` and a texture of one pixel per vertex. It
  only colours what is at the height of the ground, and draws nothing in pictures without perspective (minimap, preview of a map).
- Pathing (`Editor/WorldBuilderPathing`): the map check and the overlay use the same functions. It is worked out on another thread, 0.4 s
  after the last change. Orange is what cannot be reached from start 1.
- Whatever selects or changes objects asks `GetIsObjectShown` first, so hidden layers stay as they are.
- Kept camera views are in `GameUserSettings.ini`, per map. Outside Shipping the engine uses F1 to F4 itself; the controller takes them back.

**Recovery copy** (`Document/WorldBuilderRecovery`, `Editor/WorldBuilderAutosave`): three minutes after a change the document is copied, and another
thread writes it to `Saved/CustomMaps/Recovery/<game>.rwbcopy`. The game holds `<game>.lock` open, so a second game leaves the copy alone;
Windows lets go of it when a game dies. Saving and leaving delete the copy; closing the window writes it once more, because the game does not ask then. The builder offers what is left when it is
opened from the menu. Automatic tests never write or offer one, except in a folder of their own.

**Brush sets and replacing** (`Editor/WorldBuilderBrushSet`, `WorldBuilderAlike`): Ctrl + click in the palette makes a set for the scatter brush; saved
sets are in `Saved/CustomMaps/BrushSets.txt`. Replacing keeps the key of an object, so undo gives an objective its target back.

**Starts and owners** (`Editor/WorldBuilderStartOwners`): on a skirmish map the number of a start is the number of its player. When a
start is deleted, the units of the players after it follow their start; those of the deleted one get the last number, which the map
check reports. When two players swap, their units and forces stay with the base where they stand. The enemy's units stay the
enemy's; on a map that became a skirmish map they count as those of Start 2. A mirrored
unit belongs to the player that begins on its side.

**Tools on the map** (`Editor/WorldBuilderEditor_Tools.cpp`): the ramp between two set points, the bucket
(`Terrain/WorldBuilderFill`: spreads over ground on the same side of a slope angle), the marquee and the move gizmo
(`Editor/WorldBuilderGizmo`, strokes in `Editor/WorldBuilderEditor_Shape.cpp`). Holding R, S or G shows only the arcs, only the blocks, or moves
without a button; letting go is one step for undo. Starts have the gizmo without blocks. Tilt and stretch of an object are section 15.
Marquee and gizmo work with places on the screen, which `FWorldBuilderPointer::Project` gives them.
`UI/WorldBuilderMapMarks` draws whatever has a fixed size on the screen.

**Rows** (`Editor/WorldBuilderRow`, `Editor/WorldBuilderEditor_Row.cpp`): holding the button while placing lays objects along the path of the mouse.
- Walls and fences meet end to end and turn with the path, the others keep the distance of their own size.
- It ends at the edge of the map and at the object limit, counting the copies of the mirror. The whole row is one step for undo.

**Local fog** (`Document/WorldBuilderFog`, `Editor/WorldBuilderFogEditor`, `Editor/WorldBuilderFogMirror`,
`Objects/WorldBuilderFogSheets`, panel in `UI/W_WorldBuilder_Fog.cpp`): squares of drifting fog or smoke, after the haze squares of
the Berlin map (`ATM_Sheet_*`, `BerlinLighting.md`).
- Each square is two flat sheets above the ground with `M_WB_LocalFog` (`wb_fog_material.py`), one material instance per square.
  Berlin's own material has no settings per square, so the builder has a copy with parameters. No volumetric fog is used.
- It is only a look: no collision, no navmesh, nothing replicated. Units see and shoot through it.
- Cost is the area on the screen times the sheets over each other. Berlin lays 67 cards on 41 squares of 80 m, which
  `BerlinLighting.md` measures at 0.08 to 0.27 ms; hence at most 40 squares, of 10 to 160 m. Four squares of 160 m over each
  other cost far more than that; from the fourth on a place, a square gets one sheet. The builder's fog itself is not measured yet.
- Draw order: the fog is at -20 as in Berlin and the roads at -1000 and up, so the fog lies over the roads and under effects.
- Without glow the fog follows the sun brightness of the map's own light.
- The mirror copies it as an option of its own; the wind keeps its direction, because it blows one way over the whole map.
- Section 13 of the map file.

**Light and Fog** (`Editor/WorldBuilderEditor_Light.cpp`, panel in `UI/W_WorldBuilder_Light.cpp`): the light of a map is always its
own. While `FWorldBuilderLighting::bIsCustom` is false (new and old maps) the panel shows the values of the template level's sun
and nothing is written over them; the first change of the player sets it, the small button clears it.

**Lights** (`Document/WorldBuilderLamp`, `Editor/WorldBuilderLampEditor`, `Editor/WorldBuilderLampMirror`,
`Objects/WorldBuilderLampLights`): point lights and spotlights above the ground, at most 60 with a radius of 2 to 40 m, without
shadows, global illumination or volumetric light. Only flickering and pulsing lights tick, 20 times a second. Nothing is
replicated: both PCs make them from the map file. Section 16.

**Light function** (`Document/WorldBuilderLightFunction`, `Terrain/WorldBuilderCloudShadows`, `UI/W_WorldBuilder_Clouds.cpp`): the
shadows of drifting clouds. Section 17.
- The engine takes one light function per light. "Cloud masks" (`M_WB_CloudMasks`) lays up to three pictures over each other; the
  others are the light functions of the game's own maps with parameters for their fixed numbers. The originals of Berlin, the
  first mission and the trains take their numbers from parameter collections, and that of the trains only drifts when an actor of
  that map moves it, so the builder has copies in `WorldBuilder/Materials/Clouds`.
- The settings of a function and their usual values are in `WorldBuilderLightFunctions::GetRanges` and, as defaults of the
  materials, in `wb_light_function_material.py`: change both.
- The masks are even: every grey value covers the same share of the tile, so "Amount of clouds" is the share in the shade.
- `Landscape` (the default) leaves the sun of the template level alone, `M_Clouds_Default` with a fade distance of 150 m. The
  others use the 1500 m of the Berlin sun. Their cost on the graphics card is not measured yet.
- Shader check without a graphics card: cook only these materials (`-run=Cook -cooksinglepackagenorefs -PACKAGE=a+b -OutputDir=...
  -nullrhi`) and look for "Failed to compile" in the log; that compiles SM6 and SM5.

**Play** (`Play/`): custom maps join the skirmish lobby's list through `UWorldBuilderCustomMaps`. When the match level
opens, `UWorldBuilderPlaySubsystem` applies terrain, light and objects before play begins and waits for the navmesh.

## Tests

- `wb_test.sh editor|packaged builder`: drives every tool and saves the map "WB automatic test". It closes the game with a change
  that is not saved; "CLOSE COPY PASS" means that the recovery copy was there.
- `wb_test.sh editor|packaged play`: starts a skirmish on that map.
- `wb_test.sh editor|packaged mission`: plays the map "WB automatic mission", which the builder test also saves, and
  destroys its targets; the match must end in a victory.
- `wb_test.sh editor|packaged menu`: clicks the WORLD BUILDER button of the start menu and comes back.
- `wb_coop_test.sh editor|packaged victory|defeat`: two games on this PC play the co-op map "WBCoopTest" that the builder
  test saves.
- The same with `WB_MAP=WBSkirmishTest WB_CASE=<name>` plays the skirmish map with four starts, for example
  `wb_coop_test.sh editor victory -RTSSkirmishTeams=1122 -RTSSkirmishAI=Soviet+StrikeDivision`; victory and defeat are those
  of the host. Without the switches: both people against one Soviet AI.
- `-RTSWorldBuilderOnly=08e+09` takes only the pictures whose names begin with one of these; the checks all run.
- `wb_hold_port.py <host log>` beside a two-game test: keeps port 7777 busy until the lobby is open, then lets go. The guest must still arrive.
- `wb_test.sh ... tryout`: from the builder with "Play, starting with this trigger" into the match, a restart, the main menu and back to the log of the builder.
- `wb_unit_tests.sh`: the unit tests of the network and player code, without graphics; `RTS.Net.Lobby.Skirmish*` covers teams, starts, colours and what the lobby sends.
- `wb_terrain_test.sh editor|packaged <Theme>`: the terrain on its own (milestone 0).
- The engine writes no screenshot files in a Shipping build. Take pictures with `WorldBuilderTestChecks::RequestPicture`.

## Assets, in the order to rebuild them

`wb_template_maps.py`, `wb_guide_material.py`, `wb_fog_material.py`, `wb_cloud_masks.py` and
`wb_light_function_material.py`, `wb_catalog_build.py` (`build()`, then `write_unit_models()`),
`wb_icons.sh objects` and `units`, `wb_icon_gamma.py` (once over all, or once per name prefix), `wb_import_icons.py`,
`wb_catalog_build.py` again (links the pictures), `wb_menu_button.py`. The pictures of the builder's own buttons:
`EditorIcons/wb_icons_make.sh`, then `wb_import_icons.build_buttons()`; the widget loads them by name from
`/Game/RTS_Survival/WorldBuilder/EditorIcons`.

## Packaging trap

Cooked assets are unversioned: a game executable reads a cooked `DA_WorldBuilderCatalog` correctly only when both come from
the same C++ properties. After a change to the catalog's structs: build the editor target, run `wb_catalog_build.py`,
cook again, and only then use a newer executable.

**Package of 2026-12-23 15:12** (`D:/UE5Projects/RR_WorldBuilder/StagedBuilds/Windows`, 15 GB, cooked with the DebugGame editor): builder, menu,
skirmish, mission won and lost, headquarters lost, co-op victory and defeat, and skirmish between two PCs as rivals, allies and
mixed pass, all without the graphics card (`WB_RHI=-nullrhi`). Cooked files go to `D:/UE5Projects/WBC/Windows`: below `Saved/Cooked`
twenty assets pass 260 characters and are left out. The folder must end in `Windows`, or staging does not find the files.
The checker for uncooked files names three, all of other game modes: a tire (survival), the intro film and the tram wire.
The older package of 2026-12-22 08:55: `E:/RR_WorldBuilder/StagedBuilds/Windows/RTS_SurvivalWorldBuilder`, with the catalog of 08:06 and the
executable of 08:55 (review fixes). `wb_packaged_all.sh` runs every single-player test in it. The first staging pass ends with
code 25 on errors that the cook reports; the script then stages anyway. The cook can hang after its last manifest with no
processor use: stop that process, and the script goes on.

## Merge notes

**Main was merged into the branch on 2026-12-24** (main's Source `ac6e13a0`, project `e2e57ad66`). What changed in the notes below by that:
- Network protocol is 28 (main was at 27) and the lobby setup is schema 5: both sides had made a schema 4. Main's vote to skip films
  comes before the custom map in the setup. The lobby hides that vote on custom maps, because it only reaches Berlin's films.
- The camera tour's shot math moved to `GameUI/CameraTour/CameraTourMath`; the height for `bPawnFollowsFocus` is now worked out in
  `UMissionCameraTourSession::GetShotPawnHeight`.
- `StartGameUI` did not change in main since the branch began, so the branch's file is the current one. Do not edit it in main before
  the branch is merged there.
- `wb_berlin_test.sh` plays main's Berlin checks here; `WB_MODULES=<plugin module>` makes `wb_build.sh` build a changed plugin too.
- Merging main again later: merge `Source` first, then the project; the untracked `AGENTS.md`/`CLAUDE.md` of this folder are now main's.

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
- `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h/.cpp`: new `StartAsBuildingAt()`; `StartAsConvertedBuilding` now keeps the
  truck animating until it is a building. That counts for every truck with `bStartAsConvertedToBuilding`, also on campaign maps.
- `RTSComponents/.../FieldConstructionActor/FieldConstruction.h/.cpp`: new `TakeSideOf()`.
- `Game/Net/State/RTSNetMoveEntry.h` and `Game/Net/Events/Tests/RTSNetEventWireTests.cpp`: the branch uses protocol version 201.
  At the merge take main's number plus one, keep main's comments, and add that the co-op status carries shown trigger actions.
  Set the same number in `Tools/Multiplayer/start_model.py` and write `start_known_bytes.txt` and `lobby_known_bytes.txt` anew.
- `GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h/.cpp`: remembers the last hit per player and square of the map before any
  throttle (`GetWasHitNear`), and `AddNoticePing` for flashes that do not hold back the pings of hits. Both are for triggers; what
  the game shows today stays the same.
- `Units/Squads/SquadReplacement.h/.cpp`: new. `Units/SquadController.cpp`: broadcasts it in
  `TryRemanAbandonedTeamWeapon_FinalizeSuccessfulTransfer` (M5.14).
- `GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h/.cpp`: also remembers which unit was hit (`FindHitNear`), for "the unit that set this off".
- `Skirmish/SkirmishMatchSubsystem.h/.cpp`: also `ShareStarts()`, used by co-op matches on custom maps.
- `Game/Net/Lobby/`: `RTSCoopMatchSetup.h/.cpp` (`ERTSCoopMap::Custom`, `FRTSCoopShared::Custom`, `Installed()`; the bytes
  and hash of Berlin stay the same), `RTSLobbyContent.cpp` and `RTSCoopLobby.cpp` (use `Installed()`),
  `Online/RTSLanSession.cpp` (accepts the label "Custom map"), `UI/W_CoopScreen.h/.cpp` (button kind `SetMap`),
  `UI/W_CoopLobby.h/.cpp` (map dropdown and the picture of a custom map). New files: `RTSCoopCustomMap.h/.cpp`,
  `UI/W_CoopLobbyCustomMaps.cpp`.
- `Navigation/CoverFinder/CoverFinderWorldSubsystem.cpp`: no cover search in preview worlds; `Subsystems/FireSubsystem/
  RTSFireSubsystem.cpp`: no error for a world without a fire manager. Both opened error windows in an editor build.
- `Game/Net/Lobby/Online/RTSLanSession.cpp`, `Travel()`: a fix for all co-op, Berlin too. When port 7777 is taken the lobby listens on the
  next one, but the match went back to 7777 as soon as that was free, and the guest waited 5 minutes for a host that was not there.
  The host now keeps the port of its lobby.
- `GameUI/SteelSkin/RTSSteelSkin.h/.cpp`: `MakeMapFrame` takes an optional picture size; the default is as before.
- `Content/RTS_Survival/Maps/COOP/` is in `.gitignore`: a new checkout has no `Coop_Lobby.umap`, and co-op then does not open.
- `Game/Net/Start/RTSMapInventory.h/.cpp`: `IncludeCustomMap()` adds the classes of a custom match to the list both PCs load.
- `Game/Coop/Players/Arrival/CoopArrivalDirector.h/.cpp`: the placing half of `Prepare` is now the public static `MakeSlots`;
  Berlin's arrival works as before. `FCoopStartArea::bAcceptsAnyGround` (off for Berlin) also takes places without navmesh.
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
- `Game/Net/Lobby/`: new `RTSCoopSkirmish.h/.cpp` and `UI/W_CoopLobbySkirmish.cpp`; `RTSCoopMatchSetup` is schema 5.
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
