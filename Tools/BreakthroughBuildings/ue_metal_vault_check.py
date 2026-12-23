"""Reads the saved Breakthrough Metal Vault assets back in a fresh process and checks them against the tables next to this file.
Read-only. Good only if the last RESULT line is 'CHECK ALL OK'. Import: ue_metal_vault_import.py."""
import json

import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/BreakthroughBuildings/'
ROOT = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughMetalVault'
MAIN, RIG = 'SM_BF_MetalVault', 'SK_BF_MetalVault_Crane'
MESHES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
BAD = []


def check(what, ok, value=''):
    if not ok:
        BAD.append(what)
    unreal.log(f'RESULT {"ok " if ok else "BAD"} {what} {value}')


def attempt(what, run):
    try:
        run()
    except Exception as error:
        check(what, False, repr(error)[:300])


def load(sub, name, cls):
    a = unreal.load_asset(f'{ROOT}/{sub}/{name}')
    if not isinstance(a, cls):
        raise RuntimeError(f'{sub}/{name} is {type(a).__name__}')
    return a


def facts(mesh):
    b, body = mesh.get_bounding_box(), mesh.get_editor_property('body_setup')
    geom = body.get_editor_property('agg_geom') if body else None
    return dict(tris=mesh.get_num_triangles(0), hulls=len(geom.get_editor_property('convex_elems')) if geom else 0,
                box=[round(v) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)], uv=MESHES.get_num_uv_channels(mesh, 0),
                slots=[(str(s.get_editor_property('material_slot_name')), mesh.get_material(i).get_name() if mesh.get_material(i) else None)
                       for i, s in enumerate(mesh.get_editor_property('static_materials'))])


def main_mesh():
    mesh = load('Mesh', MAIN, unreal.StaticMesh)
    f = facts(mesh)
    size = [f['box'][3] - f['box'][0], f['box'][4] - f['box'][1]]
    check('main bounds: 13.73 x 10.98 m, foot at -40', abs(size[0] - 1373) < 3 and abs(size[1] - 1098) < 3 and abs(f['box'][2] + 40) < 2, f['box'])
    check('main triangles', f['tris'] == 4484, f['tris'])
    check('main hulls', f['hulls'] == 6, f['hulls'])
    check('main UV channels', f['uv'] == 2, f['uv'])
    check('main slots', [m for _, m in f['slots']] == ['MI_BF_MetalVault_Concrete', 'M_BF_Trim', 'M_BF_TeamPaint', 'M_BF_VaultFloor'], f['slots'])
    rows, off = json.load(open(TOOLS + MAIN + '_Sockets.json')), {}
    for name, row in rows.items():
        s = mesh.find_socket(name)
        if s is None:
            off[name] = 'missing'
            continue
        p, r = s.get_editor_property('relative_location'), s.get_editor_property('relative_rotation')
        far = max(abs(a - b) for a, b in zip((p.x, p.y, p.z), row['location_cm']))
        turn = abs((r.yaw - row['yaw'] + 180) % 360 - 180)
        if far > 1 or turn > 0.1 or abs(r.pitch) > 0.1 or abs(r.roll) > 0.1:
            off[name] = (round(far, 2), round(turn, 2))
    check('main sockets, place and yaw', not off, off or list(rows))
    ghost = facts(load('Mesh', MAIN + '_Preview', unreal.StaticMesh))
    check('preview', {m for _, m in ghost['slots']} == {'MI_ConstructionPrev'} and ghost['tris'] == 4484, ghost['tris'])


def fills():
    for good in ('Metal', 'VehicleParts'):
        last = 0
        for level in (10, 25, 50, 75, 100):
            f = facts(load('Fills', f'{MAIN}_{good}At{level}', unreal.StaticMesh))
            check(f'{good} {level}', f['tris'] > last and f['hulls'] == 0 and [m for _, m in f['slots']] == ['M_BF_VaultGoods'], (f['tris'], f['box']))
            last = f['tris']
    for name, srgb in (('BaseColor', True), ('ORM', False), ('NormalDX', False)):
        t = load('Fills', 'T_BF_VaultGoods_' + name, unreal.Texture2D)
        check('texture ' + name, t.get_editor_property('srgb') == srgb and t.blueprint_get_size_x() == 2048, (t.get_editor_property('compression_settings'), t.get_editor_property('srgb')))


def crane():
    mesh, want = load('Crane', RIG, unreal.SkeletalMesh), json.load(open(TOOLS + RIG + '_rig.json'))
    names = [m.get_editor_property('material_interface').get_name() for m in mesh.get_editor_property('materials')]
    check('crane slots', names == ['M_BF_Crane_PaintedSteel', 'M_BF_Crane_WornSteel', 'M_BF_TeamPaint', 'M_BF_VaultGoods'], names)
    for m in mesh.get_editor_property('materials'):
        base = m.get_editor_property('material_interface').get_base_material()
        check('skeletal mesh usage ' + base.get_name(), base.get_editor_property('used_with_skeletal_mesh'))
    b = mesh.get_bounds()
    check('crane bounds hold the jib all round (8 m), its tip at full luff (6.1 m) and the tongs at the stores (-4.5 m)',
          min(b.box_extent.x, b.box_extent.y) > 800 and b.origin.z + b.box_extent.z > 610 and b.origin.z - b.box_extent.z < -450, (b.origin, b.box_extent))
    skeleton = mesh.get_editor_property('skeleton')
    check('crane skeleton', skeleton is not None and skeleton.get_path_name().startswith(ROOT), skeleton.get_path_name() if skeleton else None)
    lib = unreal.AnimationLibrary
    for action in ('Work', 'Idle'):
        a = load('Crane', 'A_MetalVault_Crane_' + action, unreal.AnimSequence)
        check(f'{action} length and skeleton', abs(a.get_play_length() - want['seconds'][action]) < 0.05 and a.get_editor_property('skeleton') == skeleton, round(a.get_play_length(), 2))
        tracks = [str(n) for n in lib.get_animation_track_names(a)]
        check(f'{action} has a track for every bone', set(want['bones']) - {'root'} <= set(tracks), tracks)


attempt('main mesh', main_mesh)
attempt('fills', fills)
attempt('crane', crane)
unreal.log('RESULT ' + ('CHECK ALL OK' if not BAD else f'CHECK FAILED {BAD}'))
