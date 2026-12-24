"""Reference poses of the soldiers that crew team weapons, sampled playing a crew clip, plus their FBX. Read only.
Commandlet like ue_dump_crews.py. Writes Saved/TWCrewRefined/bodies.json and meshes/*.fbx."""
import json
import os
import unreal

OUT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'TWCrewRefined/'
os.makedirs(OUT + 'meshes', exist_ok=True)
S = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/'
MESHES = {'SK_Ger_Armored': S + 'Skeletons/GermanSoldier/Meshes/Armored/SK_Ger_Armored',
          'SK_RussianSoldier': S + 'SkeletonsRus/RusSoldier/SK_RussianSoldier',
          'SK_SovietBackroomHazmat': S + 'SkeletonsRus/Hazmat/SK_SovietBackroomHazmat'}
report = {}
for name, path in MESHES.items():
    mesh = unreal.load_asset(path)
    skeleton = mesh.skeleton
    entry = {'skeleton': skeleton.get_path_name()}
    try:
        entry['compatible'] = str(skeleton.get_editor_property('compatible_skeletons'))
    except Exception as error:
        entry['compatible'] = str(error)
    report[name] = entry
    options = unreal.FbxExportOption()
    options.level_of_detail = False
    options.collision = False
    options.set_editor_property('bake_material_inputs', unreal.FbxMaterialBakeMode.DISABLED)
    task = unreal.AssetExportTask()
    task.object, task.filename, task.options = mesh, OUT + 'meshes/' + name + '.fbx', options
    task.automated = task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.SkeletalMeshExporterFBX()
    unreal.log_warning('TWCREW_BODY %s export %s' % (name, unreal.Exporter.run_asset_export_task(task)))
    json.dump(report, open(OUT + 'bodies.json', 'w'), indent=1)
unreal.log_warning('TWCREW_BODY DONE')
