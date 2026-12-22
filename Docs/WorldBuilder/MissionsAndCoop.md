# World builder: missions and co-op maps (M5.5, M5.6)

Nothing here changes shipped missions or the Berlin co-op.

## Map types
A map has one type, chosen in the first step of "New map" and changeable in Map settings: **Skirmish** (as before), **Mission** or **Co-op**. The type is in the
file header, so the lists can show it without loading the map.

## File format (version 3)
- The header flag `bIsFitForLan` (since version 3): a skirmish map that two PCs can play. Older files do not load.
- Every object keeps its key in the file, so objectives can name objects. Keys stay unique per map.
- After the objects come sections: id, version, byte count, content. A reader skips sections that it does not know.
- `mission` section: groups and objectives. `enemy` section: the AI settings of M5.6. `points` section: the points, and which
  point every place of every group uses. Files without it load as before, with no points.
- `regions` section: shape and size of the points that are regions. `objective kinds`: kind, region and time of each objective.
  `difficulties`: from which difficulty each force comes. `player rules`: starting resources and blocked units. Each comes after
  the sections that it speaks about. `triggers` is the last one. An older file has none of them, and its objectives are all "Destroy".
- Units are stored by enum name, not number; an unknown name drops that unit and is reported on load.
- Limits are checked on load like the rest of the file: 40 groups, 12 stops and 20 units per group, 10 objectives,
  30 targets per objective, 60 points, 30 triggers.

## Mission editor (M5.5)
**Points** are named places (`FWorldBuilderPoint`), placed with the tool Points (7), on mission and co-op maps. The place where a
force appears and every stop of its route can use one (`PointKey`); otherwise it has a position of its own.
- `FWorldBuilderMission::FollowPoints()` runs after every edit and copies the positions of the points to the places that use them.
  So the match only reads positions and does not know points. A place whose point is gone keeps its last position.
- Three ways to use one: "New enemy force at this point" in the Points panel (an attack wave or patrol then goes on with
  clicking stops), the list beside each place in the Enemy panel, or a click or drag within 6 m of the point on the map.
- A point can be a **region**: a circle or a box (`EWorldBuilderRegionShape`), 3 to 150 m from its middle to its edge. Choose the
  shape before placing or change it later; pull an edge with the mouse, or use the sliders. Boxes always lie north to south.
- Their names stand on the map and they are yellow squares on the minimap, on mission and co-op maps with every tool.

| Player sees | Runs as |
|---|---|
| Enemy building (new palette tab, Soviet) | `FRTSUnitOwnerSpawning::SpawnUnitForPlayer` for player 2 |
| Guard group: units that hold a place | `ARTSAsyncSpawner` spawns, no orders |
| Patrol: units that walk between stops **in random order** | wave spawner subclass, `PatrolWave`, 2 stops or more |
| Attack wave: route, first arrival, repeats, interval, "go on to the player's HQ" | wave spawner subclass, `AttackWave` |
| Air drop: landing point, parachute or drop ship, first arrival, repeats, interval | air drop subclass |
| Objective: a title and one of five kinds, below | `UWorldBuilderObjectiveMission` for its plate; the mission subsystem judges it |

| Kind of objective | Needs | Done when | Lost when |
|---|---|---|---|
| Destroy | enemy buildings, guards, patrols | none of them is left | - |
| Survive | a time | the time is over | - |
| Reach | a region | the player has a squad or vehicle in it | - |
| Hold | a region and a time | the time is over; it only counts while the player has units there and the enemy has none | - |
| Protect | enemy buildings, which then belong to the player; a time is optional | the time is over, or without a time when the others are done | one of the buildings is destroyed |

- `FWorldBuilderObjectiveProgress` holds these rules, for missions and co-op alike; `UWorldBuilderMissionSubsystem` looks at the
  battlefield every half second. A region that an objective asks for is outlined on the ground and has an icon on the minimap
  (`AWorldBuilderRegionMarks`, on each PC).
- **Difficulty per force**: always, or from Normal, Hard or Brutal on. Forces that stay away are taken out before the match
  starts. A Destroy objective needs a target that comes at every difficulty.
- **Player settings** (Map settings): starting resources through `AMissionManager::M_MissionStartingResources`, or
  `FCoopArrivalDirector::Resources` in co-op; units that cannot be trained through `UMissionTrainingRestrictionSubsystem`, on the
  host for both people. Harvesters, trucks and buildings are never blocked. The enemy AI is not limited by it.

- `AWorldBuilderWaveSpawner` and `AWorldBuilderAirDrop` are native subclasses in the WorldBuilder folder. They only fill
  in the protected settings of `AEnemyWaveSpawner` / `AEnemyAirDrop`. Waves share one
  supply of 200 living units (`AddWaveSupply`); units that die give theirs back, so endless waves cannot fill the map.
- **Start of the objectives**: an objective without targets would be done at once. The objectives therefore start only after
  every spawn of its targets has returned. A target that could not be spawned is reported and left out; an objective
  without any target left stops the mission with an error message instead of handing out a victory.
- `UWorldBuilderMissionSubsystem` spawns a new one-time spawner for every repeat of an attack wave or air drop. So each wave
  goes to where the headquarters is at that moment, patrols get their supply before the first wave leaves, and an air drop
  (which costs no supply) is skipped while the enemy has 200 living squads and vehicles; it does not count then.
- A force that arrives more than 60 s late is an ordinary enemy: it never joins an objective that already started.
- A file only claims to be playable. Loading takes that back when a start is too close to the edge or a mission has no
  objectives.
- Objectives can target buildings and guard or patrol groups. Attack waves and air drops cannot be targets: their units
  do not exist yet when the mission starts.
- **Result**: all objectives done = victory. The player's HQ lost (`UDontLoseHQMission`) or an objective lost = defeat.
- **Start**: one start position for the player. The match runs through the skirmish lobby, which already has the
  faction and the difficulty. The definition adds an enemy slot that the player does not see on the map.
- **Skirmish code**: one guarded check in `USkirmishMatchSubsystem::ApplySetup`. A mission map skips
  `ReplaceAIControllers` (no AI base) and the skirmish outcome (it would eliminate an enemy without a base after about
  four minutes). `UWorldBuilderMissionSubsystem` spawns one plain enemy controller with building and training off.
- **Map check** for missions: one start; at least one objective, and not only buildings to protect without a time; every objective has its targets or its
  region; patrols have two
  stops; groups have units; groups stand on ground that vehicles can use.

## Triggers (M5.11)
A trigger (`FWorldBuilderTrigger`) is one cause and any number of results. It happens once in a match. Up to 30 on a map, made with
the tool Triggers (-) on mission and co-op maps.

| Cause | Needs | Happens when |
|---|---|---|
| Time passed | minutes | the match has run that long |
| Region entered | a region | a squad or vehicle of a player is in it |
| Target destroyed | an enemy building, guard or patrol | nothing of it is left; never when it did not come at this difficulty |
| Objective done | an objective | that objective is done |

| Result | How it works |
|---|---|
| Show a message | a portrait and typed text, up to 240 characters, without a voice: `UPlayerPortraitManager::PlayTextMessage`. `SubtitleTextTiming` gives the words their times; they wait 1.5 s, because the portrait fades in over 2 s |
| Send enemy forces | attack waves and air drops. A force that any trigger sends no longer comes by itself; its first arrival counts from the trigger |
| Start an objective | the objective is hidden until then (`FWorldBuilderObjectiveProgress::Waiting`) and its clock starts then. It still has to be completed to win |
| Reveal a region | sight for one minute, a circle around the whole region (`AGlobalAbilityVisionBubble`) |
| Give resources | up to 2,000 of each; what does not fit in the storage is lost. In co-op each player gets the full amount |

- `UWorldBuilderMissionSubsystem::JudgeTriggers` looks at them every half second, together with the objectives. In co-op only the host
  does. `AWorldBuilderCoopStatus` tells the guest which ones happened, one bit each, and each PC shows the messages and marks itself.
  A guest who comes back sees the marks, but no old messages.
- **Map check** (`WorldBuilderTriggerCheck`): every trigger has its region, target or objective and at least one result, and no
  trigger waits for something that never comes. An objective must be able to start at every difficulty.
- Removing an objective keeps the triggers on the others (`WorldBuilderTriggers::ForgetObjective`).
- File section `triggers`. Older files have none.

## Co-op maps and enemy AI settings (M5.6)
The panel "Enemy AI" is there for missions and co-op maps. Its settings are the document section `EnemyAI`.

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

The lobby hides the personality on a custom map, because the map brings its own. `FCoopArrivalDirector::MakeSlots` (split off
from `Prepare`) tests every place of the arrival, so a start turns until all units fit.

## Skirmish between two PCs (M5.8)
A skirmish map appears in the co-op lobby's map list when every start has two Radixite crystals of its own within 120 m;
the arriving harvesters need them. The map check says so when a start lacks them. The game's own skirmish maps are not in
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
- A trigger has one cause; there is no "and" or "or", and none repeats.
- Patrols visit their points in random order; that is how the game's patrol waves work.
- Co-op passed with two games in the editor (victory and defeat, 2026-12-22). In the package that run is still open.
- Co-op: crushed crops are not shared between the PCs (each PC crushes them itself, as in the other co-op maps' net code).
- Actors inside a placed Blueprint (child actors) are not registered with the net layer. A scan of the catalog's own
  Blueprints (not their parents) found 31 with child actors: 17 enemy buildings, which the host spawns through the game's
  unit spawner, and 14 trees, garrison buildings and barriers whose child actors are navigation blockers, which each PC
  makes itself. A new catalog object with another kind of child actor needs registering.
- Co-op: after the result, orders are refused but the battle behind the result screen goes on, as on Berlin.
