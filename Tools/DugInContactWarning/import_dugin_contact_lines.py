"""Imports the dug-in SU-85 contact warning lines (2026-12-01) for UDugInContactWarningSubsystem.

    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script="D:/UE5Projects/RTS_Survival/Source/Tools/DugInContactWarning/import_dugin_contact_lines.py"
      -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate

Sources: BlenderTanks Announcer/AAAGerMissions/DugInContact (crew = starik_lines.py --speaker operator, advisor =
elevenlabs_lines.py take 2 -> make_mission_lines.py). Saves only the two SoundWaves; the lines are named in
Config/DefaultGame.ini [/Script/RTS_Survival.DugInContactWarningSettings].
"""
import json

import unreal

SOURCE_DIR = 'D:/Blender/BlenderProjects/BlenderTanks/VoiceLines/Announcer/AAAGerMissions/DugInContact'
WAVE_DIR = '/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/DugInContact'
LINES = ['DugIn_SU85_CrewContact', 'DugIn_SU85_AnnouncerFlank']
SCLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_CinematicAndTransmissions'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/DugInContactWarning/import_lines.json'

out = {}
sound_class = unreal.load_asset(SCLASS)
out['sound_class'] = sound_class.get_path_name() if sound_class else None
for name in LINES:
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', SOURCE_DIR + '/' + name + '.wav')
    task.set_editor_property('destination_path', WAVE_DIR)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = unreal.load_asset(WAVE_DIR + '/' + name)
    entry = {'wave': wave.get_path_name() if wave else None}
    if wave:
        if sound_class:
            wave.set_editor_property('sound_class_object', sound_class)
        entry['seconds'] = wave.get_editor_property('duration')
        entry['sound_class'] = str(wave.get_editor_property('sound_class_object'))
        entry['saved'] = bool(unreal.EditorAssetLibrary.save_loaded_asset(wave, False))
    out[name] = entry
import os
os.makedirs(os.path.dirname(REPORT), exist_ok=True)
with open(REPORT, 'w') as fh:
    json.dump(out, fh, indent=1)
unreal.log_warning('IMPORT_DUGIN_CONTACT ' + json.dumps(out))
