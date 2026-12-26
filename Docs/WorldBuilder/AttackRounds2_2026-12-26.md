# Twenty more attack rounds, 2026-12-26

Rounds 7 to 26: two agents wrote tests that try to break the world builder; what they found was repaired. The tests are kept as
`RTS.WorldBuilder.Attack7` to `Attack26` in `WorldBuilder/Tests`. They are unit tests and need no graphics card. The first six rounds are
in `AttackRounds_2026-12-25.md`.

## What was repaired

| Round | Subject | Repaired |
|---|---|---|
| 7 | Terrain, fog, lamps | Slopes at the edge of the map, rounding of the brush, middle of a cliff, size of fog at the edge, aim of lamps |
| 8 | Objects, roads, rows | Limits of roads, points on one place, turning a group inside the map, snapped moves, saving in the middle of a stroke |
| 9 | Trigger runner | Exact intervals and pauses, "Run a trigger" works at once, the first look knows the variables, timers |
| 10 | What co-op sends | Lobby texts, cleaned names, whole descriptions, order of messages |
| 11 | Map files | A checksum of the head of the file; objects are sorted once |
| 12 | Undo and redo | Picking on the map, half finished points, mirrored steps, memory of the history |
| 13 | Screens | Text fields keep to the limit of the map, search, numbers |
| 14 | Forces, waves, map check | Unit limit of each owner, a mission without a winning objective is won when the enemy base is gone |
| 15 | Values of events, variables | When a value can be unknown, "the same place" after "Remember a place" |
| 16 | Texts and names | Names that are taken, very long words in subtitles, direction signs |
| 17 | Events of any unit, orders, regions | Attackers that are lost or replaced, late orders, squads that stand in a region at the start |
| 18 | Kinds of maps, starts | Owners that fit the new kind, the nearest start, a map without an enemy base |
| 19 | Size and speed | See below |
| 20 | Check against match | What the check calls impossible never happens; missions that cannot be won at every difficulty |
| 21 | The repairs themselves | See below |
| 22 | Mirror, copy, templates | Twins keep their key, Ctrl + D near a corner, pasting related triggers one after the other |
| 23 | Saving, opening, recovery | See below |
| 24 | Objectives, winning, losing | The triggers look once more before the match ends, objectives that only a trigger completes, texts of a defeat |
| 25 | Long random work, triggers that run each other | See below |
| 26 | What was left | See below |

Round 19, all on maps with thousands of objects or triggers:

- Deleting, mirroring and undoing many objects, each letter typed in a text, and the check of triggers took seconds to minutes.
- A loop without a wait wrote about 150 MB each hour to the log of the game. After 1000 lines the log leaves lines out.

Round 26:

- "Mirror once" gave a searchlight or a long bank of fog on the line a second one in the same place.
- A click for an objective takes the smallest region, as it does for a trigger.
- The check knows that lines below "Next round" and "Leave the loop" never run, that a wait in Then does not count for Else, and that a call
  which was skipped gives no new pause.
- No question mark for units that are created in Then and in Else, or in a loop with a fixed number of rounds.
- A long object no longer blocks the ground on its empty side.

Round 21, attacks on the repairs of the rounds before:

- The corner of a fog square follows the mouse along the edge of the map.
- After undoing a new order of a route, Delete takes the stop that was clicked and no other.
- Redo turns mirroring off when only one side changes, as undo did.
- A trigger that counts gives the same number whatever the order of its events.
- Conditions and events with a calculated number are exact above the slider too: 120 soldiers are not "at least 150".
- Waits and timers in a trigger that another one runs keep time with those of the other one.
- Chinese and Japanese messages stay long enough and are cut between sentences.

Round 23:

- Saving never writes over a version that this builder has not opened: that of a friend with the same file name, or of a second game. The own
  version goes into a file beside it.
- The map that was saved last is the one that is played, also when a file of a friend has a later time.
- A deleted or renamed map does not come back from what an interrupted save has left.
- After a power cut the last whole version is used, for maps, recovery copies and brush sets.
- A file that a virus scanner holds for a moment is in the list again at the next look, and saving it stops the game for 0.3 s at most, not 5 s.
- Maps that are read-only can be deleted, and there is a message when deleting fails.
- The recovery copy is tried again when the disk was full. It is also written before another landscape is loaded.
- The list of maps says how many files in the folder cannot be opened, for example because they are from a newer version.

Round 25:

- The check of triggers that run each other goes through the actions in the order of a match (`WorldBuilderActionWalk.h`, `WorldBuilderCallTimes`).
  It knows now that a trigger skips a call while it still waits itself, how long loops take, and which lines are never reached.
- A question mark for "the units just created" when the round before can have left nobody.
- Long random work with undo, redo, mirroring, saving and loading found no fault.

## What can be noticed in maps from before

- "Run a trigger" runs the other trigger at once, before the next action. It used to wait for the end of the look.
- A mission without a winning objective and without "Win the match" is won when the enemy base is gone.
- A trigger that counts, with two events in one moment, counts both in any order.
- Calculated numbers in conditions and events above the end of the slider are compared as they are.

## Left as it is

Editor:

- Undo does not cover the name, description and kind of the map, and its history is gone after a test match.
- Ctrl + D on a selection as wide as the map puts the copy on the original. The search for objects shows 60 at most.
- Escape and a right click do not cancel a move.
- Delete also takes a chosen trigger that a search hides.
- When the hand-placed starts are more than 10 m from symmetric and are not mirrored, mirrored units keep their old player.
- From co-op to mission, forces of player 2 become the player's and placed units the enemy's.
- With a list of tens of thousands of trigger lines each letter of a search can take about a second.
- A map file that was copied in Windows keeps its id: the list only shows the newest, and "Delete map" deletes both.

Match:

- A calculated wait or timer of 0 s takes 1 s.
- "Variable reaches" counts one time in each look.
- A squad stands where its first living soldier stands.
- In co-op, a map without a winning objective but with "Win the match" is also won when the enemy base falls; in a mission only by the trigger.
- In the lobby, the host, the guest and one computer can all be in team 1; the start is then refused with a text.

## Only a running game can show

- A mission that is won because the enemy base falls.
- The side of enemy aircraft, and squads that stand in a region at the start.
- Subtitles in Chinese or Japanese.
- Saving while another program holds the file.

## Result

1057 unit tests (with those of the network, players, co-op, economy and skirmish), the editor test, two matches in the editor and all
16 package tests passed. The program of 04:11 is in the package.
