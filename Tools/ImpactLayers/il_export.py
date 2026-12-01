"""Impact layer prototypes, step 1: export candidate layer waves (sub, whomp, debris) to WAV. Read-only for Content.

Headless: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Output: Saved/ImpactLayers/src/<AssetName>.wav
"""
import os
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/ImpactLayers/src/'
S = '/Game/RTS_Survival/Sounds/'
FOLDERS = [
    (S + 'DestructionAndCollapse/CollapseSmallStoneObj', None),
    (S + 'DestructionAndCollapse/CollapsingMetal/MetalDebrisCollapse', None),
    (S + 'DestructionAndCollapse/CollapsingMetal/MetalObject', None),
    (S + 'Explosions/BuildingCollapse/MediumBuildingCollapse', None),
    (S + 'Explosions/General_Rubble', None),
    (S + 'Explosions/Debris', None),
    (S + 'WeaponSounds/SmallArms/BulletImpactsSpecial', ['dirt']),
    ('/Game/WARFARE_SOUNDS/Explosion_Fire_Gas/Wavs', ['deep_low', 'large_0', 'med_long_tail']),
    ('/Game/WARFARE_SOUNDS/Miscellaneous_Sounds/Cinematic_Sounds/Wavs', ['deep_boom', 'deep_low_whoosh']),
]


def export_wave(wave):
    target = OUT + wave.get_name() + '.wav'
    if os.path.isfile(target) and os.path.getsize(target) > 1000:
        return True
    task = unreal.AssetExportTask()
    task.set_editor_property('object', wave)
    task.set_editor_property('filename', target)
    task.set_editor_property('automated', True)
    task.set_editor_property('prompt', False)
    task.set_editor_property('replace_identical', True)
    task.set_editor_property('exporter', unreal.SoundExporterWAV())
    return bool(unreal.Exporter.run_asset_export_task(task))


os.makedirs(OUT, exist_ok=True)
reg = unreal.AssetRegistryHelpers.get_asset_registry()
done, failed = 0, []
for folder, filters in FOLDERS:
    for data in reg.get_assets_by_path(folder, recursive=False):
        if str(data.asset_class_path.asset_name) != 'SoundWave':
            continue
        name = str(data.asset_name)
        if filters and not any(f.lower() in name.lower() for f in filters):
            continue
        if export_wave(data.get_asset()):
            done += 1
        else:
            failed.append(name)
print('IL_EXPORT done', done, 'failed', failed)
