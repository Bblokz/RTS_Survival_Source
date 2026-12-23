"""Ger_FrankfurtOder round 1+ apply (throwaway editor, fo_run.sh): imports the Blender kit, rewrites the landscape
heights + paint, replaces the dressing with Saved/TramMap/<tag>/dress.json, adds the horizon skirt, rebuilds the
navmesh and saves the map (forced) once the build is idle. Env: FO_TAG (default r1), FO_STEPS (comma list, default
all: kit,mat,land,clear,look,dress,skirt,sky,save). Runs with FO_NULLRHI=1 (no GPU).

Kept from create_level.py: the template actors, FO_Landscape (heights / paint rewritten), the RVT volumes, the
Marienkirche, FO_Oder (resized), the layout notes and the two resources (both re-seated on the new ground).
"""
import json
import math
import os
from pathlib import Path

import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
TAG = os.environ.get('FO_TAG', 'r1')
STEPS = os.environ.get('FO_STEPS', 'kit,mat,land,clear,look,dress,skirt,sky,save').split(',')
SAVED = ROOT / 'Saved/TramMap' / TAG
MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder'
KIT_FBX = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/FrankfurtOder/Model/'
KIT_HOME = '/Game/RTS_Survival/Blueprints/Environment/Frankfurt/Meshes'
RUIN_MAT = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/'
SLOT_MATS = {'M_BerlinRuin_Wall': RUIN_MAT + 'MI_BerlinRuin_Wall', 'M_BerlinRuin_Rubble': RUIN_MAT + 'MI_BerlinRuin_Rubble',
             'MAT_Steel': '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/'
                          'M_BF_Crane_WornSteel',
             'MAT_Concrete': '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/MI_Berlin_Ruin_Concrete',
             'MAT_Roof': '/Game/MilitaryAirport/Materials/Tileable/MI_CorrugatedPanel',
             'MAT_Road': '/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/MI_GroundPath_BerlinSett',
             'MAT_SettJunction': '/Game/RTS_Survival/Blueprints/Environment/Frankfurt/Junction/MI_FO_SettJunction'}
JN_TEX_SRC = 'D:/Blender/BlenderProjects/BlenderTanks/GroundPath/out_settjunction/'
JN_HOME = '/Game/RTS_Survival/Blueprints/Environment/Frankfurt/Junction'
ROAD_MASTER = '/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/Road/M_GroundPath_Road'
FO_MAT = '/Game/RTS_Survival/Blueprints/Environment/Frankfurt/Materials/'       # round 11: map-local instances
LANDSCAPE_MI = FO_MAT + 'MI_FO_Landscape'
FOOT_MAT = FO_MAT + 'MI_FO_RuinFoot'
FOOT_TINTS = ((0.95, 0.95, 0.95, 0.80, 0.20), (0.85, 0.86, 0.87, 0.90, 0.35),
              (1.00, 0.97, 0.94, 0.60, 0.10), (0.80, 0.81, 0.82, 0.90, 0.30))
LAMP_MAT = '/Game/RTS_Survival/Blueprints/Environment/IntroMission/LandingField/MI_LandingField_Lamp_'
WIRE = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Ambient/Dressing/SM_BerlinAmb_WireSpan_B'
SKIRT_PARENT = '/Game/RTS_Survival/Materials/ground/Landscape/Berlin/MI_Berlin_HorizonSkirt_Film'      # round 11
SKIRT_MI = '/Game/RTS_Survival/Blueprints/Environment/Frankfurt/MI_FO_HorizonSkirt'
OLD_FOLDERS = ('Frankfurt/Blocks', 'Frankfurt/Depot', 'Frankfurt/Bridge', 'Frankfurt/Rail', 'Frankfurt/Detail',
               'Frankfurt/Gardens', 'Frankfurt/RuinDecals', 'Frankfurt/R1')
FOLDER = 'Frankfurt/R1/'
V, R = u.Vector, u.Rotator
REPORT = {}
PROBLEMS = []


def log(msg):
    u.log_warning('FO_APPLY ' + msg)


def sub():
    return u.get_editor_subsystem(u.EditorActorSubsystem)


def world():
    return u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()


def actors():
    return sub().get_all_level_actors()


def spawn(cls, loc, rot=None):
    """MissionMapTestLibrary instead of EditorActorSubsystem: the latter divides by zero in a -nullrhi editor. It may
    nudge the actor out of a collision, so the transform is set again"""
    rot = R(0.0, 0.0, 0.0) if rot is None else rot
    a = u.MissionMapTestLibrary.map_test_spawn_actor(world(), cls, loc, rot)
    if a is None:
        PROBLEMS.append('spawn failed %s' % cls)
        return None
    a.set_actor_location(loc, False, True)
    a.set_actor_rotation(rot, True)
    return a


_ASSETS = {}


def asset(path):
    if path not in _ASSETS:
        _ASSETS[path] = u.load_asset(path)
        if _ASSETS[path] is None:
            log('MISSING ' + path)
            PROBLEMS.append('missing ' + path)
    return _ASSETS[path]


# ------------------------------------------------------------------------------------------------ kit
def junction_material():
    """MI_FO_SettJunction: the road master with the arc-sett atlas (gen_sett_junction.py) and every scalar / vector
    override of MI_GroundPath_BerlinSett, so the junction plates shade like the lanes they join"""
    mel = u.MaterialEditingLibrary
    tasks = []
    for suf in ('BC', 'N', 'M'):
        t = u.AssetImportTask()
        t.filename = JN_TEX_SRC + 'T_FO_SettJunction_%s.png' % suf
        t.destination_path = JN_HOME
        t.destination_name = 'T_FO_SettJunction_' + suf
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append(t)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    TC, TG = u.TextureCompressionSettings, u.TextureGroup
    tex = {}
    for suf, comp, srgb, group in (('BC', TC.TC_DEFAULT, True, TG.TEXTUREGROUP_WORLD),
                                   ('N', TC.TC_NORMALMAP, False, TG.TEXTUREGROUP_WORLD_NORMAL_MAP),
                                   ('M', TC.TC_MASKS, False, TG.TEXTUREGROUP_WORLD)):
        t = u.load_asset('%s/T_FO_SettJunction_%s' % (JN_HOME, suf))
        if t is None:
            PROBLEMS.append('junction texture missing ' + suf)
            return
        t.set_editor_property('compression_settings', comp)
        t.set_editor_property('srgb', srgb)
        t.set_editor_property('lod_group', group)
        t.set_editor_property('never_stream', True)      # 3 x 2048^2 for 46 plates: keep the setts sharp
        u.EditorAssetLibrary.save_loaded_asset(t, False)
        tex[suf] = t
    path = JN_HOME + '/MI_FO_SettJunction'
    mi = u.load_asset(path)
    if mi is None:
        mi = u.AssetToolsHelpers.get_asset_tools().create_asset('MI_FO_SettJunction', JN_HOME,
                                                                u.MaterialInstanceConstant,
                                                                u.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', u.load_asset(ROAD_MASTER))
    src = u.load_asset(SLOT_MATS['MAT_Road'])
    copied = []
    for nm in mel.get_scalar_parameter_names(src):
        mel.set_material_instance_scalar_parameter_value(mi, nm, mel.get_material_instance_scalar_parameter_value(src, nm))
        copied.append(str(nm))
    for nm in mel.get_vector_parameter_names(src):
        mel.set_material_instance_vector_parameter_value(mi, nm, mel.get_material_instance_vector_parameter_value(src, nm))
        copied.append(str(nm))
    for pname, suf in (('RoadColor', 'BC'), ('RoadNormal', 'N'), ('RoadMasks', 'M')):
        mel.set_material_instance_texture_parameter_value(mi, pname, tex[suf])
    mel.update_material_instance(mi)
    ok = u.EditorAssetLibrary.save_loaded_asset(mi, False)
    REPORT['junction_material'] = dict(saved=ok, copied=copied)
    _ASSETS.pop(path, None)


def step_kit():
    junction_material()
    info = json.loads(open(KIT_FBX + 'kit.json').read())
    u.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    out = {}
    for name in info:
        ui = u.FbxImportUI()
        ui.set_editor_property('import_mesh', True)
        ui.set_editor_property('import_as_skeletal', False)
        ui.set_editor_property('import_materials', False)
        ui.set_editor_property('import_textures', False)
        ui.set_editor_property('import_animations', False)
        ui.set_editor_property('mesh_type_to_import', u.FBXImportType.FBXIT_STATIC_MESH)
        data = ui.get_editor_property('static_mesh_import_data')
        data.set_editor_property('combine_meshes', True)
        data.set_editor_property('auto_generate_collision', False)
        data.set_editor_property('one_convex_hull_per_ucx', True)
        data.set_editor_property('generate_lightmap_u_vs', False)
        data.set_editor_property('normal_import_method', u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        data.set_editor_property('vertex_color_import_option', u.VertexColorImportOption.REPLACE)
        task = u.AssetImportTask()
        task.filename = KIT_FBX + 'FBX/' + name + '.fbx'
        task.destination_path = KIT_HOME
        task.destination_name = name
        task.automated = True
        task.save = False
        task.replace_existing = True
        task.options = ui
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        mesh = u.load_asset(KIT_HOME + '/' + name)
        if mesh is None:
            log('kit import failed ' + name)
            continue
        mats = mesh.get_editor_property('static_materials')
        for i, m in enumerate(mats):
            slot = str(m.get_editor_property('material_slot_name'))
            target = next((v for k, v in SLOT_MATS.items() if slot.startswith(k)), None)
            if target:
                mesh.set_material(i, u.load_asset(target))
            else:
                PROBLEMS.append('unmapped slot %s on %s' % (slot, name))
        body = mesh.get_editor_property('body_setup')
        hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
        mesh.modify()
        ok = u.EditorAssetLibrary.save_asset(KIT_HOME + '/' + name, only_if_is_dirty=False)
        box = mesh.get_bounding_box()
        out[name] = dict(hulls=hulls, kit_hulls=info[name]['hulls'], saved=ok,
                         slots=[str(m.get_editor_property('material_slot_name')) for m in mats],
                         z=[round(box.min.z), round(box.max.z)])
        _ASSETS.pop(KIT_HOME + '/' + name, None)
    REPORT['kit'] = out
    PROBLEMS.extend('hull mismatch ' + k for k, v in out.items() if v['hulls'] != v['kit_hulls'])
    PROBLEMS.extend('kit not saved ' + k for k, v in out.items() if not v['saved'])
    log('kit %d meshes; hull mismatches %s' % (len(out), [k for k, v in out.items() if v['hulls'] != v['kit_hulls']]))


# ------------------------------------------------------------------------------------------------ landscape
def landscape():
    lands = [a for a in actors() if isinstance(a, u.Landscape)]
    assert len(lands) == 1, len(lands)
    return lands[0]


def step_land():
    lay = json.loads((SAVED / 'layout.json').read_text())
    land = landscape()
    grid = u.RTSShortsLandscapeLibrary.get_landscape_grid_info(land)
    gx0, gy0, gx1, gy1, cq = [int(v) for v in grid.split()]
    nx, ny = lay['landscape']['verts_x'], lay['landscape']['verts_y']
    assert (gx1 - gx0 + 1, gy1 - gy0 + 1) == (nx, ny), (grid, nx, ny)
    tl = land.get_editor_property('target_layers')
    by = {str(k): tl[k].get_editor_property('layer_info_obj') for k in tl.keys()}
    names = lay['layers']
    infos = [by[n] for n in names]
    ok = u.RTSShortsLandscapeLibrary.import_landscape_region(land, gx0, gy0, gx1, gy1, lay['files']['height'], infos,
                                                             [lay['files']['layers'][n] for n in names])
    loc = land.get_actor_location()
    REPORT['land'] = dict(grid=grid, ok=ok, loc=[loc.x, loc.y, loc.z], scale=str(land.get_actor_scale3d()))
    log('land import %s grid %s' % (ok, grid))
    if not ok:
        raise RuntimeError('landscape import failed')
    sc = land.get_actor_scale3d()
    if abs(loc.z) > 1 or abs(sc.z - 100.0) > 0.01 or abs(sc.x - 100.0) > 0.01:
        PROBLEMS.append('landscape transform %s %s' % (loc, sc))
    # exact round trip of the heights (same file convention both ways); orientation is checked by traces in step_clear
    back = str(SAVED / 'roundtrip.r16')
    u.RTSShortsLandscapeLibrary.export_landscape_region(land, gx0, gy0, gx1, gy1, back, [], [])
    a, b = open(lay['files']['height'], 'rb').read(), open(back, 'rb').read()
    diff = sum(1 for k in range(0, len(a), 2) if a[k:k + 2] != b[k:k + 2]) if len(a) == len(b) else -1
    REPORT['roundtrip_diff_verts'] = diff
    if diff != 0:
        PROBLEMS.append('height round trip differs in %d verts' % diff)


def probes():
    """orientation probes (plateau points whose transposes lie in the low town), traced once the frames have run"""
    lay = json.loads((SAVED / 'layout.json').read_text())
    REPORT['probes'] = []
    # round 10: the 30 km sky dome encloses the trace start; ignore it (round 9's apply never saved because of it)
    ignore = [a for a in actors() if a.get_actor_label().startswith('FO_SKY_')]
    for x, y in ((1500.0, -33000.0), (-15000.0, -35000.0), (18000.0, -38000.0), (-3000.0, 12000.0)):
        want = height_at(lay, x, y)
        hit = u.SystemLibrary.line_trace_single(world(), V(x, y, 20000.0), V(x, y, -20000.0),
                                                u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore, u.DrawDebugTrace.NONE, True)
        t = hit.to_tuple() if hit is not None else None
        got = t[4].z if t else None
        actor = t[9].get_class().get_name() if t and t[9] else None
        REPORT['probes'].append([x, y, round(want, 1), got, actor])
        if actor and 'Landscape' in actor and abs(got - want) > 40.0:
            PROBLEMS.append('height probe %d,%d want %.0f got %.0f' % (x, y, want, got))
    if not any(p[4] and 'Landscape' in p[4] for p in REPORT['probes']):
        PROBLEMS.append('no probe hit the landscape %s' % REPORT['probes'])


# ------------------------------------------------------------------------------------------------ clear
def step_clear():
    n = 0
    for a in actors():
        folder = str(a.get_folder_path())
        lab = a.get_actor_label()
        if folder.startswith(OLD_FOLDERS) or lab.startswith(('FO_R1_', 'FO_SKIRT_', 'FO_SKY_')):
            sub().destroy_actor(a)
            n += 1
    REPORT['cleared'] = n
    log('cleared %d' % n)



# ------------------------------------------------------------------------------------------------ dress
def spawn_obj(path, loc, rot):
    obj = asset(path)
    if obj is None:
        return None
    return spawn(obj.generated_class(), loc, rot)


def instance_actor(label, folder, mesh, transforms, collision, material=None, cpd=None):
    actor = spawn(u.Actor, V(0.0, 0.0, 0.0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    sds = u.get_engine_subsystem(u.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    handle, _ = sds.add_new_subobject(u.AddNewSubobjectParams(parent_handle=root,
                                                              new_class=u.HierarchicalInstancedStaticMeshComponent))
    comp = u.SubobjectDataBlueprintFunctionLibrary.get_object(u.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
    comp.set_static_mesh(mesh)
    comp.set_mobility(u.ComponentMobility.STATIC)
    if material is not None:
        comp.set_material(0, material)
    if not collision:
        comp.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property('can_ever_affect_navigation', False)
    if cpd is not None:
        for i, v in enumerate(cpd):
            comp.set_default_custom_primitive_data_float(i, float(v))
    comp.add_instances(transforms, False, True)
    return actor


def set_cpd_actor(a, cpd):
    comp = a.get_component_by_class(u.StaticMeshComponent)
    if comp is not None:
        comp.set_default_custom_primitive_data_vector4(0, u.Vector4(*cpd[:4]))


def quiet(comp):
    if isinstance(comp, u.PrimitiveComponent):
        comp.set_collision_profile_name('NoCollision')
        comp.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property('generate_overlap_events', False)
        comp.set_editor_property('cast_shadow', False)
    comp.set_editor_property('can_ever_affect_navigation', False)


def spline_points(spline, pts, closed):
    spline.clear_spline_points(False)
    for p in pts:
        spline.add_spline_point(V(*p), u.SplineCoordinateSpace.LOCAL, False)
    for i in range(len(pts)):
        spline.set_spline_point_type(i, u.SplinePointType.LINEAR, False)
    spline.set_closed_loop(closed, False)
    spline.update_spline()
    spline.set_editor_property('spline_has_been_edited', True)


FENCE_BP = '/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/BP_DestSpline_FarmFence'
GIFT = '/Game/RTS_Survival/Blueprints/Environment/GroundFoliage/Giftschimmer/Meshes/SM_GF_Gift_'
GIFT_LOOK = {'Fireweed': (True, 9000, 12000), 'Mugwort': (True, 9000, 12000), 'Grass': (False, 7000, 9000),
             'Rosette': (False, 7000, 9000)}


def step_round11(D, rep):
    """round 11 (fo_detail.py): crushable fences and scrub fields, smoke / crows / litter, radixite weeds"""
    short = []
    for k, pts in enumerate(D.get('fences', [])):
        p0 = pts[0]
        a = spawn_obj(FENCE_BP, V(*p0), R(0.0, 0.0, 0.0))
        a.set_actor_label('FO_R1_Fence_%02d' % k)
        a.set_folder_path(FOLDER + 'Detail/Fences')
        spline_points(a.get_component_by_class(u.SplineComponent), [[p[i] - p0[i] for i in range(3)] for p in pts], False)
        a.set_editor_property('piece_health', a.get_editor_property('piece_health'))        # reruns the construction
        n = len(a.get_components_by_class(u.SplineMeshComponent))
        if n < len(pts) - 1:
            short.append([k, n, len(pts) - 1])
    rep['fences'] = dict(count=len(D.get('fences', [])), short=short)
    plants = []
    for k, e in enumerate(D.get('scrub', [])):
        a = spawn_obj(e['bp'], V(e['x'], e['y'], e['z']), R(0.0, 0.0, 0.0))
        a.set_actor_label('FO_R1_Scrub_%02d' % k)
        a.set_folder_path(FOLDER + 'Detail/Scrub')
        spline_points(a.get_editor_property('field_outline'), [[x - e['x'], y - e['y'], 0.0] for x, y in e['poly']], True)
        lay = a.get_editor_property('layout')
        lay.set_editor_property('random_seed', e['seed'])
        a.set_editor_property('layout', lay)
        if 'DryGrass' in e['bp']:
            a.set_editor_property('material_override', asset(FO_MAT + 'MI_FO_DryGrass'))        # reruns the construction
        plants.append(sum(c.get_instance_count() for c in a.get_components_by_class(u.InstancedStaticMeshComponent)))
    rep['scrub_plants'] = plants
    for k, e in enumerate(D.get('fx', [])):
        loc, rot = V(e['x'], e['y'], e['z']), R(0.0, 0.0, e['yaw'])
        if e['kind'] == 'crows':
            a = spawn_obj(e['asset'], loc, rot)
            # as in ambient_place.py: a small slow circle, low enough to stay under the game camera
            el = a.get_editor_property('ellipse')
            el.set_editor_property('semi_axis_x', 1700.0)
            el.set_editor_property('semi_axis_y', 1150.0)
            a.set_editor_property('ellipse', el)
            fl = a.get_editor_property('flight_settings')
            for key, val in (('bird_count', 7), ('flight_height', 1500.0), ('height_spread', 200.0), ('speed', 820.0)):
                fl.set_editor_property(key, val)
            a.set_editor_property('flight_settings', fl)
        else:
            a = spawn(u.NiagaraActor, loc, rot)
            c = a.get_component_by_class(u.NiagaraComponent)
            c.set_asset(asset(e['asset']))
            quiet(c)
            if c.get_asset() is None:
                PROBLEMS.append('niagara asset not set %s' % e['asset'])
        a.set_actor_label('FO_R1_FX_%s_%02d' % (e['kind'], k))
        a.set_folder_path(FOLDER + 'Detail/FX')
    rep['fx'] = len(D.get('fx', []))
    for role, items in D.get('foliage', {}).items():
        a = instance_actor('FO_R1_Gift_' + role, FOLDER + 'Detail/Giftschimmer', asset(GIFT + role),
                           [u.Transform(V(x, y, z), R(roll=0.0, pitch=0.0, yaw=ya), V(s, s, s)) for x, y, z, ya, s in items],
                           False)
        c = a.get_component_by_class(u.HierarchicalInstancedStaticMeshComponent)
        shadow, c0, c1 = GIFT_LOOK[role]
        c.set_editor_property('cast_shadow', shadow)
        c.set_editor_property('instance_start_cull_distance', c0)
        c.set_editor_property('instance_end_cull_distance', c1)
        c.set_editor_property('affect_distance_field_lighting', False)
    rep['gift'] = {k: len(v) for k, v in D.get('foliage', {}).items()}


# ------------------------------------------------------------------------------------------------ round 11 look
RUBBLE = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/'
FOOTPRINT = '/Game/RTS_Survival/Materials/Decals/Footprint/MI_RTS_FootprintDecal_'
FILM = '/Game/RTS_Survival/Materials/ground/Landscape/Berlin/MI_RTS_Landscape_Berlin_Film'
TRACK_MI = '/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/MI_GroundPath_BerlinTrack'
# the shared decals were painted for the old, 2-3x brighter ground: the pale ones come down furthest
RUBBLE_TONE = {4: (0.42, 0.35), 12: (0.50, 0.45), 11: (0.50, 0.45), 14: (0.50, 0.40), 10: (0.60, 0.40), 5: (0.60, 0.40),
               15: (0.60, 0.40), 8: (0.90, 0.10), 9: (0.90, 0.10)}


DRY_GRASS = '/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/DryScrub/MI_DryScrub_FeralGrass'


def child(name, parent, scalars=None, vectors=None):
    mel = u.MaterialEditingLibrary
    path = FO_MAT + name
    mi = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        mi = u.AssetToolsHelpers.get_asset_tools().create_asset(name, FO_MAT.rstrip('/'), u.MaterialInstanceConstant,
                                                                u.MaterialInstanceConstantFactoryNew())
    src = u.load_asset(parent)
    if src is None or mi is None:
        PROBLEMS.append('material %s / parent %s' % (name, parent))
        return
    mel.set_material_instance_parent(mi, src)
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
        if abs(mel.get_material_instance_scalar_parameter_value(mi, k) - v) > 1e-3:
            PROBLEMS.append('%s.%s not set' % (name, k))
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, u.LinearColor(*v, 1.0))
        if abs(mel.get_material_instance_vector_parameter_value(mi, k).r - v[0]) > 1e-3:
            PROBLEMS.append('%s.%s not set' % (name, k))
    mel.update_material_instance(mi)
    if not u.EditorAssetLibrary.save_loaded_asset(mi, False):
        PROBLEMS.append('not saved ' + name)
    REPORT.setdefault('materials', []).append(name)


def step_mat():
    """map-local instances only (no shared master or instance is edited, no graph is built)"""
    child('MI_FO_Landscape', FILM)
    for p in u.EditorAssetLibrary.list_assets(RUBBLE.rstrip('/'), recursive=False):
        n = p.split('/')[-1].split('.')[0]
        if not n.startswith('MI_BerlinRubbleDecal_'):
            continue
        k = int(n.split('_')[2])
        t, des = RUBBLE_TONE.get(k, (0.70, 0.30))
        child('MI_FO_Rubble_' + n[len('MI_BerlinRubbleDecal_'):], RUBBLE + n, dict(Desaturate=des),
              dict(BedTint=(t, t * 0.985, t * 0.965), PieceTint=(t * 1.08, t * 1.06, t * 1.04)))
    for cell in ('A0_FoundationSlab', 'A3_PavedYard', 'B0_WallBaseSoot', 'B1_FloorPlanTrace', 'B2_BrokenBurntSlab',
                 'B3_GritApron'):
        child('MI_FO_Foot_' + cell, FOOTPRINT + cell, dict(Desaturate=0.7), dict(BedTint=(0.72, 0.71, 0.70),
                                                                              PieceTint=(0.78, 0.77, 0.76)))
    child('MI_FO_RuinFoot', RUIN_MAT + 'MI_BerlinRuin_Rubble_Foot', None, dict(RuinRubbleColor=(0.58, 0.57, 0.555)))
    child('MI_FO_DryGrass', DRY_GRASS, None, dict(InstanceTintLow=(0.20, 0.22, 0.33), InstanceTintHigh=(0.31, 0.34, 0.50),
                                                  FieldPatchTint=(0.62, 0.62, 0.62)))      # was glowing yellow on the Film ground
    tex = lane_textures()
    child('MI_FO_LaneTrack', TRACK_MI, dict(DustAmount=0.15, DampAmount=0.7), dict(DustTint=(0.8, 0.77, 0.73)))
    child('MI_FO_LaneSett', SLOT_MATS['MAT_Road'])
    mel = u.MaterialEditingLibrary
    for path, t in ((FO_MAT + 'MI_FO_LaneTrack', 'T_FO_LaneTrack_BC'), (FO_MAT + 'MI_FO_LaneSett', 'T_FO_LaneSett_BC'),
                    (SLOT_MATS['MAT_SettJunction'], 'T_FO_SettJunctionGraded_BC')):
        mi = u.load_asset(path)
        mel.set_material_instance_texture_parameter_value(mi, 'RoadColor', tex[t])      # returns False under -nullrhi
        if mel.get_material_instance_texture_parameter_value(mi, 'RoadColor') != tex[t]:
            PROBLEMS.append('RoadColor not set on ' + path)
        mel.update_material_instance(mi)
        u.EditorAssetLibrary.save_loaded_asset(mi, False)


def lane_textures():
    """the paving colours graded to the Film ground (fo_grade.py), as map-local textures"""
    names = ('T_FO_LaneSett_BC', 'T_FO_LaneTrack_BC', 'T_FO_SettJunctionGraded_BC')
    tasks = []
    for n in names:
        t = u.AssetImportTask()
        t.filename = str(ROOT / 'Saved/TramMap/r11/tex' / (n + '.png'))
        t.destination_path = FO_MAT.rstrip('/')
        t.destination_name = n
        t.replace_existing = t.automated = True
        t.save = False
        tasks.append(t)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    out = {}
    for n in names:
        t = out[n] = u.load_asset(FO_MAT + n)
        t.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_DEFAULT)
        t.set_editor_property('srgb', True)
        t.set_editor_property('lod_group', u.TextureGroup.TEXTUREGROUP_WORLD)
        t.set_editor_property('never_stream', True)      # as the ungraded ones: streamed, the spline lanes stay blurred
        u.EditorAssetLibrary.save_loaded_asset(t, False)
    return out


def step_look():
    """the Berlin Film ground on this map's landscape"""
    land = [a for a in actors() if a.get_class().get_name() == 'Landscape']
    if len(land) != 1:
        PROBLEMS.append('landscapes %d' % len(land))
        return
    mi = asset(LANDSCAPE_MI)
    land[0].set_editor_property('landscape_material', mi)
    got = land[0].get_editor_property('landscape_material')
    if got != mi:
        PROBLEMS.append('landscape material not set')
    REPORT['look'] = dict(material=got.get_path_name(), nanite=bool(land[0].get_editor_property('enable_nanite')))


def step_dress():
    D = json.loads((SAVED / 'dress.json').read_text())
    rep = {}
    # lanes
    for ln in D['lanes']:
        p0 = ln['points'][0]
        a = spawn_obj(ln['bp'], V(*p0), R(0, 0, 0))
        if a is None:
            continue
        a.set_actor_label('FO_R1_Lane_' + ln['name'])
        a.set_folder_path(FOLDER + 'Lanes')
        a.tags = [u.Name('PCG_NoStonesPath')]
        spline = a.get_component_by_class(u.SplineComponent)
        spline.set_spline_points([V(*p) for p in ln['points']], u.SplineCoordinateSpace.WORLD, True)
        spline.set_editor_property('spline_has_been_edited', True)
        a.set_editor_property('GroundOffset', float(ln['offset']))
        a.set_editor_property('PathMaterial', asset(FO_MAT + ('MI_FO_LaneTrack' if 'BerlinTrack' in ln['bp'] else 'MI_FO_LaneSett')))
        a.set_editor_property('PathWidth', ln['width'] + 1.0)
        a.set_editor_property('PathWidth', ln['width'])
    rep['lanes'] = len(D['lanes'])
    # blueprints
    nb = 0
    for k, e in enumerate(D['bps']):
        a = spawn_obj(e['bp'], V(e['x'], e['y'], e['z']), R(0.0, 0.0, e['yaw']))
        if a is None:
            continue
        a.set_actor_location(V(e['x'], e['y'], e['z']), False, True)
        a.set_actor_rotation(R(0.0, 0.0, e['yaw']), True)
        if 'scale' in e:
            a.set_actor_scale3d(V(*e['scale']))
        a.set_actor_label('FO_R1_%s_%04d' % (e['bp'].split('/')[-1].replace('BP_', ''), k))
        a.set_folder_path(FOLDER + e['group'])
        if 'cpd' in e:
            set_cpd_actor(a, e['cpd'])
        if 'paint' in e:                      # OldCar: the construction script writes the paint from these
            a.set_editor_property('RandomPaint', False)
            a.set_editor_property('Paint', u.LinearColor(*e['paint'], 1.0))
            a.set_editor_property('Wear', float(e['wear']))
        nb += 1
    rep['bps'] = nb
    # instanced meshes
    ni = 0
    for key, items in D['ism'].items():
        path, group, col = key.split('|')
        mesh = asset(path)
        if mesh is None:
            continue
        tfs = [u.Transform(V(x, y, z), R(roll=ro, pitch=pi, yaw=ya), V(sx, sy, sz))
               for x, y, z, pi, ya, ro, sx, sy, sz in items]
        material, cpd = None, None
        if group.startswith('Feet_'):
            material = asset(FOOT_MAT)
            cpd = FOOT_TINTS[int(group.split('_')[1])]
        instance_actor('FO_R1_ISM_%s_%s' % (group.replace('/', '_'), path.split('/')[-1]), FOLDER + 'ISM/' + group,
                       mesh, tfs, col == '1', material, cpd)
        ni += len(tfs)
    rep['instances'] = ni
    # rails
    track = asset('/Game/RTS_Survival/Meshes/Civilian/Rails/SM_RTS_Railway_Track_01')
    box = track.get_bounding_box()
    size = box.max - box.min
    center = (box.min + box.max) * 0.5
    along_x = size.x > size.y
    np_ = 0
    for r in D['rails']:
        panels = []
        for x0, y0, z0, x1, y1, z1 in r['panels']:
            dx, dy = x1 - x0, y1 - y0
            ln = math.hypot(dx, dy)
            if ln < 1:
                continue
            yaw = math.atan2(dy, dx)
            pitch = math.degrees(math.atan2(z1 - z0, ln))
            scale = math.hypot(ln, z1 - z0) / max(size.x, size.y) * 1.012
            rot = R(0, pitch, math.degrees(yaw)) if along_x else R(-pitch, 0, math.degrees(yaw) - 90)
            sc = V(scale, 1, 1) if along_x else V(1, scale, 1)
            longitudinal = (center.x if along_x else center.y) * scale
            lateral = center.y if along_x else -center.x
            c = complex(longitudinal * math.cos(math.radians(pitch)), lateral) * complex(math.cos(yaw), math.sin(yaw))
            mx, my = (x0 + x1) / 2, (y0 + y1) / 2
            panels.append(u.Transform(V(mx - c.real, my - c.imag, (z0 + z1) / 2 - longitudinal * math.sin(math.radians(pitch))),
                                      rot, sc))
        instance_actor(r['label'], FOLDER + 'Rail', track, panels, False)
        np_ += len(panels)
    rep['rail_panels'] = np_
    # contact wires
    wire = asset(WIRE)
    tfs = []
    for (ax, ay, az), (cx, cy, cz) in D.get('wires', []):
        diff = complex(cx - ax, cy - ay)
        rot = R(math.degrees(math.atan2(cz - az, abs(diff))), 0, math.degrees(math.atan2(diff.imag, diff.real)) + 90)
        tfs.append(u.Transform(V(ax, ay, az), rot, V(1, math.hypot(abs(diff), cz - az) / 1000, 1)))
    if tfs:
        instance_actor('FO_R1_Catenary_Wires', FOLDER + 'Catenary', wire, tfs, False)
    rep['wires'] = len(tfs)
    # decals
    nd = 0
    for k, d in enumerate(D['decals']):
        mi = asset(d['mi'])
        if mi is None:
            continue
        a = spawn(u.DecalActor, V(d['x'], d['y'], d['z']),
                                         R(roll=d['yaw'] - 90.0, pitch=-90.0, yaw=0.0))
        a.decal.set_decal_material(mi)
        a.decal.set_editor_property('decal_size', V(*d['size']))
        a.decal.set_editor_property('sort_order', int(d.get('sort', 0)))
        if 'fade' in d:
            a.decal.set_editor_property('fade_screen_size', float(d['fade']))
        if 'color' in d:
            a.decal.set_editor_property('decal_color', u.LinearColor(*d['color']))
        a.set_actor_label('FO_R1_Decal_%04d' % k)
        a.set_folder_path(FOLDER + 'Decals/' + d['group'])
        nd += 1
    rep['decals'] = nd
    # volumes (tank blockers)
    for k, v in enumerate(D['volumes']):
        a = spawn_obj(v['bp'], V(v['x'], v['y'], v['z']), R(0.0, 0.0, v['yaw']))
        if a is None:
            continue
        a.set_actor_scale3d(V(*v['scale']))
        # trap (Docs/Environment/BerlinGasometer.md): a blocker scaled in the session it spawned in keeps its
        # spawn-time ~2 m nav modifier through RebuildNavigation; toggling the box re-registers it at the new scale
        for box in a.get_components_by_class(u.BoxComponent):
            box.set_editor_property('can_ever_affect_navigation', False)
            box.set_editor_property('can_ever_affect_navigation', True)
        a.set_actor_label('FO_R1_HillTankBlocker_%02d' % k)
        a.set_folder_path(FOLDER + 'Nav')
    rep['volumes'] = len(D['volumes'])
    # static meshes (kit + props)
    nm = 0
    for k, m in enumerate(D['meshes']):
        mesh = asset(m['mesh'])
        if mesh is None:
            continue
        a = spawn(u.StaticMeshActor, V(m['x'], m['y'], m['z']),
                                         R(roll=m['roll'], pitch=m['pitch'], yaw=m['yaw']))
        c = a.static_mesh_component
        c.set_static_mesh(mesh)
        a.set_actor_scale3d(V(*m['scale']))
        if not m['collision']:
            c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
            c.set_editor_property('can_ever_affect_navigation', False)
        if m.get('cpd'):
            c.set_default_custom_primitive_data_vector4(0, u.Vector4(*m['cpd'][:4]))
        if m.get('shadow') is False:
            c.set_cast_shadow(False)
        a.set_actor_label('FO_R1_%s_%03d' % (m['mesh'].split('/')[-1], k))
        a.set_folder_path(FOLDER + m['group'])
        nm += 1
    rep['meshes'] = nm
    step_round11(D, rep)
    # lamps (landing field)
    for k, l in enumerate(D.get('lamps', [])):
        shape = asset('/Engine/BasicShapes/Sphere' if l.get('sphere') else '/Engine/BasicShapes/Cylinder')
        r_, h_ = (16.0, 16.0) if l.get('sphere') else (12.0, 10.0)
        a = spawn(u.StaticMeshActor, V(l['x'], l['y'], l['z'] + (0 if l.get('sphere') else h_ / 2)))
        c = a.static_mesh_component
        c.set_static_mesh(shape)
        c.set_material(0, asset(LAMP_MAT + l['colour']))
        c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        c.set_editor_property('can_ever_affect_navigation', False)
        c.set_cast_shadow(False)
        a.set_actor_scale3d(V(r_ / 50.0, r_ / 50.0, h_ / 100.0))
        for i, v in enumerate(l.get('blink', [])):
            c.set_custom_primitive_data_float(i, v)
        a.set_actor_label('FO_R1_Lamp_%03d' % k)
        a.set_folder_path(FOLDER + 'Forge/Lamps')
    rep['lamps'] = len(D.get('lamps', []))
    # water: one plane over the whole meandering channel (hidden under the banks)
    for a in actors():
        if a.get_actor_label() == 'FO_Oder':
            a.set_actor_location(V(0.0, 33700.0, -185.0), False, False)
            box = a.static_mesh_component.static_mesh.get_bounding_box()
            sx, sy = box.max.x - box.min.x, box.max.y - box.min.y
            a.set_actor_scale3d(V(100800.0 / sx, 13000.0 / sy, 1.0))
            rep['water'] = 'resized'
    # re-seat notes and resources on the new ground
    lay = json.loads((SAVED / 'layout.json').read_text())
    H = None
    reseat = 0
    for a in actors():
        folder = str(a.get_folder_path())
        if folder.startswith(('Frankfurt/Layout', 'Frankfurt/Resources')):
            p = a.get_actor_location()
            z = height_at(lay, p.x, p.y)
            a.set_actor_location(V(p.x, p.y, z + (250.0 if 'Layout' in folder else 0.0)), False, False)
            reseat += 1
    rep['reseated'] = reseat
    REPORT['dress'] = rep
    log('dress %s' % json.dumps(rep))


_H = {}


def height_at(lay, x, y):
    if 'h' not in _H:
        import array
        a = array.array('H')
        with open(lay['files']['height'], 'rb') as f:
            a.frombytes(f.read())
        _H['h'] = a
    nx, ny = lay['landscape']['verts_x'], lay['landscape']['verts_y']
    x0, y0 = lay['landscape']['corner']
    fi, fj = (x - x0) / 100.0, (y - y0) / 100.0
    i, j = max(0, min(nx - 2, int(fi))), max(0, min(ny - 2, int(fj)))
    tx, ty = fi - i, fj - j
    h = _H['h']
    v = lambda ii, jj: (h[jj * nx + ii] - 32768) / 1.28
    a = v(i, j) * (1 - tx) + v(i + 1, j) * tx
    b = v(i, j + 1) * (1 - tx) + v(i + 1, j + 1) * tx
    return a * (1 - ty) + b * ty


# ------------------------------------------------------------------------------------------------ skirt
def skirt_material():
    mi = u.load_asset(SKIRT_MI)
    if mi is None:
        tools = u.AssetToolsHelpers.get_asset_tools()
        mi = tools.create_asset('MI_FO_HorizonSkirt', SKIRT_MI.rsplit('/', 1)[0], u.MaterialInstanceConstant,
                                u.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property('parent', u.load_asset(SKIRT_PARENT))
    u.MaterialEditingLibrary.set_material_instance_parent(mi, u.load_asset(SKIRT_PARENT))      # round 11: Film ground
    u.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, 'RimHalfSize', 50400.0)
    u.MaterialEditingLibrary.update_material_instance(mi)
    u.EditorAssetLibrary.save_asset(SKIRT_MI, only_if_is_dirty=False)
    return mi


SKY_M = '/Game/RTS_Survival/Blueprints/Environment/Frankfurt/M_FO_HorizonSky'
SKY_HORIZON = (0.52, 0.49, 0.45)       # warm smoke haze at the horizon (blends into the skirt's far rubble)
SKY_ZENITH = (0.20, 0.20, 0.22)        # dark overcast overhead


def sky_material():
    """unlit two-sided gradient by view elevation: haze at and below the horizon, soot-grey overcast above"""
    m = u.load_asset(SKY_M)
    if m is not None and not os.environ.get('FO_SKY_REBUILD'):
        return m                        # never rebuild a material graph in an editor with a map open unless asked
    MEL = u.MaterialEditingLibrary
    if m is None:
        tools = u.AssetToolsHelpers.get_asset_tools()
        m = tools.create_asset('M_FO_HorizonSky', SKY_M.rsplit('/', 1)[0], u.Material, u.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    m.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided', True)
    m.set_editor_property('used_with_static_lighting', False)
    cam = MEL.create_material_expression(m, u.MaterialExpressionCameraVectorWS, -900, 0)
    mask = MEL.create_material_expression(m, u.MaterialExpressionComponentMask, -700, 0)
    mask.set_editor_property('r', False); mask.set_editor_property('g', False); mask.set_editor_property('b', True)
    MEL.connect_material_expressions(cam, '', mask, '')
    neg = MEL.create_material_expression(m, u.MaterialExpressionMultiply, -520, 0)
    neg.set_editor_property('const_b', -2.2)            # elevation sine -> 0 at the horizon, 1 at ~27 deg up
    MEL.connect_material_expressions(mask, '', neg, 'A')
    sat = MEL.create_material_expression(m, u.MaterialExpressionSaturate, -360, 0)
    MEL.connect_material_expressions(neg, '', sat, '')
    pw = MEL.create_material_expression(m, u.MaterialExpressionPower, -220, 0)
    pw.set_editor_property('const_exponent', 0.6)
    MEL.connect_material_expressions(sat, '', pw, 'Base')
    a_ = MEL.create_material_expression(m, u.MaterialExpressionVectorParameter, -360, -220)
    a_.set_editor_property('parameter_name', 'Horizon')
    a_.set_editor_property('default_value', u.LinearColor(*SKY_HORIZON, 1.0))
    b_ = MEL.create_material_expression(m, u.MaterialExpressionVectorParameter, -360, 220)
    b_.set_editor_property('parameter_name', 'Zenith')
    b_.set_editor_property('default_value', u.LinearColor(*SKY_ZENITH, 1.0))
    lerp = MEL.create_material_expression(m, u.MaterialExpressionLinearInterpolate, -60, 0)
    MEL.connect_material_expressions(a_, '', lerp, 'A')
    MEL.connect_material_expressions(b_, '', lerp, 'B')
    MEL.connect_material_expressions(pw, '', lerp, 'Alpha')
    gain = MEL.create_material_expression(m, u.MaterialExpressionScalarParameter, -60, 200)
    gain.set_editor_property('parameter_name', 'Brightness')
    gain.set_editor_property('default_value', float(os.environ.get('FO_SKY_GAIN', '1.0')))
    mul = MEL.create_material_expression(m, u.MaterialExpressionMultiply, 120, 0)
    MEL.connect_material_expressions(lerp, '', mul, 'A')
    MEL.connect_material_expressions(gain, '', mul, 'B')
    MEL.connect_material_property(mul, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    u.EditorAssetLibrary.save_asset(SKY_M, only_if_is_dirty=False)
    return m


def step_sky():
    """owner item 7 (round 9): low views showed black above the horizon (no SkyAtmosphere/fog: Ger_Berlin's lighting,
    owner rule). A 60 km unlit dome gives a smoky overcast instead; it casts nothing and is kept out of sky-light and
    reflection captures, so the lighting is unchanged."""
    m = sky_material()
    a = spawn(u.StaticMeshActor, V(0.0, 0.0, -2000.0), R(roll=0.0, pitch=0.0, yaw=0.0))
    c = a.static_mesh_component
    c.set_static_mesh(asset('/Engine/EngineMeshes/Sphere'))
    c.set_material(0, m)
    c.set_collision_profile_name('NoCollision')
    c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    c.set_editor_property('can_ever_affect_navigation', False)
    c.set_editor_property('cast_shadow', False)
    for prop in ('visible_in_reflection_captures', 'visible_in_real_time_sky_captures', 'visible_in_ray_tracing',
                 'affect_distance_field_lighting', 'affect_dynamic_indirect_lighting'):
        try:
            c.set_editor_property(prop, False)
        except Exception:  # noqa: BLE001
            pass
    c.set_editor_property('hidden_in_scene_capture', True)
    b = c.get_editor_property('static_mesh').get_bounds()
    r = max(b.box_extent.x, b.box_extent.y, b.box_extent.z)
    k = 3000000.0 / r
    a.set_actor_scale3d(V(k, k, k))
    a.set_actor_label('FO_SKY_Dome')
    a.set_folder_path('Frankfurt/Sky')
    REPORT['sky'] = dict(mesh_radius=r, scale=k)


def plane(label, cx, cy, cz, sx, sy, roll, mi):
    a = spawn(u.StaticMeshActor, V(cx, cy, cz), R(roll=roll, pitch=0.0, yaw=0.0))
    c = a.static_mesh_component
    c.set_static_mesh(asset('/Engine/BasicShapes/Plane'))
    c.set_material(0, mi)
    c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    c.set_editor_property('can_ever_affect_navigation', False)
    c.set_editor_property('cast_shadow', False)
    c.set_editor_property('hidden_in_scene_capture', True)
    a.set_actor_scale3d(V(sx / 100.0, sy / 100.0, 1.0))
    a.set_actor_label(label)
    a.set_folder_path('Frankfurt/Skirt')
    return a


def step_skirt():
    D = json.loads((SAVED / 'dress.json').read_text())
    S = D['skirt']
    mi = skirt_material()
    x0, y0, x1, y1 = S['rect']
    REACH, TUCK = 150000.0, 400.0
    n = 0
    # REACH is an absolute coordinate (skirt_ring_apply): each plane runs from its rim (tucked 4 m under) out to it
    plane('FO_SKIRT_W', 0.0, (y0 + TUCK - REACH) / 2.0, S['W'] - 3.0, 2 * REACH, (y0 + TUCK) + REACH, 0.0, mi)
    plane('FO_SKIRT_E', 0.0, (y1 - TUCK + REACH) / 2.0, S['E'] - 3.0, 2 * REACH, REACH - (y1 - TUCK), 0.0, mi)
    ky = S['knots_y']
    sign = None
    for name, xs in (('N', (x1 - TUCK, REACH)), ('S', (-REACH, x0 + TUCK))):
        zs = S[name]
        for k in range(len(ky) - 1):
            ya, yb, za, zb = ky[k], ky[k + 1], zs[k] - 3.0, zs[k + 1] - 3.0
            span = math.hypot(yb - ya, zb - za)
            ang = math.degrees(math.atan2(zb - za, yb - ya))
            a = plane('FO_SKIRT_%s_%02d' % (name, k), (xs[0] + xs[1]) / 2, (ya + yb) / 2, (za + zb) / 2,
                      xs[1] - xs[0], span + 6.0, ang if sign is None else sign * ang, mi)
            if sign is None:
                # which roll sign lifts +Y: check where the plane's +Y edge ended up
                p = a.get_actor_transform().transform_location(V(0.0, 50.0, 0.0))
                want = (za + zb) / 2 + (zb - za) / 2
                if abs(p.z - want) > abs(((za + zb) / 2 - (zb - za) / 2) - p.z) and abs(zb - za) > 1:
                    sign = -1.0
                    a.set_actor_rotation(R(roll=-ang, pitch=0.0, yaw=0.0), False)
                elif abs(zb - za) > 1:
                    sign = 1.0
            n += 1
    REPORT['skirt'] = dict(planes=n + 2, roll_sign=sign)
    log('skirt %d planes, roll sign %s' % (n + 2, sign))


# ------------------------------------------------------------------------------------------------ save
STATE = {'n': 0}


def tick(dt):
    if STATE.get('finished'):
        return
    try:
        STATE['n'] += 1
        n = STATE['n']
        if n == 20:
            u.SystemLibrary.execute_console_command(None, 'RebuildNavigation')
        if n < 120:
            return
        # the build can report idle for a few frames before its tasks start: require 60 quiet frames in a row
        if u.NavigationSystemV1.is_navigation_being_built(world()):
            STATE['quiet'] = 0
        else:
            STATE['quiet'] = STATE.get('quiet', 0) + 1
        if STATE['quiet'] < 60 and n < 30000:
            return
        REPORT['nav_ticks'] = n
        STATE['finished'] = True          # save_packages pumps slate ticks: no re-entry from here on
        probes()
        REPORT['problems'] = PROBLEMS
        if PROBLEMS:
            log('NOT SAVED, problems: %s' % PROBLEMS[:20])
        if 'save' in STEPS and not STATE.get('saved') and not PROBLEMS:
            pkg = u.find_package(MAP)
            ok = u.EditorLoadingAndSavingUtils.save_packages([pkg], False)
            STATE['saved'] = True
            path = ROOT / 'Content/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder.umap'
            REPORT['save'] = dict(ok=ok, size=os.path.getsize(path), mtime=os.path.getmtime(path), ticks=n)
            log('saved %s' % REPORT['save'])
        STATE['finished'] = True
        (SAVED / 'apply_report.json').write_text(json.dumps(REPORT, indent=1, default=str))
        u.unregister_slate_post_tick_callback(STATE['handle'])
        u.EditorPythonScripting.set_keep_python_script_alive(False)
        u.SystemLibrary.quit_editor()
    except Exception as ex:
        log('tick error %s' % ex)
        u.unregister_slate_post_tick_callback(STATE['handle'])
        u.EditorPythonScripting.set_keep_python_script_alive(False)
        raise


def main():
    path = ROOT / 'Content/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder.umap'
    want = int(os.environ.get('FO_EXPECT_SIZE', '0'))
    if want and os.path.getsize(path) != want:
        log('ABORT: map changed on disk (%d != %d)' % (os.path.getsize(path), want))
        u.SystemLibrary.quit_editor()
        return
    if 'kit' in STEPS:
        step_kit()
    if 'mat' in STEPS:
        step_mat()
    u.EditorLoadingAndSavingUtils.load_map(MAP)
    for name in ('land', 'clear', 'look', 'dress', 'skirt', 'sky'):
        if name in STEPS:
            globals()['step_' + name]()
    (SAVED / 'apply_report.json').write_text(json.dumps(REPORT, indent=1, default=str))
    u.EditorPythonScripting.set_keep_python_script_alive(True)
    STATE['handle'] = u.register_slate_post_tick_callback(tick)


main()
