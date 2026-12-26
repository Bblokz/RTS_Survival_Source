# World builder: missions and co-op maps (M5.5, M5.6)

Nothing here changes shipped missions or the Berlin co-op.

## Map types
A map has one type, chosen in the first step of "New map" and changeable in Map settings: **Skirmish** (as before), **Mission** or **Co-op**. The type is in the
file header, so the lists can show it without loading the map.

## File format (version 4)
- Version 4 changed no content, only what `bIsPlayable` means: starts are missing or blocked. In a file of version 3 the flag could be off for
  any error, so there it only depends on the number of starts.
- The header flag `bIsFitForLan` (since version 3): a skirmish map with crystals for every start. The lobby does not ask for it. Older files do not load.
- Every object keeps its key in the file, so objectives can name objects. Keys stay unique per map.
- After the objects come sections: id, version, byte count, content. A reader skips sections that it does not know.
- `mission` section: groups and objectives. `enemy` section: the AI settings of M5.6. `points` section: the points, and which
  point every place of every group uses. Files without it load as before, with no points.
- `regions` section: shape and size of the points that are regions. `objective kinds`: kind, region and time of each objective.
  `difficulties`: from which difficulty each force comes. `player rules`: starting resources and blocked units. Each comes after
  the sections that it speaks about. Then `triggers` (only read, see "Triggers"), `roads`, `shots`, `own forces` (which player each force belongs to) and the new triggers. An older file has none of them, and its objectives are all "Destroy".
- Section 18 (`WorldBuilderObjectiveFile`): description and bonus mark of each objective, and what triggers that decide an objective have more than others.
  Section 19: the rules of the match. Without them: no descriptions, no bonus objectives, and the unit limit is on.
- Units are stored by enum name, not number; an unknown name drops that unit and is reported on load.
- Limits are checked on load like the rest of the file: 40 groups, 12 stops and 20 units per group, 10 objectives,
  30 targets per objective, 60 points, 2048 triggers.

## Mission editor (M5.5)
**Points** are named places (`FWorldBuilderPoint`), placed with the tool Points (7), on mission and co-op maps. The place where a
force appears and every stop of its route can use one (`PointKey`); otherwise it has a position of its own.
- `FWorldBuilderMission::FollowPoints()` runs after every edit and copies the positions of the points to the places that use them.
  So the match only reads positions and does not know points. A place whose point is gone keeps its last position.
- Three ways to use one: "New force at this point" in the Points panel (an attack wave or patrol then goes on with
  clicking stops), the list beside each place in the Forces panel, or a click or drag within 6 m of the point on the map.
- A point can be a **region**: a circle or a box (`EWorldBuilderRegionShape`), 3 to 150 m from its middle to its edge. Choose the
  shape before placing or change it later; pull an edge with the mouse, or use the sliders. Boxes always lie north to south.
- Their names stand on the map and they are yellow squares on the minimap, on mission and co-op maps with every tool.

| Player sees | Runs as |
|---|---|
| Placed building or unit of anybody (Units tool) | `UWorldBuilderOwnedUnits`; see "Placed units" |
| Guard group: units that hold a place | `ARTSAsyncSpawner` spawns, no orders |
| Patrol: units that walk between stops **in random order** | wave spawner subclass, `PatrolWave`, 2 stops or more |
| Attack wave: route, first arrival, repeats, interval, "go on to the player's HQ" | wave spawner subclass, `AttackWave` |
| Player units: stand on the map from the start, or come later, once or repeated; an optional route | `ARTSAsyncSpawner` spawns for player 1, or 2 in co-op; see "Player units" |
| Air drop: landing point, parachute or drop ship, first arrival, repeats, interval, an optional patrol after landing | air drop subclass |
| Objective: a title, a description and one of six kinds, below | `UWorldBuilderObjectiveMission` for its plate; the mission subsystem judges it |

| Kind of objective | Needs | Done when | Lost when |
|---|---|---|---|
| Destroy | placed buildings and units of the enemy, guards, patrols | none of them is left | - |
| Survive | a time | the time is over | - |
| Reach | a region | the player has a squad or vehicle in it | - |
| Hold | a region and a time | the time is over; it only counts while the player has units there and the enemy has none | - |
| Decided by a trigger | a trigger of its own, see "Objectives decided by a trigger" | its Complete part happens | its Fail part happens |
| Protect | placed buildings and units of a player, and forces of the player that stand on the map from the start; a time is optional | the time is over, or without a time when the others are done | one of the placed things, or every unit of one of the forces, is destroyed |

- `FWorldBuilderObjectiveProgress` holds these rules, for missions and co-op alike; `UWorldBuilderMissionSubsystem` looks at the
  battlefield every half second. A region that an objective asks for is outlined on the ground and has an icon on the minimap
  (`AWorldBuilderRegionMarks`, on each PC).
- **Bonus objectives** (`bIsBonus`) decide nothing: not needed to win, and nothing is lost when one fails. The plate has the look that
  bonus objectives have in the missions of the game. Winning needs at least one objective that is no bonus (`GetCanBeWon`).
- Without a description the plate says what the kind of objective asks for.
- **Difficulty per force**: always, or from Normal, Hard or Brutal on. Forces that stay away are taken out before the match
  starts. A Destroy objective needs a target that comes at every difficulty.
- **Player settings** (Map settings): starting resources through `AMissionManager::M_MissionStartingResources`, or
  `FCoopArrivalDirector::Resources` in co-op; units that cannot be trained through `UMissionTrainingRestrictionSubsystem`, on the
  host for both people. Harvesters, building trucks and buildings are never blocked. The enemy AI is not limited by it.

- `AWorldBuilderWaveSpawner` and `AWorldBuilderAirDrop` are native subclasses in the WorldBuilder folder. They only fill
  in the protected settings of `AEnemyWaveSpawner` / `AEnemyAirDrop`.
- **Unit limit** (`WorldBuilderUnitLimit`): a side with 300 living squads and vehicles gets no more from the map: forces, waves, air drops,
  reinforcements and units of triggers. A squad counts once; units that are on their way count too. A wave that begins under the limit
  comes in whole. An arrival that finds no room is skipped, does not count and is tried again at its next time. "No unit limit" in the map
  settings turns the rule off. What the player trains and what the enemy AI builds have their own limits.
- Forces that an objective names are spawned first, so the unit limit never takes them away before others. The map check warns when one side
  begins with more than the limit.
- **Start of the objectives**: an objective without targets would be done at once. The objectives therefore start only after
  every spawn of its targets has returned. A target that could not be spawned is reported and left out; an objective
  that never had a target stays open. Maps with errors can be played, so unfinished content does nothing instead of ending the match.
- `UWorldBuilderMissionSubsystem` spawns a new one-time spawner for every repeat of an attack wave or air drop. So each wave
  goes to where the headquarters is at that moment, patrols get their supply before the first wave leaves, and arrivals follow the unit limit.
- A force that arrives more than 60 s late is an ordinary enemy: it never joins an objective that already started.
- Only missing or blocked starts stop a map from being played (`FWorldBuilderIssue::bIsCritical`). On missions and co-op maps only the starts
  that the match uses count. All other errors are shown and the match leaves out what does not work.
- A map whose objectives cannot win the match (none, or only bonus ones) is won when the enemy base falls, in co-op too. A mission with a
  trigger that wins the match leaves it to that trigger; a co-op map is won by either. "Complete an objective" for one to protect without a time counts as winning too.
- When the objectives decide the match, the triggers look once more before it ends: "When objective 1 is completed" runs wherever it stands.
- Objectives can target buildings and guard or patrol groups. Attack waves and air drops cannot be targets: their units
  do not exist yet when the mission starts.
- **Result**: all objectives that are no bonus done = victory. The player's HQ lost (`UDontLoseHQMission`) or such an objective lost = defeat.
- **Start**: one start position for the player. The match runs through the skirmish lobby, which already has the
  faction and the difficulty. The definition adds an enemy slot that the player does not see on the map.
- **Skirmish code**: one guarded check in `USkirmishMatchSubsystem::ApplySetup`. A mission map skips
  `ReplaceAIControllers` (no AI base) and the skirmish outcome (it would eliminate an enemy without a base after about
  four minutes). `UWorldBuilderMissionSubsystem` spawns one plain enemy controller with building and training off.
- **Map check** for missions: one start; at least one objective, and not only buildings to protect without a time; every objective has its targets or its
  region; patrols have two
  stops; groups have units; groups stand on ground that vehicles can use.

## Player units (M5.14)
The fifth kind of force, `EWorldBuilderGroupType::Own`, with German units. The tool is called **Forces** since then.
- The catalog marks each unit with `bIsForPlayer`; the panel only offers the units of the right side, and loading drops others.
  `PLAYER_UNITS` in `wb_catalog_build.py` lists them, with the pictures that the training menu uses.
- `FirstMinutes` 0 (what a new one has) = they stand there when the match begins, during the intro too. Later than that, or sent
  by a trigger, they are reinforcements. `WorldBuilderTriggers::GetStandsAtStart` decides; only such a force can be protected or
  watched by a trigger.
- With a route they get move orders from stop to stop once their soldiers have loaded, each unit beside the others. After that
  they are ordinary units of the player, who can order them at any time.
- They follow the unit limit of the player they belong to.
- They come at every difficulty. On co-op maps the panel asks which of the two players gets them (`bForSecondPlayer`).
- A squad that crews an abandoned gun stays the same unit of its force (`SquadReplacement::OnReplaced`). One that is used up by
  salvaging a wreck or by holding a place is gone.
- Protect judges each target by itself: lost when something that had come is gone completely. The map check asks for a target that stands
  there from the start, so that there is something to protect at once.
- Mirroring a co-op map gives a copy to the player whose start is nearer; changing its player afterwards does not make a second one.
- Losing them loses nothing, unless a Protect objective names them. A Reach or Hold objective, or a trigger, whose region holds
  such units at the start gets an advice in the map check.

## Placed units (list item 12)
Buildings, expansions, weapon pits, barriers, trenches, tanks, other vehicles, infantry, crewed guns and aircraft, German and
Soviet, on **every** kind of map. Each has an owner (`EWorldBuilderOwner`), whatever army it comes from.

| Owner | Skirmish | Mission | Co-op |
|---|---|---|---|
| Player 1 to 4 | who starts at that start position; nothing comes when nobody does | player 1 | host, guest |
| Enemy | - | player 2 | player 3 |

- `WorldBuilderOwnedObjects` holds the rules without a world: who gets what, what objectives and triggers can ask for, and how
  many come. An owner that a kind of map does not have is replaced by `WorldBuilderOwners::Fit`; the file keeps the old one.
- `UWorldBuilderOwnedUnits` makes them, only on the host. It waits until the players are known (a skirmish has its slots, a mission
  runs, in co-op both people are there) and the game's unit spawner exists, loads the classes and then spawns for 8 ms a frame,
  buildings before units. Objectives start when all of them are there.
- Expansions, pits, bunkers and walls are built in no time, the way the AI builds them. German buildings are trucks that unfold when
  the match begins; the same truck is in the catalog as a vehicle. Trenches are single pieces of the trench kit. Barriers are the
  pieces that soldiers put down. Aircraft start on their wheels or at the height where they fly; without an airfield they
  cannot reload.
- **Limits** for each owner: 60 units and 200 buildings, pits, barriers and trench pieces. The map check refuses more, and a match
  leaves the rest out.
- **Objectives**: Destroy takes what the enemy owns, Protect what a player owns, a trigger anything but trenches. When the owner is
  changed afterwards, the map check says so. In maps from before units had owners a protected building becomes player 1's, and every
  other one the enemy's.
- **Who is beaten**: the game's own rule stays. A player is out without anything that produces, so a placed production building or German truck
  keeps its owner in the match, and a placed pit, wall or tank does not.
- **Catalog**: `wb_catalog_units.py`, a part of `wb_catalog_build.py`, also says what is left out and why. The `enemy_` ids are
  from when only the enemy had buildings; saved maps use them.
- **Tests**: `RTS.WorldBuilder.Owner*` and, for the automatic builder and match tests, `WorldBuilderOwnedUnitChecks`.
- The builder shows a squad as its soldiers in rows with their gun in front (`WorldBuilderSquadModel`), and a German building as its
  finished mesh (`ModelMesh`).

## Triggers
A trigger (`FWorldBuilderTrigger`) works as in the StarCraft II editor: when one of its **events** happens and its **conditions** are
true, its **actions** run one after the other. Mission and co-op maps. They are made in a screen of their own, opened with Triggers
(T); its layout and keys are in `UILayout.md`.

Each trigger also has a name, a comment, a folder and these switches: on or off (off = the match and the map check leave it out), on
at the start of the match, the maximum number of runs (off = every time, with a pause of 1 s to 99:59), and whether all conditions must be true or one is
enough. Limits: 2048 triggers, 128 folders, 512 variables; per trigger 8 events, 10 conditions, 60 lines of actions.

`Document/WorldBuilderStatementTable.cpp` is the one table of everything that a trigger can do: name, category, sentence, hint and
the values to fill in. The screen, the file, the check and the tests all read it. To add one: a new kind at the end of
`EWorldBuilderStatementKind`, a row in the table, and what it does in `FWorldBuilderTriggerRunner` or `FWorldBuilderTriggerWorld`.

| Category | Events | Conditions | Actions |
|---|---|---|---|
| Match | match starts, time has passed, again and again | later than, earlier than, difficulty, chance | wait, win the match, lose the match, text of the end screen |
| Units and buildings | units enter a region, units leave a region, something is destroyed, less than a part of it is left, it is in combat, a side has no units left, a force arrives, the base is attacked, a side holds the supply crane, a side has a squad in a building, a buried vehicle is dug out, something is captured | units in a region, units of a side, units of one type, something still stands, something is gone, less than a part is left, it is in combat, supply crane, capture point, squad in a building | send a force, create units, order an attack, a retreat or to dig in, call a strike, fly in units, deliver a building, destroy something, let the enemy base attack, its income, its army limit, promote, repair or stop something |
| Objectives | completed, failed | is completed, is open | start, complete, fail, more time, set the title, set the description |
| Players | resource reached, resources of a region run low or are used up, energy runs short | resource in storage, resources of a region, energy is short | give, take resources, allow or block a kind of units, drop a crate, give a strike |
| Triggers | another trigger ran, a variable reaches a number | another trigger has run, a variable compared with a number | If/Then/Else, set or change a variable, run, turn on, turn off |
| Messages and map | - | - | message, announcer line, countdown, music, battle music, move, hold or fly the camera, title, flash, mark or unmark a place or a target, reinforcements, route, reveal a region |
| Atmosphere | - | - | background sounds, light, turn lights on or off, show or remove local fog, explosion, fire, camera shake |

**In the match**
- `FWorldBuilderTriggerRunner` holds the rules and knows no level; it asks and changes the match through `IWorldBuilderTriggerWorld`
  (in a match `FWorldBuilderTriggerWorld`, in the tests a small fake one). Only the host has one.
- It has no clock: `UWorldBuilderMissionSubsystem` tells it every half second how much time has passed. So waits and repeats
  stand still during the intro and a pause, and stop with the match.
- An event happens when something **changes**: units enter a region that was empty, a storage gets full enough. What is already the
  case when the trigger is turned on counts too. When the conditions are false at that moment, the event is lost.
- A trigger that waits between two actions cannot happen again before it is through, and one that repeats keeps its pause. So
  triggers that run each other in a circle come to rest; a limit of runs in one look stops the rest and writes it to the log.
- **Events for each unit** (any unit is destroyed, is attacked, enters, leaves) and those about what a player does (built, trained, researched,
  scavenged, strike called) run the trigger once for every time. The runs that cannot start yet are owed, 100 at most, and do not wait for the
  pause. Only "is attacked" waits for it and forgets hits meanwhile, and counts at most every 5 seconds for a unit. The game tells
  `URTSMatchEventSubsystem` what happened (`Game/MatchEvents`); it is silent without a listener and on the PC of the second player.
- **Values** of events and actions (`WorldBuilderEventValues`): who was attacked, by whom, where, which units were made. An action whose value is
  not known is skipped, unless it has a fallback. An action about units that were just made waits until they are ready.
- **Blocks**: If, wait until and the loops are flat lines with an end mark (`WorldBuilderBlocks`), at most 4 inside each other. A loop does 100
  rounds in one look at most and goes on in the next one.
- **Numbers** (`WorldBuilderNumbers`) are worked out when the action or condition is reached; steps go from left to right. A division
  leaves out its rest, so that it fits "what is left after dividing". Conditions compare with the exact number, also below the least of the slider and above its most.
- **"Run a trigger"** runs the other one at once, before the next action; one that is still busy (also the trigger itself) at the end of the look.
- **Orders** (`WorldBuilderUnitOrders`) are kept as a row for each unit. An order of the player ends that row.
- A force that any trigger sends no longer comes by itself; its first arrival counts from that action. An objective that any trigger
  starts is hidden until then, and still has to be completed to win.
- A trigger that is turned off only ignores its events: "Run a trigger" still runs it. One that is not used in the match (the first
  switch) never runs.
- **The units just created**: "Order an attack" can name what the same run of the trigger has created or sent last, also units of
  the players. These come later than the action, so `FWorldBuilderWaitingAttack` holds the order until each of them can take it, up
  to 20 s after the first one is there. In the file it is key 0 (`WorldBuilderFields::JustCreated`); things of the map count from 1.
- "The base is attacked" asks `URTSCombatPingSubsystem::GetWasHitNear` for hits within 60 m of the start of each chosen owner, also when
  the minimap shows no ring for them. "Flash on the minimap" does not hold back the rings of real hits.
- Messages use a portrait and typed text without a voice (`UPlayerPortraitManager::PlayTextMessage`), up to 240 characters.
- **Co-op**: the host sends what players see (messages, lines, camera, minimap) as numbered actions through
  `AWorldBuilderCoopStatus`, and each PC shows them once. Messages, lines, flashes and camera moves leave that list after 10 s;
  marks and started objectives stay (`FWorldBuilderShownActions`). The first list that a PC gets from the host counts as old
  (`FWorldBuilderShownReader`), so a guest who comes back sees the marks of now, but no old messages, however late it arrives.

- **A base is attacked** asks for any of the chosen owners (`FWorldBuilderStatement::Bases`, a bit for each `EWorldBuilderOwner`).
  Maps from before that choice have no such field and mean every player, but not the enemy. The combat pings tell whose base is hit.
- Times of statements and the pause of a trigger go up to 99:59 (`WorldBuilderTriggerLimits::MaxSeconds`).

**Strikes, planes and orders** (`FWorldBuilderTriggerWorld`, files `_Air`, `_Orders`, `_Asks`, `_Shown`)
- A strike is a copy of a global ability of the game: the German one for the players, the Soviet one for the enemy, without cost or cooldown. The
  mission subsystem holds the copy until it ends (`HoldStrike`). "For the players" is one strike, also in co-op.
- Units that are flown in and delivered buildings use the planes of the missions. Units count for the limit of 300 from the action on; buildings
  do not. A building looks for a free place near the chosen one, also free of other buildings that are still in the air.
- `FWorldBuilderWaitingAttack` holds a retreat or dig in for the units just created too. A retreat takes enemy units out of their formation. They stay
  at the place; the game's own retreat of the enemy would remove them there. An enemy base may use them again later.
- "Less than n % is left" is the mean health of the units of the last arrival; dead ones are 0. 100 % means any damage.
- Allow and block change a copy of the player rules of the map, on the host. Orders of the second player are checked there too.
- **Shown on each PC** by `FWorldBuilderPlayerScreen`: the clock (`W_BP_MissionTimer`) and the music. In co-op the countdown carries the seconds that
  are left and a marked target its place, so a guest who joins late gets both right (`FWorldBuilderShownActions::Refresh`). The clock decides nothing.
- The supply crane and buildings have no owner in the map, so these two ask for a region.

**How the map looks and sounds** (`FWorldBuilderMapLook`, `WorldBuilderAtmosphere`)
- Each PC does this for itself. `UWorldBuilderPlaySubsystem` owns the map look: the light of this moment, a copy of the lamps and squares of fog that
  says which are on, and the background sounds. A change of the light starts from what is shown now and has a timer only until it is over.
- Lamps can be off and fog can be hidden at the start (`bIsOffAtStart`, `bIsHiddenAtStart`). The builder shows them all. A skirmish map has no
  triggers, so there everything is on.
- A guest who joins late gets the light, lamps, fog, sounds and battle music too. The light carries the seconds that are left of its change.
  It starts from the light of the map, so until the change is over a late guest sees other light than the host.
- Explosions, fires and the shake are only a look. The game has room for few fires: 12 small, 4 medium and 2 large ones.
- **Hold the camera** (`FWorldBuilderPlayerScreen::HoldView`) uses the same switch as the intro and the end screen. Its own clock gives the screen back
  after 60 seconds at most, and so does the end of the match. Nothing happens while something else has the screen, and for 5 seconds after the last time.
  A lost headquarters also ends it (`FreeViewWithoutHQ`): the defeat of the game comes 5 seconds later and cannot pause a match while the view is held.
  The takeover stops every camera shake; `HoldView` lets them through again.

**Ranks, repairs, supplies** (`FWorldBuilderTriggerWorld`, files `_Care`, `_Supplies`)
- A promotion waits for units that still load or are on their way, up to two minutes for the first one. Stopping a vehicle is what the freeze strike does;
  vehicles that arrive later stop for the seconds that are left. A repair up to 100 % also mends tracks, gun and engine.
- The freeze strike is no global ability: it has its own branch in `_Air`, and it warns the players and reaches a guest by itself.
- The resource fields and buried vehicles are looked for once, at the start, and only when a trigger asks for them. A field that is gone is empty.

**Films: camera flights and titles** (`FWorldBuilderFilms`, `UWorldBuilderKeepHQMission::PlayFilm`)
- A film is every shot of the list with the same `FWorldBuilderShot::Flight` (0 is the intro). `WorldBuilderShots::ListFlight` picks them;
  code that means the intro must ask it for 0 and not take the whole list. Its titles, sounds and effects are in
  `FWorldBuilderMission::FilmClips` ([CuttingRoom.md](CuttingRoom.md)). A film has no data of its own: `WorldBuilderFilmList` names it after
  the caption of its first shot, or "Film 1". The action names it with the field `EWorldBuilderField::Film`, a key that is saved as the old `Number`,
  so maps from before keep their flights. `FindFree` gives a new film a number that no line names, if there is one.
- **In co-op** each PC plays them for its own player. They are shown actions that pass (`GetIsShown`, not `GetStaysVisible`): both PCs get them at
  the same moment, the title with the numbers of the host, and a guest who comes later gets no old ones. Each player skips only their own.
  `UWorldBuilderCoopDirector` gives each PC a `UWorldBuilderFilmPlayer`, a mission that never starts, because co-op has no missions and a guest may
  not run any. The host lifts the fog around the shots for both (`RevealFor`). The vote of the lobby to skip films is
  hidden on custom maps and does not count.
- Films play one after the other, up to 4 in a row. Then none comes until 5 seconds after the last one, so that a
  repeating trigger cannot keep the screen. One that waits more than 10 seconds for the screen (held camera, menu) is left out too.
- The game's tour and title give the screen back themselves. `FWorldBuilderFilmClock` runs on real time and ends one that takes 10 seconds too long.
  A lost headquarters and the end of the match end all of them (`EndTakeovers`). The match goes on during a film, and the clock on the screen hides.

**Text of the end screen**: it does not end the match. It is an action that is shown and stays, and so is "lose the match", so both people in co-op read it
(`UW_WorldBuilderCoopHud::NoteEnd`). A lost headquarters keeps the words of the game. `AMissionManager::TriggerDefeatWithReason` is the twin for defeats.

**Crates and strikes for the players** (`_Gifts`)
- A crate is the pickup of the game's supply drop with other contents. The first player who touches it gets everything; "for both" drops two.
- `WorldBuilderStrikeAbilities` is the one table from a strike to the ability of each side. `WorldBuilderStrikes::GetHasSide` must say the same (a unit test
  compares them): the game has no Soviet flare curtain or fire barrage. The picker hides what a side lacks, and the check refuses it.
- A given strike is a mission grant with charges and without cost. The panel has 8 places and the commander 7 abilities, so further ones wait. Not in
  co-op: the ability panel of a guest lives on the guest's own PC and the host cannot add a button to it.
- Paratroopers come only while their side has room under the unit limit; the squads of one drop are not counted beforehand.
- Limits against repeating triggers: 40 crates on the map, 200 mines before another minefield, 8 waiting strikes.

**Capture points** (`_Captures`, `FWorldBuilderCaptureWatch`)
- The game tells only the Blueprint of a capture point that it was captured, and that puts a working gun in its place. So the match looks at each point
  every half second (`ACaptureActor::GetCapturingPlayer`): one whose capture was about to end and is over now was captured. Towers and ore stations stay
  and say who holds them.
- What comes to the place within 5 seconds counts as the captured gun; the point is held until that is destroyed.
- They are looked for once, at the start, and only when a trigger asks. Supply cranes and buried vehicles have statements of their own.

**Air drops that patrol** (`FWorldBuilderAirPatrols`): with two stops or more the units of one drop wait for each other after landing, up to 20 seconds, and
then get the patrol of the game. Without stops the enemy AI takes them as before. Squads that jump with parachutes do not take the order; the check says so.

**Variables** (`FWorldBuilderVariable`, `WorldBuilderVariables`)
- Whole numbers of the map with a name and a start value, from -99999 to 99999. Typical: three triggers add 1, a fourth waits until it reaches 3.
- "A variable reaches" happens on the **change** that makes it true, also when a later action undoes it at once. The start value is no change.
- A text (message, title or description that an action sets) can hold a variable. In the file that is a mark with its id
  (`WorldBuilderVariableTexts`), on the screen `[name]`, in the match the value at that moment.
- A variable that is deleted leaves empty values, which the map check reports.

**If/Then/Else** (`WorldBuilderBlocks`)
- Stored flat in the list of actions with four marks: If, its conditions, Then, actions, Else, actions, End. Up to 4 inside each other. A
  file with a list that does not fit is refused as damaged; the editor never makes one.
- An If that is off skips everything in it. All conditions or one, as chosen on the If.
- Code that asks what a trigger does looks at `WorldBuilderBlocks::GetIsLive` (it is on, and so is every If around it) or `GetIsSure` (it is in
  no If). The action that completes or fails an objective, and its title at the start, must be sure.

**Places that the match finds** (`FWorldBuilderPlace`, `_Places`)
- Every action with a place can also use: a random place in a region, a random place between two points, the closest place on a line,
  the place of a unit on the map, the place of a unit that fits, or the same place as the action before. A line is two points of the
  map, chosen in the action; there is no line object. The first point or the region stays in `PointKey`, the rest is in `Place`.
- `WorldBuilderStatements::ForEachField(Statement)` lists the fields that a line uses now. Use it, and not the fields of the kind,
  wherever a field of a place matters.
- `FWorldBuilderTriggerWorld::Execute` finds the place once (`ResolvePlace`) and gives the action a point key of its own, so all of an
  action is at one place. The host sends the place to a second player with the shown action.
- A random place is thrown up to 24 times until units can stand there. A search looks at squads, vehicles and aircraft at that moment;
  without a unit the action is left out and the log says so. A building of the map that is gone still has its place.
- A map that uses one of these has file version 10; other maps keep their older version.
- Tests: `RTS.WorldBuilder.Place*`; in a match the triggers "Place test" of "WB automatic mission".

**The unit that set this off** (`WorldBuilderFields::Cause`)
- For a target, attackers or a place, in a trigger with an event that is about units (`FWorldBuilderStatementInfo::bGivesCause`): units enter or
  leave a region, something is destroyed, a force arrives, a base is attacked (what was hit).
- The match keeps the units of each run under a number of their own (`NoteCause`, `ForgetCause`), like the units just created. So a trigger
  that repeats never mixes them up. What leaves or dies is noted at each look before that. Its last place is kept too, for the minimap.
- Units that are gone by the time of the action are left out. A trigger that another trigger runs has no such unit: the action is skipped.

**Objectives decided by a trigger** (`WorldBuilderObjectiveTriggers`)
- Such a trigger has `bIsForObjective` and `Objective`; one trigger belongs to one objective. It has no events. Its conditions, only
  "later than" and "objective is completed", say when the objective starts; without any it starts at once, unless another trigger starts it.
- It has three parts (`EWorldBuilderTriggerPart`). Main: what happens when the objective starts. Complete and Fail: conditions that are looked at
  every half second while the objective is open, and actions that run once. Both at the same time: it is completed.
- `FWorldBuilderTrigger::GetLists` names every list of every part. Code that goes through the lines of a trigger uses it, so no part is forgotten.
- "Complete Objective" and "Fail Objective" exist only in their own part, and mean this objective. `Resolve` turns them into the ordinary
  actions; the PC of a co-op guest does the same with its own copy of the map. `GetActionNumber` gives the actions of all parts one number.
- `WorldBuilderObjectiveTriggerCheck` has the rules: an objective, a title, a Complete part with a condition and its action, and the same for a
  Fail part that has anything in it. A match leaves out a part that breaks them (`GetIsReady`), so the objective stays open.

**Map check** (`WorldBuilderTriggerCheck`): values that are missing, triggers without an event or action, triggers that can never
happen or run in circles, and forces and objectives that wait for such a trigger. The list of the screen marks these triggers.

**File**: section 14 with the new form (`WorldBuilderTriggerFile`). Section 8, the first form with one cause and its results, is still
read and turned into the new form, but no longer written. Older games skip section 14 and load the map without triggers.
Section 20 holds the variables. A map that uses variables, If/Then/Else, the unit that set a trigger off, "exactly", more than 30 actions, a statement of
`OwnerList4_2026-12-23.md` or `OwnerList5_2026-12-23.md`, the freeze strike, background sounds, a lamp that is off or fog that is hidden at the start
(section 21), or another icon than the warning has a newer file version, so an older game refuses it with "made with a newer version of the game".
That is version 6 for what came with `OwnerList5_2026-12-23.md`, version 5 for the rest. Version 7 is for `NightList6_2026-12-24.md`: its statements and
strikes, shots of a flight (section 22), more than 8 shots, and an air drop with stops (`GetNeedsFilmGame`). Version 8 is for more than 30 triggers or
variables, or more than 12 folders (`GetNeedsLongListGame`). Version 9 is for a German enemy, version 10 for places that the match finds
(`GetNeedsPlaceGame`). Every other map stays version 4.
**Accepted difference**: in the first form a force came once in a match, whatever triggers named it. When two triggers of such a
map send the same force, and the second one happens after the force has come, it now comes a second time.

**Many triggers**: whoever asks which trigger does what for more than one thing makes an `FWorldBuilderTriggerIndex` first instead of looking through every
line each time. Lists of the screen only make the rows around the visible part (`FWorldBuilderRowWindow`). `RTS.WorldBuilder.LongList*` tests a full map.

**Making something for a line** (`UI/W_WorldBuilder_MakeForTrigger.cpp`): every field that names something of the map has "New ..." as its last choice, and as its
only button while the map has none. A variable or trigger is made at once. For the others the tool opens with **Back to the trigger** on top;
`FWorldBuilderTriggerReturn` remembers the line and what the field could name before, so the newest thing that was not there is chosen on the way back. The key
or button of the trigger tool does the same. Another tool forgets it.

**Copies** (`FWorldBuilderTriggerClipboard`) belong to `UWorldBuilderSession`, so they survive another map and a test match. On another map, which is also
the same file loaded again because its keys are new, every key is emptied through `WorldBuilderStatements::ForEachKey`; a new field that names something of
the map only has to be listed there. "This trigger", "the units just created" and the unit that set it off stay. Variables are found by name or made, in the
same step of undo. "Fly the camera" loses its film there, as other lines lose their region.
Ids of triggers and variables are used again: `Follow` runs after every change of the map and empties the names of deleted ones before that can happen.

**Log of a test match**: `UW_WorldBuilder::TestPlay` plans the match in `FWorldBuilderTestMatch` of the session, with the trigger to start with if one was
chosen. The plan outlives the faction selection level and a restart, and ends at any other level. `UWorldBuilderMissionSubsystem::StartMission` takes
it when the id of the map is the same; only then the runner has a log (`Watch`), and without one nothing of this runs. The match reads its map
from the file and gets other keys, so `FWorldBuilderTriggerLog` holds places in the list and a copy of the triggers of the builder. It keeps 200 lines; the
same thing again within 12 lines only counts up. `Follow` of the log remembers which triggers were deleted since, so a new one with the same id is not taken for it. A trigger that was held is also written to the log of the game (`RTS_CUSTOM_MISSION`). Triggers of objectives are
looked at all the time, so they only log start and end. The first trigger runs before the first look at events, whatever its conditions and
"on at the start" say, but not when it is disabled; one that does not repeat has then had its turn. Co-op maps have no test match.

**Tests**: `RTS.WorldBuilder.TriggerSearch`, `TriggerUses`, `TriggerOtherMap*`, `TriggerCopy*`, `TriggerNewTemplates`, `TriggerTemplateSides`, `TriggerLog`, `TestMatch`, `TriggerWatch` and `FirstTrigger` are
about the tools above (`WorldBuilderTriggerToolTests.cpp`), with the steps `13a` to `13e` of the builder test. `RTS.WorldBuilder.Block*`, `Branch*`, `Variable*` and `CauseRuns` for the three parts above; in the mission of the builder test a trap for
an enemy unit uses all of them, and the play test looks at its variable and message. `RTS.WorldBuilder.Trigger*` and `RTS.WorldBuilder.OldTriggers`; the builder test makes a mission with five triggers
(two waits for objectives, a condition, a wait and a repeat) and the play test waits until each has happened. `RTS.WorldBuilder.Action*` test the
statements of list 4; the five triggers "Field test" of the same mission use most of them (`WorldBuilderEditorTest_Actions.cpp`, `CheckFieldTest`).
`RTS.WorldBuilder.Atmosphere*` and the six triggers "Atmosphere test" do the same for list 5 (`WorldBuilderEditorTest_Atmosphere.cpp`,
`WorldBuilderPlayTest_Atmosphere.cpp`); no test digs out a buried vehicle. `RTS.WorldBuilder.Film*`, `Capture*`, `StrikeTable` and `AirPatrol`
with the three triggers "Film test" are for night list 6 (`WorldBuilderEditorTest_Films.cpp`, `WorldBuilderPlayTest_Films.cpp`).
`RTS.WorldBuilder.CoopFilm*` and `CoopIntro` are about films in co-op; the co-op test looks on both PCs whether the intro, a flight and a title play. `RTS.WorldBuilder.Objective*` and `RTS.WorldBuilder.UnitLimit` test the objectives; the
same mission has one that a trigger decides.

## Films tool (M5.13)
Its screen, the timeline and everything but the camera are in [CuttingRoom.md](CuttingRoom.md).

Shots (`FWorldBuilderShot`) that the camera shows before a mission begins, made with the tool Films (=), which was called Intro. Up to 100, together
with those of the films that triggers start ("Films" above). The mission editor has one open film (`GetOpenFilm`); new shots go there. For missions
and co-op maps, not for skirmish maps.

- A shot goes from one view to another in 0.5 to 60 s, with a caption of up to 40 characters, because the match shows it as one line of wide letters. A view is a place on the ground with
  yaw, pitch and distance, taken from the builder's own camera.
- **Limits of the match camera**: it hangs on an arm that looks down 70 degrees, and a tour can lift it by 30. So a shot looks down
  at least 40 degrees, from 15 to 240 m away. The builder moves its camera to the nearest view that fits and says so.
- **Preview**: `AWorldBuilderController::ShowFilm` plays a film on the whole screen without panels or guides, with the
  curve and the blend of the match (`WorldBuilderShots::GetViewAt`). A click, Space or Escape stops it.
- **Match**: `WorldBuilderIntro` turns the shots into the game's own camera tour (`UMissionBase::PlayCameraTour`) on the hidden
  mission that guards the headquarters. The fog of war lifts around each shot and the player can skip it.
- The tour begins when all forces that stand on the map have arrived. `UWorldBuilderMissionSubsystem::TryFinishIntro` holds back
  attack waves, air drops, objectives and triggers until it is over, and the quiet time of an enemy base counts from there. Patrols
  already walk and a base already builds. Targets are counted before the intro, so what falls during it is not forgotten.
- **Co-op**: the host says in `AWorldBuilderCoopStatus` that the intro begins, and both PCs play it as their first film. Nothing goes from the guest to
  the host, so the host does not know who has skipped. Its objectives, triggers and timed forces wait for the length of the intro and 2 seconds
  (`FWorldBuilderCoopIntroClock`), also when both skip; whoever skips can give orders at once. A guest who is gone holds up nothing, and one who
  comes back during or after the intro does not see it (`FWorldBuilderCoopIntroReader`).
- Losing the headquarters ends the tour at once (`UDontLoseHQMission`; in co-op `EndTakeovers`, when the match is over for both), because the defeat cannot pause the game under it.
- `FMissionCameraTourSettings::bPawnFollowsFocus` (off for the game's own tours) keeps the distance right on hills. The check of the
  map warns when a camera would go through a hill.
- File section `shots` (10). Older files have none.

## Co-op maps and enemy AI settings (M5.6)
The panel "Enemy AI" is there for missions and co-op maps. Its settings are the document section `EnemyAI`.

### Faction of the enemy
Soviets, Strike Division or Breakthrough (`EWorldBuilderEnemyFaction`, in `FWorldBuilderEnemyAI`). A new co-op map asks for it right after its kind, and so
does a map that becomes a co-op map; the panel Enemy AI changes it afterwards, on missions too.
- The faction decides what the builder offers for the enemy: the units and filters of its forces, the unit of a trigger line with the side Enemy, and the things in
  the Units list while the owner is Enemy. `WorldBuilderRosters` answers that. The German units come from the training layout of the game
  (`DA_TrainingLayout`); a German unit that neither faction trains fits both.
- A change gives the enemy forces and trigger lines units of the same kind that are about as strong, in one step of undo. Placed buildings and units stay; the
  message and the map check count those of the other army.
- File: section `EnemyFaction` (23) and file version 9, only when the enemy is not Soviet. Older games refuse such a map.
- Match: `AWorldBuilderBaseController` starts the German AI of the skirmish mode (`UStrikeDivisionSkirmishComponent`). It trains the units of its faction
  (`SetGermanFaction`), and the army limit of the map counts (`GetGermanUnitLimit`). Only the Strike Division builds the supply crane. The Soviet directors have no
  meaning for it. Skirmish matches from the lobby stay as they were.
- Strikes and air drops of a German enemy use the German aircraft; the announcer warns in the same way.
- Not in the lists: the Sd.Kfz. 221 and the harvesters. The spawner of the game has no class for the plain 221.


| Setting | Uses |
|---|---|
| Enemy base on or off (missions) | on: `AWorldBuilderBaseController`, a skirmish AI at start 2; off: `AWorldBuilderEnemyController` |
| Personality, army, director | `ConfigureSkirmishPlayer` |
| Quiet at the start | `GetMayAttack()`: no attacks, scouts, mortar strikes or global abilities before that time |
| Economy | multiplies both incomes, on top of the difficulty |
| Most units at once | `MaxAliveBuildingTrainedUnits` |

The starting force stays with the difficulty, as in a skirmish.

The match (`Coop/`), the same on both PCs until the co-op start lets them go:
1. `UWorldBuilderPlaySubsystem` applies terrain and light and spawns the objects with fixed names and `bNetStartup`, so the
   net layer sees them as level actors.
2. `UWorldBuilderCoopDirector` places `AWorldBuilderCoopStatus`, the one replicated actor: what is left of each objective, and the result.
3. After the start, each PC puts its camera on its own start and shows the objectives.
4. The host brings in both headquarters and columns with the game's `FCoopArrivalDirector`, then the enemy through
   `UWorldBuilderMissionSubsystem::StartCoopMission`. `USkirmishMatchSubsystem::ShareStarts` tells the enemy AI the starts.
5. The host judges once per second; both PCs show the result.

Test: `wb_coop_test.sh editor|packaged victory|defeat` (two games on this PC, needs the owner's editor closed).

- Slots: host 1, guest 2, enemy 3. A co-op map needs three starts: two players and the enemy base.
- The guest needs the same file. Both sides compare the SHA-256 of the map; a guest without it gets a message with the
  map name. No files are sent over the network.
- New lobby map `ERTSCoopMap::Custom`. The map is applied on both PCs before the net map ids are frozen, and the placed
  objects are registered there.
- Result: with objectives as in a mission; without them the enemy base must fall. Either HQ lost = defeat, as in the
  owner's rule for co-op.

Too little room at a start does not stop the match: `FCoopStartArea::bAcceptsAnyGround` then lets units arrive on ground they cannot drive on.
A harvester only gets a crystal within 120 m (`WorldBuilderCoopArrival::CrystalRangeCm`); without one it waits at its base.

The lobby hides the personality on a custom map, because the map brings its own. `FCoopArrivalDirector::MakeSlots` (split off
from `Prepare`) tests every place of the arrival, so a start turns until all units fit.

## Skirmish between two PCs (M5.8)
Every playable skirmish map appears in the co-op lobby's map list. The arriving harvesters need two Radixite crystals of their own within
120 m of each start: the map check gives advice when a start lacks them, and a harvester then waits. A damaged file is not offered. The game's own skirmish maps are not in
that list.

- Players 1 and 2 are the host and the guest, 3 and 4 are AI players: Soviet, Strike Division, Director of Forge or random.
  Teams are free, so the two people can be allies or rivals. Two starts: one against the other. More: both against one AI.
- Only the host sets teams, starts and AI players. Every player has a colour of its own; camo counts as one.
- `FRTSCoopSkirmish` holds this in the lobby setup, `FWorldBuilderNetSkirmish` turns it into the players of the match.
  Random armies are rolled from the seed of the setup.
- Arrival as in co-op. The AI players start at the same time as the arrival.
- A player is out without headquarters, factory or truck (`USkirmishOutcomeSubsystem`, as in a skirmish on one PC). A
  person loses when the whole team is out and wins when no other team is left, so each gets a result of its own. Who lost
  can keep watching; when the host leaves before the end, the guest is told.
- Lost connection: allies as in co-op, the host takes over. A rival gets the same time to come back, and then loses.

## Known limits
- Mirroring the map copies forces and regions, but adds none of the copies to objectives or triggers.
- Triggers cannot change the owner of a unit, or the behaviour of the enemy AI apart from its quiet time, income and army limit.
- "A force arrives" happens when a later arrival is sent, slightly before its units stand there.
- Patrols visit their points in random order; that is how the game's patrol waves work.
- Co-op passed with two games in the editor (victory and defeat, 2026-12-22). In the package that run is still open.
- Co-op: crushed crops are not shared between the PCs (each PC crushes them itself, as in the other co-op maps' net code).
- Actors inside a placed Blueprint (child actors) are not registered with the net layer. A scan of the catalog's own
  Blueprints (not their parents) found 31 with child actors: 17 enemy buildings, which the host spawns through the game's
  unit spawner, and 14 trees, garrison buildings and barriers whose child actors are navigation blockers, which each PC
  makes itself. A new catalog object with another kind of child actor needs registering.
- Co-op: after the result, orders are refused but the battle behind the result screen goes on, as on Berlin.
