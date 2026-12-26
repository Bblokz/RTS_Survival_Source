"""Warsaw house kit: import the meshes and build every Blueprint. Idempotent; never deletes a Blueprint.

  python ../run_locked.py ue tenements --debuggame -- sh ten_cmd.sh war_kit_build.py kit -nullrhi [KIT_STEPS=meshes,heaps,base,ruins,table] [KIT_ONLY=T16A+TC12A]
Source: WarsawTenements/{FBX,build_info.json} (generate_warsaw.py). Destination /Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/:
Meshes, Footprints (rubble aprons), Debris, Cover (BP_WAR_Heap_*), Blueprints (BP_WAR_House_Base + one BP_WAR_House_* per house).
The Blueprint work is the Berlin builder's (ruin_blueprints_build.py, cover_build.py, heap_cover_build.py), pointed at this folder.
BP_WAR_House_Base is a copy of BP_BerlinRuin_Base; only the two classes its death graph spawns are changed. The graph names those classes as
literals, so every remnant has its own copy, BP_WAR_House_Base_<plot>_<roof>: 'large' = BP_WAR_Remnant_<plot>_<roof> (once, at the house),
'small' = BP_WAR_DustSpot (an empty actor that removes itself; its places are only used for the dust before it). Values: war_death.py.
A house is one nav box over its whole plot: the layout makes the rows impassable, also after the house fell. Report: Saved/Warsaw/tenements/kit_build_report.json.
"""
import json
import os
import sys
import time

import unreal

P = 'D:/UE5Projects/RTS_Survival/'
sys.path.insert(0, P + 'Source/Tools/BerlinMap/ruinkit')
import cover_build as cb  # noqa: E402
import heap_cover_build as hb  # noqa: E402
import ruin_blueprints_build as B  # noqa: E402

EAL = unreal.EditorAssetLibrary
MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawTenements/'
SAVED = P + 'Saved/Warsaw/tenements/'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/'
MATS = ROOT + 'Materials/MI_WAR_'
FOLDER = {'ruin': ROOT + 'Meshes', 'heap': ROOT + 'Meshes', 'remnant': ROOT + 'Meshes', 'line': ROOT + 'Line', 'field': ROOT + 'Footprints', 'foot': ROOT + 'Footprints', 'debris': ROOT + 'Debris'}
BERLIN = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/'
INFO = json.load(open(MODEL + 'build_info.json'))
for _s in INFO.values():                                      # Blender is right-handed: Y changes sign on the way in
    _b = _s['bounds']
    _s['bounds'] = [_b[0], -_b[4], _b[2], _b[3], -_b[1], _b[5]]
REPORT = {'meshes': {}, 'heaps': {}, 'ruins': {}, 'errors': []}
COLOURS = ['Ochre', 'PinkGrey', 'GreenGrey', 'Grey', 'Cream']
ZONE_COLOURS = {'inner': COLOURS, 'any': COLOURS, 'old': ['Cream', 'PinkGrey', 'Ochre', 'GreenGrey'], 'praga': ['Grey', 'Ochre', 'Cream', 'GreenGrey']}
RUINS = [n for n, s in INFO.items() if s['type'] == 'ruin']
OWN_COLOUR = {n: ZONE_COLOURS[INFO[n]['zone']][i % len(ZONE_COLOURS[INFO[n]['zone']])] for i, n in enumerate(RUINS)}



def colours_of(name):
    """Own colour first, then two more."""
    c = ZONE_COLOURS[INFO[name]['zone']]
    i = c.index(OWN_COLOUR[name])
    return [c[(i + k) % len(c)] for k in (0, 1, 2)]


B.ROOT, B.MESHES, B.DEBRIS, B.BLUEPRINTS, B.BASE_NAME = ROOT, ROOT + 'Meshes', ROOT + 'Debris', ROOT + 'Blueprints', 'BP_WAR_House_Base'
B.HOLES_MI, B.DUST_COLOR = MATS + 'Wall_Grey_Holes', (0.33, 0.28, 0.23, 1.0)                 # brick and plaster dust
cb.COVER, cb.HOLES_MI = ROOT + 'Cover', MATS + 'Wall_Grey_Holes'
REMNANTS = sorted(n[7:] for n, _s in INFO.items() if _s['type'] == 'remnant')                       # Remnant_160x130_SH
HEAP_STATS = {'Heap_S': (1200, 8), 'Heap_L': (1800, 10), 'Heap_Floors': (1600, 10), 'Heap_BankA': (2600, 12), 'Heap_BankB': (2200, 12),
              'Heap_Mound': (4000, 15), 'Heap_Cellar': (2400, 12)}
LINE_COLOUR = {'SM_WAR_Line_Front8_A': 'Ochre', 'SM_WAR_Line_Front8_B': 'PinkGrey', 'SM_WAR_Line_Front12_A': 'GreenGrey', 'SM_WAR_Line_Front12_B': 'Cream'}
INFANTRY_ONLY = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Terrain/BP_NavArea_WAR_InfantryOnly.BP_NavArea_WAR_InfantryOnly_C'     # of the terrain, read only
REMNANT_STATS = {k: (3000 + 20 * round(INFO['SM_WAR_' + k]['w'] * INFO['SM_WAR_' + k]['d']), 15) for k in REMNANTS}


sys.path.insert(0, P + 'Source/Tools/WarsawMap/tenements')
import war_death as WD  # noqa: E402


def top_of(name):
    return INFO[name]['bounds'][5]


def death_class(name):
    top, area = top_of(name), INFO[name]['w'] * INFO[name]['d']
    return 'stub' if area < 40 else 'hero' if top > 1500 and area > 150 else 'tall' if top > 1200 else 'two_storey' if top > 750 else 'one_storey'


def stats(name):
    """hole class, health, damage reduction: the Berlin values of the same size."""
    top, area = top_of(name), INFO[name]['w'] * INFO[name]['d']
    if area < 40:
        return 'stub', 900, 5
    if area < 70:
        return 'filler', 1800, 8
    return ('hero', 5000, 15) if top > 1500 else ('slab', 3600, 10) if top > 1100 else ('filler', 2600, 10)


# the lookup uses the text before the first underscore: our ids have none
B.DEATH_CLASS_OF, B.HEAP_SPOT, B.PIECES = {INFO[n]['id']: death_class(n) for n in RUINS}, {}, {}
B.DEATH_PIECE = {}                                                    # sink, tilt and dust come from war_death.py


def log(text):
    unreal.log_warning('WAR_TEN ' + text)


def import_fbx(names):
    cb.MODEL = MODEL
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        for name in names:
            cb.MESHES = FOLDER[INFO[name]['type']]
            cb.import_mesh(name)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')


def reduce_lods(mesh, tris):
    steps = [(1.0, 1.0)] + ([(0.42, 0.38), (0.16, 0.17)] if tris > 2000 else [(0.45, 0.28)] if tris > 700 else [])
    opt = unreal.StaticMeshReductionOptions()
    opt.set_editor_property('auto_compute_lod_screen_size', False)
    opt.set_editor_property('reduction_settings', [unreal.StaticMeshReductionSettings(percent_triangles=a, screen_size=b) for a, b in steps])
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    sms.set_lods(mesh, opt)
    return [mesh.get_num_triangles(i) for i in range(sms.get_lod_count(mesh))]


def finish_mesh(name):
    st = INFO[name]
    mesh = unreal.load_asset(FOLDER[st['type']] + '/' + name)
    slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    if any(s not in ('M_WAR_Wall', 'M_WAR_Rubble') for s in slots) or (st['type'] == 'ruin' and slots != ['M_WAR_Wall', 'M_WAR_Rubble']):
        raise RuntimeError('%s: slots %s' % (name, slots))
    for i, slot in enumerate(slots):
        if slot == 'M_WAR_Rubble':
            kind = 'Rubble_Foot' if st['type'] in ('foot', 'field') else 'Rubble'
        else:
            kind = 'Wall_' + (LINE_COLOUR.get(name, 'Grey') if st['type'] == 'line' else OWN_COLOUR[name] if name in OWN_COLOUR else 'Grey_Holes' if st['type'] == 'debris' else 'Grey')
        mesh.set_material(i, unreal.load_asset(MATS + kind))
    mesh.set_editor_property('light_map_coordinate_index', 1)
    lods = reduce_lods(mesh, st['tris']) if st['type'] != 'debris' else [st['tris']]
    hulls = len(B.hull_boxes(mesh))
    if st['type'] in ('ruin', 'heap', 'remnant', 'line') and hulls != st['hulls']:
        raise RuntimeError('%s: %d hulls arrived, Blender made %d' % (name, hulls, st['hulls']))
    if st['type'] in ('foot', 'field'):
        mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    mesh.modify()
    if not unreal.EditorLoadingAndSavingUtils.save_packages([mesh.get_outermost()], False):
        REPORT['errors'].append(name + ': not saved (file held by another editor?)')
    box = mesh.get_bounding_box()
    got = [round(v, 1) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)]
    if max(abs(a - b) for a, b in zip(got, st['bounds'])) > 3:
        REPORT['errors'].append('%s: bounds %s, Blender says %s' % (name, got, st['bounds']))
    REPORT['meshes'][name] = dict(lods=lods, hulls=hulls, bounds=got)


def debris():
    return [unreal.load_asset(ROOT + 'Debris/SM_WAR_Debris_%d' % i) for i in range(6)]


def build_heaps(only):
    before, base = cb.parent_snapshot(), unreal.load_asset(BERLIN + 'Cover/BP_BerlinCover_Base')
    for key, (health, reduction) in {**HEAP_STATS, **REMNANT_STATS}.items():
        if 'SM_WAR_' + key not in INFO or (only and key not in only and not ('Remnants' in only and key in REMNANT_STATS)):
            continue
        mesh = unreal.load_asset(FOLDER['heap'] + '/SM_WAR_' + key)
        hulls = cb.hull_points(mesh)
        boxes = cb.nav_boxes(hulls)
        clear = boxes                                          # cover sockets keep out of these
        if key in REMNANT_STATS:
            # vehicles keep off the whole plot; infantry only off the wall stumps, so nobody who stood at or in the house is shut in
            hx, hy = INFO['SM_WAR_' + key]['d'] * 50.0 - 10, INFO['SM_WAR_' + key]['w'] * 50.0 - 10
            plot = dict(cx=0.0, cy=0.0, hu=hx, hv=hy, yaw=0.0, z0=0.0, z1=cb.NAV_BOX_TOP, rect=(0.0, 0.0, hx, hy, 0.0), area=unreal.load_class(None, INFANTRY_ONLY))
            clear = [dict(plot)]
            boxes = [plot] + [b for b in boxes if 2 * min(b['hu'], b['hv']) <= cb.WALL_MAX_THICKNESS and b['z1'] > 60]
        sockets = hb.make_sockets(hulls, clear, 15.0)
        hb.apply_sockets(mesh, sockets)
        hb.HEAPS[key] = (None, None, health, reduction, 15.0)
        make = cb.get_or_create_blueprint                      # the Berlin function writes its own names: give it ours
        hb.cb.get_or_create_blueprint = lambda _n, b, k=key: make('BP_WAR_' + k, b)
        set_box = cb.setup_nav_box
        cb.setup_nav_box = lambda comp, box, area=None: set_box(comp, box, area or box.get('area'))
        try:
            info = hb.build_blueprint(key, mesh, hulls, boxes, debris(), base)
        finally:
            hb.cb.get_or_create_blueprint, cb.setup_nav_box = make, set_box
        REPORT['heaps'][key] = dict(info, sockets=len(sockets), nav_boxes=len(boxes))
        if len(sockets) < 3:
            REPORT['errors'].append('%s: only %d cover sockets' % (key, len(sockets)))
    if before != cb.parent_snapshot():
        REPORT['errors'].append('BP_NaturalCover changed in memory')


def dust_spot():
    path = ROOT + 'Cover/BP_WAR_DustSpot'
    if not EAL.does_asset_exist(path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property('parent_class', unreal.Actor)
        unreal.AssetToolsHelpers.get_asset_tools().create_asset('BP_WAR_DustSpot', ROOT + 'Cover', unreal.Blueprint, factory)
    bp = unreal.load_asset(path)
    unreal.get_default_object(bp.generated_class()).set_editor_property('initial_life_span', 0.1)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    if not EAL.save_loaded_asset(bp, False):
        REPORT['errors'].append('BP_WAR_DustSpot: not saved')


def base_name(remnant):
    return B.BASE_NAME + remnant[len('Remnant'):]


def build_base():
    """The plain base (all houses inherit from it by class or by copy) and one copy of it per remnant."""
    dust_spot()
    plain, edits = ROOT + 'Blueprints/' + B.BASE_NAME, []
    if not EAL.does_asset_exist(plain) and EAL.duplicate_asset(BERLIN + 'Blueprints/BP_BerlinRuin_Base', plain) is None:
        raise RuntimeError('duplicate of the death base failed')
    for key in REMNANTS:
        name = base_name(key)
        path = ROOT + 'Blueprints/' + name
        if not EAL.does_asset_exist(path) and EAL.duplicate_asset(plain, path) is None:
            raise RuntimeError('duplicate failed: ' + name)
        if not B.base_death_ready(unreal.load_asset(path)):
            raise RuntimeError(name + ' has no death graph')
        nodes = [n for n in ('K2Node_SpawnActorFromClass_%d' % i for i in range(3000)) if unreal.find_object(None, '%s.%s:SpawnDeathHeaps.%s' % (path, name, n)) is not None]
        if len(nodes) != 2:
            raise RuntimeError('%s: expected two spawn nodes, found %s' % (name, nodes))
        edits.append({'blueprint': path, 'edits': [{'graph': 'SpawnDeathHeaps', 'node': n, 'pin': 'Class', 'value': ROOT + 'Cover/BP_WAR_%s.BP_WAR_%s_C' % (c, c)}
                                                   for n, c in zip(nodes, ('DustSpot', key))]})
    json.dump(edits, open(SAVED + 'pin_edits.json', 'w'), indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'RTS.Blueprint.SetPinDefaults ' + SAVED + 'pin_edits.json')


def adopt(name):
    """The base of this house's remnant; an existing house Blueprint moves over to it."""
    base, path = unreal.load_asset(ROOT + 'Blueprints/' + base_name(INFO[name]['remnant'])), ROOT + 'Blueprints/BP_WAR_House_' + INFO[name]['id']
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
        if not unreal.MathLibrary.class_is_child_of(bp.generated_class(), base.generated_class()):
            unreal.BlueprintEditorLibrary.reparent_blueprint(bp, base.generated_class())
            log('%s now inherits from %s' % (bp.get_name(), base.get_name()))
    return base


def build_ruin(name):
    base = adopt(name)
    st, mesh = INFO[name], unreal.load_asset(FOLDER['ruin'] + '/' + name)
    suffix = st['id']
    kind, health, reduction = stats(name)
    hulls = B.hull_boxes(mesh)
    hx, hy = st['d'] * 50.0 - 10, st['w'] * 50.0 - 10
    boxes = [(-hx, -hy, 0.0, hx, hy, 400.0)]
    aims = B.aim_points(hulls, B.CLASSES[kind]['aims'])
    bp, created = B.get_or_create_blueprint('BP_WAR_House_' + suffix, base)
    named = B.ensure_components(bp, 1)
    B.setup_mesh_template(named['StaticMesh'][1], mesh)
    B.HOLES_MI = MATS + 'Wall_%s_Holes' % OWN_COLOUR[name]
    B.setup_holes_template(named['WallHoleDamage'][1], kind, False, debris(), True, suffix)
    B.setup_nav_box(named['NavBlock_00'][1], boxes[0], True)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    B.death_heaps = lambda s, row: ({'DeathHeapsSmall': [], 'DeathHeapsLarge': []}, [])       # war_death.py sets them
    values, death = B.death_defaults(suffix, mesh)
    if death['class'] != death_class(name):
        raise RuntimeError('%s dies as %s, not as %s' % (suffix, death['class'], death_class(name)))
    values.update(health=float(health), damage_reduction=float(reduction), aim_offset_points=aims)
    for key, value in values.items():
        cdo.set_editor_property(key, value)
    WD.assign(cdo, WD.death(st))                        # sink, tilt and dust from this house's own footprint
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = EAL.save_loaded_asset(bp, False)
    if not saved:
        UNSAVED.append(bp)
    REPORT['ruins'][suffix] = dict(created=created, saved=bool(saved), hole_class=kind, death=death_class(name), health=health, reduction=reduction,
                                   colour=OWN_COLOUR[name], remnant=st['remnant'], aims=len(aims))


def build_colours(name):
    """The same house in two more plaster colours: child Blueprints that change only the wall material and its hole twin."""
    suffix, parent = INFO[name]['id'], unreal.load_asset(ROOT + 'Blueprints/BP_WAR_House_' + INFO[name]['id'])
    for colour in colours_of(name)[1:]:
        bp, _ = B.get_or_create_blueprint('BP_WAR_House_%s_%s' % (suffix, colour), parent)
        named = cb._named(bp)
        cb._own(bp, named, 'StaticMesh').set_editor_property('override_materials', [unreal.load_asset(MATS + 'Wall_' + colour)])
        cb._own(bp, named, 'WallHoleDamage').set_editor_property('DamagedMaterials', [unreal.load_asset(MATS + 'Wall_%s_Holes' % colour)])
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        if not EAL.save_loaded_asset(bp, False):
            UNSAVED.append(bp)


def table():
    """kit_table.json: what place.py and the other agents read. Unreal axes, cm."""
    houses = {}
    for name in RUINS:
        st = INFO[name]
        houses[st['id']] = dict(blueprint=ROOT + 'Blueprints/BP_WAR_House_' + st['id'], mesh=ROOT + 'Meshes/' + name, foot=ROOT + 'Footprints/' + st['foot'], zone=st['zone'],
                                width_y=round(st['w'] * 100), depth_x=round(st['d'] * 100), corner=st['corner'], remnant=st['remnant'], grade=st['grade'], height=round(top_of(name)), tris=st['tris'],
                                colours=colours_of(name))
    out = dict(axes='Unreal cm. Pivot = plot centre on the ground. Street front = local +X. Width runs along Y. Corner houses: second front on local -Y.',
               grade='1 nearly whole .. 5 heap', scale='1.0 to 1.1, never negative', foot='rubble apron, same transform, no collision, stays when the house falls',
               colours='the first colour is the Blueprint itself, the others are <blueprint>_<colour>', materials=MATS + 'Wall_<colour> and _Holes', houses=houses,
               heaps={k: dict(blueprint=ROOT + 'Cover/BP_WAR_' + k, mesh=ROOT + 'Meshes/SM_WAR_' + k, bounds=INFO['SM_WAR_' + k]['bounds'], tris=INFO['SM_WAR_' + k]['tris'])
                      for k in HEAP_STATS if 'SM_WAR_' + k in INFO},
               remnants={k: dict(blueprint=ROOT + 'Cover/BP_WAR_' + k, mesh=ROOT + 'Meshes/SM_WAR_' + k, bounds=INFO['SM_WAR_' + k]['bounds'], tris=INFO['SM_WAR_' + k]['tris']) for k in REMNANTS},
               fields={n[7:]: dict(mesh=ROOT + 'Footprints/' + n, bounds=s['bounds'], tris=s['tris']) for n, s in INFO.items() if s['type'] == 'field'})
    json.dump(out, open(SAVED + 'kit_table.json', 'w'), indent=1)


def save_again():
    """An editor that has the map open holds the files for a moment (error 32): try again for KIT_WAIT minutes."""
    end = time.time() + 60 * float(os.environ.get('KIT_WAIT', '4'))
    while UNSAVED and time.time() < end:
        time.sleep(15)
        UNSAVED[:] = [bp for bp in UNSAVED if not EAL.save_loaded_asset(bp, False)]
    if UNSAVED:
        REPORT['errors'].append('not saved, build again with KIT_ONLY=' + '+'.join(sorted({bp.get_name()[13:].split('_')[0] for bp in UNSAVED})))


UNSAVED = []


def line_table():
    """line_table.json: the pieces that close the building line between houses. Unreal axes, cm."""
    rows = {}
    for name, st in INFO.items():
        if st['type'] != 'line':
            continue
        boxes = []
        if st['hulls']:
            for b in cb.nav_boxes(cb.hull_points(unreal.load_asset(FOLDER['line'] + '/' + name))):
                boxes.append([round(b['cx']), round(b['cy']), round(b['hu']), round(b['hv']), round(b['yaw'], 1), round(b['z1'])])
        rows[name[12:]] = dict(mesh=FOLDER['line'] + '/' + name, along_the_line=round(st['width'] * 100), bounds=st['bounds'], tris=st['tris'], colour=LINE_COLOUR.get(name, 'Grey'),
                               nav_boxes_cx_cy_halfx_halfy_yaw_top=boxes)
    json.dump(dict(origin='on the building line = the front face of the houses, middle of the piece, on the ground', axes='local +X looks to the street, the piece stands behind the line (X below 0), loose brick to X +125',
                   use='static instances, two materials each; collision is in the mesh (simple hulls); scale 0.95 to 1.05; mirror not allowed', pieces=rows), open(SAVED + 'line_table.json', 'w'), indent=1)


def run():
    steps = os.environ.get('KIT_STEPS', 'meshes,heaps,base,ruins,table').split(',')
    only = os.environ.get('KIT_ONLY')
    only = only.split('+') if only else None
    names = [n for n, s in INFO.items() if s['type'] in FOLDER and (not only or s.get('id', n[7:]) in only or (s['type'] == 'foot' and 'Feet' in only) or (s['type'] == 'remnant' and 'Remnants' in only) or (s['type'] == 'line' and 'Line' in only))]
    if 'meshes' in steps:
        import_fbx(names)
        for name in names:
            finish_mesh(name)
    if 'heaps' in steps:
        build_heaps(only)
    if 'base' in steps:
        build_base()
    if 'ruins' in steps:
        for name in names:
            if INFO[name]['type'] == 'ruin':
                build_ruin(name)
                build_colours(name)
        save_again()
        json.dump({'pieces': {INFO[n]['id']: {'dead': [dict(mesh='SM_WAR_Remnant', x=0, y=0, yaw=0, scale=1.0)]} for n in RUINS}}, open(SAVED + 'dead_heaps.json', 'w'), indent=1)
    if 'table' in steps:
        table()
        line_table()


try:
    run()
except Exception as error:  # noqa: BLE001
    REPORT['errors'].append(repr(error))
    log('FAILED %r' % error)
    raise
finally:
    json.dump(REPORT, open(SAVED + 'kit_build_report.json', 'w'), indent=1)
    log('done: %d meshes, %d heaps, %d ruins, errors %s' % (len(REPORT['meshes']), len(REPORT['heaps']), len(REPORT['ruins']), REPORT['errors']))
