# Paris films, voice lines and stage texts

The JSON files are the source. Texts for people: `Docs/Campaign/ParisCoopCinematics.md` and `ParisCoopVoiceLines.md`.

| File | What |
|---|---|
| `shots.json` | `source` = the films in the shape of Berlin's `films.json`; `storyboard` = one row per shot for people |
| `lines.json` | `entries` = in-game lines in the shape of Berlin's `cues.json` plus trigger, priority and cooldown; `filmLines` = lines inside the films |
| `stages.json` | the nine stages in the shape of Berlin's `stages.json`; `liveTexts` is not imported |
| `build_cinema.py` | after every edit: line lengths, shot lengths, the `properties` import text, the tables in both docs |
| `check_cinema.py` | after every build: ids, timing, camera inside the play area and clear of ruins, fog, accent rules |
| `preview.py` | block-out pictures of every shot in `Saved/Paris/cinema/` (CPU only) |
| `camera.py` | the camera maths of `FCameraTourMath` |

`properties` is written and films are checked by `Tools/Multiplayer/coop/berlin/story/check_story.py`, so both maps follow the
same rules. Names that start with `Coop.Paris.` are proposed map anchors; the mission owner decides the real ones.
