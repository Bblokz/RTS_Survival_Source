# Warsaw films, voice lines and stage texts

| File | What |
|---|---|
| `lines.json` | Every spoken line: `entries` = in the mission, `filmLines` = inside a film |
| `shots.json` | `source` = the pins of `PlayCameraTour` per film, `storyboard` = what each shot shows, `properties` = import text |
| `stages.json` | Title, description and live texts of every mission stage, with `MissionWidgetState` as import text |
| `build_cinema.py` | Run after every edit: line lengths, shot lengths, import text, tables in both documents |
| `check_cinema.py` | Checks ids, texts, lengths and every camera pose against the layout. Writes `poses.json` |
| `preview.py` | Storyboard of the films from `surface.json`. No Unreal |
| `edges.py` | Which shots look past the play area, on which side and how far |
| `run_stills.sh`, `stills.py`, `sheets.py` | Real pictures of every shot (graphics queue) and one sheet per film in `stills/` |
| `check_film_asset.py` | In Unreal: does the mission's `DA_Warschau_Films` hold the shots of `shots.json`? Read only |
| `ue_placeholders.py` | In Unreal: silent sounds, subtitle tables, and a read test of all import text |
| `check_on_map.py` | In Unreal: measures every pose on the saved map, looks for the anchors, writes `surface.json` (what lies on top every 2 m). Read only |
| `run_ue.sh` | Runs one of the Unreal scripts headless, through the lock tool |

After an edit of a JSON file:

    python -X utf8 -B build_cinema.py
    python -X utf8 -B check_cinema.py
    python -X utf8 -B preview.py Opening
    bash run_ue.sh ue_placeholders.py      # when a line or its length changed

After a new map: `bash run_ue.sh check_on_map.py`, then `preview.py`.

After a change of the shots the mission has to build its film asset again (`WarsawMap/mission/content/build.sh`).

Pictures and reports go to `Saved/Warsaw/cinema/`. Documents: `Source/Docs/Campaign/WarsawCinematics.md` and `WarsawVoiceLines.md`.
