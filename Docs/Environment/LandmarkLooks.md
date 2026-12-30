# Landmark looks (painted unique texture sets, 2026-12-28)

The owner found the big Berlin landmarks too even in colour. Each one now gets ONE painted 4096 set (diffuse, DirectX normal,
RAOM = roughness / AO / metallic) on its own unique texture layout, so one diffuse can show many materials.

| Landmark | State (2026-12-30) |
|---|---|
| Brandenburg Gate, Victory Column | LIVE: A2 |
| Brewery hall and vaults | LIVE: A2 "Spree Maltworks" with more relief |
| Flak tower, light damage | LIVE: F "Last stand" |
| Flak tower, damaged | LIVE: F "Last stand" (12-30) |
| Reichstag kit (20 pieces) | LIVE: C2 "Zinc and Lime" (12-30) |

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
- **Trap: blurry in the game, sharp in test pictures.** Material instances made by script have no texture density data (the material
  editor writes it on save). The game then assumes texture channel 0, which tiles a lot, and loads the 4096 sets at 64 px. Run
  `look_streaming.py` after every `look_install.py`; it writes the data and saves only the 11 landmark instances. Test pictures turn
  streaming off and hide this, so check in Play mode (`InvestigateTexture T_LL_<Name>_BC` shows current and wanted size;
  `look_play_check.py` does this for all seven). Checked 12-30 on Ger_Berlin: 512-2048 (Reichstag 4096) from 125 m, 1024-4096 from 70 m.
- **Trap:** set `never_stream` on the textures in throwaway editors, or the pictures show blurry low mips.
- **Held files:** the installer lists other programs that hold a package (`holders.ps1`, Restart Manager) and saves nothing of a
  look until all its files are free, so the Reichstag kit is never half installed. Its own process id is ignored: Unreal keeps
  loaded packages open itself.
- **Trap:** the importer moves the lightmap index of the `SM_RT_*` meshes from 1 to 3; the installer sets it back.
- No map overrides these materials (checked: Ger_Berlin, Coop_Berlin, SK_Spreeinsel).
