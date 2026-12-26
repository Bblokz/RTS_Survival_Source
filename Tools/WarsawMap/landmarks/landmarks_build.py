"""Warsaw landmarks: material instances, meshes (LODs, hulls) and Blueprints from the Blender kit.

Kit: D:/Blender/.../Environment/WarsawLandmarks/gen_wlm.py -> FBX/ + warsaw_landmarks_kit.json.
Run:  sh cmdlet.sh run_build.py build     (commandlet behind the machine lock; saves only packages in HOME)
Doc:  Source/Docs/Environment/WarsawLandmarks.md
"""
import json
import os
import sys
import time

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit')
import ruin_blueprints_build as rb  # noqa: E402  (component plumbing, collision and aim point rules of the ruin kit)

KIT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawLandmarks/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Landmarks'
ENV = '/Game/RTS_Survival/Blueprints/Environment/'
SOURCES = {'PARIS:': ENV + 'Paris/Haussmann/Materials/', 'ORE:': ENV + 'OreMountains/MineralFlora/', 'KUV:': ENV + 'Kursk/Vegetation/Materials/'}
TEXTURES = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/landmarks/textures/'
RUBBLE = ENV + 'Warsaw/Tenements/Materials/T_WAR_Rubble_D'                  # the houses' rubble: same bricks, read only
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/landmarks/build_report.json'
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
C = lambda r, g, b: unreal.LinearColor(r, g, b, 1.0)
LOOK_FILE = 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/landmarks/materials.json'
LOOK = json.load(open(LOOK_FILE))
BPS = {'castle': 'BP_WAR_RoyalCastle', 'theatre': 'BP_WAR_GrandTheatre', 'prudential': 'BP_WAR_Prudential', 'station': 'BP_WAR_CentralStation',
       'column': 'BP_WAR_SigismundColumn', 'colonnade': 'BP_WAR_SaxonColonnade', 'fountain': 'BP_WAR_SaxonFountain'}
# With falling parts: ABellTower without bells. Its health stops at a quarter, so nothing here is ever destroyed.
TOWERS = ('castle', 'theatre', 'prudential', 'station', 'colonnade')
MAX_HEALTH = 16000.0
STAGES = (0.93, 0.8, 0.6)
TOWER_SHARE = 8.0          # allowed hole area = lost health share x this
HEALTH, REDUCTION, HIDDEN_SHARE = 100000.0, 15.0, 60.0            # column and fountain: as the Paris landmarks
SILENT = '/Game/RTS_Survival/Sounds/Ambience/Horror/Church_Bells'         # the class reports an error without a sound; the first ring is years away
NEVER = 1.0e7
BREAK_FX = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Dusty'
NO_HOLES = ('Frame', 'Floors', 'Inner', 'Roof', 'Floor', 'King', 'Foot')          # steel, slabs, rubble: no flat wall
PLANTS = {'birch': '/Game/RTS_Survival/Blueprints/Environment/OreMountains/MineralFlora/Trees/Meshes/SM_OreFlora_OchreBirch_8m',
          'bramble': '/Game/RTS_Survival/Blueprints/Environment/OreMountains/MineralFlora/Bushes/Meshes/SM_OreFlora_BrambleClumpOchre',
          'grass': '/Game/RTS_Survival/Blueprints/Environment/Kursk/Vegetation/Meshes/SM_KUV_Fescue_Clump'}
LODS = [(1.0, 1.0), (0.55, 0.45), (0.28, 0.18)]        # (share of triangles, screen size)


def log(m):
    unreal.log('WLMB ' + m)


def current(asset, source):
    """Is the saved asset newer than the file it is made from? Then a run leaves it alone."""
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + asset[len('/Game/'):] + '.uasset'
    return os.path.exists(disk) and os.path.getmtime(disk) > os.path.getmtime(source)


def material(name):
    return unreal.load_asset('%s/Materials/MI_WAR_Lmk_%s' % (HOME, name))


def slot_material(slot):
    return LOOK['slots'][slot]


def textures():
    """The two pictures of lmk_textures_gen.py: BC7, colour, world group, as the tenements'."""
    out = {}
    for name, param in LOOK['textures'].items():
        if current(HOME + '/Textures/' + name, TEXTURES + name + '.png'):
            out[param] = unreal.load_asset(HOME + '/Textures/' + name)
            continue
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.destination_name = TEXTURES + name + '.png', HOME + '/Textures', name
        t.automated, t.replace_existing, t.save = True, True, False
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        tex = unreal.load_asset(HOME + '/Textures/' + name)
        assert tex, name
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property('srgb', True)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
        for _ in range(30):                              # a game with the map open holds the file: wait up to five minutes
            if EAL.save_loaded_asset(tex, False):
                break
            time.sleep(10)
        else:
            raise AssertionError('save failed ' + name)
        log('texture %s %d x %d' % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
        out[param] = tex
    return out


def materials():
    own = textures()
    rubble = unreal.load_asset(RUBBLE)
    assert rubble, RUBBLE
    for name, d in LOOK['materials'].items():
        src = d['source']
        for k, v in SOURCES.items():
            src = src.replace(k, v)
        path = '%s/Materials/MI_WAR_Lmk_%s' % (HOME, name)
        if current(path, LOOK_FILE):
            continue
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(src, path)
        assert mi, name
        tex = own if d.get('tex') == 'own' else {'RuinRubbleTexture': rubble} if d.get('tex') == 'rubble' else {}
        for kind, vals, names in (('vector', d.get('vector', {}), MEL.get_vector_parameter_names(mi)), ('scalar', d.get('scalar', {}), MEL.get_scalar_parameter_names(mi)),
                                  ('texture', tex, MEL.get_texture_parameter_names(mi))):
            have = [str(n) for n in names]
            for k, v in vals.items():
                assert k in have, (name, k, have)
                if kind == 'vector':
                    MEL.set_material_instance_vector_parameter_value(mi, k, C(*v))
                elif kind == 'scalar':
                    MEL.set_material_instance_scalar_parameter_value(mi, k, v)
                else:
                    MEL.set_material_instance_texture_parameter_value(mi, k, v)
        MEL.update_material_instance(mi)
        for k, v in d.get('scalar', {}).items():                 # the setters' answers are unreliable: read back
            assert abs(MEL.get_material_instance_scalar_parameter_value(mi, k) - v) < 1e-3, (name, k)
        for k, v in tex.items():
            assert MEL.get_material_instance_texture_parameter_value(mi, k) == v, (name, k)
        assert EAL.save_loaded_asset(mi, False), 'save failed ' + name
        log('material %s <- %s' % (name, src.rsplit('/', 1)[-1]))


OLD = ['Stone_' + a + b for a in ('Castle', 'Theatre', 'Prudential', 'Station', 'Garden') for b in ('', '_Holes')] + ['Rubble', 'Rubble_Grey', 'Iron', 'Roof', 'Glass', 'Bronze']


def drop_old():
    """The sixteen instances of the first version (made by this script): away as soon as nothing uses them."""
    for n in OLD:
        path = '%s/Materials/MI_WAR_Lmk_%s' % (HOME, n)
        if EAL.does_asset_exist(path):
            users = [str(u) for u in EAL.find_package_referencers_for_asset(path, False)]
            log('old %s users %s %s' % (n, users, 'kept' if users else EAL.delete_asset(path)))


def import_meshes(kit):
    """Mesh by mesh, each saved before the next: the PC is short of memory, and a run that dies goes on where it stopped."""
    bad = {}
    for i, name in enumerate(kit['meshes']):
        new = not current(HOME + '/Meshes/' + name, KIT + 'FBX/' + name + '.fbx')
        bad.update(import_batch(kit, [name], new))
        if i % 4 == 3:
            unreal.SystemLibrary.collect_garbage()
    return bad


def import_batch(kit, names, new):
    for name in names if new else []:           # a reimport keeps old slots and their section map: other slots = make the mesh new
        path = HOME + '/Meshes/' + name
        if EAL.does_asset_exist(path):
            old = [str(s.get_editor_property('material_slot_name')) for s in unreal.load_asset(path).get_editor_property('static_materials')]
            if old != kit['meshes'][name]['slots']:
                assert EAL.delete_asset(path), 'cannot replace ' + name
                log('renewed ' + name)
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    bad = {}
    try:
        for name in names if new else []:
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
        slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
        if new:
            for i, s in enumerate(slots):
                mesh.set_material(i, material(slot_material(s)))
            mesh.set_editor_property('light_map_coordinate_index', 1)
            mesh.set_editor_property('light_map_resolution', 128)
            if k['tris'] > 300:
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


def holes_template(comp, mesh_comp, mesh, pieces, landmark):
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    dmg = {'WLM_Surface': material('Masonry_Holes')}
    rb.setup_holes_template(comp, 'hero', False, pieces)
    comp.set_editor_property('WallMeshComponentName', mesh_comp)
    comp.set_editor_property('DamagedMaterials', [dmg.get(s) for s in slots])
    hole = comp.get_editor_property('HoleSettings')
    hole.set_editor_property('max_hidden_share_while_alive', TOWER_SHARE if landmark in TOWERS else HIDDEN_SHARE)
    comp.set_editor_property('HoleSettings', hole)
    col = comp.get_editor_property('CollapseSettings')
    col.set_editor_property('collapse_into_chunks_on_death', False)
    comp.set_editor_property('CollapseSettings', col)


def drop_template(comp, tag):
    """A loose part: hangs without collision, its body exists already, ABellTower lets it fall by tag."""
    comp.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property('always_create_physics_state', True)
    comp.set_editor_property('component_tags', [tag])


def plants_template(comp, kind, spots):
    mesh = unreal.load_asset(PLANTS[kind])
    comp.set_editor_property('static_mesh', mesh)
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    for slot, name in LOOK['plant_slots'][kind].items():        # dry and dark instead of autumn gold
        comp.set_material(slots.index(slot), material(name))
    comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property('can_ever_affect_navigation', False)
    comp.set_editor_property('generate_overlap_events', False)
    comp.set_editor_property('cast_shadow', kind != 'grass')
    comp.clear_instances()
    for i, (x, y, z, s) in enumerate(spots):
        comp.add_instance(unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, (i * 137) % 360), unreal.Vector(s, s, s)), False)
    assert comp.get_instance_count() == len(spots), kind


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


def tower_defaults(cdo, tags):
    cdo.set_editor_property('MaxHealth', MAX_HEALTH)
    cdo.set_editor_property('HealthFloorShare', 0.25)
    cdo.set_editor_property('health', MAX_HEALTH)
    cdo.set_editor_property('damage_reduction', 0.0)
    stages = []
    for i, tag in sorted(tags.items()):
        st = unreal.BellTowerDamageStage()
        st.set_editor_property('HealthShare', STAGES[i - 1])
        st.set_editor_property('ComponentTag', tag)
        stages.append(st)
    cdo.set_editor_property('DamageStages', stages)
    ring = cdo.get_editor_property('RingSettings')
    ring.set_editor_property('Sound', unreal.load_asset(SILENT))
    ring.set_editor_property('FirstRingDelayMin', NEVER)
    ring.set_editor_property('FirstRingDelayMax', NEVER)
    cdo.set_editor_property('RingSettings', ring)
    drop = cdo.get_editor_property('DropSettings')
    drop.set_editor_property('OutwardSpeed', 220.0)
    drop.set_editor_property('MaxDriftCm', 7000.0)          # the station's head building is 37 m from the pivot; 35 m would hide its parts
    drop.set_editor_property('BreakEffect', unreal.load_asset(BREAK_FX))
    drop.set_editor_property('BreakSound', unreal.load_asset(rb.COLLAPSE_CUE))
    drop.set_editor_property('BreakSoundAttenuation', unreal.load_asset(rb.COLLAPSE_ATT))
    cdo.set_editor_property('DropSettings', drop)


def blueprints(kit):
    pieces = [unreal.load_asset('/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Debris/SM_BerlinRuin_Debris_%d' % i) for i in range(6)]
    out = {}
    for lm, name in BPS.items():
        K, tower = kit['landmarks'][lm], lm in TOWERS
        meshes, boxes = K['meshes'], K['nav_boxes']
        bp = new_blueprint(name, unreal.BellTower if tower else unreal.DestructableEnvActor)
        part = {m: kit['meshes'][m]['part'] for m in meshes}
        drops = [m for m in meshes if kit['meshes'][m]['stage']]
        holed = [m for m in meshes if m not in drops and part[m] not in NO_HOLES]
        grow = {}
        for kind, x, y, z, s in K['growth']:
            grow.setdefault(kind, []).append((x, y, z, s))
        want = {'Mesh_' + p: (unreal.StaticMeshComponent, True) for p in part.values()}
        want.update({'Holes_' + part[m]: (unreal.WallHoleDamageComponent, False) for m in holed})
        want.update({'NavBlock_%02d' % i: (unreal.BoxComponent, True) for i in range(len(boxes))})
        want.update({'Plants_' + k: (unreal.InstancedStaticMeshComponent, True) for k in grow})
        named = sync_components(bp, want)
        hulls, tags = [], {}
        for m in meshes:
            mesh, k = unreal.load_asset(HOME + '/Meshes/' + m), kit['meshes'][m]
            comp = named['Mesh_' + part[m]][1]
            rb.setup_mesh_template(comp, mesh)
            comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
            if k['hulls'] == 0:                             # steel: shells and orders pass
                comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            if part[m] == 'Foot':
                comp.set_editor_property('can_ever_affect_navigation', False)
                comp.set_editor_property('cast_shadow', False)
            if k['stage']:
                tags[k['stage']] = 'WarStage%d' % k['stage']
                drop_template(comp, tags[k['stage']])
            if m in holed:
                holes_template(named['Holes_' + part[m]][1], 'Mesh_' + part[m], mesh, pieces, lm)
                hulls += rb.hull_boxes(mesh)
        for i, b in enumerate(boxes):
            nav_box(named['NavBlock_%02d' % i][1], b)
        for k, spots in grow.items():
            plants_template(named['Plants_' + k][1], k, spots)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        if tower:
            tower_defaults(cdo, tags)
        else:
            cdo.set_editor_property('health', HEALTH)
            cdo.set_editor_property('damage_reduction', REDUCTION)
        cdo.set_editor_property('aim_offset_points', rb.aim_points(hulls, 6))
        finish(bp, name)
        out[name] = dict(meshes=len(meshes), holes=len(holed), nav=len(boxes), stages=len(tags), plants=sum(map(len, grow.values())), tris=K['tris'])
        log('bp %s %s' % (name, out[name]))
    return out


def run():
    kit = json.load(open(KIT + 'warsaw_landmarks_kit.json'))
    materials()
    bad = import_meshes(kit)
    assert not bad, bad
    bps = blueprints(kit)
    drop_old()
    json.dump(dict(bad=bad, blueprints=bps), open(REPORT, 'w'), indent=1)
    log('DONE bad=%s blueprints=%s' % (list(bad), len(bps)))


if __name__ == '__main__':
    run()
