"""Paris landmarks: textures, material instances, meshes (LODs, hulls) and Blueprints from the Blender kit.

Kit: D:/Blender/.../Environment/ParisLandmarks/gen_landmarks.py -> FBX/ + landmarks_kit.json.
Run:  sh cmdlet.sh landmarks_build.py build     (commandlet behind the machine lock; saves only packages in HOME)
Doc:  Source/Docs/Environment/ParisLandmarks.md
"""
import json
import sys

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit')
import ruin_blueprints_build as rb  # noqa: E402  (component plumbing, collision and aim point rules of the ruin kit)

KIT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisLandmarks/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Paris/Landmarks'
RUIN = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/Paris/landmarks/build_report.json'
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
C = lambda r, g, b: unreal.LinearColor(r, g, b, 1.0)
# (source instance, {vector parameter: colour}, {scalar parameter: value})
MATS = json.load(open('D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks/materials.json'))
BPS = {'palais': 'BP_ParisLmk_Palais', 'orsay': 'BP_ParisLmk_Orsay', 'chaillot': 'BP_ParisLmk_Chaillot', 'ecole': 'BP_ParisLmk_Ecole'}
# Never collapses: far more health than a match deals, and the class has no death graph. Holes still open, because the
# allowed hole area is lost health share x MaxHiddenShareWhileAlive.
HEALTH, REDUCTION, HIDDEN_SHARE = 100000.0, 15.0, 60.0
NO_HOLES = ('Iron', 'Tracks', 'Floor')         # sections without a flat wall
LODS = [(1.0, 1.0), (0.55, 0.45), (0.28, 0.18)]        # (share of triangles, screen size)


def log(m):
    unreal.log('LMKB ' + m)


def material(name):
    if name == 'Dial':
        return unreal.load_asset(HOME + '/Materials/M_ParisLmk_Dial')
    return unreal.load_asset('%s/Materials/MI_ParisLmk_%s' % (HOME, name))


def import_texture(name):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = KIT + name + '.png', HOME + '/Textures', name
    task.automated, task.save, task.replace_existing = True, False, True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    t = unreal.load_asset(HOME + '/Textures/' + name)
    EAL.save_loaded_asset(t, False)
    return t


def dial_material():
    """The clock face needs its own picture and no opaque master here takes one: one texture, fully rough, nothing else."""
    dial, path = import_texture('T_ParisLmk_Dial'), HOME + '/Materials/M_ParisLmk_Dial'
    if EAL.does_asset_exist(path):
        return
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_ParisLmk_Dial', HOME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    t = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSample, -400, 0)
    t.set_editor_property('texture', dial)
    MEL.connect_material_property(t, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    m.set_editor_property('fully_rough', True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m, False)


def far_material():
    """The far skyline: one tiling facade picture, no normal map, fully rough. Vertex colour: R soot, G facade or plain grime,
    B haze. The ruin masters blend several large textures and take no picture, so none of them can show windows at 500 m."""
    pic, path = import_texture('T_ParisLmk_Far'), HOME + '/Materials/M_ParisLmk_Far'
    if EAL.does_asset_exist(path):
        return
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_ParisLmk_Far', HOME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    X = lambda cls, x, y: MEL.create_material_expression(m, getattr(unreal, 'MaterialExpression' + cls), x, y)

    def param(cls, name, value, x, y):
        e = X(cls, x, y)
        e.set_editor_property('parameter_name', name)
        e.set_editor_property('default_value', value)
        return e

    def join(cls, a, b, k, x, y):
        """Multiply (a, b) or Lerp (a, b, k); every input is (node, output name)."""
        e = X(cls, x, y)
        for pin, v in zip(('A', 'B', 'Alpha'), (a, b, k)):
            if v:
                assert MEL.connect_material_expressions(v[0], v[1], e, pin), (cls, pin)
        return (e, '')
    t, vc = X('TextureSample', -1300, 0), X('VertexColor', -1300, 350)
    t.set_editor_property('texture', pic)
    plain = join('Multiply', (param('VectorParameter', 'PlainColor', C(0.2, 0.18, 0.15), -1300, -250), ''), (t, 'A'), None, -950, -200)
    base = join('LinearInterpolate', plain, (t, 'RGB'), (vc, 'G'), -750, 0)
    black = join('Multiply', base, (param('ScalarParameter', 'SootLeft', 0.28, -950, 250), ''), None, -550, 150)
    base = join('LinearInterpolate', base, black, (vc, 'R'), -380, 0)
    hz = join('Multiply', (vc, 'B'), (param('ScalarParameter', 'HazeStrength', 0.4, -950, 520), ''), None, -550, 450)
    base = join('LinearInterpolate', base, (param('VectorParameter', 'HazeColor', C(0.11, 0.1, 0.09), -550, 620), ''), hz, -180, 0)
    assert MEL.connect_material_property(base[0], '', unreal.MaterialProperty.MP_BASE_COLOR)
    m.set_editor_property('fully_rough', True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m, False)


def materials(only=None):
    if not only:
        dial_material()
        far_material()
    for name, d in MATS.items():
        if only and name not in only:
            continue
        path = '%s/Materials/MI_ParisLmk_%s' % (HOME, name)
        src = d['source'].replace('RUIN:', RUIN)
        own = HOME + '/Materials/' + src if '/' not in src else None       # a parent of this package
        if EAL.does_asset_exist(path):
            mi = unreal.load_asset(path)
            if own and mi.get_editor_property('parent') != unreal.load_asset(own):
                MEL.clear_all_material_instance_parameters(mi)
                MEL.set_material_instance_parent(mi, unreal.load_asset(own))
        elif own:
            mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset('MI_ParisLmk_' + name, HOME + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            MEL.set_material_instance_parent(mi, unreal.load_asset(own))
        else:
            mi = EAL.duplicate_asset(src, path)
        assert mi, name
        vec, sca = ([str(n) for n in f(mi)] for f in (MEL.get_vector_parameter_names, MEL.get_scalar_parameter_names))
        for k, v in d.get('vector', {}).items():
            assert k in vec, (name, k, vec)
            MEL.set_material_instance_vector_parameter_value(mi, k, C(*v))
        for k, v in d.get('scalar', {}).items():
            assert k in sca, (name, k, sca)
            MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        MEL.update_material_instance(mi)
        EAL.save_loaded_asset(mi, False)
        log('material %s <- %s' % (name, src.rsplit('/', 1)[-1]))


def import_meshes(kit, only=None):
    names = [n for n in kit['meshes'] if not only or any(o in n for o in only)]
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    bad = {}
    try:
        for name in names:
            path = HOME + '/Meshes/' + name
            ui = unreal.FbxImportUI()
            for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False,
                             import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
                ui.set_editor_property(k, v)
            data = ui.get_editor_property('static_mesh_import_data')
            opts = dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                        normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                        vertex_color_import_option=unreal.VertexColorImportOption.REPLACE)
            targets = [data]
            if EAL.does_asset_exist(path):
                targets.append(unreal.load_asset(path).get_editor_property('asset_import_data'))
            for t in targets:
                for k, v in opts.items():
                    t.set_editor_property(k, v)
            task = unreal.AssetImportTask()
            task.filename, task.destination_path, task.destination_name = KIT + 'FBX/' + name + '.fbx', HOME + '/Meshes', name
            task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    for name in names:
        mesh = unreal.load_asset(HOME + '/Meshes/' + name)
        assert mesh, 'import made nothing for ' + name
        k = kit['meshes'][name]
        sky = k['landmark'] == 'skyline'
        slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
        for i, s in enumerate(slots):
            mesh.set_material(i, material('FarCity' if sky else s.replace('LMK_', '')))
        mesh.set_editor_property('light_map_coordinate_index', 0 if sky else 1)
        mesh.set_editor_property('light_map_resolution', 16 if sky else 128)
        if not sky and k['tris'] > 300:
            o = unreal.StaticMeshReductionOptions()
            o.set_editor_property('auto_compute_lod_screen_size', False)
            o.set_editor_property('reduction_settings', [unreal.StaticMeshReductionSettings(percent_triangles=a, screen_size=b) for a, b in LODS])
            SMS.set_lods(mesh, o)
        mesh.modify()
        EAL.save_loaded_asset(mesh, False)
        box = mesh.get_bounding_box()
        body = mesh.get_editor_property('body_setup')
        hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
        err = max(abs(a - b) for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), k['lo'] + k['hi']))
        vc = SMS.has_vertex_colors(mesh)
        tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
        ok = err < 3 and hulls == k['hulls'] and vc and tris[0] >= k['tris'] * 0.97 and slots == k['slots']
        log('mesh %-34s slots %s hulls %d/%d err %.1f vc %s lod tris %s %s' % (name, slots, hulls, k['hulls'], err, vc, tris, 'ok' if ok else 'BAD'))
        if not ok:
            bad[name] = [err, hulls, k['hulls'], vc, tris, slots, k['slots']]
    return bad


def holes_template(comp, mesh_comp, mesh, pieces):
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    dmg = {'LMK_Stone': material('Stone_Holes'), 'LMK_Roof': material('Roof_Holes')}
    rb.setup_holes_template(comp, 'hero', False, pieces)
    comp.set_editor_property('WallMeshComponentName', mesh_comp)
    comp.set_editor_property('DamagedMaterials', [dmg.get(s) for s in slots])
    hole = comp.get_editor_property('HoleSettings')
    hole.set_editor_property('max_hidden_share_while_alive', HIDDEN_SHARE)
    comp.set_editor_property('HoleSettings', hole)
    col = comp.get_editor_property('CollapseSettings')
    col.set_editor_property('collapse_into_chunks_on_death', False)
    comp.set_editor_property('CollapseSettings', col)


def nav_box(comp, b):
    cx, cy, z0, z1, hx, hy, yaw = b
    comp.set_editor_property('relative_location', unreal.Vector(cx, cy, (z0 + z1) * 0.5))
    comp.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    comp.set_editor_property('box_extent', unreal.Vector(hx, hy, (z1 - z0) * 0.5))
    comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property('generate_overlap_events', False)
    comp.set_editor_property('can_ever_affect_navigation', True)
    comp.set_editor_property('dynamic_obstacle', True)
    comp.set_editor_property('area_class_override', unreal.NavArea_Null)
    comp.set_editor_property('use_system_default_obstacle_area_class', False)
    comp.set_editor_property('visible', False)
    comp.set_editor_property('hidden_in_game', True)


def new_blueprint(name, parent):
    """(Blueprint, {component name: template}); an existing one is reused, its components updated by name."""
    path = HOME + '/' + name
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property('parent_class', parent)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, HOME, unreal.Blueprint, f)
    named = rb._named(bp)
    if '__root__' not in named:
        rb._add_component(bp, named['__actor__'][0], unreal.SceneComponent, 'DefaultSceneRoot')
        named = rb._named(bp)
    named['__root__'][1].set_editor_property('mobility', unreal.ComponentMobility.STATIC)
    return bp


def sync_components(bp, wanted):
    """wanted: {name: (class, is_scene)}; adds the missing ones, deletes own components that are no longer wanted."""
    named = rb._named(bp)
    actor, root = named['__actor__'][0], named['__root__'][0]
    for n in list(named):
        if n not in wanted and n not in ('__actor__', '__root__', 'DefaultSceneRoot'):
            rb._delete_component(bp, actor, named[n][0])
    for n, (cls, scene) in wanted.items():
        if n not in named:
            rb._add_component(bp, root if scene else actor, cls, n)
    return rb._named(bp)


def finish(bp, name):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert EAL.save_loaded_asset(bp, False), 'save failed ' + name


def blueprints(kit):
    pieces = [unreal.load_asset(m) for m in debris()]
    out = {}
    for lm, name in BPS.items():
        meshes = kit['landmarks'][lm]['meshes']
        boxes = kit['landmarks'][lm]['nav_boxes']
        bp = new_blueprint(name, unreal.DestructableEnvActor)
        short = {m: m.replace('SM_ParisLmk_', '').split('_', 1)[1] for m in meshes}
        want = {'Mesh_' + s: (unreal.StaticMeshComponent, True) for s in short.values()}
        holed = [m for m in meshes if short[m] not in NO_HOLES]
        want.update({'Holes_' + short[m]: (unreal.WallHoleDamageComponent, False) for m in holed})
        want.update({'NavBlock_%02d' % i: (unreal.BoxComponent, True) for i in range(len(boxes))})
        named = sync_components(bp, want)
        hulls = []
        for m in meshes:
            mesh = unreal.load_asset(HOME + '/Meshes/' + m)
            comp = named['Mesh_' + short[m]][1]
            rb.setup_mesh_template(comp, mesh)
            comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
            if kit['meshes'][m]['hulls'] == 0:              # ironwork: shells and orders pass, no collision at all
                comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            if short[m] in ('Floor', 'Tracks'):
                comp.set_editor_property('receives_decals', True)
            if m in holed:
                holes_template(named['Holes_' + short[m]][1], 'Mesh_' + short[m], mesh, pieces)
                hulls += rb.hull_boxes(mesh)
        for i, b in enumerate(boxes):
            nav_box(named['NavBlock_%02d' % i][1], b)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property('health', HEALTH)
        cdo.set_editor_property('damage_reduction', REDUCTION)
        cdo.set_editor_property('aim_offset_points', rb.aim_points(hulls, 6))
        finish(bp, name)
        out[name] = dict(meshes=len(meshes), holes=len(holed), nav=len(boxes))
        log('bp %s %s' % (name, out[name]))
    out.update(skyline_blueprints(kit))
    return out


def skyline_blueprints(kit):
    out = {}
    for m, k in kit['meshes'].items():
        if k['landmark'] != 'skyline':
            continue
        name = m.replace('SM_', 'BP_')
        bp = new_blueprint(name, unreal.Actor)
        comp = sync_components(bp, {'Mesh': (unreal.StaticMeshComponent, True)})['Mesh'][1]
        comp.set_editor_property('static_mesh', unreal.load_asset(HOME + '/Meshes/' + m))
        comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property('can_ever_affect_navigation', False)
        comp.set_editor_property('generate_overlap_events', False)
        comp.set_editor_property('cast_shadow', False)
        finish(bp, name)
        out[name] = 'skyline'
    return out


def debris():
    return ['/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Debris/SM_BerlinRuin_Debris_%d' % i for i in range(6)]


def run(sky_only=False):
    """sky_only: the far material and the skyline meshes, nothing else (an open map holds the files of the landmarks)."""
    kit = json.load(open(KIT + 'landmarks_kit.json'))
    if sky_only:
        far_material()
        materials(['FarCity'])
        bad = import_meshes(kit, ['_Far_'])
        log('DONE skyline bad=%s blueprints=%d' % (list(bad), len(skyline_blueprints(kit))))
        return
    materials()
    bad = import_meshes(kit)
    bps = blueprints(kit)
    json.dump(dict(bad=bad, blueprints=bps), open(REPORT, 'w'), indent=1)
    log('DONE bad=%s blueprints=%s' % (list(bad), len(bps)))


if __name__ == '__main__':
    run()
