# Weapon UI icons

The weapon panel (`BP_W_WeaponItem`) shows one picture per weapon. `OnSetupWidgetForWeapon(FName)` gets the weapon's
`EWeaponName` as an FName (`Global_GetWeaponNameAsFName`), looks up that row in
`/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponUI_Data` (struct `F_WeaponUI_Data`, one SlateBrushAsset column)
and draws the brush. A weapon with no row, or a row on `SB_DEFAULT`, shows the default brush.

**A new `EWeaponName` needs a row in WeaponUI_Data**, or it has no picture.

## Looks

- Vehicle, team and emplaced weapons: 198 x 90, close side view on a grey vignette (corners about 62, centre about 93).
  The hand-made ones are `WpUI_*` under `Blueprints/GameUI/WeaponUI/WeaponIcons/`.
- Hand weapons: 198 x 90 on a dark vignette (corners about 16), `T_WeaponUI_*`.
- Textures: `TC_EditorIcon`, `TEXTUREGROUP_Pixels2D`, no mips, never stream.

## Rendered icons (2026-12-15)

148 weapons had no icon. They were rendered and imported by the tools in `Source/Tools/WeaponIcons/`:
- textures: `/Game/RTS_Survival/Textures/GameUI/WeaponUI/Rendered/T_WeaponUI_<EWeaponName>`;
- brushes: `/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponIcons/Rendered/SB_WeaponUI_<EWeaponName>`.

To redo one icon or add a new weapon, run these steps in order:

0. **`dump_weapon_ui_table.py`** (headless) writes `Saved/WeaponIcons/weapon_ui_table.json`. Then
   **`scan_weapon_usage.py`** (plain Python, about 10 minutes) writes `weapon_names.txt` (the `EWeaponName` list) and
   `weapon_usage.json` (weapons without an icon, and the assets whose name tables hold their FName).
1. **`build_weapon_icon_jobs.py`** (plain Python) writes `Saved/WeaponIcons/jobs.json`. For each weapon it picks the
   asset that fires the weapon, from `Saved/WeaponIcons/weapon_usage.json`, the content scan of the FName pins.
   - `OVERRIDES` covers buildings, weapons set up in code, and unused weapons. Stand-ins have a note, for example
     DP-28 shows the DS-39 and the KS-30 shows the ISU-130 gun.
   - `HULL_GUNS` lists embedded turrets that draw nothing, because the gun is in the hull mesh. These render the vehicle
     and frame its gun or roof mortar.
2. **`render_weapon_icons.py`** renders each job in a rendering editor:
   `UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -RenderOffscreen "-ExecCmds=py <copy> <jobs.json>"`.
   - Each job writes a colour pass and a mask pass, rendered twice so textures can stream in.
   - Crew are hidden. A crew member is any skeletal mesh with a `head`, `neck_01` or `spine_01` bone, and anything
     attached to one. To keep them, set `keep_crew`.
   - Job keys: `azimuth` (70: the gun points right), `elevation`, `yaw`, `pitch`, `fov`, `hide`.
   - The jobs file can be `{"jobs": [...], "fix_default_textures": {material: texture}, "pass_gap_seconds": s}`.
     `fix_default_textures` fixes a broken material in memory only; it is never saved.
3. **`compose_weapon_icons.py`** (Pillow) cuts out each render and places it on the vignette for its `kind`. Job keys
   `zoom`, `anchor_x` and `anchor_y` set the crop. It writes `Saved/WeaponIcons/icons/` and `icons_sheet.png`.
4. **`import_weapon_icons.py`** runs headless (`-nullrhi`). It imports the PNGs with the legacy `TextureFactory`,
   because a batched Interchange import hangs headless. It copies the settings of a hand-made icon texture, creates
   the brushes, and writes table rows only where a row is missing or on `SB_DEFAULT`.
5. **`verify_weapon_icons.py`** runs headless. It checks that every name in `Saved/WeaponIcons/weapon_names.txt`
   (the `EWeaponName` list) has a row whose brush exists, is not `SB_DEFAULT`, and draws a texture.

## Issue found while rendering (fixed)

`Blueprints/Aircraft/RusAircraft/RusStrikeShared/M_RusStrike_Airframe` did not compile. Its RAOM sampler is Masks,
but its default texture was the Il-2's colour texture `T_Rus_IL2_Atlas_RAOM`, so the Yak-3, MiG-21 and Su-2 drew with
the default material. On 2026-12-15 the default was changed to `Yastreb/Material/T_Yak3_RAOM` (a Masks texture) and
saved. A texture parameter's default texture must match its sampler type, even when every instance overrides it.
