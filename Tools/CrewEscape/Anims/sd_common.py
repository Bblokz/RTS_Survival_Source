"""Side/Door clip agent helpers (runs inside UnrealEditor python, on top of ce_clip_tools).
Key edits that ce_clip_tools does not have: baking the root yaw into the root's children, rotating a segment about Z,
moving the root vertically without moving the body, and dumping component-space bone positions for stick-figure sheets.
Quaternions are handled as plain (x, y, z, w) tuples here so no unreal operator overloads are relied on.
"""
import json
import math

import unreal
import ce_clip_tools as T

_PARENTS = None


def qmul(a, b):
    """Hamilton product a*b (apply b first, then a), tuples (x, y, z, w)."""
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def qconj(q):
    return (-q[0], -q[1], -q[2], q[3])


def qrot(q, v):
    """Rotates vector v (tuple) by quaternion q."""
    p = qmul(qmul(q, (v[0], v[1], v[2], 0.0)), qconj(q))
    return (p[0], p[1], p[2])


def qt(q):
    return (q.x, q.y, q.z, q.w)


def vt(v):
    return (v.x, v.y, v.z)


def make(pos, rot, scale):
    out = unreal.Transform()
    out.translation = unreal.Vector(*pos)
    out.rotation = unreal.Quat(*rot)
    out.scale3d = scale
    return out


def yaw_quat(deg):
    h = math.radians(deg) * 0.5
    return (0.0, 0.0, math.sin(h), math.cos(h))


def quat_yaw(q):
    """Yaw (deg) of the quaternion's forward (+X) axis projected on XY."""
    f = qrot(q, (1.0, 0.0, 0.0))
    return math.degrees(math.atan2(f[1], f[0]))


def parents():
    """bone -> parent bone, derived numerically from a pose (comp(b) == local(b) * comp(p))."""
    global _PARENTS
    if _PARENTS is not None:
        return _PARENTS
    anim = T.load('RT_anim_Run_To_Prone_02_R')
    pose = T.pose_at(anim, 0.9)
    names = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(pose)]
    comp = {n: unreal.AnimPoseExtensions.get_bone_pose(pose, n, T.COMPONENT) for n in names}
    local = {n: unreal.AnimPoseExtensions.get_bone_pose(pose, n, T.LOCAL) for n in names}
    out = {}
    for n in names:
        if n == T.ROOT:
            continue
        best, best_err = None, 1e9
        for p in names:
            if p == n or p.startswith('ik_'):
                continue
            pr = qt(comp[p].rotation)
            pos = qrot(pr, vt(local[n].translation))
            pos = (pos[0] + comp[p].translation.x, pos[1] + comp[p].translation.y, pos[2] + comp[p].translation.z)
            c = comp[n].translation
            err = abs(pos[0] - c.x) + abs(pos[1] - c.y) + abs(pos[2] - c.z)
            if err < best_err:
                best, best_err = p, err
        out[n] = best
    # The ik roots are at the root (identity), so the numeric test ties for their children: use the mannequin layout.
    out.update({'ik_foot_root': T.ROOT, 'ik_hand_root': T.ROOT, 'ik_foot_l': 'ik_foot_root',
                'ik_foot_r': 'ik_foot_root', 'ik_hand_gun': 'ik_hand_root', 'ik_hand_l': 'ik_hand_gun',
                'ik_hand_r': 'ik_hand_gun'})
    _PARENTS = out
    return out


def root_children():
    return [b for b, p in parents().items() if p == T.ROOT]


def bake_root_yaw(keys):
    """Moves the root's rotation into its children: the root keeps only its translation (yaw 0), the body does not move
    in component space. C++ then never turns the proxy for this clip; the body turns inside the pose."""
    kids = root_children()
    out = []
    for key in keys:
        moved = dict(key)
        root = key[T.ROOT]
        r = qt(root.rotation)
        moved[T.ROOT] = make(vt(root.translation), (0.0, 0.0, 0.0, 1.0), root.scale3d)
        for kid in kids:
            if kid not in key:
                continue
            c = key[kid]
            moved[kid] = make(qrot(r, vt(c.translation)), qmul(r, qt(c.rotation)), c.scale3d)
        out.append(moved)
    return out


def rotate_segment(keys, yaw_deg):
    """Turns a whole segment (root yaw already baked) about Z around its first key's root."""
    q = yaw_quat(yaw_deg)
    kids = root_children()
    origin = vt(keys[0][T.ROOT].translation)
    out = []
    for key in keys:
        moved = dict(key)
        root = key[T.ROOT]
        p = vt(root.translation)
        d = qrot(q, (p[0] - origin[0], p[1] - origin[1], 0.0))
        moved[T.ROOT] = make((origin[0] + d[0], origin[1] + d[1], p[2]), (0.0, 0.0, 0.0, 1.0), root.scale3d)
        for kid in kids:
            if kid not in key:
                continue
            c = key[kid]
            moved[kid] = make(qrot(q, vt(c.translation)), qmul(q, qt(c.rotation)), c.scale3d)
        out.append(moved)
    return out


def shift_root(keys, offsets):
    """Moves the root by offsets[i] (x, y, z) on key i while the body stays where it was (children get the opposite
    shift). Root yaw must be baked (identity root rotation)."""
    kids = root_children()
    out = []
    for key, off in zip(keys, offsets):
        moved = dict(key)
        root = key[T.ROOT]
        p = vt(root.translation)
        moved[T.ROOT] = make((p[0] + off[0], p[1] + off[1], p[2] + off[2]), qt(root.rotation), root.scale3d)
        for kid in kids:
            if kid not in key:
                continue
            c = key[kid]
            t = vt(c.translation)
            moved[kid] = make((t[0] - off[0], t[1] - off[1], t[2] - off[2]), qt(c.rotation), c.scale3d)
        out.append(moved)
    return out


def move_root(keys, offsets):
    """Moves the root and the body together by offsets[i] (adds root motion)."""
    out = []
    for key, off in zip(keys, offsets):
        moved = dict(key)
        root = key[T.ROOT]
        p = vt(root.translation)
        moved[T.ROOT] = make((p[0] + off[0], p[1] + off[1], p[2] + off[2]), qt(root.rotation), root.scale3d)
        out.append(moved)
    return out


def comp_positions(key, bones=None):
    """Component-space positions from a local key (FK with the derived parents)."""
    par = parents()
    cache = {}

    def solve(b):
        if b in cache:
            return cache[b]
        local = key[b]
        if b == T.ROOT:
            cache[b] = (vt(local.translation), qt(local.rotation))
            return cache[b]
        pp, pq = solve(par[b])
        lp = qrot(pq, vt(local.translation))
        cache[b] = ((pp[0] + lp[0], pp[1] + lp[1], pp[2] + lp[2]), qmul(pq, qt(local.rotation)))
        return cache[b]

    names = bones or list(key.keys())
    return {b: solve(b)[0] for b in names if b in key}


def rebake_ik(keys):
    """Re-derives the ik bones from FK, as the retarget bake does: ik_foot_root / ik_hand_root at the root,
    ik_foot_l/r = foot_l/r, ik_hand_gun = hand_r, ik_hand_l/r = hand_l/r (in their parents' space)."""
    out = []
    ident = (0.0, 0.0, 0.0, 1.0)
    for key in keys:
        moved = dict(key)
        comp = {}
        par = parents()
        # Component transforms of the FK bones we copy.
        cache = {}

        def solve(b):
            if b in cache:
                return cache[b]
            local = key[b]
            if b == T.ROOT:
                cache[b] = (vt(local.translation), qt(local.rotation))
                return cache[b]
            pp, pq = solve(par[b])
            lp = qrot(pq, vt(local.translation))
            cache[b] = ((pp[0] + lp[0], pp[1] + lp[1], pp[2] + lp[2]), qmul(pq, qt(local.rotation)))
            return cache[b]

        root_p, root_q = solve(T.ROOT)

        def rel(b, parent_p, parent_q):
            p, q = solve(b)
            inv = qconj(parent_q)
            d = qrot(inv, (p[0] - parent_p[0], p[1] - parent_p[1], p[2] - parent_p[2]))
            return d, qmul(inv, q)

        scale = key[T.ROOT].scale3d
        if 'ik_foot_root' in key:
            moved['ik_foot_root'] = make((0.0, 0.0, 0.0), ident, scale)
        if 'ik_hand_root' in key:
            moved['ik_hand_root'] = make((0.0, 0.0, 0.0), ident, scale)
        for ik, fk in (('ik_foot_l', 'foot_l'), ('ik_foot_r', 'foot_r'), ('ik_hand_gun', 'hand_r')):
            if ik in key:
                d, q = rel(fk, root_p, root_q)
                moved[ik] = make(d, q, scale)
        if 'ik_hand_gun' in key:
            gun_p, gun_q = solve('hand_r')
            for ik, fk in (('ik_hand_l', 'hand_l'), ('ik_hand_r', 'hand_r')):
                if ik in key:
                    d, q = rel(fk, gun_p, gun_q)
                    moved[ik] = make(d, q, scale)
        out.append(moved)
    return out


DRAW = ['root', 'pelvis', 'spine_01', 'spine_02', 'spine_03', 'neck_01', 'head', 'clavicle_l', 'upperarm_l',
        'lowerarm_l', 'hand_l', 'clavicle_r', 'upperarm_r', 'lowerarm_r', 'hand_r', 'thigh_l', 'calf_l', 'foot_l',
        'ball_l', 'thigh_r', 'calf_r', 'foot_r', 'ball_r']


def dump(keys, path, extra=None):
    """Writes per-key component positions of the drawn bones (for sd_sheets.py) plus the parent map."""
    par = parents()
    frames = [{b: [round(c, 2) for c in p] for b, p in comp_positions(k, DRAW).items()} for k in keys]
    data = {'fps': T.FPS, 'frames': frames, 'parents': {b: par.get(b) for b in DRAW}}
    if extra:
        data.update(extra)
    with open(path, 'w') as handle:
        json.dump(data, handle)
