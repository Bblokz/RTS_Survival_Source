# Velbert films, voice lines and stage texts

Copied from `WarsawMap/cinema` and adapted. The difference: **the texts and cameras live in three Python files**, and the JSON files are made from them.

| File | What |
|---|---|
| `script_films.py` | Cameras, pictures, sounds and timed events of every film. Edit here |
| `script_lines.py` | Every spoken line. Edit here |
| `script_stages.py` | Title, description and live texts of the stages. Edit here |
| `shots.json`, `lines.json`, `stages.json` | Made by `build_cinema.py`, same keys as Warsaw's, for the mission's `plan.py`. New in `shots.json`: `events` |
| `build_cinema.py` | Run after every edit: JSON files, line and shot lengths, import text, tables in both documents |
| `check_cinema.py` | Ids, texts, lengths, events, and every camera pose against the layout or the measured map. Writes `poses.json` |
| `layout_surface.py` | `surface.json` from the layout, until the real map is measured |
| `preview.py` | Block pictures of the films from `surface.json`. No Unreal |
| `edges.py` | Which shots look past the play area, on which side and how far |
| `check_on_map.py` | In Unreal: measures every pose on the saved map, looks for the anchors, writes `surface.json`. Read only |
| `run_stills.sh`, `stills.py`, `sheets.py` | Real pictures of every shot, one sheet per film group, and the brightness of each picture |
| `ue_placeholders.py` | In Unreal: silent sounds, subtitle tables, and a read test of all import text |
| `check_film_asset.py` | In Unreal: does the mission's `DA_Velbert_Films` hold the shots of `shots.json`? Read only |
| `run_ue.sh` | Runs one of the Unreal scripts headless, through the queue |

After an edit:

    python -X utf8 -B build_cinema.py
    python -X utf8 -B check_cinema.py
    python -X utf8 -B preview.py Opening
    bash run_ue.sh ue_placeholders.py      # when a line or its length changed

`DEV=1` before a command takes the Development editor when its queue is shorter (read-only scripts and stills only).

When the map changed: `bash run_ue.sh check_on_map.py`, then `check_cinema.py` and `preview.py` again, then one batch `bash run_stills.sh`.
After a change of the shots the mission has to build its film asset again.

Pictures and reports go to `V:/RR_Velbert/cinema/`. Documents: `Source/Docs/Campaign/VelbertCinematics.md` and `VelbertVoiceLines.md`.
