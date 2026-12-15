"""Unreal side of the Po-2 'Kukuruznik' Soviet recon plane (run in a throwaway editor through gh_cmd.py).

Imports the Blender build (build_po2.py -> D:/Blender/.../RusRecon/Model), makes M_PO2, and copies
Rus_PE2_Aircraft_Recon into Rus_PO2_Aircraft_Recon with the Po-2 frame and the prop on the Il-2 rotor rig
(SK_Sturmovic_Rotor_Skeleton + AnimBp_Sturmovic, so no new animation is needed). Saves only the new PO2 assets.
"""
import unreal

SRC = 'D:/Blender/BlenderProjects/BlenderTanks/Planes/RusRecon/Model/'
DST = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PO2'
IL2 = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic'
PE2_RECON = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE2/Rus_PE2_Aircraft_Recon'
BP = DST + '/Rus_PO2_Aircraft_Recon'

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary


def _task(filename, dest, options=None):
    t = unreal.AssetImportTask()
    t.filename = SRC + filename
    t.destination_path = dest
    t.automated = True
    t.replace_existing = True
    t.save = False
    if options:
        t.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    return [unreal.load_asset(p) for p in t.imported_object_paths]


def textures():
    """Diffuse (sRGB), ORM (R ao, G roughness, B metallic) and a tangent normal map, all baked by build_po2.py."""
    out = {}
    for name, srgb, comp in (('Diffuse', True, unreal.TextureCompressionSettings.TC_DEFAULT),
                             ('ORM', False, unreal.TextureCompressionSettings.TC_MASKS),
                             ('Normal', False, unreal.TextureCompressionSettings.TC_NORMALMAP)):
        tex = _task('T_PO2_%s.png' % name, DST + '/Material')[0]
        tex.set_editor_property('srgb', srgb)
        tex.set_editor_property('compression_settings', comp)
        out[name] = tex
    return out


def _sample(m, tex, x, y, sampler):
    ts = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSample, x, y)
    ts.texture = tex
    ts.sampler_type = sampler
    return ts


def material(tex):
    """Builds M_PO2 in place (deleting it would orphan the mesh and Blueprint references)."""
    path = DST + '/Material/M_PO2'
    if EAL.does_asset_exist(path):
        m = unreal.load_asset(path)
        MEL.delete_all_material_expressions(m)
    else:
        m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_PO2', DST + '/Material', unreal.Material,
                                                                      unreal.MaterialFactoryNew())
    st = unreal.MaterialSamplerType
    d = _sample(m, tex['Diffuse'], -500, -200, st.SAMPLERTYPE_COLOR)
    MEL.connect_material_property(d, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    o = _sample(m, tex['ORM'], -500, 100, st.SAMPLERTYPE_MASKS)
    MEL.connect_material_property(o, 'G', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(o, 'B', unreal.MaterialProperty.MP_METALLIC)
    MEL.connect_material_property(o, 'R', unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    n = _sample(m, tex['Normal'], -500, 400, st.SAMPLERTYPE_NORMAL)
    MEL.connect_material_property(n, 'RGB', unreal.MaterialProperty.MP_NORMAL)
    m.set_editor_property('used_with_skeletal_mesh', True)
    m.set_editor_property('used_with_geometry_collections', True)
    MEL.recompile_material(m)
    return m


def frame(mat):
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.static_mesh_import_data.combine_meshes = True
    ui.static_mesh_import_data.auto_generate_collision = False
    ui.static_mesh_import_data.generate_lightmap_u_vs = False
    sm = [a for a in _task('SM_PO2_Frame.fbx', DST + '/Mesh', ui) if isinstance(a, unreal.StaticMesh)][0]
    sm.set_material(0, mat)
    unreal.EditorStaticMeshLibrary.remove_collisions(sm)
    unreal.EditorStaticMeshLibrary.set_convex_decomposition_collisions(sm, 1, 24, 100000)
    return sm


def prop(mat):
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
    sk = [a for a in _task('SK_PO2_Prop.fbx', DST + '/Mesh', ui) if isinstance(a, unreal.SkeletalMesh)][0]
    mats = sk.get_editor_property('materials')
    for sm in mats:
        sm.set_editor_property('material_interface', mat)
    sk.set_editor_property('materials', mats)
    sk.set_editor_property('physics_asset', unreal.load_asset(IL2 + '/Mesh/SK_Sturmovic_Rotor_PhysicsAsset'))
    return sk


def blueprint(sk, sm):
    if not EAL.does_asset_exist(BP):
        EAL.duplicate_asset(PE2_RECON, BP)
    bp = unreal.load_asset(BP)
    anim = unreal.EditorAssetLibrary.load_blueprint_class(IL2 + '/AnimBp_Sturmovic')
    done = set()
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        d = SDS.k2_find_subobject_data_from_handle(h)
        o = SLIB.get_object_for_blueprint(d, bp)
        name = str(SLIB.get_variable_name(d))
        if name == 'AircraftMesh' and isinstance(o, unreal.SkeletalMeshComponent):
            o.set_editor_property('skeletal_mesh_asset', sk)
            o.set_editor_property('anim_class', anim)
            done.add(name)
        elif name == 'Frame' and isinstance(o, unreal.StaticMeshComponent):
            o.set_editor_property('static_mesh', sm)
            o.set_editor_property('override_materials', [])
            done.add(name)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    print('PO2_BP set', sorted(done))
    return bp


def run():
    tex = textures()
    mat = material(tex)
    sm = frame(mat)
    sk = prop(mat)
    bp = blueprint(sk, sm)
    for a in EAL.list_assets(DST, recursive=True):
        EAL.save_asset(a, only_if_is_dirty=False)
    print('PO2_DONE', EAL.list_assets(DST, recursive=True))
    print('PO2 frame bounds', sm.get_bounds().origin, sm.get_bounds().box_extent)
    print('PO2 prop bounds', sk.get_bounds().origin, sk.get_bounds().box_extent)


run()
