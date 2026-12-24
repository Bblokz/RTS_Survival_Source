# Berlin band team colour on the Soviet field guns

What it does and which guns: `Docs/Rendering/TeamColorShaders.md`, "Soviet field guns". All Unreal steps are headless.

| Step | Command |
|---|---|
| List the gun materials and their users (read-only) | `python run_ue.py ue_gun_inventory.py inventory` |
| Dump the pit meshes (read-only; needs the dump in `Saved/T34RankCamo/tw/meshes` for the field guns) | `python run_ue.py ue_dump_meshes.py dump` |
| Bake masks, about 30 s each, several names or none = all | `python bake_masks.py Zis3 Maxim` |
| Cut the veteran star, badge, ribbon and rings out of the masks (after the bake; needs `Saved/T34RankCamo`) | `python bake_vet_marks.py Zis3 K53 BS3 ML20 M1938_Body Maxim Bofors Mortar120`, then `python bake_vet_marks.py B4_Gun B4_Trails` |
| Where the paint lands on meshes that share a texture | `python check_shared_texels.py` |
| Build function, masks, master copy and materials; safe to run again | `python run_ue.py ue_gun_band.py build` |
| Pictures in the game (`Saved/SovietGunTeamColor/cap`) | `python make_capture_lists.py && bash run_captures.sh all far` |
| The colour follows the owner (squads, pits) | `RTS_EDITOR=<UnrealEditor-Cmd.exe> ../TeamColor/run_team_weapon_team_color_test.sh` |

- Which mesh part is shield, trail, recoil cover: `roles.py` (piece numbers from `parts.py`). Band heights and lengths: `band`
  in `bake_masks.py`.
- Colours and wear: `HLSL` in `ue_gun_band.py`; `--only=function` rebuilds just the function, `--only=vets` just the veteran
  materials.
- `run_captures.sh` waits for `Saved/TeamColorDesigns/.render_lock` and never removes a lock it did not make.
- The before/after pictures need the committed materials from before the band in `_Prototypes/GunBandBefore`
  (`git cat-file --filters <commit>:<file> > ...`); delete that folder afterwards.
