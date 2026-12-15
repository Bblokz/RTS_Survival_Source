# Wall gun platforms (Rus_BXP_WallPlatform_A..E)

Five Soviet wall-top gun platforms, each with a 53-K, a 120 mm mortar and two or three DShKs. The skirmish AI builds them on its wall straights. Gameplay notes are in `Docs/EnemyAI/SkirmishAI.md`, section "Wall gun platforms".

Run the steps from this folder. Blender 5 is `D:/Blender/BlenderSoftware/5/Blender5.0.exe`; Blender 4.0 (VAT) is `D:/Blender/BlenderSoftware/4.0/blender.exe`. Headless Unreal runs through `run_wp.sh <script> [K=V ...]`, which uses the DebugGame `-Cmd` pythonscript commandlet. Pass `WP_EXE=UnrealEditor-Cmd` for Development, and `WP_DISABLE=Fab` for scripts that use UECP, because UECP needs BpGeneratorUltimate. Logs go to `Saved/SkirmishAI/WallPlatform/logs/`.

| Step | Command | Output |
|---|---|---|
| Concepts (design source) | `wp_concepts.py` | `DESIGNS`, shared with the mesh step |
| SandBagPack meshes for Blender | `sh run_wp.sh ue_export_bags.py` | `Saved/.../bags/` |
| Meshes | `Blender5 -b --factory-startup -P wp_bxp_mesh.py -- [A,B,..]` | `Saved/.../bxp/SM_RusWallPlatform_X.fbx` + `.json` (guns, bounds) |
| Import, hole MIs, debris | `sh run_wp.sh ue_wp_import.py` | `RusWallPlatform/Meshes`, `RusWallPlatform/Holes` |
| Blueprints | `sh run_wp.sh wp_build_bps.py WP_DISABLE=Fab [WP_ONLY=A]` | `Rus_BXP_WallPlatform_X` (copies of `Rus_BXP_53KPit`) |
| VAT work dirs | `python wp_vat_setup.py setup` | `Saved/NomadicDeploy/BxpWallPlatform_X/` (`config.json`, `choreo.py` → `wp_choreo.py`) |
| VAT export | `wp_nd_batch.py` with `ue_export.py` jobs | `building.fbx` |
| VAT Blender | `pieces.py`, `vat_animate.py`, `vat_bake.py`, `vat_events.py` (NomadicDeploy README, steps 3-6) | `deploy.blend`, EXRs, `deploy_mesh.fbx` |
| VAT bursts | `python wp_vat_setup.py bursts` | `config.json` `extra_bursts` |
| VAT Unreal | `sh run_wp.sh wp_nd_batch.py WP_DISABLE=Fab WP_ND_JOBS=<jobs.json>` (import, textures, masters once, mis, data) | `BxpDeploy/BxpWallPlatform_X`, `DeployAnimationData` on the BP |
| Test | `sh run_wp_game.sh` | `Saved/SkirmishAI/WallPlatform/test/` |
| AI test | `run_skirmish_ai.ps1 -Suite WallPlatforms [-WallPlatformDeaths]` | `WALL_PLATFORM_DONE`; with deaths, `RESULT PASS` |
| DShK gun material (once) | `sh run_wp.sh wp_fix_dshk.py` | `RusDShKPit/Meshes/M_DShKPit_Gun` on `SK_DShKPit_Gun` |

`wp_nd_batch.py` runs NomadicDeploy's `ue_*.py` steps in one commandlet. The job lists used on 2026-12-15 are `Saved/SkirmishAI/WallPlatform/jobs_export.json` and `jobs_vat.json`.

Re-running `wp_build_bps.py` deletes and re-copies the Blueprints, which drops `DeployAnimationData`. Run the `ue_data_asset.py` jobs again afterwards.
