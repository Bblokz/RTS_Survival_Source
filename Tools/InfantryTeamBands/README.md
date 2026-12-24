# Soldier team colour bands

Armbands and left/right helmet stripes in the player's colour. How it works: `Docs/Rendering/TeamColorShaders.md`, "Soldiers".

| File | What it does |
| --- | --- |
| `bands.py` | The numbers: band sizes, and per material the shoulder, elbow, helmet rim and texture brightness. |
| `ue_dump_soldiers.py` | Read-only: writes all soldier meshes and materials to `Saved/InfantryTeamBands/`. |
| `preview.py <out.jpg> [mesh...]` | Quick picture of where the bands land, without Unreal. |
| `ue_soldier_bands.py` | Builds the function and puts it in every material in `bands.py`. Safe to run again. |
| `run_ue.sh <script> <log name> [args]` | Runs one of the `ue_` scripts headless. `--only=<material>` or `--only=function` limits a build. |
| `run_captures.sh [all far]` | In-game pictures (`make_capture_lists.py` writes the lists). |

New soldier model: run `ue_dump_soldiers.py`, add its material to `bands.py`, check with `preview.py`, then
`bash run_ue.sh ue_soldier_bands.py build --only=<material>`.

Test in the game: `Tools/TeamColor/run_team_weapon_team_color_test.sh` (infantry squads and gun crews are part of it).
