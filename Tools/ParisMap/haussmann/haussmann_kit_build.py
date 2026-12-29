"""Paris Haussmann ruin kit: import the meshes and build every Blueprint. Idempotent; never deletes a Blueprint.

  python ../run_locked.py ue paris-haussmann --debuggame -- sh haussmann_cmd.sh haussmann_kit_build.py kit -nullrhi [KIT_STEPS=meshes,base,heaps,ruins,table]
Source: D:/Blender/.../Environment/ParisHaussmann (generate_haussmann.py: FBX/, FBX/LOD/, build_info.json).
Destination /Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/: Meshes (SM_ParisHaus_*), Footprints (SM_ParisFoot_*),
Debris, Cover (BP_ParisHeap_*), Blueprints (BP_ParisHaus_Base + one BP_ParisHaus_* per ruin).
The Blueprint work is the Berlin builder's (ruin_blueprints_build.py, cover_build.py, heap_cover_build.py): imported, pointed at
the Paris folder, no Berlin asset is saved. BP_ParisHaus_Base is a copy of BP_BerlinRuin_Base with its death graph; only the
two heap classes it spawns are changed (RTS.Blueprint.SetPinDefaults). Report: Saved/Paris/haussmann/kit_build_report.json.
"""
import json
import math
import os
import sys

import unreal

P = 'D:/UE5Projects/RTS_Survival/'
sys.path.insert(0, P + 'Source/Tools/BerlinMap/ruinkit')
import cover_build as cb  # noqa: E402
import heap_cover_build as hb  # noqa: E402
import ruin_blueprints_build as B  # noqa: E402
sys.path.insert(0, P + 'Source/Tools/ParisMap/ruinlook')
import look_meshes  # noqa: E402

EAL = unreal.EditorAssetLibrary
MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann/'
SAVED = P + 'Saved/Paris/haussmann/'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/'
MATS = ROOT + 'Materials/MI_ParisRuin_'
FOLDER = {'ruin': ROOT + 'Meshes', 'heap': ROOT + 'Meshes', 'foot': ROOT + 'Footprints', 'debris': ROOT + 'Debris'}
BERLIN_BASE = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_Base'
INFO = json.load(open(MODEL + 'build_info.json'))
REPORT = {'meshes': {}, 'heaps': {}, 'ruins': {}, 'errors': []}

# ---- Berlin builders pointed at this kit
B.ROOT, B.MESHES, B.DEBRIS, B.BLUEPRINTS = ROOT, ROOT + 'Meshes', ROOT + 'Debris', ROOT + 'Blueprints'
B.HOLES_MI, B.BASE_NAME = MATS + 'Wall_Holes', 'BP_ParisHaus_Base'
B.DUST_COLOR = (0.36, 0.32, 0.25, 1.0)             # limestone dust
cb.COVER, cb.HOLES_MI = ROOT + 'Cover', MATS + 'Wall_Holes'
CLASS_OF = {'F1': 'hero', 'C1': 'hero', 'F2': 'tall', 'P1': 'tall', 'F3': 'two_storey', 'F4': 'two_storey', 'Y1': 'two_storey', 'B1': 'two_storey',
            'C2': 'two_storey', 'P2': 'two_storey', 'F5': 'one_storey', 'F6': 'one_storey', 'B3': 'one_storey', 'B2': 'one_storey',
            'F7': 'stub', 'F8': 'stub'}
# the Berlin builder looks the class up by the whole id: a variant (F1B) needs its own row or it dies like a one-storey piece
CLASS_OF.update({st['id']: CLASS_OF[st['id'][:2]] for st in INFO.values() if st['type'] == 'ruin'})
B.DEATH_CLASS_OF, B.HEAP_SPOT = CLASS_OF, {}
# what still stands after the sink: a facade foot, never a tall wall. The gateway goes deep, or its arch would stay low over an open passage.
B.DEATH_PIECE = {'F6_Gateway16': dict(sink=0.62), 'P1_PartyWall': dict(sink=0.68), 'F1_FacadeWhole16': dict(sink=0.68), 'F1B_FacadeWhole16': dict(sink=0.68), 'C1_CornerDome': dict(sink=0.66)}
# suffix id -> (hole class, health, damage reduction): the Berlin values of the same size
STATS = {'F1': ('hero', 5000, 15), 'F2': ('slab', 4000, 10), 'F3': ('slab', 3000, 10), 'F4': ('slab', 2200, 10), 'F5': ('slab', 1600, 10),
         'F6': ('slab', 1800, 10), 'F7': ('stub', 700, 5), 'F8': ('stub', 900, 5), 'C1': ('hero', 6000, 15), 'C2': ('filler', 2200, 10),
         'P1': ('slab', 4000, 10), 'P2': ('slab', 2000, 10), 'Y1': ('slab', 2200, 10), 'B1': ('filler', 2800, 10), 'B2': ('filler', 2400, 15),
         'B3': ('filler', 1400, 8)}
B.PIECES = {}
HEAP_CLASS = {'DeathHeapsSmall': 'Heap_S', 'DeathHeapsLarge': 'Heap_L'}
HEAP_STATS = {'Heap_S': (1200, 8), 'Heap_L': (1800, 10), 'Heap_Zinc': (1200, 8)}


def log(text):
    unreal.log_warning('PARIS_HAUS ' + text)


def suffix_of(mesh):
    return mesh.get_name()[len('SM_ParisHaus_'):]


# ---------------------------------------------------------------- meshes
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
    """Skirts only. Ruins and heaps have LODs from Blender (look_meshes.put_lods): the reduction bends pictures over the bands of the atlas."""
    steps = [(1.0, 1.0)] + ([(0.45, 0.35), (0.2, 0.16)] if tris > 2000 else [(0.5, 0.25)] if tris > 900 else [])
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
    want = {'ruin': ['M_ParisRuin_Wall', 'M_ParisRuin_Rubble'], 'heap': ['M_ParisRuin_Wall', 'M_ParisRuin_Rubble'], 'foot': ['M_ParisRuin_Rubble'],
            'debris': ['M_ParisRuin_Wall']}[st['type']]
    if slots != want:
        raise RuntimeError('%s: slots %s, expected %s' % (name, slots, want))
    for i, slot in enumerate(slots):
        kind = {'foot': 'Rubble_Foot', 'debris': 'Wall_Holes'}.get(st['type']) or ('Wall' if slot.endswith('Wall') else 'Rubble')
        mesh.set_material(i, unreal.load_asset(MATS + kind))
    mesh.set_editor_property('light_map_coordinate_index', 1)
    lods = reduce_lods(mesh, st['tris']) if st['type'] == 'foot' else look_meshes.put_lods(mesh, name) if st['type'] != 'debris' else [st['tris']]
    hulls = len(B.hull_boxes(mesh))
    if st['type'] in ('ruin', 'heap') and hulls != st['hulls']:
        raise RuntimeError('%s: %d hulls arrived, Blender made %d' % (name, hulls, st['hulls']))
    if st['type'] == 'foot':                     # dressing: no collision at all
        body = mesh.get_editor_property('body_setup')
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    mesh.modify()
    saved = unreal.EditorLoadingAndSavingUtils.save_packages([mesh.get_outermost()], False)
    if not saved:
        REPORT['errors'].append(name + ': not saved (file held by another editor?)')
    box = mesh.get_bounding_box()
    REPORT['meshes'][name] = dict(path=mesh.get_path_name(), lods=lods, hulls=hulls, saved=bool(saved),
                                  bounds=[round(v, 1) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)])


# ---------------------------------------------------------------- heaps (natural cover)
def build_heaps():
    before, base, pieces = cb.parent_snapshot(), unreal.load_asset(ROOT.replace('Paris/Haussmann/', 'Berlin/RuinKit/') + 'Cover/BP_BerlinCover_Base'), debris()
    for key, (health, reduction) in HEAP_STATS.items():
        mesh = unreal.load_asset(FOLDER['heap'] + '/SM_ParisHaus_' + key)
        hulls = cb.hull_points(mesh)
        boxes = cb.nav_boxes(hulls)
        sockets = hb.make_sockets(hulls, boxes, 15.0)
        hb.apply_sockets(mesh, sockets)
        hb.HEAPS[key] = (None, None, health, reduction, 15.0)
        # the Berlin function names its Blueprints BP_BerlinCoverHeap_<key>: give it a Paris name
        make = cb.get_or_create_blueprint
        hb.cb.get_or_create_blueprint = lambda _n, b, k=key: make('BP_Paris' + k, b)
        try:
            info = hb.build_blueprint(key, mesh, hulls, boxes, pieces, base)
        finally:
            hb.cb.get_or_create_blueprint = make
        REPORT['heaps'][key] = dict(info, sockets=len(sockets), nav_boxes=len(boxes))
        if len(sockets) < 3:
            REPORT['errors'].append('%s: only %d cover sockets' % (key, len(sockets)))
    if before != cb.parent_snapshot():
        REPORT['errors'].append('BP_NaturalCover changed in memory')


def debris():
    return [unreal.load_asset(ROOT + 'Debris/SM_ParisHaus_Debris_%d' % i) for i in range(6)]


# ---------------------------------------------------------------- base with the death graph
def build_base():
    path = ROOT + 'Blueprints/' + B.BASE_NAME
    if not EAL.does_asset_exist(path):
        if EAL.duplicate_asset(BERLIN_BASE, path) is None:
            raise RuntimeError('duplicate of the death base failed')
    classes = {k: ROOT + 'Cover/BP_Paris%s.BP_Paris%s_C' % (v, v) for k, v in HEAP_CLASS.items()}
    if not B.base_death_ready(unreal.load_asset(path)):
        raise RuntimeError('BP_ParisHaus_Base has no death graph')
    nodes = [n for n in ('K2Node_SpawnActorFromClass_%d' % i for i in range(3000))
             if unreal.find_object(None, '%s.%s:SpawnDeathHeaps.%s' % (path, B.BASE_NAME, n)) is not None]
    log('spawn nodes in SpawnDeathHeaps: %s' % nodes)
    order = os.environ.get('HEAP_ORDER', 'DeathHeapsSmall+DeathHeapsLarge').split('+')     # check it against the old values in RTS_PIN_DEFAULT
    if len(nodes) != 2:
        raise RuntimeError('expected two spawn nodes, found %s' % nodes)
    pins = [{'graph': 'SpawnDeathHeaps', 'node': n, 'pin': 'Class', 'value': classes[k]} for n, k in zip(nodes, order)]
    pin_file = SAVED + 'pin_edits.json'
    json.dump([{'blueprint': path, 'edits': pins}], open(pin_file, 'w'), indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'RTS.Blueprint.SetPinDefaults ' + pin_file)


# ---------------------------------------------------------------- ruins
def dead_heaps(suffix, mesh):
    """Collapse heaps in the piece's own frame (cm): in front of a facade's wall line, inside a shell."""
    box, key = mesh.get_bounding_box(), suffix[:2]
    ly = box.max.y - box.min.y
    out = {'DeathHeapsSmall': [], 'DeathHeapsLarge': []}
    kind = CLASS_OF[key]

    def put(array, x, y, yaw, s):
        out[array].append(unreal.Transform(unreal.Vector(x, y, 0), unreal.Rotator(roll=0, pitch=0, yaw=yaw), unreal.Vector(s, s, s)))
    if kind == 'hero':
        put('DeathHeapsLarge', 60, ly * 0.22, 15, 1.15)
        put('DeathHeapsLarge', -60, -ly * 0.2, -20, 1.0)
        put('DeathHeapsSmall', 240, 0, 40, 1.0)
    elif kind == 'tall':
        put('DeathHeapsLarge', 80, ly * 0.12, 8, 1.0)
        put('DeathHeapsSmall', -60, -ly * 0.3, 60, 1.0)
    elif kind == 'two_storey':
        put('DeathHeapsLarge', 40, 0, 12, 0.9)
    elif kind == 'one_storey' and key != 'B2':
        put('DeathHeapsSmall', 60, ly * 0.12, 25, 1.0)
    DEAD[suffix] = {'dead': [dict(mesh='SM_ParisHaus_' + HEAP_CLASS[k], x=t.translation.x, y=t.translation.y, yaw=t.rotation.rotator().yaw, scale=t.scale3d.x)
                             for k, a in out.items() for t in a]}
    return out


DEAD = {}


def build_ruin(mesh, base):
    suffix = suffix_of(mesh)
    key = suffix[:2]
    kind, health, reduction = STATS[key]
    hulls = B.hull_boxes(mesh)
    boxes = B.nav_boxes(hulls)
    aims = B.aim_points(hulls, B.CLASSES[kind]['aims'])
    bp, created = B.get_or_create_blueprint('BP_ParisHaus_' + suffix, base)
    named = B.ensure_components(bp, len(boxes))
    B.setup_mesh_template(named['StaticMesh'][1], mesh)
    B.setup_holes_template(named['WallHoleDamage'][1], kind, False, debris(), True, suffix)
    keep = B.remnant_nav_flags(suffix, mesh, hulls, boxes)
    for i, box in enumerate(boxes):
        B.setup_nav_box(named['NavBlock_%02d' % i][1], box, keep[i])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    heaps = dead_heaps(suffix, mesh)
    B.death_heaps = lambda s, row: (heaps, [['heap', t.translation.x, t.translation.y, 0, t.scale3d.x] for a in heaps.values() for t in a])
    values, death = B.death_defaults(suffix, mesh)
    if death['class'] != CLASS_OF[key]:
        raise RuntimeError('%s dies as %s, not as %s' % (suffix, death['class'], CLASS_OF[key]))
    values.update(health=float(health), damage_reduction=float(reduction), aim_offset_points=aims)
    for name, value in values.items():
        cdo.set_editor_property(name, value)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = EAL.save_loaded_asset(bp, False)
    if not saved:
        REPORT['errors'].append(suffix + ': Blueprint not saved')
    REPORT['ruins'][suffix] = dict(blueprint=bp.get_path_name(), created=created, saved=bool(saved), kind=kind, health=health,
                                   nav_boxes=[[round(v) for v in b] for b in boxes], kept_nav=sum(keep), nav_m2=round(sum(B._area(b) for b in boxes) / 1e4, 1),
                                   ground_hull_m2=round(sum(B._area(h) for h in hulls if h[2] < 150) / 1e4, 1), aims=[[a.x, a.y, a.z] for a in aims], death=death)


def table():
    """kit_table.json and first_set_ready.txt for the agents that dress the city. Unreal axes, cm, from the imported meshes."""
    rows, lines = [], []
    for name, st in INFO.items():
        if st['type'] != 'ruin':
            continue
        suffix, m = name[len('SM_ParisHaus_'):], REPORT['meshes'].get(name)
        mesh = unreal.load_asset(FOLDER['ruin'] + '/' + name)
        box = mesh.get_bounding_box()
        ground = [h for h in B.hull_boxes(mesh) if h[2] < 150]
        g = [min(h[0] for h in ground), min(h[1] for h in ground), max(h[3] for h in ground), max(h[4] for h in ground)]
        faces = ['+X', '-Y'] if st['id'][0] == 'C' else ['+X']
        same_plot = sorted(n[len('SM_ParisHaus_'):] for n, o in INFO.items() if o['type'] == 'ruin' and o['id'][:2] == st['id'][:2] and n != name)
        rows.append(dict(name=suffix, swap_with=same_plot, blueprint=ROOT + 'Blueprints/BP_ParisHaus_' + suffix, mesh=ROOT + 'Meshes/' + name, skirt=ROOT + 'Footprints/SM_ParisFoot_' + suffix,
                         footprint_cm=dict(depth_x=round(g[2] - g[0]), length_y=round(g[3] - g[1]), min=[round(g[0]), round(g[1])], max=[round(g[2]), round(g[3])]),
                         height_cm=round(box.max.z), height_class=st['height_class'], street_sides=faces if st['street'] else [], front=faces[0], ruin_grade=st['grade'],
                         weight=st['weight'], triangles=st['tris'], hulls=st['hulls']))
        lines.append('%-18s %5.1f x %4.1f m (length Y x depth X)  height %4.1f m  %-4s grade %d  weight %.1f  street %s' % (
            suffix, (g[3] - g[1]) / 100, (g[2] - g[0]) / 100, box.max.z / 100, st['height_class'], st['grade'], st['weight'], ' and '.join(faces) if st['street'] else 'no (yard side)'))
    heaps = [dict(name=k, blueprint=ROOT + 'Cover/BP_Paris' + k, mesh=ROOT + 'Meshes/SM_ParisHaus_' + k, cover=True) for k in HEAP_STATS]
    json.dump(dict(axes='Unreal, cm, pivot at the centre of the ground footprint; the street front is local +X, length runs along Y',
                   skirt='spawn as a StaticMeshActor at the same transform as the ruin (no collision, no nav); it stays when the ruin dies',
                   grade='1 nearly whole .. 5 stub', height_class='low under 8.5 m, mid under 15 m, tall 19-22 m (hides about 0.7 x its height behind it from the camera)',
                   swap_with='other ruins with the same length and nearly the same depth: use them on the same plot against repetition',
                   scale='1.0 to 1.15, never negative', pieces=rows, heaps=heaps), open(SAVED + 'kit_table.json', 'w'), indent=1)
    return lines


def run():
    steps = os.environ.get('KIT_STEPS', 'meshes,base,heaps,ruins,table').split(',')
    only = os.environ.get('KIT_ONLY')
    names = [n for n in INFO if not only or any(('_%s_' % k) in n + '_' for k in only.split('+'))]
    if 'meshes' in steps:
        import_fbx(names)
        for name in names:
            finish_mesh(name)
    if 'heaps' in steps:
        build_heaps()
    if 'base' in steps:
        build_base()
    if 'ruins' in steps:
        base = unreal.load_asset(ROOT + 'Blueprints/' + B.BASE_NAME)
        if not B.base_death_ready(base):
            raise RuntimeError('BP_ParisHaus_Base has no death graph')
        for name in names:
            if INFO[name]['type'] == 'ruin':
                build_ruin(unreal.load_asset(FOLDER['ruin'] + '/' + name), base)
        if not only:
            json.dump({'pieces': DEAD}, open(SAVED + 'dead_heaps.json', 'w'), indent=1)      # read by the death test
    if 'table' in steps:
        open(SAVED + 'kit_lines.txt', 'w').write('\n'.join(table()) + '\n')


try:
    run()
except Exception as error:  # noqa: BLE001
    REPORT['errors'].append(repr(error))
    unreal.log_warning('PARIS_HAUS FAILED %r' % error)
    raise
finally:
    json.dump(REPORT, open(SAVED + 'kit_build_report.json', 'w'), indent=1)
    log('done: %d meshes, %d heaps, %d ruins, errors %s' % (len(REPORT['meshes']), len(REPORT['heaps']), len(REPORT['ruins']), REPORT['errors']))
