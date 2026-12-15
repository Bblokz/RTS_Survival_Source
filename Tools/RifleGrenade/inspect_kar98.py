"""Third inspect pass: the Schiessbecher kit goes on the real Kar98k (Ger_Weapon_Kar98), not the C96 carbine of
Ger_Weapon_Mauser. Logs the squad makeup of the Resistance squads, which weapon each soldier carries, and the Kar98
weapon's mesh, sockets and field kit slot; exports the Kar98 mesh FBX for Blender. Writes Saved/RifleGrenade/kar98.json."""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/RifleGrenade'
SQUADS = '/Game/RTS_Survival/Blueprints/Squads/'
SQUAD_BPS = {'Mauser': SQUADS + 'Ger/Squad_Ger_Mauser',
             'JagerTrupp': SQUADS + 'Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp',
             'Scavengers': SQUADS + 'Ger/Barracks_Infantry/Scavengers/Squad_Ger_Scavengers',
             'MedicScavengers': SQUADS + 'Ger/Barracks_Infantry/Scavengers/Squad_Ger_MedicScavengers'}
WEAPONS = {'Kar98': SQUADS + 'InfantryWeapons/German/Kar98/Ger_Weapon_Kar98',
           'GrenadeRifle': SQUADS + 'InfantryWeapons/German/GrenadeRifle/Ger_Weapon_GrenadeRifle',
           'Mauser': SQUADS + 'InfantryWeapons/German/Mauser/Ger_Weapon_Mauser'}


def gather(blueprint):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    result = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        template = library.get_object(library.get_data(handle))
        if template is not None:
            result.append(template)
    return result


def soldier_weapon(soldier_class_path):
    blueprint = unreal.load_asset(soldier_class_path.split('.')[0])
    if blueprint is None:
        return None
    for template in gather(blueprint):
        if isinstance(template, unreal.ChildActorComponent):
            child = template.get_editor_property('child_actor_class')
            return child.get_path_name() if child else None
    return None


def socket_report(mesh):
    component = unreal.StaticMeshComponent()
    component.set_static_mesh(mesh)
    sockets = {}
    for name in component.get_all_socket_names():
        socket = mesh.find_socket(name)
        location = socket.get_editor_property('relative_location')
        rotation = socket.get_editor_property('relative_rotation')
        sockets[str(name)] = [location.x, location.y, location.z, rotation.pitch, rotation.yaw, rotation.roll]
    return sockets


def export_fbx(mesh, filename):
    task = unreal.AssetExportTask()
    task.object = mesh
    task.filename = filename
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.StaticMeshExporterFBX()
    return bool(unreal.Exporter.run_asset_export_task(task))


MESHES = {'Kar': SQUADS + 'InfantryWeapons/German/Kar98/Mesh/SM_Ger_InfWeapon_Kar',
          'GrenadeRifle': SQUADS + 'InfantryWeapons/German/GrenadeRifle/SM_Ger_InfantryWeapon_GrenadeRifle',
          'Mauser': SQUADS + 'InfantryWeapons/German/Mauser/Mesh/SM_Ger_InfWeapon_MAUSER'}


def mesh_facts(report):
    report['meshes'] = {}
    for label, path in MESHES.items():
        mesh = unreal.load_asset(path)
        box = mesh.get_bounding_box()
        report['meshes'][label] = {
            'bounds': [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z],
            'materials': [str(m.get_editor_property('material_interface').get_path_name())
                          for m in mesh.get_editor_property('static_materials')],
            'sockets': socket_report(mesh), 'fbx': export_fbx(mesh, f'{OUT}/source/{mesh.get_name()}.fbx')}
        for weapon_label, weapon_path in WEAPONS.items():
            blueprint = unreal.load_asset(weapon_path)
            cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
            for component in cdo.get_components_by_class(unreal.StaticMeshComponent):
                report['weapons'].setdefault(weapon_label + '_components', []).append(
                    [component.get_name(), str(component.static_mesh.get_name() if component.static_mesh else None),
                     str(component.get_editor_property('relative_scale3d'))])


def main():
    report = {'squads': {}, 'weapons': {}}
    mesh_facts(report)
    for label, path in SQUAD_BPS.items():
        blueprint = unreal.load_asset(path)
        cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
        classes = [str(c) for c in cdo.get_editor_property('squad_unit_classes')]
        report['squads'][label] = [{'soldier': c.split('/')[-1], 'weapon': (soldier_weapon(c) or 'none').split('/')[-1]}
                                   for c in classes]
    for label, path in WEAPONS.items():
        blueprint = unreal.load_asset(path)
        cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
        entry = {'kit_tech': str(cdo.get_editor_property('field_kit_mesh_technology')),
                 'kit_mesh': str(cdo.get_editor_property('field_kit_mesh'))}
        for template in gather(blueprint):
            if isinstance(template, unreal.StaticMeshComponent) and template.get_editor_property('static_mesh'):
                mesh = template.get_editor_property('static_mesh')
                box = mesh.get_bounding_box()
                entry.setdefault('meshes', []).append({
                    'component': template.get_name(), 'mesh': mesh.get_path_name(),
                    'scale': str(template.get_editor_property('relative_scale3d')),
                    'bounds': [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z],
                    'materials': [str(m.get_editor_property('material_interface').get_path_name())
                                  for m in mesh.get_editor_property('static_materials')],
                    'sockets': socket_report(mesh)})
                if label == 'Kar98':
                    entry['fbx'] = export_fbx(mesh, f'{OUT}/source/{mesh.get_name()}.fbx')
        report['weapons'][label] = entry
    with open(OUT + '/kar98.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    unreal.log_warning('RIFLE_GRENADE_KAR98 ' + json.dumps(report))


try:
    main()
except Exception as error:  # noqa: BLE001
    unreal.log_error('RIFLE_GRENADE_KAR98 failed ' + repr(error))
finally:
    unreal.SystemLibrary.quit_editor()
