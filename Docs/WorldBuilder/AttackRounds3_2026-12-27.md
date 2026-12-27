# Five more attack rounds, 2026-12-27

Rounds 27 to 31: eight agents at a time, each with its own part of the editor, wrote unit tests that try to break the world builder. Each
failing test was judged by reading the code. What was really wrong was repaired; tests that asked for something else were deleted. The others
are kept as `RTS.WorldBuilder.Attack27` to `Attack31` in `WorldBuilder/Tests`. They need no graphics card. The rounds before are in
`AttackRounds_2026-12-25.md` and `AttackRounds2_2026-12-26.md`.

The eight parts were terrain, objects, players and mirroring, triggers, the match, films, sounds, and files.

## What was repaired

| Round | Subject | Tests kept |
|---|---|---|
| 27 | What the editor promises | 35 |
| 28 | Long work with undo and redo | 41 |
| 29 | Between the parts | 37 |
| 30 | Unusual and huge maps | 15 |
| 31 | The repairs, and what was left | 30 |

Terrain and light:

- The flat bucket stops at a bank of one quad. Quick strokes leave no gaps, also with the smallest brush.
- "Paint slopes" sees both sides of a cliff, and does not take the line where two slopes meet for a steeper one.
- The paint of a landscape comes back when the player returns to that landscape.
- Aiming a searchlight works from far away, on raised ground and when it is steep. Fog corners stay on the map.

Objects and roads:

- Joined walls go on from the end that is seen, also when they lean over both ways or cross a ridge.
- A road has the right light on its edge after the ground beside it changes.
- Moving and pasting near the edge, brush sets without a name, objects on a hidden layer that undo brings back.

Players and mirroring:

- A mirrored region is a region of its own and never takes the place of a plain point.
- When two mirrored points or forces meet on the line, objectives and triggers name the one that stays.
- The check and the pathing overlay skip what no match brings in: things without a start for their owner, or over the limits.
- The marker of the enemy start is grey while the enemy has no base.

Triggers:

- What is chosen follows its thing through undo and redo.
- "Back to the trigger" returns to the same line and calculation, and takes what the player made and not its mirrored copy.
- Pasted lines, variables and events keep their names and numbers.
- "Show a route" also shows patrols, and only offers routes that can be drawn.
- The check knows negated conditions about cranes and waits.

The match:

- A trigger that counts misses no arrival, dug-out vehicle or capture: not when two happen at once, nor while it is still waiting.
- "The place of the event" is right for each of two arrivals at one moment.
- The time limit of "Wait until" counts while its units are still coming, also when that time is calculated.
- A guest who comes late sees the lights and fog of each region.

Films:

- Fog is lifted only where a film looks, but also where the camera cuts a corner between two shots. Each place is lifted once.
- Captions of very short shots, cut shots and cut titles, fires that start late, hills between two shots in the check.
- After undo, the shot that was edited stays chosen, also beside an identical one.

Sounds:

- Music that is cut with the blade sounds the same. Music that is muted does not push other music away.
- Another fade leaves the trimmed edge of a piece where it is.
- A voice sounds in the preview as it does in the film: with one channel.
- Files are remembered after undo, or after the file was moved.

Files:

- A recovery copy is written also while a slider or a piece of film is held, and when the game is closed in the middle of the first change.
- A broken beginning of a map file no longer hides its recovery copy.

Speed: texts without variables, circles of triggers and songs in hundreds of parts take no noticeable time.

## What can be noticed in maps from before

- A trigger that counts and waits can now run more often, because it no longer misses arrivals, dug-out vehicles and captures.
- Setting a variable to the number that it has already sets off no event.
- Films lift the fog in fewer places, and in some new ones between two shots. The captions and fog circles of the campaign's camera tours use
  the same code (`GameUI/CameraTour`).
- Two pieces of music that begin at the same moment keep their mix after a cut.

## Left as it is

- A match looks at its triggers every half second, so events and timers can come up to one look later.
- A map file that is replaced by one with the same size and the same time counts as the same file.
- The Fog slider and fog in films do nothing on Ruined City: that landscape has no fog of its own. This needs a change of the map itself.
- After the last music of a film, the music of the match comes back when the film ends.
- A recording whose own volume is 0 still makes room in the music, as long as its piece on the timeline has a volume.
- The mirror dialog works its plan out again at each change, and a stroke rebuilds each sheet of fog that it touches.
- Files that only another program can write, as long as they open or are refused without a crash.
- A ramp can have a small kink, and undo of paint may differ by 1/255.
- A mirrored force keeps the mirrored player when the nearest base differs. A start on the other side stays, or goes with "clear".

## Only a running game can show

- Fog and captions in films, and in the camera tours of the campaign.
- The sound of cut and muted music.
- A guest who joins late.

## Result

1395 unit tests pass (with those of the network, players, co-op and economy), as do the editor test, two matches in the editor and all 18 tests of
the package. The program of 10:50 is in the package.
