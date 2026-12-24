"""Imports the Breakthrough Metal Vault, design E Dreistern (headless: -run=pythonscript -script=<this file>).

Blender source and rebuild steps: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/MetalVault/Model/README.md.
Makes, under ChildBlueprints/BreakthroughMetalVault:
- Mesh:  SM_BF_MetalVault (hulls, sockets), its _Preview, MI_BF_MetalVault_Concrete, M_BF_VaultFloor;
- Fills: SM_BF_MetalVault_<Metal|VehicleParts>At<10|25|50|75|100>, M_BF_VaultGoods and its three textures;
- Crane: SK_BF_MetalVault_Crane with skeleton, A_MetalVault_Crane_Idle and _Work.
Shared materials are only referenced. No Blueprint, no faction wiring. Safe to rerun: assets reimport in place, materials made once stay.
Every line that matters starts with RESULT; the run is good only if the last one is 'RESULT ALL OK'.
"""
import json
import math

import unreal

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/MetalVault/Model/'
TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/BreakthroughBuildings/'     # holds the copy of the socket table
SHARED = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared'
ROOT = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughMetalVault'
HOME, FILLS, CRANE = ROOT + '/Mesh', ROOT + '/Fills', ROOT + '/Crane'
SCRATCH = ROOT + '/__CraneImport'
MAIN, RIG = 'SM_BF_MetalVault', 'SK_BF_MetalVault_Crane'
PREVIEW_MATERIAL = '/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev'
FLOOR_TEX = '/Game/MilitaryBaseCamp/Textures/Concrete/'
ACTIONS = dict(Idle='A_MetalVault_Crane_Idle', Work='A_MetalVault_Crane_Work')
LEVELS = (10, 25, 50, 75, 100)
HULLS = 6
BOUNDS_CM = unreal.Vector(900, 900, 350)     # the jib sweeps a full circle and its tip rises to 6 m: grow the bounds or it culls mid-move
TOOLS_LIB = unreal.AssetToolsHelpers.get_asset_tools()
ASSETS = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty
MESHES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
BAD = []


def say(*parts):
    unreal.log('RESULT ' + ' '.join(str(p) for p in parts))


def check(what, ok, value=''):
    if not ok:
        BAD.append(what)
    say('ok ' if ok else 'BAD', what, value)


def save(path):
    obj = unreal.load_asset(path)
    if obj is None:
        raise RuntimeError('nothing at ' + path)
    obj.modify()
    if not unreal.EditorLoadingAndSavingUtils.save_packages([obj.get_outermost()], False):
        raise RuntimeError('save failed ' + path)
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + path[len('/Game/'):] + '.uasset'
    if not unreal.Paths.file_exists(disk):
        raise RuntimeError('not on disk ' + disk)


def fbx(on):
    unreal.SystemLibrary.execute_console_command(None, f'Interchange.FeatureFlags.Import.FBX {int(on)}')


# ---------------------------------------------------------------- materials
def texture(name, kind):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = f'{MODEL}Textures/{name}.png', FILLS, name
    task.automated, task.save, task.replace_existing = True, False, True
    TOOLS_LIB.import_asset_tasks([task])
    tex = unreal.load_asset(f'{FILLS}/{name}')
    comp = unreal.TextureCompressionSettings
    tex.set_editor_property('compression_settings', dict(color=comp.TC_DEFAULT, orm=comp.TC_MASKS, normal=comp.TC_NORMALMAP)[kind])
    tex.set_editor_property('srgb', kind == 'color')
    save(f'{FILLS}/{name}')
    return tex


def material(folder, name, build, skeletal=False):
    path = f'{folder}/{name}'
    if ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    mat = TOOLS_LIB.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    build(mat)
    if skeletal:
        MEL.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    MEL.recompile_material(mat)
    save(path)
    return mat


def sampler(mat, tex, kind, y):
    n = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -600, y)
    n.set_editor_property('texture', tex)
    t = unreal.MaterialSamplerType
    n.set_editor_property('sampler_type', dict(color=t.SAMPLERTYPE_COLOR, orm=t.SAMPLERTYPE_MASKS, normal=t.SAMPLERTYPE_NORMAL, gray=t.SAMPLERTYPE_LINEAR_COLOR)[kind])
    return n


def link(node, pin, prop):
    if not MEL.connect_material_property(node, pin, prop):
        raise RuntimeError(f'link failed {pin} {prop}')


def goods(mat):
    link(sampler(mat, texture('T_BF_VaultGoods_BaseColor', 'color'), 'color', -300), 'RGB', MP.MP_BASE_COLOR)
    orm = sampler(mat, texture('T_BF_VaultGoods_ORM', 'orm'), 'orm', 0)
    link(orm, 'G', MP.MP_ROUGHNESS)
    link(orm, 'B', MP.MP_METALLIC)
    link(sampler(mat, texture('T_BF_VaultGoods_NormalDX', 'normal'), 'normal', 300), 'RGB', MP.MP_NORMAL)


def floor(mat):
    """The game's own pale concrete (MilitaryBaseCamp); the UVs already repeat every 3 m."""
    link(sampler(mat, unreal.load_asset(FLOOR_TEX + 'T_Concrete_BaseColor'), 'color', -300), 'RGB', MP.MP_BASE_COLOR)
    link(sampler(mat, unreal.load_asset(FLOOR_TEX + 'T_Concrete_Rougness'), 'gray', 0), 'R', MP.MP_ROUGHNESS)
    link(sampler(mat, unreal.load_asset(FLOOR_TEX + 'T_Concrete_Normal'), 'normal', 300), 'RGB', MP.MP_NORMAL)


def concrete():
    path = f'{HOME}/MI_BF_MetalVault_Concrete'
    if not ASSETS.does_asset_exist(path):
        mi = TOOLS_LIB.create_asset('MI_BF_MetalVault_Concrete', HOME, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, unreal.load_asset(SHARED + '/MI_BF_SootedFortress_UVTile'))
        MEL.set_material_instance_scalar_parameter_value(mi, 'BF_WearSeed', 29.0)        # its own wear pattern
        MEL.update_material_instance(mi)
        save(path)
    return unreal.load_asset(path)


# ---------------------------------------------------------------- static meshes
def static_mesh(source, folder, name, slots, hulls):
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                           mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = source, folder, name
    task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
    TOOLS_LIB.import_asset_tasks([task])
    mesh = unreal.load_asset(f'{folder}/{name}')
    if mesh is None:
        raise RuntimeError('import made nothing for ' + name)
    names = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    for i, slot in enumerate(names):
        key = next((k for k in slots if slot.startswith(k)), None)
        if key is None:
            raise RuntimeError(f'no material for slot {slot} on {name}')
        mesh.set_material(i, slots[key])
    if hulls and MESHES.get_num_uv_channels(mesh, 0) >= 2:
        mesh.set_editor_property('light_map_coordinate_index', 1)
    save(f'{folder}/{name}')
    return mesh


def describe(mesh):
    box, body = mesh.get_bounding_box(), mesh.get_editor_property('body_setup')
    hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    n = len(mesh.get_editor_property('static_materials'))
    return dict(tris=mesh.get_num_triangles(0), hulls=hulls, uv=MESHES.get_num_uv_channels(mesh, 0),
                box=[round(v) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)],
                materials=[mesh.get_material(i).get_name() if mesh.get_material(i) else None for i in range(n)])


def main_mesh():
    team = unreal.load_asset(SHARED + '/M_BF_TeamPaint')
    if team is None:
        raise RuntimeError('M_BF_TeamPaint is missing')
    slots = dict(M_BF_SootedFortress_Concrete=concrete(), M_BF_Trim=unreal.load_asset(SHARED + '/M_BF_Trim'), M_BF_TeamPaint=team,
                 M_BF_VaultFloor=material(HOME, 'M_BF_VaultFloor', floor))
    mesh = static_mesh(f'{MODEL}{MAIN}.FBX', HOME, MAIN, slots, True)
    rows = json.loads(open(TOOLS + MAIN + '_Sockets.json', encoding='utf-8').read())
    worst = 0
    for name, row in rows.items():      # FBX empties arrive tilted by 90 degrees: positions are right, yaws come from the json
        s = mesh.find_socket(name)
        if s is None:
            raise RuntimeError('missing socket ' + name)
        s.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=row['yaw']))
        s.set_editor_property('relative_scale', unreal.Vector(1, 1, 1))
        p = s.get_editor_property('relative_location')
        worst = max(worst, *(abs(a - b) for a, b in zip((p.x, p.y, p.z), row['location_cm'])))
    save(f'{HOME}/{MAIN}')
    d = describe(mesh)
    say(MAIN, d)
    check('sockets where the json puts them', worst < 1.0, f'{len(rows)} sockets, {worst:.2f} cm off')
    check('hulls', d['hulls'] == HULLS, d['hulls'])
    check('main mesh materials', d['materials'] == ['MI_BF_MetalVault_Concrete', 'M_BF_Trim', 'M_BF_TeamPaint', 'M_BF_VaultFloor'], d['materials'])
    body = mesh.get_editor_property('body_setup')       # the strip must stay open: no hull may reach over it
    front = min(rows['DropOff']['location_cm'][0], rows['DockPick']['location_cm'][0]) - 170
    try:
        reach = max(v.x for e in body.get_editor_property('agg_geom').get_editor_property('convex_elems') for v in e.get_editor_property('vertex_data'))
        check('no hull over the drop-off strip', reach < front, f'hulls end at x {reach:.0f}, harvester side at {front:.0f}')
    except Exception as error:      # vertex data may not be open to Python: mv_build.py checks the same hulls before export
        say('not checked in Unreal: hulls against the strip', repr(error)[:120])
    path = f'{HOME}/{MAIN}_Preview'
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    if ASSETS.duplicate_asset(f'{HOME}/{MAIN}', path) is None:
        raise RuntimeError('preview copy failed')
    ghost = unreal.load_asset(path)
    for i in range(len(ghost.get_editor_property('static_materials'))):
        ghost.set_material(i, unreal.load_asset(PREVIEW_MATERIAL))
    save(path)
    check('preview on the construction material', set(describe(ghost)['materials']) == {'MI_ConstructionPrev'})


def fills(goods_mat):
    for good in ('Metal', 'VehicleParts'):
        for level in LEVELS:
            name = f'{MAIN}_{good}At{level}'
            d = describe(static_mesh(f'{MODEL}Fills/{name}.FBX', FILLS, name, dict(M_BF_VaultGoods=goods_mat), False))
            check(name, d['materials'] == ['M_BF_VaultGoods'] and d['tris'] > 100, d)


# ---------------------------------------------------------------- crane
def crane_task(skeleton, with_mesh, folder, name):
    ui = unreal.FbxImportUI()
    kind = unreal.FBXImportType
    for key, value in dict(import_mesh=with_mesh, import_materials=False, import_textures=False, import_as_skeletal=True, import_animations=not with_mesh,
                           mesh_type_to_import=kind.FBXIT_SKELETAL_MESH if with_mesh else kind.FBXIT_ANIMATION,
                           original_import_type=kind.FBXIT_SKELETAL_MESH, create_physics_asset=False).items():
        ui.set_editor_property(key, value)
    if skeleton is not None:
        ui.set_editor_property('skeleton', skeleton)
    data = ui.get_editor_property('skeletal_mesh_import_data')
    data.set_editor_property('import_morph_targets', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    anim = ui.get_editor_property('anim_sequence_import_data')
    anim.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    anim.set_editor_property('remove_redundant_keys', False)
    task = unreal.AssetImportTask()
    task.filename, task.destination_path = f'{MODEL}Crane/{RIG}.FBX', folder
    if name:
        task.destination_name = name
    task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
    TOOLS_LIB.import_asset_tasks([task])


def crane(goods_mat):
    path = f'{CRANE}/{RIG}'
    crane_task(unreal.load_asset(path + '_Skeleton'), True, CRANE, RIG)
    skeleton = unreal.load_asset(path + '_Skeleton')
    if skeleton is None:
        raise RuntimeError('the crane FBX made no skeleton')
    mesh, slots = unreal.load_asset(path), []
    for slot in mesh.get_editor_property('materials'):
        name = str(slot.get_editor_property('material_slot_name'))
        mat = goods_mat if name.startswith('M_BF_VaultGoods') else unreal.load_asset(f'{SHARED}/{name}')
        if mat is None:
            raise RuntimeError('no material ' + name)
        slot.set_editor_property('material_interface', mat)
        slots.append(slot)
    mesh.set_editor_property('materials', slots)
    mesh.set_editor_property('positive_bounds_extension', BOUNDS_CM)
    mesh.set_editor_property('negative_bounds_extension', BOUNDS_CM)
    save(path + '_Skeleton')
    save(path)
    names = [m.get_editor_property('material_interface').get_name() for m in slots]
    check('crane materials', names == ['M_BF_Crane_PaintedSteel', 'M_BF_Crane_WornSteel', 'M_BF_TeamPaint', 'M_BF_VaultGoods'], names)
    for m in slots:
        mat = m.get_editor_property('material_interface').get_base_material()
        say('usage flag skeletal mesh', mat.get_name(), mat.get_editor_property('used_with_skeletal_mesh'))
    # takes only, onto that skeleton: the legacy importer names them <file>_Anim_Armature_<action>
    crane_task(skeleton, False, SCRATCH, None)
    for action, final in ACTIONS.items():
        new = unreal.load_asset(f'{SCRATCH}/{RIG}_Anim_Armature_{action}')
        if not isinstance(new, unreal.AnimSequence):
            raise RuntimeError(f'no take {action}: {ASSETS.list_assets(SCRATCH)}')
        target = f'{CRANE}/{final}'
        if ASSETS.does_asset_exist(target):
            if not ASSETS.consolidate_assets(new, [unreal.load_asset(target)]):
                raise RuntimeError('could not replace ' + target)
            ASSETS.delete_asset(target)
        if not ASSETS.rename_loaded_asset(new, target):
            raise RuntimeError('could not name ' + target)
        save(target)
    for left in ASSETS.list_assets(SCRATCH):
        ASSETS.delete_asset(left)
    ASSETS.delete_directory(SCRATCH)
    b = mesh.get_bounds()
    say(RIG, 'origin', b.origin, 'extent', b.box_extent)
    rig_facts(skeleton)


def rig_facts(skeleton):
    """Reads the axes back from the imported skeleton and the Work take, so a station can use them: logged as one json line."""
    want = json.loads(open(TOOLS + 'SK_BF_MetalVault_Crane_rig.json', encoding='utf-8').read())
    lib = unreal.AnimationLibrary
    work, idle = (unreal.load_asset(f'{CRANE}/{ACTIONS[k]}') for k in ('Work', 'Idle'))
    facts = dict(length=dict(Work=round(work.get_play_length(), 2), Idle=round(idle.get_play_length(), 2)))
    check('take lengths', all(abs(facts['length'][k] - want['seconds'][k]) < 0.05 for k in ('Work', 'Idle')), facts['length'])
    total = {}
    for bone in ('crane_yaw', 'boom_pitch', 'boom_tip', 'grab_head', 'jaw_l', 'jaw_r', 'grab_load'):
        p = lib.get_bone_pose_for_time(idle if bone != 'grab_head' else work, bone, 0.0, False)
        total[bone] = p
        row = want['bones'][bone]
        parent = want['bones'][row['parent']]['rest_cm']
        off = [a - b for a, b in zip(row['rest_cm'], parent)]
        t = p.translation
        # the idle sway moves only the hook and rope; everything else sits at rest on frame 0
        if bone != 'grab_head':
            check(f'{bone} rest offset', max(abs(a - b) for a, b in zip((t.x, t.y, t.z), off)) < 0.6, [round(v, 1) for v in (t.x, t.y, t.z)])
    for bone, probe in (('crane_yaw', 'largest'), ('boom_pitch', 'largest'), ('jaw_l', 'largest'), ('jaw_r', 'largest')):
        best = (0, None, 0)
        for i in range(0, int(work.get_play_length() * 5)):
            q = lib.get_bone_pose_for_time(work, bone, i / 5.0, False).rotation
            q0 = lib.get_bone_pose_for_time(work, bone, 0.0, False).rotation
            d = q0.inversed() * q
            angle = 2 * math.degrees(math.acos(max(-1, min(1, abs(d.w)))))
            if angle > best[0]:
                s = math.copysign(1, d.w) / max(1e-6, math.sqrt(d.x ** 2 + d.y ** 2 + d.z ** 2))
                best = (round(angle, 1), [round(d.x * s, 3), round(d.y * s, 3), round(d.z * s, 3)], i / 5.0)
        facts[bone] = dict(largest_angle=best[0], positive_axis=best[1], at_seconds=best[2])
    facts['meaning'] = 'boom_pitch: the largest angle in Work is luffing UP, so LuffAxis = its positive_axis; jaws: opening'
    say('RIG_FACTS', json.dumps(facts))
    check('luff turns about one bone axis', max(abs(v) for v in facts['boom_pitch']['positive_axis']) > 0.999, facts['boom_pitch'])


try:
    goods_material = material(FILLS, 'M_BF_VaultGoods', goods, skeletal=True)
    fbx(False)
    try:
        main_mesh()
        fills(goods_material)
        crane(goods_material)
    finally:
        fbx(True)
    say('ALL OK' if not BAD else f'FAILED {BAD}')
except Exception as error:      # a commandlet exits 0 even when the script stops
    say('BAD exception', repr(error))
    raise
