# PBR action icons (look "D2", 2026-11-29)

These tools build the barrage aim-ability icons as Blender Cycles renders inside the red action hex. The shells dive at -135° onto a glowing crosshair in the lower left, with flame plumes behind them. A big lead shell sits close to the camera, and only its metal may cross the hex rim.

| File | What it does |
|---|---|
| `pbr_icon_lib.py` | Shared Blender 4.0 library: studio rig, materials, `lathe`/`shell`/`reticle`/`trail`, `dive_scene`, `throw_scene`, `run`. |
| `designs/<Icon>.py` (+ optional `.json`) | One scene per icon. The json holds placement (`box`, `shift`, `escape_x_min`, `bloom`) and the output texture names. |
| `pbr_icon_compose.py` | Rebuilds the red hex procedurally, fits the render into it, draws the cancel cross and writes the 180 px textures and 540 px previews. |
| `pbr_icon_sheet.py` | Builds a review sheet. |
| `import_pbr_barrage_icons.py` | Headless import. Each `Icons/<Texture>.png` replaces the same-named texture under ActionUI in place, using the UI group, BC7 and no mips. |

## Pipeline
1. Render the icon in Blender:

   ```
   blender.exe -b --factory-startup --python designs/<Icon>.py -- <render_dir> 96 1024
   ```

2. Compose it into the hex:

   ```
   python pbr_icon_compose.py <render_dir> <out_dir> <Icon> [...]
   ```

3. Copy the finished textures into `Icons/`.

4. Import them headless:

   ```
   UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=import_pbr_barrage_icons.py -unattended -nullrhi
   ```

## Import gotcha
The saves fail with error 32 while any process holds the .uasset files. That includes the user's editor and any `-game` run that loaded the action UI. Find the holder with the Restart Manager (RmGetList).

## In game (imported)
AP, HE, HugeShell, Mortar and SmallRocket barrages, plus their Cancel versions.

## Studies the owner rejected (originals kept; designs left here for reference)
- **Grenades** (`*Grenade.py`, `Molotov.py`, `soviet_grenade_parts.py`; throw-arc layout): at 72 px the object came out too small.
- **FireRockets** salvos (`FireRockets*.py`, `rocket_salvo.py`).
