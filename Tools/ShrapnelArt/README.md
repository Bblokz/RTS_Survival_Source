# Shrapnel turret art

The runtime loads the assets in `/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusShrapnel`.
The corresponding C++ class is `ASovietShrapnelTurret`. The assets include the meshes and textures, so normal builds can use them directly.

## Regenerating the art

1. Run `python surface.py` with NumPy, Pillow and SciPy installed. The number stencil uses Bahnschrift on Windows.
2. Run `blender -b --factory-startup --python-exit-code 1 -P model.py` with Blender 4.0. The FBX assemblies use the existing articulated component origins. The meshes and source maps go in `Build`.
3. With the project loaded by UnrealEditor-Cmd, use `-run=pythonscript -script=<absolute path to author.py> -unattended -nop4 -NullRHI`. The `-ShardFxOnly` switch updates the effect shaders in place. The script reuses existing material nodes to preserve references from class defaults.

The four-by-four atlas uses sRGB base color, a tangent-space normal map and a linear packed texture with metallic in red, roughness in green and occlusion in blue. All five assemblies use `MI_Shrapnel_IS3`, a child of the stock IS-3 hull material `M_IS-3`. It binds the atlas to `IS3Diffuse`, `NormalMap` and `MetalRoughMap` and disables the hull-specific flag overlays. Use `-ShardHullOnly` to refresh the instance, packed map and assignments on existing meshes. Run `verify.py` in a fresh commandlet to check the saved assets. The additional streak mesh uses U for the tail-to-tip gradient.

The flash uses ArmyVFX's four-by-four front flash and flare. Dust, vent steam and the airburst ring sample its eight-by-eight smoke sheet. Dynamic material parameter `Phase` runs from zero to one. The firing state still controls all hit locations and timing.

## Checks

Run `Automation RunTests RTS.Weapons.Shrapnel` in the Development editor. Inspect both firing modes with rendering enabled to check streaming, flash visibility, heat fade and impact timing.

