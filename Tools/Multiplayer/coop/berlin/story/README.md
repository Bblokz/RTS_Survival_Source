# Berlin story import

Read the UTF-8 JSON files and pass each entry in the top-level `properties` dictionary to UE property text import on the corresponding object. For stages, that object is the placed co-op manager. For films and cues, use the two catalogue assets. The other fields are readable inputs for review.

Create each stage Blueprint at its `package` with the native `parent` from the row. Instantiate the generated class under the placed manager, apply the row's `properties`, and put the instances in `M_Stages`. This array contains instanced subobjects and is deliberately separate from the manager's scalar imports. Keep the two seat labels in host, guest order.

Copy the exported LS_Berlin_SturmovikTakeOff into the co-op Films folder under the same name before loading the catalogue. The exported sequence has a five-second playback range at 24,000 ticks per second. Set the copy's exclusive end to 216,000 ticks. The presenter controls camera motion. Preload and retain the sequence, hold class, native overlay class and all shot audio before calling Ready.

## How the values were recovered

* The manager export supplies placed proximity triggers. The mission graph exports contain pins and variable declarations but omit generated class defaults. The saved Windows cook's mission exports supply the plate text, authored variables and sound dependencies. Forge uses its native constructor. Only Patrols hides its plate. The two HQ labels are co-op additions.
* HoldRelay's secured branch completes the stage and calls TriggerVictory. DA_Berlin_ResponseForce omits bTriggerVictoryOnComplete, whose native default is false. Clearing the trains therefore leaves the relay objective active.
* Dialogue comes from the saved DT_CinematicTranscripts word timings. The alarm film owns RunnerArrived. The two post-film advisor slots are empty. The siren cue plays S_SirenStart at BerlinReichstagAlarm. Avoid starting a second siren. The first sortie's pilot and advisor lines are held until after the shot by EnemyRunwaySortieBase. Supply is a capture edge with no tutorial.
* Ping rows include the solo delivery positions and durations for the HUD integrator. Only MapAnchor and Icon are part of the imported cue definition for these rows. The hospital door uses the placed 180-degree yaw.
* Tour focus is projected onto the reference pawn plane at PlayerStart Z 80.5. For unit forward F at pitch -70 plus shot pitch, camera position equals focus minus F times (arm length plus (focus Z minus 80.5) divided by F.Z). Zero arm pins inherit the saved camera pawn's 3,000 cm default. The fixed opening looks west from the start pawn. Solo player zoom and terrain corrections can differ.
* Adjacent shots with the same audio continue one recording. The opening includes 7 seconds of title, 37 seconds for the crater line and wait, 7 and 11 seconds for the tower and bunker, and the closing recording. The first alarm shot grows to 7,658 ms following FitShotsToVoiceLines, including 400 ms each of lead and tail.
* runway.py samples AircraftRunwayTakeOff at 60 Hz with the 2,500 cm/s cruise speed from Saved/BerlinSturmovik/pie_samples.json. The actor has identity rotation and local lift and climb offsets. The first sample is the first simulation step at or below 6,000 cm remaining. Subsequent samples are 100 ms apart. A stamped aircraft takes precedence on screen.

## Verification

Run `python -B check_story.py` and `python -B test_story.py -v` here. For editor-backed checks pass `--loaded paths.json --instances instances.json`. Export paths from successfully resolved typed soft references and supply the actual stage IDs, direct native parent names, package names and manager ownership flags. Check live object lifetimes with the native readiness gate.

## Films

`films.json` holds the single-player numbers, not camera transforms. The scene runs them through the same C++ as the single-player sessions (`FCameraTourMath`, `FLocationIntroCamera`), so changing a number here changes the shot the same way as in the mission graph. Each row of `Shots` is one part: `Intro`, `Live`, `Tour`, `Return` or `Runway`. During `Live` both players have their screens and orders back.

After editing, run `check_story.py` and `test_story.py`, then `import_films.py` as a commandlet to update DA_CoopBerlin_Films. A catalogue saved before the parts existed fails Ready, so import before the next match.

| Value | Source |
| --- | --- |
| Title "Berlin / Friedrichshain ruins / 1976", 7 s, drift Y -1500, no pan | exported Arrival graph (ShowLocationIntro) |
| Both opening shots, 7 s and 11 s, captions, return 1.75 s, opening sound | exported Arrival graph (camera tour) |
| Crater line 37 s | Docs/Campaign/BerlinMissionScripting.md; the class default is not in the export |
| StayQuiet 16.127 s | saved word timings of the line |
| Alarm shots, captions, zoom, return 1.25 s | exported ResponseForce graph (camera tour) |
| Alarm shot 1 is 7.658 s, not 6.5 s | the tour stretches a shot to its line: 0.4 s delay + 6.858 s + 0.4 s |
| Take-off camera, runway and 9 s | exported sortie data asset |

Not in the export, so inferred: the Z of the four focus points (0, solved from the earlier camera transforms) and the fog radius of the title (0, the native default). Read the class defaults of the Arrival and ResponseForce Blueprints in the editor to confirm them.
