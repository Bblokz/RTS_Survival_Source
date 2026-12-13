"""Unreal side of the Soviet airstrike aircraft (owner picks 2026-12-12): Yak-3 'Yastreb', MiG-21 'Molniya', Su-2 'Ivanov'.

Imports the Blender builds (D:/Blender/BlenderProjects/BlenderTanks/Planes/RusStrike/Tools/rs_build.py -> ../Model/<Name>/)
into /Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/<Codename>/{Mesh,Material}:
  SM_<Name>_Frame          static mesh, convex collision like the Po-2
  SK_<Name>_Prop           propeller on the Il-2 rotor skeleton (SK_Sturmovic_Rotor_Skeleton; drive with AnimBp_Sturmovic)
  T_<Name>_Diffuse/Normal/RAOM, MI_<Name> of the shared M_RusStrike_Airframe (R roughness, G AO, B metallic, like the Il-2)
Meshes and materials only: no Blueprints, abilities or map changes. Run headless with -run=pythonscript.
"""
import unreal

SRC = 'D:/Blender/BlenderProjects/BlenderTanks/Planes/RusStrike/Model/'
ROOT = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft'
IL2 = ROOT + '/Sturmovic'
MASTER = ROOT + '/RusStrikeShared/M_RusStrike_Airframe'
PLANES = [('Yak3', 'Yastreb', True), ('MiG21', 'Molniya', False), ('Su2', 'Ivanov', True)]
# Extra meshes baked into an aircraft's texture set: (aircraft, mesh) -> imported next to its frame.
EXTRAS = {'MiG21': ['SM_MiG21_Rocket']}
# The NS-37 pod of the Su-2 attack variant has its own small texture set (built as design 'ns37pod').
POD = ('Su2_NS37Pod', 'Ivanov')

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def _task(filename, dest, options=None):
    t = unreal.AssetImportTask()
    t.filename = SRC + filename
    t.destination_path = dest
    t.automated = True
    t.replace_existing = True
    t.save = False
    if options:
        t.options = options
    TOOLS.import_asset_tasks([t])
    return [unreal.load_asset(p) for p in t.imported_object_paths]


def master():
    if EAL.does_asset_exist(MASTER):
        EAL.delete_asset(MASTER)
    folder, name = MASTER.rsplit('/', 1)
    m = TOOLS.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    il2 = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Material/'

    def tparam(pname, default, y, sampler):
        t = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, y)
        t.set_editor_property('parameter_name', pname)
        t.set_editor_property('texture', unreal.load_asset(il2 + default))
        t.set_editor_property('sampler_type', sampler)
        return t
    d = tparam('Diffuse', 'T_Rus_IL2_Atlas_Diffuse', -300, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    n = tparam('Normal', 'T_Rus_IL2_Atlas_Normal', 0, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    r = tparam('RAOM', 'T_Rus_IL2_Atlas_RAOM', 300, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    tint = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, -520)
    tint.set_editor_property('parameter_name', 'Tint')
    tint.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))
    mul = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, -350)
    MEL.connect_material_expressions(d, 'RGB', mul, 'A')
    MEL.connect_material_expressions(tint, '', mul, 'B')
    MEL.connect_material_property(mul, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(n, 'RGB', unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(r, 'R', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(r, 'G', unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(r, 'B', unreal.MaterialProperty.MP_METALLIC)
    m.set_editor_property('used_with_skeletal_mesh', True)
    m.set_editor_property('used_with_geometry_collections', True)
    MEL.recompile_material(m)
    return m


def textures(name, dst):
    out = {}
    for kind in ('Diffuse', 'Normal', 'RAOM'):
        tex = _task(f'{name}/T_{name}_{kind}.png', dst)[0]
        if kind == 'Diffuse':
            tex.set_editor_property('srgb', True)
        elif kind == 'Normal':
            tex.set_editor_property('srgb', False)
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property('flip_green_channel', True)        # Blender bakes OpenGL (+Y) normals
        else:
            tex.set_editor_property('srgb', False)
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_VEHICLE)
        out[kind] = tex
    return out


def instance(name, dst, base, tex):
    path = f'{dst}/MI_{name}'
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    mi = TOOLS.create_asset(f'MI_{name}', dst, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, base)
    for k, t in tex.items():
        MEL.set_material_instance_texture_parameter_value(mi, k, t)
    MEL.update_material_instance(mi)
    return mi


def static_extra(fbx, dst, mat):
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.static_mesh_import_data.combine_meshes = True
    ui.static_mesh_import_data.auto_generate_collision = False
    ui.static_mesh_import_data.generate_lightmap_u_vs = False
    sm = [a for a in _task(fbx, dst, ui) if isinstance(a, unreal.StaticMesh)][0]
    sm.set_material(0, mat)
    return sm


def set_sockets(sm, name):
    """Frame sockets from the Blender build (sockets.json, UE cm): W* gun muzzles, B_* bomb/rocket mounts."""
    import json
    with open(SRC + name + '/sockets.json') as fh:
        meta = json.load(fh)
    for sock_name, loc in meta['sockets'].items():
        sock = sm.find_socket(sock_name)
        if sock is None:
            sock = unreal.StaticMeshSocket(sm)
            sock.set_editor_property('socket_name', sock_name)
            sm.add_socket(sock)
            sock = sm.find_socket(sock_name)
        sock.set_editor_property('relative_location', unreal.Vector(*loc))
        sock.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    log('sockets %s %s' % (sm.get_name(), [(str(x.socket_name), str(x.relative_location)) for x in sm.get_sockets_by_tag('')]))
    return meta


REPORT = []


def log(line):
    REPORT.append(line)
    unreal.log('[RS] ' + line)


def frame(name, dst, mat):
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.static_mesh_import_data.combine_meshes = True
    ui.static_mesh_import_data.auto_generate_collision = False
    ui.static_mesh_import_data.generate_lightmap_u_vs = False
    sm = [a for a in _task(f'{name}/SM_{name}_Frame.fbx', dst, ui) if isinstance(a, unreal.StaticMesh)][0]
    sm.set_material(0, mat)
    unreal.EditorStaticMeshLibrary.remove_collisions(sm)
    unreal.EditorStaticMeshLibrary.set_convex_decomposition_collisions(sm, 1, 24, 100000)
    return sm


def prop(name, dst, mat):
    skel = unreal.load_asset(IL2 + '/Mesh/SK_Sturmovic_Rotor').get_editor_property('skeleton')
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = True
    ui.import_animations = False
    ui.import_materials = False
    ui.import_textures = False
    ui.create_physics_asset = False
    ui.skeleton = skel
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    sk = [a for a in _task(f'{name}/SK_{name}_Prop.fbx', dst, ui) if isinstance(a, unreal.SkeletalMesh)][0]
    mats = sk.get_editor_property('materials')
    for sm in mats:
        sm.set_editor_property('material_interface', mat)
    sk.set_editor_property('materials', mats)
    sk.set_editor_property('physics_asset', unreal.load_asset(IL2 + '/Mesh/SK_Sturmovic_Rotor_PhysicsAsset'))
    return sk


def run():
    base = master()
    EAL.save_asset(MASTER, only_if_is_dirty=False)
    il2 = unreal.load_asset(IL2 + '/Mesh/SM_Sturmovic_Frame').get_bounds()
    log('il2 frame bounds %s %s' % (il2.origin, il2.box_extent))
    for name, code, has_prop in PLANES:
        dst = f'{ROOT}/{code}'
        tex = textures(name, dst + '/Material')
        mi = instance(name, dst + '/Material', base, tex)
        sm = frame(name, dst + '/Mesh', mi)
        set_sockets(sm, name)
        log('%s frame bounds %s %s tris %d' % (name, sm.get_bounds().origin, sm.get_bounds().box_extent, sm.get_num_triangles(0)))
        for extra in EXTRAS.get(name, []):
            em = static_extra(f'{name}/{extra}.fbx', dst + '/Mesh', mi)
            log('%s extra %s bounds %s' % (name, em.get_name(), em.get_bounds().box_extent))
        if has_prop:
            sk = prop(name, dst + '/Mesh', mi)
            log('%s prop bounds %s %s' % (name, sk.get_bounds().origin, sk.get_bounds().box_extent))
        for a in EAL.list_assets(dst, recursive=True):
            EAL.save_asset(a, only_if_is_dirty=False)
        log('RS_DONE %s %s' % (name, EAL.list_assets(dst, recursive=True)))
    pod_name, code = POD
    dst = f'{ROOT}/{code}'
    tex = textures(pod_name, dst + '/Material')
    mi = instance(pod_name, dst + '/Material', base, tex)
    pm = static_extra(f'{pod_name}/SM_{pod_name}_Frame.fbx', dst + '/Mesh', mi)
    log('pod %s bounds %s %s' % (pm.get_name(), pm.get_bounds().origin, pm.get_bounds().box_extent))
    for a in EAL.list_assets(dst, recursive=True):
        EAL.save_asset(a, only_if_is_dirty=False)


try:
    run()
except Exception as error:
    import traceback
    log('ERROR %s %s' % (error, traceback.format_exc().replace('\n', ' | ')))
open('D:/UE5Projects/RTS_Survival/Saved/RusStrike/rs_import_report.txt', 'w').write('\n'.join(REPORT))
