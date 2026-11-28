"""Read-only probe 2: build_sound_cue_from_spec docs + the KwK 43 cue summary and distance cross-fade settings,
and whether Ger_Turret_E75.uasset is writable (another editor may hold it). Writes Saved/E75FireSfx/probe2.json."""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/probe2.json'
CUE = '/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/SuperHeavy_KWK43/S_FireWeapon_KWK43'
BP_FILE = 'D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Turrets/German/Heavy/E75/Ger_Turret_E75.uasset'
bridge = unreal.UECPScriptBridge
result = {}
for action in ('build_sound_cue_from_spec', 'get_sound_cue_summary', 'set_sound_node_property'):
    try:
        result['docs_' + action] = bridge.action_docs('audio', action)
    except Exception as error:  # noqa: BLE001
        result['docs_' + action] = 'ERROR ' + str(error)
result['summary'] = bridge.dispatch('audio', 'get_sound_cue_summary', json.dumps({'sound_cue_path': CUE}))
cue = unreal.load_asset(CUE)
first = cue.get_editor_property('first_node')
try:
    result['crossfade'] = [entry.export_text() for entry in first.get_editor_property('cross_fade_input')]
except Exception as error:  # noqa: BLE001
    result['crossfade'] = 'ERROR ' + str(error)
for key in ('volume_multiplier', 'pitch_multiplier', 'priority', 'virtualization_mode', 'override_attenuation'):
    try:
        value = cue.get_editor_property(key)
        result['cue_' + key] = str(value)
    except Exception as error:  # noqa: BLE001
        result['cue_' + key] = 'ERROR ' + str(error)
try:
    with open(BP_FILE, 'r+b'):
        result['bp_writable'] = True
except Exception as error:  # noqa: BLE001
    result['bp_writable'] = 'LOCKED ' + str(error)
with open(OUT, 'w') as handle:
    json.dump(result, handle, indent=1, default=str)
unreal.log_warning('E75_PROBE2 done ' + OUT)
