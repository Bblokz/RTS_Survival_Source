"""Builds the package Bridges in Unreal from the Blender kit: textures, one master and its instances, meshes, Blueprints.

    sh V:/RR_Velbert/bridges/cmdlet.sh <this file> build     headless, DebugGame, rerunnable; saves only packages below HOME
    BRG_STAGES=tex,mat,mesh,bp   BRG_ONLY=HighBridge,BP_VEL_   picks parts by substring
Report: V:/RR_Velbert/bridges/build_report.json. Doc: Source/Docs/Environment/VelbertBridges.md
"""
import json
import os
import re
import sys

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/'
sys.path[:0] = [ROOT + 'Source/Tools/VelbertMap/bridges', ROOT + 'Source/Tools/ParisMap/landmarks', ROOT + 'Source/Tools/BerlinMap/ruinkit']
sys.dont_write_bytecode = True
import brg_plan as plan  # noqa: E402
import landmarks_build as lb  # noqa: E402  (component plumbing only; its HOME is pointed at this package)

KIT = 'V:/RR_Velbert/blender/bridges/'
LIVE = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Bridges'          # the map uses this folder
HOME = os.environ.get('BRG_HOME') or LIVE               # BRG_HOME: a trial folder that no map uses (install.sh trial); what it lacks is read from LIVE, never written there
assert HOME == LIVE or HOME == LIVE + 'Trial', HOME
lb.HOME = HOME
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
STAGES = os.environ.get('BRG_STAGES', 'tex,mat,mesh,bp').split(',')
if os.path.exists(KIT + 'stages.txt'):                  # changes a run that already waits in the queue
    STAGES = open(KIT + 'stages.txt').read().strip().split(',')
    os.remove(KIT + 'stages.txt')
ONLY = [s for s in os.environ.get('BRG_ONLY', '').split(',') if s]
if os.path.exists(KIT + 'only.txt'):
    ONLY = open(KIT + 'only.txt').read().strip().split(',')
    os.remove(KIT + 'only.txt')
want = lambda n: not ONLY or any(s in n for s in ONLY)
SETS = ('Sandstone', 'Dressed', 'Brick', 'Setts', 'Concrete', 'Steel', 'Timber', 'Rubble', 'SettsRoad', 'RoadMud')
LOOK = {                                               # soot, dust, moss, dust colour; the same numbers as MATS in brg_lib.py
    'Sandstone': (0.80, 0.55, 0.65, (0.150, 0.120, 0.080)), 'Dressed': (0.80, 0.55, 0.65, (0.150, 0.120, 0.080)), 'Brick': (0.75, 0.45, 0.65, (0.150, 0.120, 0.085)),
    'Setts': (0.80, 0.80, 0.65, (0.165, 0.126, 0.080)), 'Concrete': (0.75, 0.55, 0.65, (0.150, 0.125, 0.090)), 'Steel': (0.75, 0.55, 0.0, (0.120, 0.060, 0.032)),
    'Timber': (0.75, 0.55, 0.65, (0.110, 0.084, 0.056)), 'Rubble': (0.75, 0.55, 0.65, (0.150, 0.120, 0.082)),
    'SettsRoad': (0.80, 0.80, 0.65, (0.062, 0.047, 0.032)), 'RoadMud': (0.80, 0.80, 0.65, (0.059, 0.043, 0.028))}
LODS = [(1.0, 1.0), (0.5, 0.45), (0.22, 0.18)]
KITJ = json.load(open(KIT + 'meshes.json'))
SLOT_TRIS = json.load(open(KIT + 'slot_tris.json'))        # triangles per material of the four stone decks, from slot_tris.py in Blender
report = dict(meshes={}, blueprints={}, bad=[])


def log(*a):
    unreal.log_warning('VELB ' + ' '.join(str(x) for x in a))


def save(asset):
    path = asset.get_path_name()
    assert path.startswith(HOME + '/'), 'not mine: ' + path
    if not EAL.save_loaded_asset(asset, False):
        report['bad'].append('not saved ' + path)
        log('BAD not saved', path)


# ---- textures and materials ----------------------------------------------------------------------------------------------
def textures():
    for n, kind in [('T_VEL_BRG_%s_%s' % (t, c), c) for t in SETS for c in ('BC', 'N', 'ORM')]:
        if not want(n):
            continue
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = KIT + 'Textures/%s.png' % n, HOME + '/Textures', n
        task.automated, task.replace_existing, task.save = True, True, False
        TOOLS.import_asset_tasks([task])
        t = unreal.load_asset(HOME + '/Textures/' + n)
        c = unreal.TextureCompressionSettings
        t.set_editor_property('compression_settings', dict(BC=c.TC_DEFAULT, N=c.TC_NORMALMAP, ORM=c.TC_MASKS)[kind])
        t.set_editor_property('srgb', kind == 'BC')
        t.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == 'N' else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(t)
    log('textures done')


MACRO = """// slow light and dark over the whole piece, 10 to 40 m
float3 p = P * 0.01;
float a = sin(p.x * 0.31 + 1.7 * sin(p.y * 0.17 + p.z * 0.11)) + sin(p.y * 0.43 + 1.3 * sin(p.x * 0.13)) + 0.6 * sin((p.x + p.y) * 0.83 + p.z * 0.5);
return saturate(0.5 + 0.17 * a);"""
SURFACE = """// base colour with soot (vertex R), dust (B) and moss (G, more on faces that look north, less on high spots)
float soot = saturate(Vc.r * Soot), dust = saturate(Vc.b * Dust);
float3 c = C * lerp(float3(0.72, 0.74, 0.78), float3(1.30, 1.24, 1.14), Macro);
c = lerp(c, float3(0.022, 0.020, 0.018), soot);
c = lerp(c, DustCol, dust);
float north = saturate((Nw.x * 0.35 + Macro * 0.9 - 0.55) * 1.4);
float moss = saturate((saturate(Vc.g + north) * 1.7 - Orm.r * 0.55) * Moss);
Dirt = float2(max(soot, dust), max(dust, moss));
return lerp(c, float3(0.050, 0.068, 0.020), moss);"""


def node(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, getattr(unreal, 'MaterialExpression' + cls), x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, a_out, b, b_in):
    assert MEL.connect_material_expressions(a, a_out, b, b_in), 'link %s.%s -> %s.%s' % (a.get_name(), a_out, b.get_name(), b_in)


def custom(m, x, y, code, kind, inputs, extra=(), text=''):
    c = node(m, 'Custom', x, y, code=code, output_type=getattr(unreal.CustomMaterialOutputType, 'CMOT_FLOAT%d' % kind), description=text)
    pins = []
    for name, _s, _o in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    c.set_editor_property('inputs', pins)
    outs = []
    for name, k in extra:
        o = unreal.CustomOutput()
        o.set_editor_property('output_name', name)
        o.set_editor_property('output_type', getattr(unreal.CustomMaterialOutputType, 'CMOT_FLOAT%d' % k))
        outs.append(o)
    if outs:
        c.set_editor_property('additional_outputs', outs)
    for name, source, out in inputs:
        link(source, out, c, name)
    return c


def master():
    path = LIVE + '/Materials/M_VEL_BRG_Layered'
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    m = TOOLS.create_asset('M_VEL_BRG_Layered', HOME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    tex = lambda n, y, s, k: node(m, 'TextureSampleParameter2D', -1500, y, parameter_name=n, texture=unreal.load_asset(HOME + '/Textures/T_VEL_BRG_Sandstone_' + k), sampler_type=getattr(unreal.MaterialSamplerType, 'SAMPLERTYPE_' + s))
    bc, nrm, orm = tex('BaseColor', 0, 'COLOR', 'BC'), tex('Normal', 300, 'NORMAL', 'N'), tex('ORM', 600, 'MASKS', 'ORM')
    vc = node(m, 'VertexColor', -1500, 900)
    nw, wp = node(m, 'VertexNormalWS', -1500, 1100), node(m, 'WorldPosition', -1500, 1200)
    num = {n: node(m, 'ScalarParameter', -1500, 1350 + 100 * i, parameter_name=n, default_value=v) for i, (n, v) in enumerate((('SootAmount', 0.8), ('DustAmount', 0.55), ('MossAmount', 0.85)))}
    col = node(m, 'VectorParameter', -1500, 1700, parameter_name='DustColor', default_value=unreal.LinearColor(0.15, 0.12, 0.08, 1))
    macro = custom(m, -1100, 1200, MACRO, 1, [('P', wp, '')], text='Macro tone')
    s = custom(m, -700, 200, SURFACE, 3, [('C', bc, 'RGB'), ('Orm', orm, 'RGB'), ('Vc', vc, ''), ('Nw', nw, ''), ('Macro', macro, ''), ('Soot', num['SootAmount'], ''), ('Dust', num['DustAmount'], ''),
                                          ('Moss', num['MossAmount'], ''), ('DustCol', col, '')], extra=(('Dirt', 2),), text='Layers of dirt')
    rough = custom(m, -300, 500, 'return saturate(O.g + 0.2 * D.y);', 1, [('O', orm, 'RGB'), ('D', s, 'Dirt')], text='Dust and moss are dull')
    metal = custom(m, -300, 650, 'return saturate(O.b * (1 - D.x));', 1, [('O', orm, 'RGB'), ('D', s, 'Dirt')], text='Dirt hides the metal')
    P = unreal.MaterialProperty
    for e, out, prop in ((s, 'return', P.MP_BASE_COLOR), (nrm, 'RGB', P.MP_NORMAL), (rough, '', P.MP_ROUGHNESS), (metal, '', P.MP_METALLIC), (orm, 'R', P.MP_AMBIENT_OCCLUSION)):
        ok = MEL.connect_material_property(e, out, prop) or MEL.connect_material_property(e, '', prop)
        assert ok, prop
    MEL.recompile_material(m)
    st = MEL.get_statistics(m)
    log('master: pixel instructions', st.get_editor_property('num_pixel_shader_instructions'), 'samplers', st.get_editor_property('num_samplers'))
    save(m)
    return m


def materials():
    m = master()
    for n, (soot, dust, moss, col) in LOOK.items():
        name = 'MI_VEL_BRG_' + n
        if not want(name):
            continue
        path = HOME + '/Materials/' + name
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, HOME + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, m)
        for par, suf in (('BaseColor', 'BC'), ('Normal', 'N'), ('ORM', 'ORM')):
            t = unreal.load_asset(HOME + '/Textures/T_VEL_BRG_%s_%s' % (n, suf))
            MEL.set_material_instance_texture_parameter_value(mi, par, t)
            assert t and MEL.get_material_instance_texture_parameter_value(mi, par) == t, (n, par)
        for par, v in (('SootAmount', soot), ('DustAmount', dust), ('MossAmount', moss)):
            MEL.set_material_instance_scalar_parameter_value(mi, par, v)
        MEL.set_material_instance_vector_parameter_value(mi, 'DustColor', unreal.LinearColor(*col, 1.0))
        MEL.update_material_instance(mi)
        save(mi)
    log('materials', len(LOOK) + 1)


# ---- meshes --------------------------------------------------------------------------------------------------------------
def import_options(target):
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, build_nanite=False, remove_degenerates=True,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        target.set_editor_property(k, v)


def meshes(source=KIT + 'FBX/'):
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
            task.filename, task.destination_path, task.destination_name = source + '%s.fbx' % n, HOME + '/Meshes', n
            task.automated, task.replace_existing, task.save, task.options = True, True, False, ui
            TOOLS.import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    for n in names:
        finish_mesh(n)


def set_slots(mesh):
    """Every slot gets the name and the material that the FBX asks for. A reimport over an existing mesh keeps the old slot name; only the imported name is new."""
    rows = list(mesh.get_editor_property('static_materials'))
    for i, row in enumerate(rows):
        s = str(row.get_editor_property('imported_material_slot_name'))
        m = next((unreal.load_asset(h + '/Materials/' + s) for h in (HOME, LIVE) if EAL.does_asset_exist(h + '/Materials/' + s)), None)
        if not m:
            report['bad'].append('%s slot %s' % (mesh.get_name(), s))
            log('BAD slot', mesh.get_name(), i, s)
            continue
        row.set_editor_property('material_slot_name', s)
        row.set_editor_property('material_interface', m)
    mesh.set_editor_property('static_materials', rows)


def slots():
    """Repairs only the slots of meshes that are already there: no import, no geometry."""
    for n in sorted(KITJ):
        if want(n):
            mesh = unreal.load_asset(HOME + '/Meshes/' + n)
            set_slots(mesh)
            save(mesh)
            check_mesh(n)


def wrong_slots(mesh, n):
    """What each slot holds against what it should: name, imported name and material alike; and each section of the four stone decks against the triangles of that material in the FBX."""
    rows = mesh.get_editor_property('static_materials')
    has = [r.get_editor_property('material_interface') for r in rows]
    has = [m.get_name() if m else None for m in has]
    out = ['%d %s/%s/%s' % (i, r.get_editor_property('material_slot_name'), r.get_editor_property('imported_material_slot_name'), m) for i, (r, m) in enumerate(zip(rows, has))
           if not str(r.get_editor_property('material_slot_name')) == str(r.get_editor_property('imported_material_slot_name')) == m]
    if set(has) != set(KITJ[n]['slots']):
        out.append('materials %s, FBX %s' % (sorted(set(map(str, has)) - set(KITJ[n]['slots'])), sorted(set(KITJ[n]['slots']) - set(map(str, has)))))
    if n in SLOT_TRIS:
        got = {}
        for k in range(mesh.get_num_sections(0)):
            m = has[SMS.get_lod_material_slot(mesh, 0, k)]
            got[m] = got.get(m, 0) + len(unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, k)[1]) // 3
        if got != SLOT_TRIS[n]:
            out.append('sections %s' % {m: (got.get(m), SLOT_TRIS[n].get(m)) for m in set(got) | set(SLOT_TRIS[n]) if got.get(m) != SLOT_TRIS[n].get(m)})
    return out


def finish_mesh(n):
    mesh, k = unreal.load_asset(HOME + '/Meshes/' + n), KITJ[n]
    assert mesh, 'import made nothing for ' + n
    ns = mesh.get_editor_property('nanite_settings')
    ns.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', ns)
    set_slots(mesh)
    mesh.set_editor_property('light_map_coordinate_index', 1)
    mesh.set_editor_property('light_map_resolution', 64)
    if k['tris'] > 2000:
        o = unreal.StaticMeshReductionOptions()
        o.set_editor_property('auto_compute_lod_screen_size', False)
        o.set_editor_property('reduction_settings', [unreal.StaticMeshReductionSettings(percent_triangles=a, screen_size=b) for a, b in LODS])
        SMS.set_lods(mesh, o)
    if not k['hulls']:
        SMS.remove_collisions(mesh)
        mesh.set_editor_property('has_navigation_data', False)
    body = mesh.get_editor_property('body_setup')
    if body:
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        inst = body.get_editor_property('default_instance')
        inst.set_editor_property('collision_profile_name', 'GroundNoBuilding' if k['hulls'] else 'NoCollision')
        body.set_editor_property('default_instance', inst)
    save(mesh)
    check_mesh(n)


def check_mesh(n):
    """Reads the saved mesh again and compares it with the FBX: size and place, hulls, LODs, colours, slots, Nanite."""
    mesh, k = unreal.load_asset(HOME + '/Meshes/' + n), KITJ[n]
    body = mesh.get_editor_property('body_setup')
    # the vertices of the full mesh, not the bounding box: after a rebuild Unreal's box also holds the reduced levels, which stand out up to 6 cm
    v = [p for i in range(mesh.get_num_sections(0)) for p in unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, i)[0]]
    err = max(abs(p - q) for p, q in zip([f(getattr(p, a) for p in v) for f in (min, max) for a in 'xyz'], k['min'] + k['max']))
    hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
    ok = err < 2 and hulls == k['hulls'] and (len(tris) == 3 or k['tris'] <= 2000) and SMS.has_vertex_colors(mesh)
    report['meshes'][n] = dict(ok=ok, err=round(err, 1), hulls=hulls, tris=tris)
    slots = [m.get_editor_property('material_interface') for m in mesh.get_editor_property('static_materials')]
    if not all(m and m.get_path_name().startswith((HOME + '/', LIVE + '/')) for m in slots) or mesh.get_editor_property('nanite_settings').get_editor_property('enabled'):
        ok = report['meshes'][n]['ok'] = False
    wrong = wrong_slots(mesh, n)
    if wrong:
        ok = report['meshes'][n]['ok'] = False
        log('BAD slots', n, *wrong)
    if not ok:
        report['bad'].append(n)
        log('BAD mesh', n, 'err %.1f hulls %d/%d tris %s colours %s' % (err, hulls, k['hulls'], tris, SMS.has_vertex_colors(mesh)))


# ---- navigation areas ----------------------------------------------------------------------------------------------------
AGENTS = re.findall(r'^\+SupportedAgents=\(Name="(\w+)"', open(ROOT + 'Config/DefaultEngine.ini', encoding='utf-8', errors='ignore').read(), re.M)


def area(name, open_for):
    """Own meta area: normal ground for the named agents, closed for the others."""
    path = HOME + '/' + name
    if EAL.does_asset_exist(path):
        return EAL.load_blueprint_class(path)
    assert AGENTS == ['Character', 'LightTank', 'MediumTank', 'HeavyTank'], AGENTS
    f = unreal.BlueprintFactory()
    f.set_editor_property('parent_class', unreal.NavAreaMeta_SwitchByAgent)
    bp = TOOLS.create_asset(name, HOME, unreal.Blueprint, f)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for i, a in enumerate(AGENTS):
        cdo.set_editor_property('agent%d_area' % i, (unreal.NavArea_Default if a in open_for else unreal.NavArea_Null).static_class())
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    log(name, [cdo.get_editor_property('agent%d_area' % i).get_name() for i in range(len(AGENTS))])
    save(bp)
    return bp.generated_class()


INFANTRY = lambda: area('BP_NavArea_VEL_InfantryOnly', AGENTS[:1])
LIGHT = lambda: area('BP_NavArea_VEL_LightOnly', AGENTS[:2])


def nav_rows(i):
    """Boxes of a piece in its local frame, metres: (x0, x1, y0, y1, z0, z1, area, when). when: b broken, m mended, a always."""
    L = plan.frame(i)[2] / 2
    if i in ('f1', 'f2', 's1', 's2', 's3', 's4'):
        if i[0] == 's':
            return [(-L - 0.9, L + 0.9, -3.3, 3.3, -1.0, 10.0, 'infantry', 'a')]
        x0, x1 = (-25.0, 23.6) if i == 'f1' else (-17.5, 27.0)
        return [(x0 - 0.5, x1 + 0.5, -3.3, 3.3, -0.6, 1.6, 'infantry', 'a')]
    if i[0] == 'r':
        return [r for s in (-1, 1) for r in ((-L + 1.0, L - 0.5, min(s * 6.9, s * 8.7), max(s * 6.9, s * 8.7), -1.0, 10.0, 'closed', 'a'),
                                             (-L + 1.0, L - 0.5, min(s * 6.3, s * 6.9), max(s * 6.3, s * 6.9), -1.0, 10.0, 'infantry', 'a'))]
    ends = dict(hb1=(-23.4, 22.8), hb2=(-24.4, 24.4), nb1=(-28.2, 27.9), nb2=(-22.9, 25.9))[i]
    rows = []
    for s in (-1, 1):
        a, b = ends
        spans = [(a, b)] if (i, s) != ('hb2', 1) else [(-29.4, -22.4), (15.6, 23.2)]
        for a, b in spans:
            rows.append((a, b, min(s * 5.95, s * 7.4), max(s * 5.95, s * 7.4), -0.6, 1.6, 'closed', 'a'))
            rows.append((a, b, min(s * 5.3, s * 5.95), max(s * 5.3, s * 5.95), -0.6, 1.6, 'infantry', 'a'))
    if i == 'hb2':
        rows += [(-22.4, 15.6, 0.95, 7.4, -0.6, 1.6, 'closed', 'b'),            # the torn half
                 (-23.4, 16.6, -5.3, 0.95, -0.6, 1.6, 'light', 'b'),            # seven metres: no medium or heavy tank
                 (-24.9, -22.4, 1.3, 5.95, -0.6, 1.6, 'closed', 'b'), (15.6, 18.1, 1.3, 5.95, -0.6, 1.6, 'closed', 'b'),      # barriers
                 (-22.4, 15.6, 6.1, 7.4, -0.6, 1.6, 'closed', 'm'), (-22.4, 15.6, 5.3, 6.1, -0.6, 1.6, 'infantry', 'm')]
    return rows


def box_setup(i, r):
    """Centre, half size (cm, map orientation) and yaw of a row."""
    x0, x1, y0, y1, z0, z1 = r[:6]
    c, yaw, _ = plan.frame(i)
    p = plan.at(i, (x0 + x1) / 2, (y0 + y1) / 2)
    return (p[0] - c[0], p[1] - c[1], 50 * (z0 + z1)), (50 * (x1 - x0), 50 * (y1 - y0), 50 * (z1 - z0)), yaw


# ---- Blueprints ----------------------------------------------------------------------------------------------------------
PIECES = {                                             # Blueprint: (layout id, meshes; the first ones with hulls carry the way)
    'BP_VEL_HighBridge': ('hb1', ['HighBridge_Deck', 'HighBridge_Body', 'HighBridge_Banks']),
    'BP_VEL_NorthBridge1': ('nb1', ['NorthBridge1_Deck', 'NorthBridge1_Stone', 'NorthBridge1_Steel']),
    'BP_VEL_NorthBridge2': ('nb2', ['NorthBridge2_Deck', 'NorthBridge2_Stone', 'NorthBridge2_Concrete']),
    'BP_VEL_Footbridge1': ('f1', ['Footbridge1_Deck', 'Footbridge1_Steel', 'Footbridge1_Banks']),
    'BP_VEL_Footbridge2': ('f2', ['Footbridge2_Deck', 'Footbridge2_Steel', 'Footbridge2_Banks'])}
PIECES.update({'BP_VEL_Stair%d' % k: ('s%d' % k, ['Stair_S%d' % k]) for k in range(1, 5)})
PIECES.update({'BP_VEL_RampWalls%d' % k: ('r%d' % k, ['RampWalls_R%d' % k]) for k in range(1, 7)})
LOOSE = {'BP_VEL_Weir': 'Weir', 'BP_VEL_Culvert': 'Culvert', 'BP_VEL_RevetmentStone': 'Revetment_Stone', 'BP_VEL_RevetmentRails': 'Revetment_Rails',
         'BP_VEL_TrestleTimber': 'TrestleTimber'}


def mesh_comp(comp, mesh, nav=True):
    comp.set_editor_property('static_mesh', mesh)
    comp.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
    solid = bool(KITJ[mesh.get_name()]['hulls'])
    comp.set_collision_profile_name('GroundNoBuilding' if solid else 'NoCollision')
    comp.set_editor_property('can_ever_affect_navigation', nav and solid)
    comp.set_editor_property('receives_decals', True)
    comp.set_editor_property('generate_overlap_events', False)


def plain(name, i, parts):
    areas = dict(closed=unreal.NavArea_Null, infantry=INFANTRY(), light=LIGHT())
    rows = nav_rows(i) if i else []
    bp = lb.new_blueprint(name, unreal.Actor)
    w = {'Mesh_' + p: (unreal.StaticMeshComponent, True) for p in parts}
    w.update({'Nav_%02d' % k: (unreal.BoxComponent, True) for k in range(len(rows))})
    named = lb.sync_components(bp, w)
    for p in parts:
        mesh = unreal.load_asset(HOME + '/Meshes/SM_VEL_' + p)
        assert mesh, p
        mesh_comp(named['Mesh_' + p][1], mesh, nav=bool(i))
    for k, r in enumerate(rows):
        at, half, yaw = box_setup(i, r)
        c = named['Nav_%02d' % k][1]
        lb.nav_box(c, (at[0], at[1], at[2] - half[2], at[2] + half[2], half[0], half[1], yaw))
        c.set_editor_property('area_class_override', areas[r[6]])
    lb.finish(bp, name)
    report['blueprints'][name] = '%d meshes, %d nav boxes' % (len(parts), len(rows))


def broken():
    name = 'BP_VEL_BrokenBridge'
    cls = unreal.load_class(None, '/Script/RTS_Survival.VelbertBrokenBridge')
    assert cls, 'this editor has no AVelbertBrokenBridge'
    path = HOME + '/' + name
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property('parent_class', cls)
        bp = TOOLS.create_asset(name, HOME, unreal.Blueprint, f)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for prop in ('Body', 'Deck', 'Banks', 'Rubble', 'Barrier', 'Trestles', 'Beams', 'Planks'):
        mesh = unreal.load_asset(HOME + '/Meshes/SM_VEL_BrokenBridge_' + prop)
        assert mesh, prop
        cdo.get_editor_property(prop.lower() + '_mesh').set_editor_property('static_mesh', mesh)
    areas = dict(closed=unreal.NavArea_Null.static_class(), infantry=INFANTRY(), light=LIGHT())
    out = []
    for r in nav_rows('hb2'):
        at, half, yaw = box_setup('hb2', r)
        b = unreal.VelbertBridgeNavBox()
        for k, v in dict(center=unreal.Vector(*at), half_size=unreal.Vector(*half), yaw=yaw, area_class=areas[r[6]], is_used_when_broken=r[7] in 'ab', is_used_when_mended=r[7] in 'am').items():
            b.set_editor_property(k, v)
        out.append(b)
    cdo.set_editor_property('nav_boxes', out)
    fx = []
    table = json.load(open(KIT + 'effects.json')) if os.path.exists(KIT + 'effects.json') else {}
    for row in table.get('stages', []):
        e = unreal.WarsawPropEffect()
        e.set_editor_property('system', unreal.load_asset(row['system']) if row.get('system') else None)
        e.set_editor_property('sound', unreal.load_asset(row['sound']) if row.get('sound') else None)
        e.set_editor_property('offset', unreal.Vector(*row['offset']))
        e.set_editor_property('scale', row['scale'])
        fx.append(e)
    cdo.set_editor_property('stage_effects', fx)
    for prop in ('stage_attenuation', 'stage_concurrency'):
        if table.get(prop):
            a = unreal.load_asset(table[prop])
            assert a, table[prop]
            cdo.set_editor_property(prop, a)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    report['blueprints'][name] = '8 meshes, %d nav boxes, %d stage effects' % (len(out), len(fx))


def blueprints():
    for name, (i, parts) in PIECES.items():
        if want(name):
            plain(name, i, parts)
    for name, part in LOOSE.items():
        if want(name):
            plain(name, None, [part])
    if want('BP_VEL_BrokenBridge'):
        broken()


def main():
    for stage, fn in (('tex', textures), ('mat', materials), ('mesh', meshes), ('slots', slots), ('bp', blueprints), ('check', lambda: [check_mesh(n) for n in sorted(KITJ) if want(n)])):
        if stage in STAGES:
            fn()
    json.dump(report, open('V:/RR_Velbert/bridges/build_report.json', 'w'), indent=1)
    log('DONE meshes %d blueprints %d bad %s' % (len(report['meshes']), len(report['blueprints']), report['bad']))


if __name__ == '__main__':
    main()
