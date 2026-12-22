"""Kursk destructible props, step 1 of 3: textures, material, shell-hole material and meshes. Runs INSIDE the editor
(-nullrhi is fine); the command server execs this file, so nothing here uses __file__ or __main__.

Pattern: Source/Tools/BerlinMap/furniture/furniture_import.py (same importer settings, same hole library).
Source: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/ (pieces.json, FBX/, Textures/).
Makes, only under /Game/RTS_Survival/Blueprints/Environment/Kursk/:
  Textures/T_KU_Destructible_{BC,N,ORM}
  Materials/M_KU_Destructible, MI_KU_Destructible, M_KU_Destructible_WallHoles, MI_KU_Destructible_WallHoles
  Meshes/SM_KU_*   (7 pieces, 3 remnants, 10 debris; the debris has no collision and no LODs)
Idempotent: an asset whose stored source hash matches is left alone. A CHANGED FBX is never imported over an existing
mesh (that can save empty LODs): the run fails and asks for a new REVISION, which imports it under a fresh name; then run
ku_dest_blueprints.py again. KU_DEST_FORCE=1 in the environment rebuilds textures and materials.
Last line: RESULT ku_dest_import OK | FAIL <why>
"""
import hashlib
import json
import os
import sys
import traceback

import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/'
SOURCE = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Kursk'
TEXTURES = ROOT + '/Textures'
MATERIALS = ROOT + '/Materials'
MESHES = ROOT + '/Meshes'
MASTER = MATERIALS + '/M_KU_Destructible'
INSTANCE = MATERIALS + '/MI_KU_Destructible'
HOLES_INSTANCE = MATERIALS + '/MI_KU_Destructible_WallHoles'
SLOT = 'M_KU_Destructible'
REVISION = {}                 # mesh name -> suffix of its current asset, e.g. {'SM_KU_WattleFence': '_r2'}
PLACEHOLDER_MESH = '/Engine/BasicShapes/Cube'
# Broken stone seen inside a hole (back faces).
HOLES_INNER_DARKEN = 0.6
HOLES_INNER_COLOR = (0.20, 0.18, 0.15)
SHA_TAG = 'KurskSourceSha1'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/agents/destructibles/import_report.json'
# (share of the triangles, screen size) per LOD
LODS_MAIN = [(1.0, 1.0), (0.5, 0.18), (0.22, 0.06)]
LODS_THIN = [(1.0, 1.0), (0.6, 0.08)]          # lattice and withies: heavy reduction shreds them
THIN = ('SM_KU_WindPump', 'SM_KU_WattleFence')
LODS_REMNANT = [(1.0, 1.0), (0.4, 0.12)]

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
PROP = unreal.MaterialProperty
TEXTURE_SETUP = {
    'T_KU_Destructible_BC': (True, unreal.TextureCompressionSettings.TC_DEFAULT),
    'T_KU_Destructible_N': (False, unreal.TextureCompressionSettings.TC_NORMALMAP),
    'T_KU_Destructible_ORM': (False, unreal.TextureCompressionSettings.TC_MASKS),
}


def pieces():
    return json.load(open(SOURCE + 'pieces.json'))['pieces']


def asset_name(name):
    return name + REVISION.get(name, '')


def mesh_path(name):
    return MESHES + '/' + asset_name(name)


def sha1(path):
    with open(path, 'rb') as handle:
        return hashlib.sha1(handle.read()).hexdigest()


def forced():
    return os.environ.get('KU_DEST_FORCE') == '1'


def is_current(path, source):
    return EAL.does_asset_exist(path) and str(EAL.get_metadata_tag(unreal.load_asset(path), SHA_TAG) or '') == sha1(source)


def save(asset):
    if not EAL.save_loaded_asset(asset, False):
        raise RuntimeError('save failed (open in another editor?): ' + asset.get_path_name())


def import_textures():
    out, made = {}, 0
    for name, (is_srgb, compression) in TEXTURE_SETUP.items():
        source, path = SOURCE + 'Textures/' + name + '.png', TEXTURES + '/' + name
        if forced() or not is_current(path, source):
            task = unreal.AssetImportTask()
            task.filename = source
            task.destination_path = TEXTURES
            task.destination_name = name
            task.automated = True
            task.replace_existing = True
            task.save = False
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
            tex = unreal.load_asset(path)
            if tex is None:
                raise RuntimeError('texture import made nothing: ' + name)
            tex.set_editor_property('compression_settings', compression)
            tex.set_editor_property('srgb', is_srgb)
            tex.set_editor_property('flip_green_channel', False)
            tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
            EAL.set_metadata_tag(tex, SHA_TAG, sha1(source))
            save(tex)
            made += 1
        out[name] = unreal.load_asset(path)
    return out, made


def build_master(textures):
    if EAL.does_asset_exist(MASTER):
        material = unreal.load_asset(MASTER)
        for _ in range(30):   # delete_all_material_expressions only removes about half per call
            if MEL.get_num_material_expressions(material) == 0:
                break
            MEL.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            MASTER.rsplit('/', 1)[1], MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property('blend_mode', unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property('two_sided', False)
    material.set_editor_property('used_with_static_lighting', True)
    material.set_editor_property('used_with_niagara_mesh_particles', True)     # the debris flies as mesh particles
    failed = []

    def sample(name, sampler, y):
        node = MEL.create_material_expression(material, unreal.MaterialExpressionTextureSample, -700, y)
        node.set_editor_property('texture', textures[name])
        node.set_editor_property('sampler_type', sampler)
        return node

    def link(ok, what):
        if not ok:
            failed.append(what)

    colour = sample('T_KU_Destructible_BC', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -300)
    normal = sample('T_KU_Destructible_N', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 0)
    orm = sample('T_KU_Destructible_ORM', unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, 300)
    tint = MEL.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -700, -520)
    tint.set_editor_property('parameter_name', 'Tint')
    tint.set_editor_property('default_value', unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    tinted = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -350, -400)
    link(MEL.connect_material_expressions(colour, 'RGB', tinted, 'A'), 'colour->tint')
    link(MEL.connect_material_expressions(tint, '', tinted, 'B'), 'tint->mul')
    link(MEL.connect_material_property(tinted, '', PROP.MP_BASE_COLOR), 'base colour')
    link(MEL.connect_material_property(normal, 'RGB', PROP.MP_NORMAL), 'normal')
    link(MEL.connect_material_property(orm, 'R', PROP.MP_AMBIENT_OCCLUSION), 'ao')
    link(MEL.connect_material_property(orm, 'G', PROP.MP_ROUGHNESS), 'roughness')
    link(MEL.connect_material_property(orm, 'B', PROP.MP_METALLIC), 'metallic')
    MEL.recompile_material(material)
    save(material)
    if failed:
        raise RuntimeError('M_KU_Destructible: failed links ' + str(failed))
    return material


def build_materials(textures):
    """Opaque master + instance, and the masked hole copy from the shared library (written beside OUR master)."""
    if TOOLS + 'WallChunks' not in sys.path:
        sys.path.insert(0, TOOLS + 'WallChunks')
    import make_wall_holes_material as wall_holes
    master_holes = MASTER + wall_holes.SUFFIX
    if not forced() and all(EAL.does_asset_exist(p) for p in (MASTER, INSTANCE, master_holes, HOLES_INSTANCE)):
        return 'kept'
    master = build_master(textures)
    if EAL.does_asset_exist(INSTANCE):
        instance = unreal.load_asset(INSTANCE)
    else:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            INSTANCE.rsplit('/', 1)[1], MATERIALS, unreal.MaterialInstanceConstant,
            unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, master)
    MEL.update_material_instance(instance)
    save(instance)
    if EAL.does_asset_exist(master_holes) and not EAL.delete_asset(master_holes):    # ours, stale after a rebuild
        raise RuntimeError('could not delete the stale ' + master_holes)
    holes = wall_holes.make_holes_instance(INSTANCE, MATERIALS, unreal.load_asset(PLACEHOLDER_MESH), grid_axis=None,
                                           two_sided=True, name=HOLES_INSTANCE.rsplit('/', 1)[1], inner_tint=True,
                                           inner_darken=HOLES_INNER_DARKEN, inner_color=HOLES_INNER_COLOR)
    save(holes)
    return 'built'


def lods_for(row):
    if row['name'] in THIN:
        return LODS_THIN
    return {'main': LODS_MAIN, 'remnant': LODS_REMNANT}.get(row['group'])


def import_mesh(row):
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('one_convex_hull_per_ucx', True)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    data.set_editor_property('vertex_color_import_option', unreal.VertexColorImportOption.IGNORE)
    task = unreal.AssetImportTask()
    task.filename = SOURCE + row['fbx']
    task.destination_path = MESHES
    task.destination_name = asset_name(row['name'])
    task.automated = True
    task.save = False
    task.replace_existing = False
    task.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset(mesh_path(row['name']))
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError('import made nothing for ' + row['name'])
    return mesh


def finish_mesh(row, mesh, instance):
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.enabled = False
    mesh.set_editor_property('nanite_settings', nanite)
    if row['hulls'] == 0:
        subsystem.remove_collisions(mesh)
    lods = lods_for(row)
    if lods:
        options = unreal.StaticMeshReductionOptions()
        options.auto_compute_lod_screen_size = False
        steps = []
        for share, screen in lods:
            step = unreal.StaticMeshReductionSettings()
            step.percent_triangles = share
            step.screen_size = screen
            steps.append(step)
        options.reduction_settings = steps
        subsystem.set_lods(mesh, options)
    mesh.set_material(0, instance)
    mesh.set_editor_property('light_map_coordinate_index', 1)
    EAL.set_metadata_tag(mesh, SHA_TAG, sha1(SOURCE + row['fbx']))
    mesh.modify()
    save(mesh)


def check_mesh(row, mesh):
    """Problems of an imported mesh against pieces.json (read only). Also used by ku_dest_check.py."""
    bad = []
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    if slots != [SLOT]:
        bad.append(f'slots {slots}')
    material = mesh.get_material(0)
    if material is None or material.get_name() != INSTANCE.rsplit('/', 1)[1]:
        bad.append(f'material {material.get_name() if material else None}')
    body = mesh.get_editor_property('body_setup')
    hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    if hulls != row['hulls']:
        bad.append(f'hulls {hulls}, expected {row["hulls"]}')
    box = mesh.get_bounding_box()
    got = [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]
    if any(abs(a - b) > 1.5 for a, b in zip(got, row['bounds_min'] + row['bounds_max'])):
        bad.append(f'bounds {[round(v, 1) for v in got]} (wrong scale, axis or mirror)')
    triangles = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
    if triangles[0] < row['tris'] * 0.97 or min(triangles) < 1:
        bad.append(f'triangles {triangles}, expected {row["tris"]} in LOD 0')
    want = len(lods_for(row) or [1])
    if len(triangles) != want:
        bad.append(f'{len(triangles)} LODs, expected {want}')
    return bad, dict(triangles=triangles, hulls=hulls)


def run():
    report, problems = {'meshes': {}}, []
    try:
        table = pieces()
        textures, made = import_textures()
        report['textures_imported'] = made
        report['materials'] = build_materials(textures)
        instance = unreal.load_asset(INSTANCE)
        todo = []
        for name, row in table.items():
            if not EAL.does_asset_exist(mesh_path(name)):
                todo.append(row)
            elif str(EAL.get_metadata_tag(unreal.load_asset(mesh_path(name)), SHA_TAG) or '') in ('', 'None'):
                problems.append(f'{name}: exists without a source hash (an earlier run stopped half way); delete it, run again')
            elif not is_current(mesh_path(name), SOURCE + row['fbx']):
                problems.append(f'{name}: the FBX changed; add a REVISION suffix in ku_dest_import.py')
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
        try:
            for row in todo:
                finish_mesh(row, import_mesh(row), instance)
        finally:
            unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
        report['meshes_imported'] = [row['name'] for row in todo]
        for name, row in table.items():
            bad, info = check_mesh(row, unreal.load_asset(mesh_path(name)))
            report['meshes'][name] = info
            problems += [f'{name}: {b}' for b in bad]
    except Exception as error:  # noqa: BLE001
        print(traceback.format_exc())
        problems.append(repr(error))
    report['problems'] = problems
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    json.dump(report, open(REPORT, 'w'), indent=1, default=str)
    print('ku_dest_import: textures %s, materials %s, meshes imported %d of %d, report %s' % (
        report.get('textures_imported'), report.get('materials'), len(report.get('meshes_imported', [])),
        len(report['meshes']), REPORT))
    print('RESULT ku_dest_import ' + ('OK' if not problems else 'FAIL ' + '; '.join(problems)[:1500]))
    return not problems


if __name__ != 'ku_dest_import':      # run when exec'd or run as a file; not when the other two scripts import it
    run()
