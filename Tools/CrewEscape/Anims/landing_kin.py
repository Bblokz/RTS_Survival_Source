"""Landing/jump agent: small forward-kinematics and two-bone IK helpers on ce_clip_tools key dicts (bone -> local
unreal.Transform). Pure python maths on tuples; converts to and from unreal at the edges.

Space: 'component' = the clip's mesh space with the root bone's own translation included (what the game shows when the
actor sits at the clip origin and root motion is applied). Scale is assumed 1 on every bone (checked by check_fk).
"""
import math

import unreal

# ---------------------------------------------------------------- quaternion / vector maths (x, y, z, w)


def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def v_dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def v_len(a):
    return math.sqrt(v_dot(a, a))


def v_norm(a):
    n = v_len(a)
    return (a[0] / n, a[1] / n, a[2] / n) if n > 1e-9 else (0.0, 0.0, 0.0)


def v_lerp(a, b, w):
    return (a[0] + (b[0] - a[0]) * w, a[1] + (b[1] - a[1]) * w, a[2] + (b[2] - a[2]) * w)


def q_mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def q_inv(q):
    return (-q[0], -q[1], -q[2], q[3])


def q_norm(q):
    n = math.sqrt(sum(c * c for c in q)) or 1.0
    return (q[0] / n, q[1] / n, q[2] / n, q[3] / n)


def q_rot(q, v):
    p = q_mul(q_mul(q, (v[0], v[1], v[2], 0.0)), q_inv(q))
    return (p[0], p[1], p[2])


def q_axis_angle(axis, angle):
    axis = v_norm(axis)
    s = math.sin(angle * 0.5)
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(angle * 0.5))


def q_from_to(a, b):
    """Shortest rotation taking direction a onto direction b."""
    a, b = v_norm(a), v_norm(b)
    d = max(-1.0, min(1.0, v_dot(a, b)))
    axis = v_cross(a, b)
    if v_len(axis) < 1e-8:
        return (0.0, 0.0, 0.0, 1.0)
    return q_axis_angle(axis, math.acos(d))


def q_slerp(a, b, w):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0.0:
        b, d = tuple(-c for c in b), -d
    if d > 0.9995:
        return q_norm(tuple(x + (y - x) * w for x, y in zip(a, b)))
    th = math.acos(d)
    s = math.sin(th)
    wa, wb = math.sin((1 - w) * th) / s, math.sin(w * th) / s
    return q_norm(tuple(x * wa + y * wb for x, y in zip(a, b)))


def q_angle_deg(a, b):
    d = abs(sum(x * y for x, y in zip(a, b)))
    return math.degrees(2.0 * math.acos(min(1.0, d)))


# ---------------------------------------------------------------- unreal <-> tuples


def to_tq(transform):
    t, q = transform.translation, transform.rotation
    return (t.x, t.y, t.z), (q.x, q.y, q.z, q.w)


def from_tq(t, q, scale=None):
    out = unreal.Transform()
    out.translation = unreal.Vector(t[0], t[1], t[2])
    out.rotation = unreal.Quat(q[0], q[1], q[2], q[3])
    out.scale3d = scale if scale is not None else unreal.Vector(1.0, 1.0, 1.0)
    return out


def compose(local, parent):
    """Component transform of a child: local (t, q) under parent component (t, q)."""
    lt, lq = local
    pt, pq = parent
    return v_add(q_rot(pq, lt), pt), q_norm(q_mul(pq, lq))


def relative(child, parent):
    """Local (t, q) of a component transform child under component parent."""
    ct, cq = child
    pt, pq = parent
    inv = q_inv(pq)
    return q_rot(inv, v_sub(ct, pt)), q_norm(q_mul(inv, cq))


# ---------------------------------------------------------------- skeleton hierarchy


def derive_parents(anim, ce_tools, t=None):
    """Parent of every bone, found numerically from one posed frame: the bone P for which comp(P) * local(B) ==
    comp(B). Returns {bone: parent or None (root)}."""
    t = anim.get_play_length() * 0.37 if t is None else t
    pose = ce_tools.pose_at(anim, t)
    names = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(pose)]
    comp = {n: to_tq(unreal.AnimPoseExtensions.get_bone_pose(pose, n, ce_tools.COMPONENT)) for n in names}
    loc = {n: to_tq(unreal.AnimPoseExtensions.get_bone_pose(pose, n, ce_tools.LOCAL)) for n in names}
    parents = {}
    for b in names:
        if b == 'root':
            parents[b] = None
            continue
        best, best_err = None, 1e9
        for p in names:
            if p == b:
                continue
            ct, cq = compose(loc[b], comp[p])
            err = v_len(v_sub(ct, comp[b][0])) + q_angle_deg(cq, comp[b][1]) * 0.1
            if err < best_err:
                best, best_err = p, err
        parents[b] = best
    return parents


def order(parents):
    """Bones sorted parents-first."""
    out, seen = [], set()

    def visit(b):
        if b in seen:
            return
        p = parents[b]
        if p is not None:
            visit(p)
        seen.add(b)
        out.append(b)
    for b in parents:
        visit(b)
    return out


class Kin:
    """FK over key dicts. parents: {bone: parent}."""

    def __init__(self, parents):
        self.parents = parents
        self.order = order(parents)
        self.children = {}
        for b, p in parents.items():
            self.children.setdefault(p, []).append(b)

    def fk(self, key):
        """{bone: (t, q)} component transforms of a key dict of unreal.Transform (root translation included)."""
        comp = {}
        for b in self.order:
            local = to_tq(key[b])
            p = self.parents[b]
            comp[b] = local if p is None else compose(local, comp[p])
        return comp

    def set_world_rot(self, key, comp, bone, q):
        """Sets a bone's component rotation (keeps its local translation); updates comp for its subtree."""
        p = self.parents[bone]
        pq = comp[p][1] if p is not None else (0.0, 0.0, 0.0, 1.0)
        lt, _ = to_tq(key[bone])
        lq = q_norm(q_mul(q_inv(pq), q))
        key[bone] = from_tq(lt, lq, key[bone].scale3d)
        self._refresh(key, comp, bone)

    def set_local(self, key, comp, bone, t, q):
        key[bone] = from_tq(t, q, key[bone].scale3d)
        self._refresh(key, comp, bone)

    def _refresh(self, key, comp, bone):
        stack = [bone]
        while stack:
            b = stack.pop()
            p = self.parents[b]
            local = to_tq(key[b])
            comp[b] = local if p is None else compose(local, comp[p])
            stack.extend(self.children.get(b, []))

    def two_bone_ik(self, key, comp, upper, lower, end, target, end_rot=None, weight=1.0):
        """Rotates upper and lower so `end` reaches `target` (component space), keeping the bend plane. end_rot: the
        end bone's component rotation to keep (default: its current one). weight blends the result (0 = untouched).
        Edits key and comp in place. Returns the remaining error in cm."""
        if weight <= 0.0:
            return v_len(v_sub(comp[end][0], target))
        a, b, c = comp[upper][0], comp[lower][0], comp[end][0]
        keep_end = end_rot if end_rot is not None else comp[end][1]
        target = v_lerp(c, target, weight)
        lab, lcb = v_len(v_sub(b, a)), v_len(v_sub(c, b))
        lat = max(1e-3, min(v_len(v_sub(target, a)), (lab + lcb) * 0.9999, ))
        lat = max(lat, abs(lab - lcb) + 1e-3)

        def ang(u, v):
            return math.acos(max(-1.0, min(1.0, v_dot(v_norm(u), v_norm(v)))))
        ac_ab_0 = ang(v_sub(c, a), v_sub(b, a))
        ba_bc_0 = ang(v_sub(a, b), v_sub(c, b))
        ac_at_0 = ang(v_sub(c, a), v_sub(target, a))
        ac_ab_1 = math.acos(max(-1.0, min(1.0, (lcb * lcb - lab * lab - lat * lat) / (-2.0 * lab * lat))))
        ba_bc_1 = math.acos(max(-1.0, min(1.0, (lat * lat - lab * lab - lcb * lcb) / (-2.0 * lab * lcb))))
        axis0 = v_cross(v_sub(c, a), v_sub(b, a))
        if v_len(axis0) < 1e-6:
            axis0 = v_cross(v_sub(c, a), (0.0, 1.0, 0.0))
        axis1 = v_cross(v_sub(c, a), v_sub(target, a))
        r0 = q_axis_angle(axis0, ac_ab_1 - ac_ab_0)
        r1 = q_axis_angle(axis0, ba_bc_1 - ba_bc_0)
        r2 = q_axis_angle(axis1, ac_at_0) if v_len(axis1) > 1e-8 else (0.0, 0.0, 0.0, 1.0)
        a_world = q_norm(q_mul(r2, q_mul(r0, comp[upper][1])))
        b_world = q_norm(q_mul(r2, q_mul(r0, q_mul(r1, comp[lower][1]))))
        self.set_world_rot(key, comp, upper, a_world)
        self.set_world_rot(key, comp, lower, b_world)
        self.set_world_rot(key, comp, end, keep_end)
        return v_len(v_sub(comp[end][0], target))


def rebake_ik_bones(kin, key):
    """ik_foot_l/r follow foot_l/r, ik_hand_gun follows hand_r, ik_hand_l/r follow hand_l/r, the ik roots sit at the
    root (retarget report, 'The ik_* bones are baked'). Returns a new key."""
    out = dict(key)
    comp = kin.fk(out)
    follow = {'ik_foot_l': 'foot_l', 'ik_foot_r': 'foot_r', 'ik_hand_gun': 'hand_r', 'ik_hand_l': 'hand_l',
              'ik_hand_r': 'hand_r'}
    for root_bone in ('ik_foot_root', 'ik_hand_root'):
        if root_bone in out:
            kin.set_local(out, comp, root_bone, (0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 1.0))
    for ik_bone in ('ik_foot_l', 'ik_foot_r', 'ik_hand_gun', 'ik_hand_l', 'ik_hand_r'):
        if ik_bone not in out:
            continue
        p = kin.parents[ik_bone]
        t, q = relative(comp[follow[ik_bone]], comp[p])
        kin.set_local(out, comp, ik_bone, t, q)
    return out
