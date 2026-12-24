"""Fresh-load check of everything the Nebelwerfer needs: sounds, far-sound row, both factions' lists, spawner row, gun wiring."""
import re
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403

S = '/Game/RTS_Survival/Sounds/WeaponSounds/'


def check(ok, what, detail=''):
    log('CHECK', 'PASS' if ok else 'FAIL', what, detail)
    if not ok:
        FAILURES.append(what)


for folder, stem, count in (('Rockets/Nebelwerfer150mm/', 'S_NbW_Launch_', 8), ('FarLayers/Nebelwerfer150mm/', 'SW_Far_NbW_Launch_', 4)):
    waves = [unreal.load_asset(S + folder + stem + str(i + 1)) for i in range(count)]
    lengths = [round(w.get_editor_property('duration'), 2) for w in waves if w]
    check(len(lengths) == count and min(lengths) > 1.5, stem, lengths)
near, far = unreal.load_asset(LAUNCH_CUE), unreal.load_asset(S + 'FarLayers/Nebelwerfer150mm/S_Far_Nebelwerfer150mm')
for cue in (near, far):
    deps = [str(d) for d in unreal.AssetRegistryHelpers.get_asset_registry().get_dependencies(
        cue.get_outermost().get_name(), unreal.AssetRegistryDependencyOptions()) if 'NbW' in str(d)]
    check(len(deps) == (8 if cue is near else 4), cue.get_name() + ' waves', len(deps))
layers = unreal.load_asset(S + 'FarLayers/DA_FarLaunchAudio').get_editor_property('far_layers_by_launch_sound')
check(near in layers and layers[near].get_editor_property('far_sound') == far, 'far layer row')

menu = cdo_of(unreal.load_asset('/Game/RTS_Survival/FactionSelection/UI/BP_W_FactionSelectionMenu'))
for prop in ('m_ger_breakthrough_setting', 'm_ger_thermo_korps_setting'):
    check(SUBTYPE in menu.get_editor_property(prop).export_text(), 'faction screen ' + prop)
layout_path = [str(a.package_name) for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_class(
    unreal.TopLevelAssetPath('/Script/RTS_Survival', 'TrainingLayoutDataAsset'))]
for path in layout_path:
    asset = unreal.load_asset(path)
    text = ' '.join(asset.get_editor_property(p).export_text() if hasattr(asset.get_editor_property(p), 'export_text') else
                    ' '.join('%s=%s' % (k, v.export_text() if hasattr(v, 'export_text') else v) for k, v in asset.get_editor_property(p).items())
                    for p in dir(asset) if p in ('m_faction_layouts', 'faction_layouts', 'layouts', 'm_layouts'))
    log('layout', path, 'mentions', text.count(SUBTYPE), 'of', len(text))
unlocked = unreal.load_asset('/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_TrainingLayout')
try:
    log('unlock all units', unlocked.get_editor_property('unlock_all_units_immediately'))
except Exception:
    log('unlock all units', unlocked.get_editor_property('bUnlockAllUnitsImmediately'))
spawner = cdo_of(unreal.load_asset('/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner'))
rows = [r.export_text() for r in spawner.get_editor_property('SetupGerSquads') if SUBTYPE in r.export_text()]
check(len(rows) == 1 and 'Ger_SquadTW_Nebelwerfer' in rows[0], 'spawner row')

nodes = {n['id']: n for n in graph(GUN)}
begin = [n for n in nodes.values() if n['title'] == 'Parent: BeginPlay'][0]
after = [nodes[c['node_id']]['title'] for p in begin['pins'] if p['name'] == 'then' for c in p['connected_to']]
check(after == ['SetupRailRocketWeapon'], 'gun starts the rail rocket weapon', after)
vfx = [n for n in nodes.values() if n['title'] == 'Make Weapon VFX'][0]
sound = [p['default'] for p in vfx['pins'] if p['name'] == 'LaunchSound'][0]
check('Nebelwerfer150mm' in sound, 'gun launch sound', sound.split('/')[-1])
mesh = components(unreal.load_asset(GUN))['WeaponMesh']
for name, inst in (('gun', mesh.get_editor_property('skeletal_mesh_asset').get_editor_property('materials')[0].get_editor_property('material_interface')),
                   ('rocket', unreal.load_asset(ROCKET).get_material(0)), ('wreck', unreal.load_asset(WRECK_MESH).get_material(0))):
    tex = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(inst, 'Diffuse') if isinstance(inst, unreal.MaterialInstanceConstant) else None
    check(tex is not None and 'Nebelwerfer' in tex.get_name(), name + ' material', inst.get_name())

squad_unit = cdo_of(unreal.load_asset('/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimBp_SquadUnit'))
montages = squad_unit.get_editor_property('team_weapon_crew_montages')
for role, clips in (('gunner', ['Gunner']), ('loader', ['Loader', 'Loader_L', 'Loader_Idle', 'Loader_L_Idle'])):
    rows = [o.export_text() for o in montages.get_editor_property(role).get_editor_property('overrides') if SUBTYPE in o.export_text()]
    check(len(rows) == 1 and all('Montage_TW_NbW_%s.' % c in rows[0] for c in clips), 'crew row ' + role, len(rows))
rows = [o.export_text() for o in squad_unit.get_editor_property('team_weapon_crew_transition_montages').get_editor_property('overrides') if SUBTYPE in o.export_text()]
check(len(rows) == 1 and all('Montage_TW_NbW_%s.' % c in rows[0] for c in ('Deploy_R', 'Deploy_L', 'Pack_R', 'Pack_L')), 'crew deploy and pack row', len(rows))
table = unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(unreal.load_asset('/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DT_TrainingOptions'))
check('T_Ger_TeamWeapon_Nebelwerfer_Brush' in table, 'training menu row')
finish('VERIFY')
