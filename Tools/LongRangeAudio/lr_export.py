"""Long-range weapon audio demo, step 1: export the source waves of the demo weapons + distant candidates to WAV.

Read-only for Content. Runs in any editor (execute_python) or headless -run=pythonscript.
Output: Saved/LongRangeAudio/src/<AssetName>.wav
"""
import os
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/src/'
W = '/Game/RTS_Survival/Sounds/WeaponSounds/'
FOLDERS = [
    (W + 'SmallArms/Rifles/German/Kar', None),
    (W + 'SmallArms/Rifles/German/MP40', None),
    (W + 'SmallArms/MachineGuns/Puma_MG', None),
    (W + 'HeavyCaliber/Flak88', None),
    (W + 'SmallCaliber/20MMAuto', None),
    (W + 'MediumCaliber/76MM_Medium_General', None),
    (W + 'HeavyCaliber/Ger_Panther_75/SoundFiles', ['Far']),
    (W + 'MediumCaliber/DistantSounds', None),
    (W + 'AircraftGuns', ['FireTail']),
    ('/Game/WARFARE_SOUNDS/Weapons', ['tail_only', 'gun_rifle_shot']),
    ('/Game/RTS_Survival/Sounds/Explosions/Grenades/LargeGrenade', ['far_distant']),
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
print('LR_EXPORT done', done, 'failed', failed)
