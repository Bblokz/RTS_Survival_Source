"""Mesh import with hand-made LODs. As a script: the kit into Haussmann/_Look, for judging; the live meshes are not touched.
  ... ue ruins-look --debuggame -- sh ruinlook_cmd.sh look_meshes.py meshes -nullrhi [ONLY=F3_+P2_]
haussmann_kit_build.py uses put_lods() for the real import."""
import json
import os

import unreal

R = 'D:/UE5Projects/RTS_Survival/'
MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann/'
TEST = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/_Look'
SCREENS = [1.0, 0.24, 0.10]


def fbx(path, folder, name):
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                     mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        ui.static_mesh_import_data.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=path, destination_path=folder, destination_name=name, automated=True, save=False, replace_existing=True, options=ui).items():
        t.set_editor_property(k, v)
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    mesh = unreal.load_asset(folder + '/' + name)
    if mesh is None:
        raise RuntimeError('import made nothing: ' + path)
    return mesh


def slots(mesh):
    return [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]


def put_lods(mesh, name):
    """LOD1 and LOD2 from FBX/LOD, on the slots of the mesh. Returns the triangles per LOD."""
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    sms.remove_lods(mesh)
    count, own = 1, slots(mesh)
    for lod in (1, 2):
        part = '%s_LOD%d' % (name, lod)
        path = MODEL + 'FBX/LOD/' + part + '.FBX'
        if not os.path.exists(path):
            break
        src = fbx(path, '/Temp/ParisLods', part)
        for i, slot in enumerate(slots(src)):
            src.set_material(i, mesh.get_material(own.index(slot)))
        if sms.set_lod_from_static_mesh(mesh, lod, src, 0, True) != lod:
            raise RuntimeError('%s: LOD %d failed' % (name, lod))
        count += 1
    if count > 1:
        sms.set_lod_screen_sizes(mesh, SCREENS[:count])
    if slots(mesh) != own:
        raise RuntimeError('%s: slots changed to %s' % (name, slots(mesh)))
    return [mesh.get_num_triangles(i) for i in range(count)]


def main():
    info, only = json.load(open(MODEL + 'build_info.json')), os.environ.get('ONLY')
    done = {}
    for name, st in info.items():
        if st['type'] == 'debris' or (only and not any('_' + k in name for k in only.split('+'))):
            continue
        mesh = fbx(MODEL + 'FBX/' + name + '.FBX', TEST + '/Meshes', name)
        for i, slot in enumerate(slots(mesh)):
            kind = 'Rubble_Foot' if st['type'] == 'foot' else 'Wall' if slot.endswith('Wall') else 'Rubble'
            mesh.set_material(i, unreal.load_asset(TEST + '/MI_Look_' + kind))
        mesh.set_editor_property('light_map_coordinate_index', 1)
        tris = put_lods(mesh, name) if st['type'] != 'foot' else [st['tris']]
        ok = unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
        done[name] = tris
        if not ok or tris != [st['tris']] + st['lod_tris']:
            unreal.log_warning('RUINLOOK MESH BAD %s saved %s tris %s want %s' % (name, ok, tris, [st['tris']] + st['lod_tris']))
    unreal.log_warning('RUINLOOK MESHES %d done' % len(done))


if __name__ == '__main__':
    main()
