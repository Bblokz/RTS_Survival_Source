"""Lists every team weapon squad: soldier classes, their meshes, and the crew posts of the gun. Read only.
Commandlet: UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi
Writes Saved/TWCrewRefined/crews.json; exports each soldier mesh once to Saved/TWCrewRefined/meshes/."""
import json
import os
import unreal

OUT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'TWCrewRefined/'
os.makedirs(OUT + 'meshes', exist_ok=True)
ROOT = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons'
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary


def parts(blueprint):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(blueprint):
        obj = LIB.get_object_for_blueprint(LIB.get_data(handle), blueprint)
        if obj:
            yield obj


report, meshes = {}, {}
for data in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(ROOT, recursive=True):
    if str(data.asset_class_path.asset_name) != 'Blueprint':
        continue
    name = str(data.asset_name)
    bp = data.get_asset()
    entry = {'path': str(data.package_name)}
    cdo = unreal.get_default_object(bp.generated_class())
    for prop in ('squad_unit_classes', 'SquadUnitClasses', 'team_weapon_class', 'TeamWeaponClass'):
        try:
            value = cdo.get_editor_property(prop)
        except Exception:
            continue
        values = list(value) if isinstance(value, unreal.Array) else [value]
        entry[prop] = [str(v.get_path_name()) if hasattr(v, 'get_path_name') and v else str(v) for v in values]
    posts = []
    for obj in parts(bp):
        if isinstance(obj, unreal.CrewPosition):
            loc, rot = obj.get_editor_property('relative_location'), obj.get_editor_property('relative_rotation')
            posts.append([obj.get_name(), [round(loc.x, 2), round(loc.y, 2), round(loc.z, 2)], round(rot.yaw, 2)])
    if posts:
        entry['posts'] = posts
    if len(entry) > 1:
        report[name] = entry
classes = {}
for entry in report.values():
    for prop in ('squad_unit_classes', 'SquadUnitClasses'):
        for path in entry.get(prop, []):
            classes[path] = None
for path in classes:
    cls = unreal.load_object(None, path)
    if not cls:
        continue
    comp = unreal.get_default_object(cls).get_component_by_class(unreal.SkeletalMeshComponent)
    mesh = comp.get_editor_property('skeletal_mesh_asset') if comp else None
    classes[path] = {'mesh': mesh.get_path_name() if mesh else None, 'scale': str(comp.get_editor_property('relative_scale3d')) if comp else None,
                     'mesh_loc': str(comp.get_editor_property('relative_location')) if comp else None,
                     'skeleton': mesh.skeleton.get_path_name() if mesh and mesh.skeleton else None}
    if mesh:
        meshes[mesh.get_name()] = mesh
report['__soldiers__'] = classes
json.dump(report, open(OUT + 'crews.json', 'w'), indent=1)
for name, mesh in meshes.items():
    task = unreal.AssetExportTask()
    task.object, task.filename = mesh, OUT + 'meshes/' + name + '.fbx'
    task.automated = task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.SkeletalMeshExporterFBX()
    options = unreal.FbxExportOption()
    options.level_of_detail = False
    task.options = options
    unreal.log_warning('TWCREW_DUMP mesh %s %s' % (name, unreal.Exporter.run_asset_export_task(task)))
unreal.log_warning('TWCREW_DUMP DONE %d' % len(report))
