"""The 16 pocket blocks without loose floor cells (slab() in WarsawPockets/pocketlib.py). Commandlet; started by Saved/Warsaw/main/gap/extra_floors.sh.
FLOOR_MODE=dry     import in memory and compare, save nothing
FLOOR_MODE=readold the read-back tried on the old files (floor_fix_before.json)
FLOOR_MODE=import  as dry; saves only when all 16 are right
FLOOR_MODE=read    a fresh process: the files against floor_fix_expected.json, the 16 house Blueprints and the three yards
Uses the import of pockets_build.py, so every setting is made the same way.
"""
import json
import os
import sys
import time
import traceback

os.environ['POC_STEPS'] = ''
import unreal  # noqa: E402

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/pockets')
import pockets_build as pb  # noqa: E402

MODE = os.environ.get('FLOOR_MODE', 'dry')
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/'
pb.KIT = OUT + 'floor_fix/new/'
NAMES = ['SM_WAR_' + n for n in 'BR_S0 BR_W0 BR_W1 PW_N0 PW_S0 PW_W0 PW_W1 OT_N0 OT_N1 OT_E2 OT_E3 OT_S0 OT_W0 OT_W1 OT_W2 OT_W3'.split()]
FULL_KIT = pb.kit()
BAD = []


def log(text):
    unreal.log('WAR_TEN FLOOR ' + text)


def bad(text):
    BAD.append(text)
    log('BAD ' + text)


def look(name):
    m = unreal.load_asset(pb.MESHES + '/' + name)
    body, box, sms = m.get_editor_property('body_setup'), m.get_bounding_box(), pb.SMS
    s = sms.get_lod_build_settings(m, 0)
    out = dict(slots=[[str(x.get_editor_property('material_slot_name')), x.get_editor_property('material_interface').get_path_name()] for x in m.get_editor_property('static_materials')],
               hulls=len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')), trace=str(body.get_editor_property('collision_trace_flag')),
               simple=sms.get_simple_collision_count(m), nanite=m.get_editor_property('nanite_settings').get_editor_property('enabled'),
               lods=m.get_num_lods(), screens=[round(x, 3) for x in sms.get_lod_screen_sizes(m)], uv=sms.get_num_uv_channels(m, 0), colours=sms.has_vertex_colors(m),
               light=[m.get_editor_property('light_map_coordinate_index'), m.get_editor_property('light_map_resolution')],
               cpu=m.get_editor_property('allow_cpu_access'),
               build=[s.get_editor_property(k) for k in ('generate_lightmap_u_vs', 'recompute_normals', 'recompute_tangents', 'remove_degenerates', 'use_full_precision_u_vs')],
               bounds=[round(c / 2) for c in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)])
    return out, [m.get_num_triangles(i) for i in range(m.get_num_lods())]


def compare(name, want, have):
    for key in want:
        if want[key] != have[key]:
            bad('%s %s: %s, was %s' % (name, key, have[key], want[key]))


def check_blueprints():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for path in [pb.HOME + '/' + n.replace('SM_', 'BP_') for n in NAMES] + [pb.HOME + '/BP_WAR_Pocket_' + n for n in ('Brewery', 'PowerStation', 'OldTown')]:
        own = path.rsplit('/', 1)[1]
        cls = unreal.load_class(None, '%s.%s_C' % (path, own))
        actor = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0)) if cls else None
        if actor is None:
            bad('cannot spawn ' + own)
            continue
        meshes = [c.get_editor_property('static_mesh') for c in actor.get_components_by_class(unreal.StaticMeshComponent)]
        have = [m.get_name() for m in meshes if m]
        if own.replace('BP_', 'SM_') in NAMES and own.replace('BP_', 'SM_') not in have:
            bad('%s does not show its mesh' % own)
        log('BP %s: %d meshes, %d empty, %d boxes' % (own, len(have), len(meshes) - len(have), len(actor.get_components_by_class(unreal.BoxComponent))))


def save_all():
    """All 16, up to 40 s of new tries for files that another program holds."""
    left, end = list(NAMES), time.time() + 40
    while left:
        for n in list(left):
            if pb.EAL.save_loaded_asset(unreal.load_asset(pb.MESHES + '/' + n), False):
                left.remove(n)
        if left and time.time() > end:
            bad('HELD, not saved: %s; new files are in for: %s' % (' '.join(left), ' '.join(n for n in NAMES if n not in left) or 'none'))
            return
        if left:
            time.sleep(3)


def main():
    file = OUT + ('floor_fix_before.json' if MODE in ('dry', 'readold') else 'floor_fix_expected.json')
    if MODE in ('read', 'readold'):
        expected = json.load(open(file))
        for n in NAMES:
            have, tris = look(n)
            compare(n, expected[n][0], have)
            if tris != expected[n][1] or MODE == 'read' and tris[0] != FULL_KIT[n]['tris']:
                bad('%s triangles %s, expected %s' % (n, tris, expected[n][1]))
        check_blueprints()
        return
    before = {n: look(n) for n in NAMES}
    pb.save = lambda asset: None                                             # nothing is saved before all are right
    pb.kit = lambda: {n: FULL_KIT[n] for n in NAMES}
    pb.meshes()
    for text in pb.FAILS:
        bad(text)
    after = {n: look(n) for n in NAMES}
    for n in NAMES:
        after[n][0]['screens'] = before[n][0]['screens']                    # reads 0 until the mesh is loaded again: the fresh process checks it
        compare(n, before[n][0], after[n][0])
        log('%s triangles %s -> %s' % (n, before[n][1], after[n][1]))
        if after[n][1][0] != FULL_KIT[n]['tris']:
            bad('%s has %d triangles, the kit says %d' % (n, after[n][1][0], FULL_KIT[n]['tris']))
    if MODE == 'dry':
        json.dump(before, open(file, 'w'), indent=1)
    if MODE == 'import' and not BAD:
        json.dump(after, open(file, 'w'), indent=1)
        save_all()


try:
    main()
except Exception:  # noqa: BLE001
    bad(' / '.join(traceback.format_exc().splitlines()[-4:]))
log('%s %s' % (MODE, 'OK 16 meshes' if not BAD else 'NOT OK, %d faults' % len(BAD)))
