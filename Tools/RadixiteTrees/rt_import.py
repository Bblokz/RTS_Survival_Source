"""Imports the eight Radixite-mutated trees (D3 Giftlaub, D5 Schwarzglut) into Unreal, headless. Safe to rerun.

  powershell -File run_ue_cmd.ps1 -Script <this file> [-ScriptArgs "mat" | "nobp" | "<Key> <Key>"] -NullRhi
    (no arg) textures, glow masters, instances, meshes, Blueprints;  mat: textures + materials only;  nobp: no Blueprints;
    piece keys: only those meshes / Blueprints.

Creates, only under /Game/RTS_Survival/Blueprints/Environment/RadixiteTrees:
  Textures/T_RadTrees_BC, _N, _RMA, _E           one 2048 atlas for the eight trees; _E = glow mask (R)
  Materials/M_RadTree_Trunk, M_RadTree_Foliage   DUPLICATES of the Wpo masters M_Trunks_01 / M_Foilage_00 with an emissive
                                                 branch added: Emissive mask (sampled on the Albedo's UVs) x GlowColor x
                                                 GlowStrength. The shared masters are not edited.
  Materials/MI_RadTree_<Set>_Wood, _Cards        instances per design (Giftlaub, Schwarzglut), wind on
  Meshes/SM_RadTree_*                            LODs from the Blender build, Nanite off, UCX trunk hull
  BP_RadTree_<Key>                               duplicates of BP_OreDeadSpruce_Survivor_9m (AWpoTree: tips over when
                                                 crushed), crush class + nav area per piece
  Shell holes (as the dead trees, WallChunkDamage.md "Dead trees"): Materials/Holes/MI_RadTree_<Set>_Wood_WallHoles on
  M_RadTree_Trunk_WallHoles (made by WallChunks/make_wall_holes_material.py, two-sided, charred inner tint),
  Meshes/Debris/SM_RadTree_Debris_<Set>_<n> wood shards, and a WallHoleDamage component on every BP (mesh 'Tree').
Opens no map. Report: Saved/RadixiteTrees/ue_import_report.json.
"""
import json
import sys

import unreal

SRC = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/RadixiteTrees/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/RadixiteTrees'
WPO = '/Game/RTS_Survival/Blueprints/Environment/WpoTreeFoliage/MasterMats'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/RadixiteTrees/ue_import_report.json'
TREE_SOURCE = '/Game/RTS_Survival/Blueprints/Environment/OreMountains/DeadForest/BP_OreDeadSpruce_Survivor_9m'
NAV_AREAS = '/Game/RTS_Survival/Blueprints/Nav/SpecificNavTypeBlockers/'
LOD_SCREEN = [1.0, 0.45, 0.06]
HEALTH = 300.0
CARD = {'Roughness': 0.85, 'Specular': 0.0, 'SS_Intensity': 0.06, 'Brightness': 1.0, 'Variation': 0.0, 'Desaturation': 0.0, 'Opacity_Instensity': 3.0}
SWAY = {'Trunk_Sway_Height': 1.5, 'Trunk_Sway_Intensity': 1.0, 'Trunk_Sway_Speed': 2.0, 'Trunk_Sway_Strength': 0.003}
# Glow: kept low so a tree never out-shines the harvestable Radixite crystal (the crystal's top-5% value ~0.66 in the
# game camera). Tuned in the engine shot (see the doc), not in Blender.
SETS = {
    'Giftlaub': dict(wood_glow=1.2, card_glow=0.6, color=(0.30, 1.0, 0.04), sss=(0.04, 0.05, 0.02)),     # rev2: run 2 read lush green
    'Schwarzglut': dict(wood_glow=1.6, card_glow=1.1, color=(0.28, 1.0, 0.05), sss=(0.08, 0.05, 0.10)),
}

TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
failures = []
report = dict(meshes={}, materials={}, blueprints={}, masters={}, failures=failures)


def log(msg):
    unreal.log('RADTREES ' + msg)


def save(obj):
    if not EAL.save_loaded_asset(obj, False):
        failures.append('save failed ' + obj.get_path_name())


def import_texture(name, srgb, compression, alpha_cover=False):
    task = unreal.AssetImportTask()
    task.filename = SRC + 'Model/Textures/' + name + '.png'
    task.destination_path = HOME + '/Textures'
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    TOOLS.import_asset_tasks([task])
    tex = unreal.load_asset('%s/Textures/%s' % (HOME, name))
    tex.set_editor_property('srgb', srgb)
    tex.set_editor_property('compression_settings', compression)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
    if alpha_cover:
        tex.set_editor_property('alpha_coverage_thresholds', unreal.Vector4(0.0, 0.0, 0.0, 0.3333))
        tex.set_editor_property('do_scale_mips_for_alpha_coverage', True)
    save(tex)
    return tex


# ---------------------------------------------------------------- glow masters
def own_expressions(mat):
    return [e for e in unreal.ObjectIterator(unreal.MaterialExpression) if e.get_outer() == mat and unreal.SystemLibrary.is_valid(e)]


def expr(mat, cls, x, y, **props):
    e = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, out, b, inp):
    if not MEL.connect_material_expressions(a, out, b, inp):
        raise RuntimeError('link failed %s.%s -> %s.%s' % (a.get_name(), out, b.get_name(), inp))


def glow_master(name, source, emissive_tex):
    path = '%s/Materials/%s' % (HOME, name)
    if EAL.does_asset_exist(path):
        mat = unreal.load_asset(path)
    else:
        mat = EAL.duplicate_asset(source, path)
        if mat is None:
            raise RuntimeError('duplicate failed ' + path)
    nodes = own_expressions(mat)
    if any(isinstance(e, unreal.MaterialExpressionScalarParameter) and str(e.get_editor_property('parameter_name')) == 'GlowStrength' for e in nodes):
        log('%s already has the glow branch' % name)
        report['masters'][name] = dict(asset=path, added=False, expressions=MEL.get_num_material_expressions(mat))
        return mat
    if MEL.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR) is not None:
        raise RuntimeError(name + ': emissive already wired by something else')
    albedo = [e for e in nodes if isinstance(e, unreal.MaterialExpressionTextureSampleParameter2D) and str(e.get_editor_property('parameter_name')) == 'Albedo']
    if len(albedo) != 1:
        raise RuntimeError('%s: %d Albedo samplers' % (name, len(albedo)))
    albedo = albedo[0]
    uv_src = [n for n in MEL.get_inputs_for_material_expression(mat, albedo) if n is not None and not isinstance(n, unreal.MaterialExpressionTextureObject)]
    X, Y = -1400, 1400
    samp = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, X, Y, parameter_name='Emissive', texture=emissive_tex,
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, group='RadixiteGlow')
    if uv_src:
        link(uv_src[0], '', samp, 'UVs')
    col = expr(mat, unreal.MaterialExpressionVectorParameter, X, Y + 260, parameter_name='GlowColor', default_value=unreal.LinearColor(0.3, 1.0, 0.04, 1.0),
               group='RadixiteGlow')
    stren = expr(mat, unreal.MaterialExpressionScalarParameter, X, Y + 420, parameter_name='GlowStrength', default_value=0.0, group='RadixiteGlow')
    m1 = expr(mat, unreal.MaterialExpressionMultiply, X + 300, Y + 60)
    link(samp, 'R', m1, 'A')
    link(col, '', m1, 'B')
    m2 = expr(mat, unreal.MaterialExpressionMultiply, X + 500, Y + 160)
    link(m1, '', m2, 'A')
    link(stren, '', m2, 'B')
    if not MEL.connect_material_property(m2, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError(name + ': emissive connect failed')
    MEL.recompile_material(mat)
    save(mat)
    report['masters'][name] = dict(asset=path, added=True, uv_source=uv_src[0].get_name() if uv_src else 'default UV0',
                                   expressions=MEL.get_num_material_expressions(mat))
    log('%s: glow branch added, UVs from %s' % (name, report['masters'][name]['uv_source']))
    return mat


def instance(name, parent, textures, scalars, vectors=None):
    path = '%s/Materials/%s' % (HOME, name)
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
    if mi is None:
        mi = TOOLS.create_asset(name, HOME + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for k, v in textures.items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1.0))
    MEL.update_material_instance(mi)
    save(mi)
    for k, v in scalars.items():
        got = MEL.get_material_instance_scalar_parameter_value(mi, k)
        if abs(got - v) > 1e-4:
            failures.append('%s: scalar %s reads back %s, wanted %s' % (name, k, got, v))
    report['materials'][name] = dict(asset=mi.get_path_name(), parent=parent.get_path_name(), scalars=scalars, vectors=vectors or {})
    return mi


def materials():
    C = unreal.TextureCompressionSettings
    bc = import_texture('T_RadTrees_BC', True, C.TC_DEFAULT, alpha_cover=True)
    nr = import_texture('T_RadTrees_N', False, C.TC_NORMALMAP)
    rma = import_texture('T_RadTrees_RMA', False, C.TC_MASKS)
    em = import_texture('T_RadTrees_E', False, C.TC_MASKS)
    trunk = glow_master('M_RadTree_Trunk', WPO + '/M_Trunks_01', em)
    foli = glow_master('M_RadTree_Foliage', WPO + '/M_Foilage_00', em)
    out = {}
    for s, g in SETS.items():
        out[s] = dict(
            wood=instance('MI_RadTree_%s_Wood' % s, trunk, {'Albedo': bc, 'RMA': rma, 'Normal': nr, 'Emissive': em},
                          dict(SWAY, Wind_intensity=0.03, GlowStrength=g['wood_glow']), {'GlowColor': g['color']}),
            cards=instance('MI_RadTree_%s_Cards' % s, foli, {'Albedo': bc, 'Normal': nr, 'Emissive': em},
                           dict(SWAY, Wind_intensity=0.05, GlowStrength=g['card_glow'], **CARD), {'GlowColor': g['color'], 'SubSurface_Colour': g['sss']}))
    return out


# ---------------------------------------------------------------- meshes
def fbx_options():
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('build_nanite', False)
    data.set_editor_property('vertex_color_import_option', unreal.VertexColorImportOption.REPLACE)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS)
    data.set_editor_property('one_convex_hull_per_ucx', True)
    return ui


def import_mesh(key, info, mats):
    name = info['mesh']
    task = unreal.AssetImportTask()
    task.filename = '%sModel/FBX/%s.fbx' % (SRC, name)
    task.destination_path = HOME + '/Meshes'
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = fbx_options()
    TOOLS.import_asset_tasks([task])
    mesh = unreal.load_asset('%s/Meshes/%s' % (HOME, name))
    if mesh is None:
        failures.append('import failed ' + name)
        return None
    ns = mesh.get_editor_property('nanite_settings')
    ns.enabled = False
    mesh.set_editor_property('nanite_settings', ns)
    for lod in range(1, len(info['triangles'])):
        got = sub.import_lod(mesh, lod, '%sModel/FBX/%s_LOD%d.fbx' % (SRC, name, lod))
        if got != lod:
            failures.append('%s LOD%d import returned %s' % (name, lod, got))
    sub.set_lod_screen_sizes(mesh, LOD_SCREEN[:mesh.get_num_lods()])
    set_mats = mats[key.split('_')[0]]
    slots = []
    for i, sm in enumerate(mesh.static_materials):
        slot = str(sm.material_slot_name)
        mesh.set_material(i, set_mats['cards' if 'Card' in slot else 'wood'])
        slots.append(slot)
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    save(mesh)
    box = mesh.get_bounding_box()
    geom = body.get_editor_property('agg_geom')
    prims = {k: len(geom.get_editor_property(k)) for k in ('box_elems', 'convex_elems', 'sphere_elems', 'sphyl_elems')}
    got = dict(min=[round(box.min.x, 1), round(box.min.y, 1), round(box.min.z, 1)], max=[round(box.max.x, 1), round(box.max.y, 1), round(box.max.z, 1)])
    want = info['bounds_cm']
    err = max(abs(got[k][i] - want[k][i]) for k in ('min', 'max') for i in range(3))
    report['meshes'][key] = dict(asset=mesh.get_path_name(), bounds_cm=got, bounds_error_cm=round(err, 1),
                                 lod_triangles=[mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())], collision=prims, slots=slots,
                                 materials=[m.material_interface.get_path_name() for m in mesh.static_materials])
    if err > 3.0:
        failures.append('%s bounds differ from the Blender build by %.1f cm' % (key, err))
    if prims['convex_elems'] != info['collision_hulls']:
        failures.append('%s has %d convex hulls, the build wrote %d' % (key, prims['convex_elems'], info['collision_hulls']))
    return mesh


# ---------------------------------------------------------------- Blueprints
def components(bp):
    out, seen = {}, set()
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        data = SDL.get_data(h)
        o = SDL.get_object_for_blueprint(data, bp)
        if o is None or not isinstance(o, unreal.ActorComponent) or o.get_path_name() in seen:
            continue
        seen.add(o.get_path_name())
        out[o.get_name().replace('_GEN_VARIABLE', '')] = o
    return out


def area_class(name):
    cls = unreal.load_class(None, '%s%s.%s_C' % (NAV_AREAS, name, name))
    if cls is None:
        raise RuntimeError('nav area missing ' + name)
    return cls


def make_tree(key, info, mesh):
    name = 'BP_RadTree_' + key
    path = '%s/%s' % (HOME, name)
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(TREE_SOURCE, path)
    if bp is None:
        raise RuntimeError('duplicate failed ' + path)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('TreeMesh', mesh)
    cdo.set_editor_property('TankDestructionType', getattr(unreal.CrushDestructionType, info['crush']))
    cdo.set_editor_property('Health', HEALTH)
    comps = components(bp)
    if 'Tree' not in comps:
        raise RuntimeError(name + ' has no Tree component: ' + str(list(comps)))
    comps['Tree'].set_editor_property('static_mesh', mesh)
    comps['Tree'].set_editor_property('override_materials', [])
    if 'Litter' in comps:
        comps['Litter'].set_editor_property('static_mesh', None)
    navs = [c for c in comps.values() if isinstance(c, unreal.NavModifierComponent)]
    if not navs:
        raise RuntimeError(name + ' has no nav modifier')
    for c in navs:
        c.set_editor_property('area_class', area_class(info['nav_area']))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    return bp


# ---------------------------------------------------------------- shell holes
HOLES_SRC = 'D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/make_wall_holes_material.py'
HOLE_SETTINGS = dict(hole_radius_per_calibre_mm=0.4, max_hole_radius=40.0, min_calibre_mm=20)     # = BP_Scorch_Dest_DeadTree_Radixite
GRID_SETTINGS = dict(grid_axis=unreal.WallHoleGridAxis.NO_GRID, hole_centre_outset_share=0.0, area_per_debris_piece=300.0, max_pieces_per_hit=8,
                     min_hole_radius=8.0)
INNER = dict(inner_darken=0.75, inner_color=(0.14, 0.085, 0.05))


def holes_assets(meshes):
    ns = {}
    exec(open(HOLES_SRC).read(), ns)
    out = {}
    for s in SETS:
        mesh = next(m for k, m in meshes.items() if k.startswith(s) and m is not None)
        mi = ns['make_holes_instance']('%s/Materials/MI_RadTree_%s_Wood' % (HOME, s), HOME + '/Materials/Holes', mesh, grid_axis=None,
                                       two_sided=True, inner_tint=True, **INNER)
        masked, opaque = ns['check_mask_live'](mi.get_base_material())
        report.setdefault('holes', {})[s] = dict(instance=mi.get_path_name(), master=mi.get_base_material().get_path_name(), ps_masked=masked, ps_source=opaque)
        if masked == 0 and opaque == 0:
            # -nullrhi compiles no shaders, so both counts read 0: not a failure. rt_engine_test.py measures it in a
            # real-RHI editor (run3: masked 434 vs 315 pixel instructions).
            report['holes'][s]['mask_check'] = 'skipped under -nullrhi'
        elif masked - opaque < 10:
            failures.append('%s holes mask compiled away (%d vs %d instructions)' % (s, masked, opaque))
        debris = []
        for n in range(5):
            name = 'SM_RadTree_Debris_%s_%d' % (s, n)
            task = unreal.AssetImportTask()
            task.filename = '%sModel/FBX/%s.fbx' % (SRC, name)
            task.destination_path = HOME + '/Meshes/Debris'
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = True
            task.options = fbx_options()
            TOOLS.import_asset_tasks([task])
            d = unreal.load_asset('%s/Meshes/Debris/%s' % (HOME, name))
            if d is None:
                failures.append('debris import failed ' + name)
                continue
            ns_ = d.get_editor_property('nanite_settings')
            ns_.enabled = False
            d.set_editor_property('nanite_settings', ns_)
            d.set_material(0, mi)
            save(d)
            debris.append(d)
        out[s] = dict(mi=mi, debris=debris)
    return out


def add_holes(bp, key, holes):
    comps = components(bp)
    hc = comps.get('WallHoleDamage')
    if hc is None:
        root = SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
        params = unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.WallHoleDamageComponent, blueprint_context=bp)
        handle, fail = SDS.add_new_subobject(params)
        if not fail.is_empty():
            raise RuntimeError('%s: adding WallHoleDamage failed: %s' % (bp.get_name(), fail))
        SDS.rename_subobject(handle, unreal.Text('WallHoleDamage'))
        hc = components(bp).get('WallHoleDamage')
        if hc is None:
            raise RuntimeError(bp.get_name() + ': WallHoleDamage not found after adding')
    h = holes[key.split('_')[0]]
    cards = mats_cache[key.split('_')[0]]['cards']
    hc.set_editor_property('WallMeshComponentName', 'Tree')
    hc.set_editor_property('DamagedMaterials', [h['mi'], cards])      # slot 0 wood -> holes copy, slot 1 cards unchanged
    hc.set_editor_property('DebrisMeshes', h['debris'])
    hs = hc.get_editor_property('HoleSettings')
    for k, v in HOLE_SETTINGS.items():
        hs.set_editor_property(k, v)
    hc.set_editor_property('HoleSettings', hs)
    gs = hc.get_editor_property('GridSettings')
    for k, v in GRID_SETTINGS.items():
        gs.set_editor_property(k, v)
    hc.set_editor_property('GridSettings', gs)
    cs = hc.get_editor_property('CollapseSettings')
    cs.set_editor_property('collapse_into_chunks_on_death', False)      # keep the tree's own death (AWpoTree)
    hc.set_editor_property('CollapseSettings', cs)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)


mats_cache = {}


def readback(key):
    path = '%s/BP_RadTree_%s' % (HOME, key)
    bp = unreal.load_asset(path)
    if bp is None:
        return 'missing'
    cdo = unreal.get_default_object(bp.generated_class())
    d = dict(asset=path)
    for n in ('TankDestructionType', 'Health', 'TreeMesh'):
        try:
            d[n] = str(cdo.get_editor_property(n))[:160]
        except Exception:  # noqa: BLE001
            pass
    for n, c in components(bp).items():
        if isinstance(c, unreal.StaticMeshComponent):
            sm = c.get_editor_property('static_mesh')
            d[n] = sm.get_name() if sm else None
        if isinstance(c, unreal.NavModifierComponent):
            d['nav_' + n] = c.get_editor_property('area_class').get_name()
        if isinstance(c, unreal.WallHoleDamageComponent):
            d['holes'] = dict(mesh=str(c.get_editor_property('WallMeshComponentName')),
                              damaged=[m.get_name() if m else None for m in c.get_editor_property('DamagedMaterials')],
                              debris=len(c.get_editor_property('DebrisMeshes')),
                              grid=str(c.get_editor_property('GridSettings').get_editor_property('grid_axis')))
    return d


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('-')]
    pieces = json.load(open(SRC + 'RadixiteTrees_pieces.json'))['pieces']
    keys = [a for a in args if a in pieces] or list(pieces)
    mats = materials()
    mats_cache.update(mats)
    if 'mat' not in args:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
        meshes = {}
        try:
            for key in keys:
                meshes[key] = import_mesh(key, pieces[key], mats)
        finally:
            unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
        if 'nobp' not in args:
            all_meshes = {k: (meshes.get(k) or unreal.load_asset('%s/Meshes/%s' % (HOME, pieces[k]['mesh']))) for k in pieces}
            holes = holes_assets(all_meshes)
            for key in keys:
                if meshes.get(key) is None:
                    continue
                try:
                    bp = make_tree(key, pieces[key], meshes[key])
                    add_holes(bp, key, holes)
                    report['blueprints'][key] = readback(key)
                except Exception as exc:  # noqa: BLE001
                    failures.append('%s blueprint: %r' % (key, exc))
    with open(REPORT, 'w') as f:
        json.dump(report, f, indent=1, default=str)
    log('done: %d meshes, %d blueprints, %d failures' % (len(report['meshes']), len(report['blueprints']), len(failures)))
    for line in failures:
        unreal.log_warning('RADTREES failure: ' + line)


main()
