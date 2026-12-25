# Six attack rounds, 2026-12-25

Another agent wrote tests that try to break the world builder; what they found was repaired. The tests are kept as
`RTS.WorldBuilder.Attack1` to `Attack6` in `WorldBuilder/Tests`. They are unit tests and need no graphics card.

## What was repaired

| Round | Subject | Repaired |
|---|---|---|
| 1 | Files, limits, clipboard | Texts and lists that are too long, damaged and newer files, recovery of a map, limits per field, ids that were used twice |
| 2 | Triggers | Runs that were lost or came twice, pauses, timers, waits, amounts calculated down to 0, triggers that call each other |
| 3 | A running match | Progress of objectives, who attacked last, units that a field kit replaces, losses, order of waves, clock of the match |
| 4 | The editor | Order of undo, mirror, copy and paste, formulas, the row tool, speed of the checks with thousands of triggers |
| 5 | Co-op and the map folder | Division of the crystals over harvesters, marks on the minimap, late guests, files of the same map from a friend |
| 6 | Long matches, advice, recovery | See below |

Round 6:

- A loop with a short wait ran too slowly: 400 to 500 rounds of one second in ten minutes instead of 600.
- A restored map that was saved again could delete the file of a friend with another version of the same map.
- Mirroring only the starts left units with the wrong player.
- In co-op, new messages were dropped at once when many texts that stay had been sent. Of a title, music or light only the last one is kept now.
- Wrong advice "nothing changes this variable" for triggers that are turned on later and for calculated goals.
- "Show uses" of a deleted objective showed those of the next one.
- A trigger that follows another one respects its pause when several runs come at once, unless it counts them.

## Also found

- `DA_MinimapIcon` has no picture for `Warning`, which "mark a place" uses unless another icon is chosen, so that mark was never
  visible. The attack icon is shown until there is a picture (`WorldBuilderTriggerEffects.cpp`, `GetWarningIcon`).

## Left as it is

- Changing the kind of a map is no step of undo.
- "Unsaved changes" stays on after undoing everything.
- Two points can have the same name.
- A trigger that has to stop a unit within 40 m of its goal lets it go on.

## Only a running game can show

- The match ends or is paused while waits, timers or films run; a film is skipped while triggers wait.
- A field kit replaces a unit that a trigger waits for.
- In co-op: a late or slow guest, the host leaves, a lobby with older and newer files of one map.

## Result

789 unit tests (with those of the network, players, co-op, economy and skirmish), the editor test, the matches in the editor and all
16 package tests passed. The program of 22:28 is in the package.
