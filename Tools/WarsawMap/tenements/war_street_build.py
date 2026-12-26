"""Warsaw street set: meshes, cover sockets and Blueprints (after war_material_build.py and war_kit_build.py).

  python ../run_locked.py ue tenements --debuggame -- sh ten_cmd.sh war_street_build.py street -nullrhi
Uses the Paris street builder (streets_blueprints.py: imported, pointed at our folder, no Paris asset is written). Light props are children of
BP_BerlinFurniture_Base, barricades and the tram of BP_BerlinCover_Base. When crushed they leave the Paris remnants (reference only).
Destination .../Warsaw/Tenements/Streets. Writes Saved/Warsaw/tenements/street_table.json for place.py.
"""
import json
import sys

import unreal

P = 'D:/UE5Projects/RTS_Survival/'
for q in ('Source/Tools/BerlinMap/ruinkit', 'Source/Tools/ParisMap/streets'):
    sys.path.insert(0, P + q)
import streets_blueprints as sb  # noqa: E402

cb, kb, tab = sb.cb, sb.kb, sb.tab
MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawTenements/'
SAVED = P + 'Saved/Warsaw/tenements/'
KIT = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/'
ROOT = KIT + 'Streets'
PARIS = tab.ROOT
INFO = {n: s for n, s in json.load(open(MODEL + 'build_info.json')).items() if n.startswith('SM_WAR_Street_')}
ANY, MEDIUM, HEAVY = tab.ANY, tab.MEDIUM, tab.HEAVY
PROPS = {
    'Lamp': tab._p(ANY, 140, 2, .85, 25, 1.05, 'metal', 'Iron', 'Iron', [(0, 0, 200)], ['kerb'], 28, 6),
    'LampBent': tab._p(ANY, 100, 2, .85, 25, 1.05, 'metal', 'Iron', 'Iron', [(0, 0, 100)], ['kerb'], 28, 3, 'any', 'post'),
    'AdColumn': tab._p(MEDIUM, 450, 4, .70, 60, 1.25, 'rock', 'Iron', 'Iron', [(0, 0, 170)], ['pavement'], 90, 3),
    'Kiosk': tab._p(MEDIUM, 420, 2, .55, 70, 1.25, 'wood', 'Wood', 'Wood', [(0, 0, 130)], ['pavement'], 110, 2),
}


def sides(kind, ys, x):
    return [(kind, s * x, y, 180.0 if s > 0 else 0.0) for s in (1, -1) for y in ys]


COVER = {
    'BarricadeL': dict(rule=MEDIUM, health=1500, dr=10, cue='rock', remnant='Stones', debris='Stone', sockets=sides('crouch', (-250, -125, 0, 125, 250), 165)),
    'BarricadeS': dict(rule=MEDIUM, health=1000, dr=10, cue='rock', remnant='Stones', debris='Stone', sockets=sides('crouch', (-70, 70), 165)),
    'TramToppled': dict(rule=HEAVY, health=2600, dr=10, cue='metal', remnant='Iron', debris='Iron', sockets=sides('standing', (-330, -110, 110, 330), 200)),
}
problems = []


def log(text):
    unreal.log_warning('WAR_TEN ' + text)


def name_of(paris):
    return paris.replace('BP_Paris_', 'BP_WAR_Street_')


_make, _path, _mesh = kb.get_or_create, kb.bp_path, kb.src.mesh_path
kb.HOME = ROOT
kb.get_or_create = lambda name, parent: _make(name_of(name), parent)
kb.bp_path = lambda name: (PARIS + '/' + name) if 'Remnant' in name else ROOT + '/' + name
kb.src.mesh_path = lambda name: (KIT + 'Debris/SM_WAR_Debris_%s' % name[-1]) if 'Debris_Stone' in name else _mesh(name) if 'Debris' in name else ROOT + '/' + name.replace('SM_Paris_', 'SM_WAR_Street_')
kb.src.HOLES_INSTANCE = KIT + 'Materials/MI_WAR_Wall_Grey_Holes'


def meshes():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    cb.MODEL, cb.MESHES = MODEL, ROOT
    try:
        for name in INFO:
            cb.import_mesh(name)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for name, st in INFO.items():
        mesh = unreal.load_asset(ROOT + '/' + name)
        for i, slot in enumerate(mesh.get_editor_property('static_materials')):
            mesh.set_material(i, unreal.load_asset(KIT + 'Materials/MI_WAR_' + ('Rubble' if 'Rubble' in str(slot.get_editor_property('material_slot_name')) else 'Wall_Grey')))
        mesh.set_editor_property('light_map_coordinate_index', 1)
        if st['tris'] > 250:
            opt = unreal.StaticMeshReductionOptions()
            opt.set_editor_property('auto_compute_lod_screen_size', False)
            opt.set_editor_property('reduction_settings', [unreal.StaticMeshReductionSettings(percent_triangles=a, screen_size=b) for a, b in ((1, 1), (.4, .12))])
            sms.set_lods(mesh, opt)
        for s in list(mesh.get_sockets_by_tag('')):
            mesh.remove_socket(s)
        count = {}
        for kind, x, y, yaw in COVER.get(name[14:], {}).get('sockets', []):
            count[kind] = count.get(kind, 0) + 1
            s = unreal.StaticMeshSocket(mesh)
            s.set_editor_property('socket_name', '%s_%d' % (kind, count[kind]))
            s.set_editor_property('relative_location', unreal.Vector(x, y, 0))
            s.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=yaw))
            mesh.add_socket(s)
        mesh.modify()
        if not unreal.EditorLoadingAndSavingUtils.save_packages([mesh.get_outermost()], False):
            problems.append(name + ' not saved')
        hulls = len(cb.hull_points(mesh)) if st['type'] != 'track' else 0
        if hulls != st['hulls']:
            problems.append('%s: %d hulls, Blender made %d' % (name, hulls, st['hulls']))


def run():
    meshes()
    crush, cover = unreal.load_asset('/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Blueprints/BP_BerlinFurniture_Base'), unreal.load_asset(sb.COVER_BASE)
    for name, row in PROPS.items():
        log('%s %s' % (name, sb.build_prop(name, row, crush)))
    for name, row in COVER.items():
        log('%s %s' % (name, sb.build_cover(name, row, cover, problems)))
    table = {}
    for name, st in INFO.items():
        key = name[14:]
        b = st['bounds']
        table[key] = dict(mesh=ROOT + '/' + name, blueprint=ROOT + '/BP_WAR_Street_' + key if key in PROPS or key in COVER else None, tris=st['tris'],
                          bounds=[b[0], -b[4], b[2], b[3], -b[1], b[5]])
    for car in ('CarSaloon', 'CarSmall', 'CarVan'):
        table[car] = dict(blueprint=PARIS + '/BP_Paris_' + car, tris=3500, bounds=[-230, -90, 0, 230, 90, 170], note='Paris wreck, used as it is')
        if unreal.load_asset(table[car]['blueprint']) is None:
            problems.append('no ' + car)
    json.dump(table, open(SAVED + 'street_table.json', 'w'), indent=1)


try:
    run()
except Exception as error:  # noqa: BLE001
    problems.append(repr(error))
    raise
finally:
    log('STREET done, problems %s' % problems)
