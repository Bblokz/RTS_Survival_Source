# Landmark looks (painted unique texture sets, 2026-12-28)

The owner found the big Berlin landmarks too even in colour. Each one now gets ONE painted 4096 set (diffuse, DirectX normal,
RAOM = roughness / AO / metallic) on its own unique texture layout, so one diffuse can show many materials.

| Landmark | State (2026-12-28) |
|---|---|
| Brandenburg Gate, Victory Column | LIVE: A2 |
| Brewery hall and vaults | LIVE: A2 "Spree Maltworks" with more relief |
| Flak tower, light damage | LIVE: F "Last stand" |
| Flak tower, damaged | F picked, NOT installed: file held by a dead process until the PC restarts |
| Reichstag kit (20 pieces) | C2 "Zinc and Lime" picked, dry run passed, NOT installed for the same reason |

After the restart: `bash Saved/LandmarkLooks/install_rest.sh` (installs both, then runs `look_check.py`).

- **Assets:** `Blueprints/Environment/Landmarks/Looks/`: `M_LandmarkLook` (334 pixel instructions; the old sandstone was about
  593), `MI_LL_<Name>`, `Textures/T_LL_<Name>_{BC,N,RAOM}`, `Holes/MI_LL_<Name>_WallHoles` (two-sided, NoGrid).
- **Mesh:** the layout is UV channel **2** ("Atlas"); channels 0 and 1, slots and collision are unchanged. All slots use the same
  instance. The gate lost 147 zero-area triangles in the reimport. Never reimport these meshes from the old Blender FBX without
  adding the layout again (`export_live.py`).
- **Material parameters:** `GrainTile` / `GrainStrength` (fine tiling grain), `InstanceVariation` (tint per placed copy, for the
  Reichstag kit), `Brightness`.
- **Blueprints:** `WallHoleDamage.DamagedMaterials` = the holes instance on the two stone slots, none on bronze / gilt / iron.
- **Tools:** `Tools/Landmarks/looks/`: `prep.py` (layout + position / normal / AO maps from the mesh), `mk_tiles.py`, `lmlib.py`
  (painting library), `preview.py` (Blender), `painters/`, `look_render.py` (Unreal pictures, saves nothing), `look_install.py`
  (`LOOK=gate:A2`, `DRY=1`). Working data: `Saved/LandmarkLooks` (all options, pictures, backup of the old meshes).
- **Trap:** set `never_stream` on the textures in throwaway editors, or the pictures show blurry low mips.
- **Held files:** the installer lists other programs that hold a package (`holders.ps1`, Restart Manager) and saves nothing of a
  look until all its files are free, so the Reichstag kit is never half installed. Its own process id is ignored: Unreal keeps
  loaded packages open itself.
- **Trap:** the importer moves the lightmap index of the `SM_RT_*` meshes from 1 to 3; the installer sets it back.
- No map overrides these materials (checked: Ger_Berlin, Coop_Berlin, SK_Spreeinsel).
