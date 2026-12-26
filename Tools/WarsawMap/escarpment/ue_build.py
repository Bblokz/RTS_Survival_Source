"""Builds the package Escarpment in Unreal from the Blender kit: textures, material instances, meshes, Blueprints.

    sh cmdlet.sh ue_build.py build          (headless, DebugGame; rerunnable; saves only packages below HOME)
    ESC_STAGES=tex,mat,mesh,bp   ESC_ONLY=SM_WAR_Zoo_1_Bear,BP_WAR_PalmHouse     picks parts
Report: Saved/Warsaw/escarpment/build_report.json. Doc: Source/Docs/Environment/WarsawEscarpment.md
"""
import json
import os
import subprocess
import re
import sys
import time

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/'
sys.path[:0] = [ROOT + 'Source/Tools/WarsawMap/escarpment', ROOT + 'Source/Tools/ParisMap/landmarks', ROOT + 'Source/Tools/BerlinMap/ruinkit']
sys.dont_write_bytecode = True
import esc_plan as plan  # noqa: E402
import landmarks_build as lb  # noqa: E402  (component plumbing only; its HOME is pointed at this package)
import ruin_blueprints_build as rb  # noqa: E402

KIT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawEscarpment/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Escarpment'
ENV = '/Game/RTS_Survival/Blueprints/Environment/'
RUIN = ENV + 'Berlin/RuinKit/Materials/'
GLAZE = ENV + 'Berlin/BreweryEnclave/Materials/M_BerlinBrewery_Glaze'
PSEINE = ENV + 'Paris/Seine/Textures/T_PSeine_'
HAUSSMANN = ENV + 'Paris/Haussmann/Materials/'
GH = ENV + 'Greenhouse/Kit/'
OUT = ROOT + 'Saved/Warsaw/escarpment/'
lb.HOME = HOME
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
STAGES = os.environ.get('ESC_STAGES', 'tex,mat,mesh,bp').split(',')
ONLY = [n for n in os.environ.get('ESC_ONLY', '').split(',') if n]
C = lambda c: unreal.LinearColor(*c, 1.0)
want = lambda n: not ONLY or n in ONLY

# ---- tables --------------------------------------------------------------------------------------------------------------
RUIN_MATS = {                                          # name: (source, plaster, brick)
    'Brick': ('Wall', (1.25, 1.12, 0.92), (0.92, 0.80, 0.74)), 'Brick_Holes': ('Wall_Holes', (1.25, 1.12, 0.92), (0.92, 0.80, 0.74)),
    'RedBrick': ('Wall', (1.45, 1.32, 1.08), (1.22, 0.92, 0.80)), 'RedBrick_Holes': ('Wall_Holes', (1.45, 1.32, 1.08), (1.22, 0.92, 0.80)),
    'Slate': ('Wall', (0.42, 0.47, 0.50), (0.36, 0.33, 0.31)), 'Slate_Holes': ('Wall_Holes', (0.42, 0.47, 0.50), (0.36, 0.33, 0.31))}
RUBBLE = (1.10, 0.98, 0.88)
GLAZE_MATS = {                                         # name: (texture, soot, dust, dust colour, metallic)
    'Stone': (HOME + '/Textures/T_WAR_Esc_Ashlar', 0.80, 0.50, (0.09, 0.078, 0.057), 0.0),           # was (0.30, 0.26, 0.19): parapets and stairs 8 to 9 % too pale
    'StoneOld': (HOME + '/Textures/T_WAR_Esc_Ashlar', 0.80, 0.85, (0.118, 0.102, 0.078), 0.0),      # zoo and church: dirt instead of pale dust
    'Ballast': (HOME + '/Textures/T_WAR_Esc_Ballast', 0.75, 0.60, (0.078, 0.062, 0.040), 0.0),
    'Earth': (HOME + '/Textures/T_WAR_Esc_Earth', 0.75, 0.60, (0.165, 0.138, 0.092), 0.0),
    'Setts': (HOME + '/Textures/T_WAR_Esc_Setts', 1.00, 0.80, (0.092, 0.076, 0.053), 0.0),
    'Wood': (PSEINE + 'Wood', 0.75, 0.60, (0.23, 0.20, 0.155), 0.0),
    'Steel': (PSEINE + 'Steel', 0.70, 0.60, (0.24, 0.13, 0.075), 0.1)}
FOREIGN = {'MI_WAR_Esc_Pane': GH + 'Materials/M_GH_GlassPane'}
LAMP_SOURCE = ENV + 'IntroMission/LandingField/MI_LandingField_Lamp_White'
NO_COLLISION = ('SM_WAR_PalmHouse_Floor', 'SM_WAR_PalmHouse_LampRow', 'SM_WAR_PalmHouse_LampGlow')
LODS = [(1.0, 1.0), (0.5, 0.40), (0.22, 0.16)]
HOLED = {'SM_WAR_Florian_Nave', 'SM_WAR_Florian_Towers', 'SM_WAR_Florian_Roof', 'SM_WAR_PragaStation_Hall', 'SM_WAR_PragaStation_WingWest', 'SM_WAR_PragaStation_WingEast'}
HEALTH, REDUCTION, HIDDEN_SHARE = 100000.0, 15.0, 60.0     # landmarks: holes yes, collapse never
KITJ = json.load(open(KIT + 'meshes.json'))
HELD = []
report = dict(meshes={}, blueprints={}, bad=[])


def log(*a):
    unreal.log_warning('ESCB ' + ' '.join(str(x) for x in a))


def save(asset):
    path = asset.get_path_name()
    assert path.startswith(HOME), 'not mine: ' + path
    if not EAL.save_loaded_asset(asset, False):
        if __name__ != '__main__':
            raise AssertionError('save failed ' + path)
        HELD.append(asset)                              # another editor has the file open: tried again at the end


def finish_blueprint(bp, name):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)


def save_held(minutes=7):
    end = time.time() + 60 * minutes
    while HELD and time.time() < end:
        HELD[:] = [a for a in HELD if not EAL.save_loaded_asset(a, False)]
        if HELD:
            log('held by another editor:', len(HELD), HELD[0].get_name())
            time.sleep(20)
    report['bad'] += ['not saved ' + a.get_name() for a in HELD]


def material(slot):
    if slot in FOREIGN:
        return unreal.load_asset(FOREIGN[slot])
    return unreal.load_asset(HOME + '/Materials/' + slot)


# ---- textures and materials ----------------------------------------------------------------------------------------------
def textures():
    for n in ['T_WAR_Esc_%s_%s' % (t, c) for t in ('Ashlar', 'Earth', 'Setts', 'Roof', 'Ballast') for c in 'DN' if want('T_WAR_Esc_' + t)]:
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = KIT + 'Textures/%s.png' % n, HOME + '/Textures', n
        task.automated, task.replace_existing, task.save = True, True, False
        TOOLS.import_asset_tasks([task])
        t = unreal.load_asset(HOME + '/Textures/' + n)
        nrm = n.endswith('_N')
        t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP if nrm else unreal.TextureCompressionSettings.TC_BC7)
        t.set_editor_property('srgb', not nrm)
        t.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if nrm else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(t)
    log('textures done')


def instance(name, source=None, parent=None):
    path = HOME + '/Materials/MI_WAR_Esc_' + name
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    if source:
        return EAL.duplicate_asset(source, path)
    mi = TOOLS.create_asset('MI_WAR_Esc_' + name, HOME + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(parent))
    return mi


def materials():
    for n, (src, plaster, brick) in RUIN_MATS.items():
        if not want('MI_WAR_Esc_' + n):
            continue
        mi = instance(n, RUIN + 'MI_BerlinRuin_' + src)
        for k, v in (('RuinPlasterColor', plaster), ('RuinBrickColor', brick)):
            MEL.set_material_instance_vector_parameter_value(mi, k, C(v))
        MEL.update_material_instance(mi)
        save(mi)
    if want('MI_WAR_Esc_Rubble'):
        mi = instance('Rubble', RUIN + 'MI_BerlinRuin_Rubble')
        MEL.set_material_instance_vector_parameter_value(mi, 'RuinRubbleColor', C(RUBBLE))
        MEL.update_material_instance(mi)
        save(mi)
    for n, (tex, soot, dust, col, metal) in GLAZE_MATS.items():
        if not want('MI_WAR_Esc_' + n):
            continue
        mi = instance(n, parent=GLAZE)
        for par, suf in (('BaseTex', '_D'), ('NormalTex', '_N')):
            t = unreal.load_asset(tex + suf)
            MEL.set_material_instance_texture_parameter_value(mi, par, t)
            assert t and MEL.get_material_instance_texture_parameter_value(mi, par) == t, (n, par)
        for par, v in (('SootAmount', soot), ('DustAmount', dust), ('Metallic', metal), ('RoughnessMul', 1.0)):
            MEL.set_material_instance_scalar_parameter_value(mi, par, v)
        MEL.set_material_instance_vector_parameter_value(mi, 'DustColor', C(col))
        MEL.update_material_instance(mi)
        save(mi)
    if want('MI_WAR_Esc_LampGlow'):
        save(instance('LampGlow', LAMP_SOURCE))
    for n in [n for n in ('Roof', 'Roof_Holes') if want('MI_WAR_Esc_' + n)]:                          # church and station roofs: the Paris ruin master takes a face texture and knows shell holes
        mi = instance(n, HAUSSMANN + 'MI_ParisRuin_Wall' + n[4:])
        for par in ('RuinFaceTexture', 'RuinCoreTexture'):
            t = unreal.load_asset(HOME + '/Textures/T_WAR_Esc_Roof_D')
            MEL.set_material_instance_texture_parameter_value(mi, par, t)
            assert MEL.get_material_instance_texture_parameter_value(mi, par) == t, (n, par)
        MEL.set_material_instance_scalar_parameter_value(mi, 'RuinWallTile', 1.0)
        for k in ('RuinPlasterColor', 'RuinBrickColor'):
            MEL.set_material_instance_vector_parameter_value(mi, k, C((1.0, 1.0, 1.0)))
        MEL.update_material_instance(mi)
        save(mi)
    log('materials', len(RUIN_MATS) + len(GLAZE_MATS) + 2)


# ---- meshes --------------------------------------------------------------------------------------------------------------
def import_options(target):
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, build_nanite=False, remove_degenerates=True,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        target.set_editor_property(k, v)


def meshes():
    names = [n for n in sorted(KITJ) if want(n)]
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        for n in names:
            ui = unreal.FbxImportUI()
            for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                             mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
                ui.set_editor_property(k, v)
            import_options(ui.get_editor_property('static_mesh_import_data'))
            if EAL.does_asset_exist(HOME + '/Meshes/' + n):
                import_options(unreal.load_asset(HOME + '/Meshes/' + n).get_editor_property('asset_import_data'))
            task = unreal.AssetImportTask()
            task.filename, task.destination_path, task.destination_name = KIT + 'FBX/%s.fbx' % n, HOME + '/Meshes', n
            task.automated, task.replace_existing, task.save, task.options = True, True, False, ui
            TOOLS.import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    for n in names:
        finish_mesh(n)


def finish_mesh(n):
    mesh, k = unreal.load_asset(HOME + '/Meshes/' + n), KITJ[n]
    assert mesh, 'import made nothing for ' + n
    ns = mesh.get_editor_property('nanite_settings')
    ns.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', ns)
    mats = list(mesh.get_editor_property('static_materials'))
    slots = [str(s.get_editor_property('material_slot_name')) for s in mats]
    new, old = [s for s in k['slots'] if s not in slots], [i for i, s in enumerate(slots) if s not in k['slots']]
    if new:                                             # a re-import keeps the old slot name when a material was exchanged (Slate -> Roof)
        assert len(new) == 1 and len(old) >= 1, (n, slots, k['slots'])
        slots[old[0]] = new[0]
        mats[old[0]] = unreal.StaticMaterial(material_interface=material(new[0]), material_slot_name=new[0])
        mesh.set_editor_property('static_materials', mats)
    for i, s in enumerate(slots):
        m = material(s)
        assert m, (n, s)
        mesh.set_material(i, m)
    mesh.set_editor_property('light_map_coordinate_index', 1)
    mesh.set_editor_property('light_map_resolution', 64)
    if k['tris'] > 900:
        o = unreal.StaticMeshReductionOptions()
        o.set_editor_property('auto_compute_lod_screen_size', False)
        o.set_editor_property('reduction_settings', [unreal.StaticMeshReductionSettings(percent_triangles=a, screen_size=b) for a, b in LODS])
        SMS.set_lods(mesh, o)
    if not k['hulls'] or n in NO_COLLISION:
        SMS.remove_collisions(mesh)
        mesh.set_editor_property('has_navigation_data', False)
    body = mesh.get_editor_property('body_setup')
    if body:
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        inst = body.get_editor_property('default_instance')
        inst.set_editor_property('collision_profile_name', 'NoCollision' if n in NO_COLLISION else 'GroundNoBuilding')
        body.set_editor_property('default_instance', inst)
    save(mesh)
    b = mesh.get_bounding_box()
    got = [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z]
    err = max(abs(p - q) for p, q in zip(got, k['min'] + k['max']))
    hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
    ok = err < 2 and (len(tris) == 3 or k['tris'] <= 900) and (hulls == k['hulls'] or n in NO_COLLISION) and SMS.has_vertex_colors(mesh) and set(slots) >= set(k['slots'])        # left-over slots of an older version are not drawn
    report['meshes'][n] = dict(ok=ok, err=round(err, 1), hulls=hulls, tris=tris)
    if not ok:
        report['bad'].append(n)
        log('BAD mesh', n, 'err %.1f hulls %d/%d' % (err, hulls, k['hulls']), 'colours', SMS.has_vertex_colors(mesh), slots)


# ---- Blueprints ----------------------------------------------------------------------------------------------------------
def infantry_area():
    """Null for the three tank agents, normal ground for infantry (as Paris does it)."""
    name = 'BP_NavArea_WAR_InfantryOnly'
    path = HOME + '/' + name
    if EAL.does_asset_exist(path):
        return EAL.load_blueprint_class(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property('parent_class', unreal.NavAreaMeta_SwitchByAgent)
    bp = TOOLS.create_asset(name, HOME, unreal.Blueprint, f)
    assert AGENTS == ['Character', 'LightTank', 'MediumTank', 'HeavyTank'], AGENTS
    cdo = unreal.get_default_object(bp.generated_class())
    for i, a in enumerate(AGENTS):
        cdo.set_editor_property('agent%d_area' % i, (unreal.NavArea_Default if a == AGENTS[0] else unreal.NavArea_Null).static_class())
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    log('infantry area', AGENTS, [cdo.get_editor_property('agent%d_area' % i).get_name() for i in range(len(AGENTS))])
    save(bp)
    return bp.generated_class()


def agent_order():
    """Order of SupportedAgents in DefaultEngine.ini, the order of the agentN_area properties."""
    text = open(ROOT + 'Config/DefaultEngine.ini', encoding='utf-8', errors='ignore').read()
    return re.findall(r'^\+SupportedAgents=\(Name="(\w+)"', text, re.M)


AGENTS = agent_order()


def mesh_comp(comp, mesh, profile='GroundNoBuilding', nav=True, loc=(0, 0, 0), yaw=0.0, scale=None):
    comp.set_editor_property('static_mesh', mesh)
    comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
    comp.set_editor_property('relative_location', unreal.Vector(*loc))
    comp.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    if scale:
        comp.set_editor_property('relative_scale3d', unreal.Vector(*scale))
    comp.set_collision_profile_name(profile)
    comp.set_editor_property('can_ever_affect_navigation', nav and profile != 'NoCollision')
    comp.set_editor_property('receives_decals', True)
    comp.set_editor_property('generate_overlap_events', False)


def simple(name, meshes_):
    """Plain actor with one component per mesh."""
    if not want(name):
        return
    bp = lb.new_blueprint(name, unreal.Actor)
    named = lb.sync_components(bp, {c: (unreal.StaticMeshComponent, True) for c in meshes_})
    for c, m in meshes_.items():
        mesh = unreal.load_asset(HOME + '/Meshes/' + m)
        assert mesh, m
        mesh_comp(named[c][1], mesh)
    lb.finish(bp, name)
    report['blueprints'][name] = len(meshes_)


def nav_line():
    name = 'BP_WAR_Esc_NavLine'
    if not want(name):
        return
    boxes = json.load(open(os.environ.get('ESC_NAV') or OUT + 'nav_line.json'))
    area = dict(slope=unreal.load_class(None, '/Script/RTS_Survival.NavArea_RTSVehicleBlocked'), stairs=infantry_area(), edge=infantry_area(), closed=unreal.NavArea_Null)
    assert all(area.values()), area
    bp = lb.new_blueprint(name, unreal.Actor)
    named = lb.sync_components(bp, {'Nav_%03d' % i: (unreal.BoxComponent, True) for i in range(len(boxes))})
    for i, b in enumerate(boxes):
        c = named['Nav_%03d' % i][1]
        x, y, z = b['at']
        hx, hy, hz = b['half']
        lb.nav_box(c, (x, y, z - hz, z + hz, hx, hy, b['yaw']))
        c.set_editor_property('area_class_override', area[b['area']])
    lb.finish(bp, name)
    report['blueprints'][name] = len(boxes)


def holes(comp, mesh_name, target, mesh, pieces):
    rb.setup_holes_template(comp, 'hero', False, pieces)
    comp.set_editor_property('WallMeshComponentName', target)
    dmg = {'MI_WAR_Esc_' + n: material('MI_WAR_Esc_%s_Holes' % n) for n in ('Brick', 'RedBrick', 'Roof')}
    comp.set_editor_property('DamagedMaterials', [dmg.get(str(s.get_editor_property('material_slot_name'))) for s in mesh.get_editor_property('static_materials')])
    h = comp.get_editor_property('HoleSettings')
    h.set_editor_property('max_hidden_share_while_alive', HIDDEN_SHARE)
    comp.set_editor_property('HoleSettings', h)
    c = comp.get_editor_property('CollapseSettings')
    c.set_editor_property('collapse_into_chunks_on_death', False)
    comp.set_editor_property('CollapseSettings', c)


def landmark(name, parts, walk, boxes):
    """Building with shell holes. parts: meshes; walk: meshes units may stand on (platform); boxes: closed ground (cx, cy, hx, hy) in metres."""
    if not want(name):
        return
    pieces = [unreal.load_asset(m) for m in lb.debris()]
    bp = lb.new_blueprint(name, unreal.DestructableEnvActor)
    short = lambda m: m.replace('SM_WAR_', '').split('_', 1)[1]
    w = {'Mesh_' + short(m): (unreal.StaticMeshComponent, True) for m in parts + walk}
    w.update({'Holes_' + short(m): (unreal.WallHoleDamageComponent, False) for m in parts if m in HOLED})
    w.update({'NavBlock_%02d' % i: (unreal.BoxComponent, True) for i in range(len(boxes))})
    named = lb.sync_components(bp, w)
    hulls = []
    for m in parts:
        mesh, comp = unreal.load_asset(HOME + '/Meshes/' + m), named['Mesh_' + short(m)][1]
        rb.setup_mesh_template(comp, mesh)
        comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
        holes(named['Holes_' + short(m)][1], m, 'Mesh_' + short(m), mesh, pieces)
        hulls += rb.hull_boxes(mesh)
    for m in walk:
        mesh_comp(named['Mesh_' + short(m)][1], unreal.load_asset(HOME + '/Meshes/' + m))
    for i, (cx, cy, hx, hy) in enumerate(boxes):
        lb.nav_box(named['NavBlock_%02d' % i][1], (cx * 100, cy * 100, -100, 700, hx * 100, hy * 100, 0.0))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('health', HEALTH)
    cdo.set_editor_property('damage_reduction', REDUCTION)
    cdo.set_editor_property('aim_offset_points', rb.aim_points(hulls, 6))
    lb.finish(bp, name)
    report['blueprints'][name] = len(w)


PALM_LAMP = (60.0, (255, 190, 118))                 # candela, colour; the pockets have 60 to 130 and (255, 190, 118)


def palm_house():
    """Kit walls round a hall of 15 x 25 m, own roof; lamps and lights carry the tag WarsawLit (AWarsawPalmHouse shows them)."""
    name = 'BP_WAR_PalmHouse'
    if not want(name):
        return
    cls = unreal.load_class(None, '/Script/RTS_Survival.WarsawPalmHouse')
    assert cls, 'this editor has no AWarsawPalmHouse'
    mid, low, post = (['SM_GH_Wall_Mid_A', 'SM_GH_Wall_Mid_B'], ['SM_GH_Wall_Low_A', 'SM_GH_Wall_Low_B'], 'SM_GH_Post')
    W = []                                              # (mesh, x, y, yaw): kit modules run along local +x, the inside is local +y
    for i in range(5):                                  # south side x -7.5, inside +x: yaw -90 runs towards -y, inside is +x
        W.append((mid[i % 2] if i != 3 else low[0], -750, 1250 - 500 * i, -90))
        W.append((mid[(i + 1) % 2] if i not in (3,) else low[1], 750, -1250 + 500 * i, 90))
    for i in range(3):                                  # west end y -12.5, inside +y
        W.append((mid[i % 2], -750 + 500 * i, -1250, 0))
        if i != 1:                                      # east end: the middle is the portal
            W.append((mid[(i + 1) % 2], 750 - 500 * i, 1250, 180))
    P = [(sx * 750, y) for sx in (-1, 1) for y in (-1250, 1250)]
    rows, xs = (-700, 0, 700), (-470, 470)
    w = {'Roof': (unreal.StaticMeshComponent, True), 'Floor': (unreal.StaticMeshComponent, True)}
    w.update({'Wall_%02d' % i: (unreal.StaticMeshComponent, True) for i in range(len(W))})
    w.update({'Post_%d' % i: (unreal.StaticMeshComponent, True) for i in range(len(P))})
    w.update({'%s_%d' % (n, i): (c, True) for i in range(3) for n, c in (('LampRow', unreal.StaticMeshComponent), ('LampGlow', unreal.StaticMeshComponent), ('Light', unreal.PointLightComponent))})
    w.update({'Bed_%02d' % (i + 1): (unreal.SceneComponent, True) for i in range(6)})
    bp = lb.new_blueprint(name, cls)
    named = lb.sync_components(bp, w)
    get = lambda n: named[n][1]
    own = lambda n: unreal.load_asset(HOME + '/Meshes/SM_WAR_PalmHouse_' + n)
    mesh_comp(get('Roof'), own('Roof'), 'BlockAll')
    mesh_comp(get('Floor'), own('Floor'), 'NoCollision')
    for i, (m, x, y, yaw) in enumerate(W):
        mesh_comp(get('Wall_%02d' % i), unreal.load_asset(GH + m), 'BlockAll', loc=(x, y, 0), yaw=yaw)
    for i, (x, y) in enumerate(P):
        mesh_comp(get('Post_%d' % i), unreal.load_asset(GH + post), 'BlockAll', loc=(x, y, 0))
    for i, y in enumerate(rows):
        mesh_comp(get('LampRow_%d' % i), own('LampRow'), 'NoCollision', loc=(0, y, 0))
        g, l = get('LampGlow_%d' % i), get('Light_%d' % i)
        mesh_comp(g, own('LampGlow'), 'NoCollision', loc=(0, y, 0))
        g.set_editor_property('cast_shadow', False)
        l.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
        l.set_editor_property('relative_location', unreal.Vector(0, y, 330))
        l.set_editor_property('intensity_units', unreal.LightUnits.CANDELAS)
        l.set_editor_property('intensity', PALM_LAMP[0])
        l.set_editor_property('light_color', unreal.Color(r=PALM_LAMP[1][0], g=PALM_LAMP[1][1], b=PALM_LAMP[1][2], a=255))
        l.set_editor_property('attenuation_radius', 1300.0)
        l.set_editor_property('source_radius', 60.0)
        l.set_editor_property('cast_shadows', False)
        for c in (g, l):
            c.set_editor_property('component_tags', ['WarsawLit'])
            c.set_editor_property('visible', False)
    for i in range(6):
        s = get('Bed_%02d' % (i + 1))
        s.set_editor_property('relative_location', unreal.Vector(xs[i % 2], rows[i // 2], 5))
        s.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
    lb.finish(bp, name)
    report['blueprints'][name] = len(w)


def goods_yard():
    """Sheds, loading ramp, switch tower and car bodies from existing meshes; the footprint is closed as one box (the sheds have 150 hulls)."""
    for name, d in plan.goods_json().items():
        if not want(name):
            continue
        bp = lb.new_blueprint(name, unreal.Actor)
        w = {p['comp']: (unreal.StaticMeshComponent, True) for p in d['parts']}
        w['NavBlock'] = (unreal.BoxComponent, True)
        named = lb.sync_components(bp, w)
        for p in d['parts']:
            mesh = unreal.load_asset(p['mesh'])
            assert mesh, p['mesh']
            c = named[p['comp']][1]
            mesh_comp(c, mesh, 'BlockAll', nav=False, loc=p['loc'])
            if p.get('roll'):
                c.set_editor_property('relative_rotation', unreal.Rotator(roll=p['roll'], pitch=0.0, yaw=0.0))
        lb.nav_box(named['NavBlock'][1], (0, 0, -100, 400, d['half'][0], d['half'][1], 0.0))
        lb.finish(bp, name)
        report['blueprints'][name] = len(w)


def tracks():
    """Tracks and coal: picture only, tanks drive over them. The signal bridge closes the ground under its two posts and nothing else."""
    for m in sorted(k for k in KITJ if k.startswith('SM_WAR_Goods_')):
        name = m.replace('SM_', 'BP_')
        if not want(name):
            continue
        post = 'SignalBridge' in m
        bp = lb.new_blueprint(name, unreal.Actor)
        w = {'Mesh': (unreal.StaticMeshComponent, True)}
        w.update({'NavPost_%d' % i: (unreal.BoxComponent, True) for i in range(2) if post})
        named = lb.sync_components(bp, w)
        mesh = unreal.load_asset(HOME + '/Meshes/' + m)
        assert mesh, m
        mesh_comp(named['Mesh'][1], mesh, 'BlockAll' if post else 'NoCollision', nav=False)
        for i in range(2 if post else 0):
            lb.nav_box(named['NavPost_%d' % i][1], (0, (-600, 600)[i], -100, 400, 75, 65, 0.0))
        lb.finish(bp, name)
        report['blueprints'][name] = len(w)


def blueprints():
    for m in sorted(KITJ):
        if m.startswith('SM_WAR_Esc_'):
            simple(m.replace('SM_', 'BP_'), {'Mesh': m})
        elif m.startswith('SM_WAR_Zoo_'):
            simple('BP_WAR_Zoo_' + m.split('_')[3], {'Mesh': m})
    for r in ('Karowa', 'Mostowa', 'Ksiazeca'):
        parts = {'Section_%d' % (i + 1): m for i, m in enumerate(sorted(k for k in KITJ if k.startswith('SM_WAR_%s_' % r)))}
        parts.update({'Deck_%d' % (i + 1): m for i, m in enumerate(sorted(k for k in KITJ if k.startswith('SM_WAR_Deck_%s_' % r)))})
        simple('BP_WAR_Ramp_' + r, parts)
    nav_line()
    landmark('BP_WAR_Florian_Church', ['SM_WAR_Florian_Nave', 'SM_WAR_Florian_Towers', 'SM_WAR_Florian_Roof'], [], [(0.0, 0.0, 13.0, 8.0)])
    landmark('BP_WAR_PragaStation', ['SM_WAR_PragaStation_Hall', 'SM_WAR_PragaStation_WingWest', 'SM_WAR_PragaStation_WingEast'], ['SM_WAR_PragaStation_Platform'], [(1.9, 0.0, 5.9, 26.2)])
    palm_house()
    goods_yard()
    tracks()


def check_plan():
    """Every class of placement.json must load."""
    miss = sorted({a['class'] for a in plan.actors() if not EAL.does_asset_exist(a['class'].split('.')[0])})
    log('placement classes missing:', miss)
    return miss


if __name__ == '__main__':
    lb.finish = finish_blueprint
    status = subprocess.run(['powershell', '-NoProfile', '-File', 'D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1'], capture_output=True, text=True).stdout.split()[0]
    if status not in ('AWAY', 'WORKING') and not os.environ.get('ESC_NEW_ONLY'):      # asked here, because the job may have waited long for its slot
        raise SystemExit('ESCB stopped, nothing imported: the owner is ' + status)
    for stage, f in (('tex', textures), ('mat', materials), ('mesh', meshes), ('bp', blueprints)):
        if stage in STAGES:
            f()
            log('stage', stage, 'done')
    save_held()
    report['missing'] = check_plan()
    json.dump(report, open(OUT + 'build_report.json', 'w'), indent=1)
    log('DONE meshes %d blueprints %d bad %s' % (len(report['meshes']), len(report['blueprints']), report['bad']))
