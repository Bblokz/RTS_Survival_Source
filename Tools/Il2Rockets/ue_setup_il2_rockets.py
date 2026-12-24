"""Swaps the Il-2's bombs for six RS-132 rockets under its outer wings (python commandlet, repeatable).

Sockets on the wing mesh, the rocket rack on the Blueprint, the ammo bar picture, the weapon icon row and the text of the
2x Il-2 strafing ability. Hold Saved/AgentLocks/da_globalabilities.lockdir while it runs.
"""
import json
import re
import unreal

EAL = unreal.EditorAssetLibrary
BP = '/Game/RTS_Survival/Blueprints/'
IL2 = BP + 'Aircraft/RusAircraft/Sturmovic/'
AMMO = BP + 'GameUI/InLevelAttachmentWidgets/AmmoMaterials/'
TRAILS = '/Game/RTS_Survival/SpecialEffects/ArmyVFX/Niagara/Projectiles/'
# Tail of each rocket, 15 cm under the wing (measured on the mesh); left and right in turn, so a dive fires one of each.
SOCKETS = [('R_%d' % (i * 2 + s), unreal.Vector(70, y if s == 1 else -y, z))
           for i, (y, z) in enumerate(((350, -49), (400, -45), (450, -41))) for s in (1, 2)]


def add_sockets():
    mesh = unreal.load_asset(IL2 + 'Mesh/SM_Sturmovic_Frame')
    for name, location in SOCKETS:
        socket = mesh.find_socket(name)
        if socket is None:
            socket = unreal.new_object(unreal.StaticMeshSocket, mesh)
            socket.set_editor_property('socket_name', name)
            mesh.add_socket(socket)
        socket.set_editor_property('relative_location', location)
    assert EAL.save_loaded_asset(mesh, False)


def make_ammo_icon():
    source = unreal.load_asset(AMMO + 'T_9Bomb')
    task = unreal.AssetImportTask()
    task.filename = unreal.Paths.convert_relative_path_to_full(
        unreal.Paths.project_dir()) + 'Source/Tools/Il2Rockets/T_6Rocket.png'
    task.destination_path, task.destination_name = AMMO[:-1], 'T_6Rocket'
    task.automated = task.replace_existing = task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(AMMO + 'T_6Rocket')
    for prop in ('compression_settings', 'srgb', 'lod_group', 'mip_gen_settings', 'filter', 'address_x', 'address_y'):
        texture.set_editor_property(prop, source.get_editor_property(prop))
    assert EAL.save_loaded_asset(texture, False)
    path = AMMO + 'MI_6Rockets'
    icon = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(AMMO + 'MI_9Bombs', path)
    lib = unreal.MaterialEditingLibrary
    lib.set_material_instance_texture_parameter_value(icon, 'AmmoTexture', texture)
    for name, value in (('CurrentMagAmount', 6), ('MaxMagCapacity', 6), ('VerticalSliceUVRatio', 1 / 6)):
        lib.set_material_instance_scalar_parameter_value(icon, name, value)
    lib.update_material_instance(icon)
    assert EAL.save_loaded_asset(icon, False)
    return icon


def as_reference(class_path, package):
    assert unreal.load_asset(package), package
    return '"%s\'%s.%s\'"' % (class_path, package, package.rsplit('/', 1)[1])


def set_up_rack(icon):
    path = IL2 + 'Rus_Aircraft_Sturmovic'
    bp = unreal.load_asset(path)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    rack = [o for o in (lib.get_object_for_blueprint(sds.k2_find_subobject_data_from_handle(h), bp)
                        for h in sds.k2_gather_subobject_data_for_blueprint(bp)) if isinstance(o, unreal.BombComponent)][0]
    bay = rack.get_editor_property('bomb_bay_data')
    # The fields are defaults-only, which scripts may not set one by one: change the text form of the whole struct.
    text = bay.export_text()
    sound = '/Game/RTS_Survival/Sounds/WeaponSounds/Rockets/SmallRocketLaunch/Cue_SmallRocketLaunch'
    mesh = BP + 'GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/BM13/Meshes/SM_BM13_Rocket'
    trails = ','.join(as_reference('/Script/Niagara.NiagaraSystem', TRAILS + n)
                      for n in ('NS_Rocket_Engine_1', 'NS_Rocket_Smoke_1'))
    for field, value in (
            (r'TBombEntries=\(\(.*?\)\)', 'TBombEntries=(%s)' % ','.join('(SocketName="%s")' % n for n, _ in SOCKETS)),
            (r'BombInterval=[\d.]+', 'BombInterval=0.18'),
            (r'RocketsPerDive=\d+', 'RocketsPerDive=2'),
            (r'MaxRocketAngleFromNoseDeg=[\d.]+', 'MaxRocketAngleFromNoseDeg=18.0'),
            (r'WeaponName=\w+', 'WeaponName=RS132_132MM_Il2'),
            (r'BombMesh="[^"]*"', 'BombMesh=' + as_reference('/Script/Engine.StaticMesh', mesh)),
            (r'LaunchSound="[^"]*"', 'LaunchSound=' + as_reference('/Script/Engine.SoundCue', sound)),
            # The bombs' explosion was twice as large.
            (r'M_ImpactScale=\([^)]*\)', 'M_ImpactScale=(X=1.1,Y=1.1,Z=1.1)'),
            (r'bM_IsRocket=\w+', 'bM_IsRocket=True'),
            (r'M_RocketTrails=(\([^)]*\))?(?=,)', 'M_RocketTrails=(%s)' % trails),
            # The flame of the effect is six metres long: too much for a rocket of 1.4 m.
            (r'M_RocketTrailScale=\([^)]*\)', 'M_RocketTrailScale=(X=0.5,Y=0.5,Z=0.5)'),
            (r'GravityForceMlt=[\d.]+', 'GravityForceMlt=0.01'),
            (r'BombStartingSpeed=[\d.]+', 'BombStartingSpeed=6500.0'),
            (r'BombIconMaterial="[^"]*"', 'BombIconMaterial=' + as_reference(
                '/Script/Engine.MaterialInstanceConstant', icon.get_path_name().split('.')[0]))):
        text, count = re.subn(field, lambda _: value, text, count=1)
        assert count == 1, field
    assert bay.import_text(text)
    rack.set_editor_property('bomb_bay_data', bay)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert EAL.save_asset(path, only_if_is_dirty=False)
    unreal.log_warning('IL2_ROCKETS rack %s' % rack.get_editor_property('bomb_bay_data').export_text())


def add_weapon_icon():
    table = unreal.load_asset(BP + 'GameUI/WeaponUI/WeaponUI_Data')
    lib = unreal.DataTableFunctionLibrary
    rows = json.loads(lib.export_data_table_to_json_string(table))
    if any(row['Name'] == 'RS132_132MM_Il2' for row in rows):
        return
    count = len(rows)
    # The same rocket family as the Katyusha's.
    like = next(row for row in rows if row['Name'] == 'Katyusha_M13_132MM')
    rows.append(dict(like, Name='RS132_132MM_Il2'))
    assert lib.fill_data_table_from_json_string(table, json.dumps(rows))
    assert len(lib.get_data_table_row_names(table)) == count + 1
    assert EAL.save_loaded_asset(table, False)


def describe_ability():
    abilities = unreal.load_asset(BP + 'GlobalAbilitySystem/DA_GlobalAbilitySystem')
    templates = abilities.get_editor_property('m_ability_templates_by_type')
    ability = next(value for key, value in templates.items() if 'IL2_STRAFING' in str(key).upper().replace('2X', '')
                   or 'IL2STRAFING' in str(key).upper().replace('_', ''))
    ui = ability.get_editor_property('m_ui_settings')
    ui.set_editor_property('description', 'Two Il-2 Sturmoviks strafe the target with cannons, machine guns and rockets, '
                                          'and turn back for another run.')
    ability.set_editor_property('m_ui_settings', ui)
    assert EAL.save_loaded_asset(abilities, False)
    unreal.log_warning('IL2_ROCKETS ability %s | %s' % (
        ability.get_editor_property('m_ui_settings').get_editor_property('description'),
        ability.get_editor_property('m_aircraft_strafing_settings').export_text()[:900]))


add_sockets()
set_up_rack(make_ammo_icon())
add_weapon_icon()
describe_ability()
unreal.log_warning('IL2_ROCKETS done')
