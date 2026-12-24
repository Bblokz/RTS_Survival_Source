# Guards chevron: team colour on the Soviet tanks, trucks and turrets

Owner's pick of 2026-12-23: design E, "E2" (full width, arms half as thick, Forge camo unchanged). How it works in the game: `Docs/Rendering/TeamColorShaders.md`, "Soviet vehicles". Working files are in `Saved/SovietVehicleTeamColor/`.

| Step | Command |
|---|---|
| List vehicles, meshes and materials | `Tools/VeterancyCamo/run_veterancy_camo_inventory.sh <vehicles.txt> <inventory.tsv>` |
| Read mesh shapes and materials | `python run_ue.py ue_survey.py survey --mats=<json> --meshes=<json> --out=<folder>` |
| Work out the place per mesh | `python placements.py` writes `placements.json` |
| Look at the places without Unreal | `python sheet.py [regex]` writes `sheet_<n>.png` |
| Function, materials, data table | `python run_ue.py ue_chevron.py build --do=function,materials,data` |
| Prove the camo is unchanged (needs the card) | copy the original parents to `Saved/ChevronOld/`, `python run_ue.py ue_paint_test.py paint --gpu --out=<folder>`, `python compare_paint.py <folder>` |
| Check the materials after a change | `python run_ue.py ue_material_state.py state_before --mats=<parents58.json> --out=<state_before_data.json>`, the same with `after`, `python compare_state.py`; `python run_ue.py ue_coverage.py coverage`; `bash run_shader_check.sh` |
| Test in the game, no graphics card | `bash run_chevron_test.sh` |
| Pictures | `python make_lists.py`, then `bash run_captures.sh blue rest` |

**A new Soviet vehicle:** add its class to `vehicles.txt` and run the steps in order. If the rule gives a wrong place, add the mesh to `SAME_AS`, `BOX` or `FIX` in `placements.py`; do not edit `DA_TeamChevron` by hand, because the next run overwrites it. A new parent material is found by itself.

`ue_chevron.py` copies each parent material to `Saved/SovietVehicleTeamColor/backup/` before it changes it.
