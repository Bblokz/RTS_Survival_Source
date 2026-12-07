"""Headless: measure source clips (root motion, heights), compare crew mesh ref poses, resolve the Mosin mesh.
Writes Saved/CrewEscape/Anims/sources.json.
"""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402

R = {'clips': {}, 'meshes': {}, 'notes': []}

for pack, info in C.PACKS.items():
    mesh = unreal.load_asset(info['mesh'])
    R['meshes'][pack] = {'mesh': info['mesh'], 'skeleton': mesh.skeleton.get_path_name()}
    for clip in info['clips']:
        anim = unreal.load_asset(clip)
        if anim is None:
            R['clips'][clip] = 'MISSING'
            continue
        try:
            m = C.measure(anim)
            m['skeleton'] = anim.get_editor_property('skeleton').get_path_name()
            m['skeleton_matches_mesh'] = m['skeleton'] == mesh.skeleton.get_path_name()
            m['notifies'] = len(unreal.AnimationLibrary.get_animation_notify_events(anim))
            R['clips'][clip] = m
        except Exception as e:  # noqa: BLE001
            R['clips'][clip] = 'ERR ' + repr(e)

# Mosin soldier mesh.
for bp in ['/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Rus/RusBasic/Rus_Inf_Mosin',
           '/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Ger_Inf_Scavenger']:
    try:
        cls = unreal.load_class(None, bp + '.' + bp.split('/')[-1] + '_C')
        cdo = unreal.get_default_object(cls)
        m = cdo.get_editor_property('mesh')
        R['meshes'][bp] = m.get_skinned_asset().get_path_name() if m.get_skinned_asset() else None
    except Exception as e:  # noqa: BLE001
        R['meshes'][bp] = 'ERR ' + repr(e)


def ref_pose_cs(mesh_path):
    mesh = unreal.load_asset(mesh_path)
    comp = unreal.SkeletalMeshComponent()
    comp.set_skinned_asset_and_update(mesh)
    out = {}
    for i in range(comp.get_num_bones()):
        name = comp.get_bone_name(i)
        # Mesh ref pose (component space), not the skeleton's.
        out[str(name)] = comp.get_ref_pose_position(i) if hasattr(comp, 'get_ref_pose_position') else None
    return comp, out


# Compare mesh ref poses: local ref translation per bone via the component's ref pose transform.
def mesh_ref_local(mesh_path):
    mesh = unreal.load_asset(mesh_path)
    comp = unreal.SkeletalMeshComponent()
    comp.set_skinned_asset_and_update(mesh)
    out = {}
    for i in range(comp.get_num_bones()):
        t = comp.get_ref_pose_transform(i)
        out[str(comp.get_bone_name(i))] = (t.translation, t.rotation)
    return out


base = mesh_ref_local(C.TARGET_MESH)
for key, path in C.CREW_MESHES.items():
    other = mesh_ref_local(path)
    worst_t, worst_r = 0.0, 0.0
    worst_tb, worst_rb = '', ''
    for b, (t, q) in base.items():
        if b not in other or b.startswith('ik_') or any(f in b for f in ['thumb', 'index', 'middle', 'ring', 'pinky']):
            continue
        dt = (other[b][0] - t).length()
        o = other[b][1]
        dq = abs(q.x * o.x + q.y * o.y + q.z * o.z + q.w * o.w)  # 1 = identical
        ang = 2.0 * unreal.MathLibrary.acos(min(1.0, dq)) * 57.2958
        if dt > 0.5 or ang > 2.0:
            R['notes'].append(f'{key} {b} dt={dt:.2f}cm dang={ang:.1f}deg')
        if dt > worst_t:
            worst_t, worst_tb = dt, b
        if ang > worst_r:
            worst_r, worst_rb = ang, b
    R['meshes']['refpose_vs_SK_InfantryMaster_' + key] = {'path': path, 'bones': len(other),
                                                         'max_trans_diff_cm': round(worst_t, 3), 'at': worst_tb,
                                                         'max_rot_diff_deg': round(worst_r, 3), 'rot_at': worst_rb}

# Compatibility of rig sources with each other: bone counts of each source mesh.
for pack, info in C.PACKS.items():
    comp = unreal.SkeletalMeshComponent()
    comp.set_skinned_asset_and_update(unreal.load_asset(info['mesh']))
    R['meshes'][pack]['bones'] = comp.get_num_bones()

C.dump('sources.json', R)
print('MEASURE_SOURCES_DONE')
