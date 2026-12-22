"""Read-only dump of the templates and data assets the Nebelwerfer squad is built from -> Saved/Nebelwerfer/dump/."""
import json
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/Nebelwerfer/dump/'
TW = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/'
AR = unreal.AssetRegistryHelpers.get_asset_registry()
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
BFL = unreal.SubobjectDataBlueprintFunctionLibrary


def write(name, data):
    with open(OUT + name, 'w', encoding='utf-8') as handle:
        handle.write(data if isinstance(data, str) else json.dumps(data, indent=1, default=str))
    unreal.log_warning('NW_DUMP ' + name)


def t3d(obj, name):
    task = unreal.AssetExportTask()
    task.object = obj
    task.exporter = unreal.ObjectExporterT3D()
    task.filename = OUT + name + '.t3d'
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    unreal.Exporter.run_asset_export_task(task)


def bridge(category, action, **params):
    return unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))


def attempt(label, fn):
    try:
        fn()
    except Exception as error:  # keep dumping the rest
        unreal.log_error('NW_DUMP FAILED %s: %s' % (label, error))


def blueprint(path, name, graphs=('EventGraph', 'UserConstructionScript')):
    bp = unreal.load_asset(path)
    t3d(bp, name)
    for graph in graphs:
        write('%s_%s.json' % (name, graph), bridge('blueprint', 'get_blueprint_graph', blueprint_path=path, graph_name=graph,
              detail='full', include_unconnected_pins=True, max_nodes=200))
    parts = []
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = BFL.get_object_for_blueprint(BFL.get_data(handle), bp)
        if obj is None:
            continue
        entry = {'name': obj.get_name(), 'class': obj.get_class().get_name()}
        if isinstance(obj, unreal.SceneComponent):
            entry['loc'] = str(obj.get_editor_property('relative_location'))
            entry['rot'] = str(obj.get_editor_property('relative_rotation'))
        if isinstance(obj, unreal.SkeletalMeshComponent):
            entry['mesh'] = str(obj.get_editor_property('skeletal_mesh_asset'))
            entry['anim'] = str(obj.get_editor_property('anim_class'))
        parts.append(entry)
    cdo = unreal.get_default_object(bp.generated_class())
    info = {'parent': str(cdo.get_class().get_super_class() if hasattr(cdo.get_class(), 'get_super_class') else ''), 'components': parts}
    for prop in ('m_team_weapon_config', 'Squad Subtype', 'Weapon Name', 'TeamWeaponClass', 'SquadUnitClasses',
                 'm_team_weapon_decal_manager', 'm_ground_conform_settings', 'm_pushed_crew_settings'):
        try:
            value = cdo.get_editor_property(prop)
            info[prop] = value.export_text() if hasattr(value, 'export_text') else str(value)
        except Exception:
            pass
    write(name + '_info.json', info)


def data_assets():
    layout = unreal.load_asset('/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_TrainingLayout')
    out = {}
    for faction, item in layout.get_editor_property('faction_layouts').items():
        for building, content in item.get_editor_property('buildings').items():
            text = content.export_text()
            out['%s/%s' % (faction, building)] = text
    write('training_layout.json', out)
    spawner = unreal.load_asset('/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner')
    cdo = unreal.get_default_object(spawner.generated_class())
    write('spawner_ger.json', [r.export_text() for r in cdo.get_editor_property('SetupGerSquads')])
    menu = unreal.load_asset('/Game/RTS_Survival/FactionSelection/UI/BP_W_FactionSelectionMenu')
    menu_cdo = unreal.get_default_object(menu.generated_class())
    write('faction_menu.json', {k: menu_cdo.get_editor_property(k).export_text() for k in
                                ('m_ger_breakthrough_setting', 'm_ger_thermo_korps_setting')})
    far = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/DA_FarLaunchAudio')
    t3d(far, 'DA_FarLaunchAudio')


def tables():
    for asset in AR.get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'DataTable'), False):
        name = str(asset.asset_name)
        if name in ('DT_TrainingOptions', 'WeaponUI_Data'):
            table = asset.get_asset()
            write(name + '.csv', unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(table))


def meshes():
    out = {}
    for path in (TW + 'LFH18/Mesh/SK_Ger_SFH18Anim', '/Game/RTS_Survival/Blueprints/Turrets/German/Medium/PanzerWerfer/Meshes/SK_Pzwerfer_RocketLauncher'):
        mesh = unreal.load_asset(path)
        if mesh:
            out[path] = {'bounds': mesh.get_bounds().export_text(),
                         'materials': [[str(m.material_slot_name), str(m.material_interface)] for m in mesh.materials]}
    write('meshes.json', out)


def anim_bps():
    for path, name in ((TW + 'Soviet/ML20_152MM/AnimBp_TW_ML20', 'AnimBp_TW_ML20'), (TW + 'LFH18/AnimBp_Sfh18', 'AnimBp_Sfh18')):
        t3d(unreal.load_asset(path), name)


attempt('gun', lambda: blueprint(TW + 'LFH18/BP_TW_Sfh18', 'BP_TW_Sfh18'))
attempt('ml20', lambda: blueprint(TW + 'Soviet/ML20_152MM/BP_TW_ML20', 'BP_TW_ML20'))
attempt('squad', lambda: blueprint(TW + 'LFH18/Ger_SquadTW_Sfh18', 'Ger_SquadTW_Sfh18'))
attempt('base', lambda: blueprint(TW + 'BP_TeamWeapon', 'BP_TeamWeapon'))
for asset in AR.get_assets_by_path('/Game/RTS_Survival/Blueprints/Turrets', True):
    if str(asset.asset_class_path.asset_name) == 'Blueprint' and 'BM13' in str(asset.asset_name):
        attempt('bm13', lambda a=asset: blueprint(str(a.package_name), str(a.asset_name)))
attempt('data', data_assets)
attempt('tables', tables)
attempt('meshes', meshes)
attempt('animbps', anim_bps)
write('done.txt', 'ok')
