# Shared construction choreography of the wall gun platforms (Rus_BXP_WallPlatform_A..E), exec'd by
# NomadicDeploy/vat_animate.py through each work dir's choreo.py (Saved/NomadicDeploy/BxpWallPlatform_<X>/).
# Mesh space = BXP space: the wall straight's footprint centre on the ground; the wall itself (x -130..130, top 740.5)
# is NOT in the mesh, so pieces may hide inside it. +X = outside. 180 frames over the build time (queue driven).
#   F1-48     SUPPORTS: corbels slide out of the wall faces, piers / shafts / mushroom posts rise out of the ground or
#             the wall top (hidden inside until they move).
#   F40-82    DECK: slab blocks lowered from 3 m with a small yaw, dust where each lands.
#   F52-120   LADDERS (steel below the deck) assemble bottom to top: each part pops in 30 cm out and is pushed home.
#   F74-128   UPPER concrete (parapets, drums, gun blocks, towers, casemate) grows up from the deck, lowest first.
#   F118-156  deck steel: rails, hazard strips, red bands, emblem plates pop on.
#   F112-170  sandbags dropped course by course; F150-166 ammo crates.
#   0.94/1.0  smoke over every gun position (the turrets appear at 1.0 and go at the start of a pack-up).
import json
import math
import os

from mathutils import Quaternion, Vector

N = FRAME_END - FRAME_START  # 180
BURSTS = []
WALL_HALF = 130.0
WALL_TOP = 740.5
DECK_Z0 = 690.0


def burst(f, loc, scale, system='dust', sound=False, note=''):
    BURSTS.append((int(round(f)), [round(float(v), 1) for v in loc], scale, system, sound, note))


def clamp01(x):
    return min(max(x, 0.0), 1.0)


def smooth(x):
    x = clamp01(x)
    return x * x * (3 - 2 * x)


def ease_in(x):
    x = clamp01(x)
    return x * x


def rot(axis, deg):
    a = Vector(axis)
    if a.length < 1e-6 or abs(deg) < 1e-9:
        return Quaternion()
    return Quaternion(a.normalized(), math.radians(deg))


def to_bl(q):
    return Quaternion((q.w, -q.x, q.y, -q.z))


def lo_hi(r):
    return Vector(r['lo']), Vector(r['hi'])


def classify(r):
    lo, hi = lo_hi(r)
    ext = hi - lo
    mat = r['material']
    if 'SandBag' in mat:
        return 'bag'
    if 'AmmoCrate' in mat:
        return 'crate'
    if 'SovietConcrete' in mat:
        if lo.z < 30:
            return 'ground'
        if hi.z <= 760 and (lo.x < -WALL_HALF + 5 < hi.x or lo.x < WALL_HALF - 5 < hi.x) and lo.z < DECK_Z0:
            return 'face'
        if hi.z <= 760 and lo.z < DECK_Z0:
            return 'post'
        if lo.z >= DECK_Z0 - 50 and ext.z <= 80 and max(ext.x, ext.y) > 200:
            return 'deck'
        return 'upper'
    return 'ladder' if lo.z < DECK_Z0 else 'trim'


GROUP = {r['id']: classify(r) for r in pieces}
COUNTS = {}
for g in GROUP.values():
    COUNTS[g] = COUNTS.get(g, 0) + 1
print('wall platform choreo: groups', COUNTS)


def members(group, key):
    return sorted((r for r in pieces if GROUP[r['id']] == group), key=key)


def spread(rs, f0, f1):
    n = max(len(rs) - 1, 1)
    return {r['id']: f0 + (f1 - f0) * k / n for k, r in enumerate(rs)}


def centre(r):
    lo, hi = lo_hi(r)
    return (lo + hi) / 2


def bottom(r):
    lo, hi = lo_hi(r)
    return Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))


# --- timing -------------------------------------------------------------------------------------------------------
SUPPORT = members('ground', lambda r: (centre(r).y, -centre(r).x)) + \
    members('post', lambda r: centre(r).y) + members('face', lambda r: (centre(r).y, centre(r).x))
SUPPORT_F = spread(SUPPORT, 1, 30)
DECK = members('deck', lambda r: centre(r).y)
DECK_F = spread(DECK, 40, 62)
LADDER = members('ladder', lambda r: (r['lo'][2], centre(r).y))
LADDER_F = spread(LADDER, 52, 112)
UPPER = members('upper', lambda r: (round(r['lo'][2] / 60.0), centre(r).y))
UPPER_F = spread(UPPER, 74, 116)
TRIM = members('trim', lambda r: (centre(r).y, r['lo'][2]))
TRIM_F = spread(TRIM, 118, 150)
BAGS = members('bag', lambda r: (round(r['lo'][2] / 14.0), math.atan2(centre(r).y, centre(r).x)))
BAG_F = spread(BAGS, 112, 160)
CRATES = members('crate', lambda r: centre(r).y)
CRATE_F = spread(CRATES, 150, 158)


# --- poses: (pivot ue, rotation ue, scale) as a function of the frame ---------------------------------------------
def support_pose_fn(r):
    lo, hi = lo_hi(r)
    ext = hi - lo
    piv = bottom(r)
    group = GROUP[r['id']]
    if group == 'face':
        # slides out of the wall face it is cast against
        out = 1.0 if centre(r).x > 0 else -1.0
        start = Vector((-out * (ext.x + 10.0), 0.0, 0.0))
    else:
        # rises out of the ground or the wall top
        start = Vector((0.0, 0.0, -(ext.z + 10.0)))
    f0 = SUPPORT_F[r['id']]
    dur = 16.0

    def pose(f):
        k = smooth((f - f0) / dur)
        return piv + start * (1 - k), Quaternion(), 1.0 if f >= f0 else 0.0
    return pose, piv, f0, f0 + dur


def deck_pose_fn(r):
    piv = bottom(r)
    f0 = DECK_F[r['id']]
    land = f0 + 16
    yaw0 = 12.0 if r['id'] % 2 else -12.0

    def pose(f):
        s = 0.35 + 0.65 * smooth((f - f0) / 3.0)
        k = (f - f0) / (land - f0)
        if f < land:
            h = 300.0 * (1 - smooth(k))
        else:
            h = max(0.0, 3.0 * math.sin(math.pi * (f - land) / 3.0)) if f < land + 3 else 0.0
        return piv + Vector((0, 0, h)), rot((0, 0, 1), yaw0 * (1 - smooth(k * 1.1))), s
    return pose, piv, f0, land + 4


def grow_pose_fn(r, f0, dur, base_scale=0.05):
    piv = bottom(r)

    def pose(f):
        k = (f - f0) / dur
        s = base_scale + (1 - base_scale) * smooth(k)
        if k > 0.85:
            s = min(1.0 + 0.02 * math.sin(math.pi * (k - 0.85) / 0.15), 1.02) if k < 1 else 1.0
        return piv, Quaternion(), s if f >= f0 else 0.0
    return pose, piv, f0, f0 + dur


def push_pose_fn(r, f0, dur=7.0, push=30.0):
    """Pops in a little out of place (away from the wall centre, or up) and is pushed home."""
    piv = centre(r)
    c = centre(r)
    d = Vector((c.x, 0.0, 0.0))
    d = d.normalized() if d.length > 1 else Vector((0, 0, 1))
    off = d * push + Vector((0, 0, 10.0))

    def pose(f):
        k = (f - f0) / dur
        s = 0.3 + 0.7 * smooth(k * 2.0)
        return piv + off * (1 - smooth(k)), Quaternion(), s if f >= f0 else 0.0
    return pose, piv, f0, f0 + dur


def drop_pose_fn(r, f0, height, dur=5.0):
    piv = bottom(r)
    land = f0 + dur

    def pose(f):
        s = 0.4 + 0.6 * smooth((f - f0) / 2.0)
        if f < land:
            h = height * (1 - ease_in((f - f0) / dur))
        else:
            h = max(0.0, 3.0 * math.sin(math.pi * (f - land) / 3.0)) if f < land + 3 else 0.0
        tilt = 9.0 * (1 - smooth((f - f0) / (dur + 2)))
        return piv + Vector((0, 0, h)), rot((1, 0.3, 0), tilt), s if f >= f0 else 0.0
    return pose, piv, f0, land + 4


# --- keying -------------------------------------------------------------------------------------------------------
def track(ob, f0, f1, pose_f):
    """Hidden (scale 0) until f0, keyed every frame f0..f1 from pose_f(f)."""
    f0 = max(int(math.floor(f0)), 1)
    f1 = min(int(math.ceil(f1)), N)
    loc, q, s = pose_f(f0)
    key(ob, 0.0, loc=bl(loc), rot=to_bl(q), scale=0.0)
    key(ob, (f0 - 1) / N, loc=bl(loc), rot=to_bl(q), scale=0.0)
    for f in range(f0, f1 + 1):
        loc, q, s = pose_f(f)
        key(ob, f / N, loc=bl(loc), rot=to_bl(q), scale=max(s, 0.0))


def animate(ob, r):
    group = GROUP[r['id']]
    r['cat'] = 'prop'  # every dust burst is placed here (BURSTS), none from vat_events
    ob['category'] = 'prop'
    i = r['id']
    if group in ('ground', 'post', 'face'):
        pose, piv, f0, f1 = support_pose_fn(r)
    elif group == 'deck':
        pose, piv, f0, f1 = deck_pose_fn(r)
    elif group == 'upper':
        pose, piv, f0, f1 = grow_pose_fn(r, UPPER_F[i], 12.0)
    elif group == 'ladder':
        pose, piv, f0, f1 = push_pose_fn(r, LADDER_F[i])
    elif group == 'trim':
        pose, piv, f0, f1 = push_pose_fn(r, TRIM_F[i], 6.0, 20.0)
    elif group == 'bag':
        pose, piv, f0, f1 = drop_pose_fn(r, BAG_F[i], 110.0)
    elif group == 'crate':
        pose, piv, f0, f1 = drop_pose_fn(r, CRATE_F[i], 90.0, 6.0)
    else:
        raise RuntimeError('unknown group %s' % group)
    repivot(ob, r, piv)
    track(ob, f0, f1, pose)
    return True


def post():
    # dust where the big pieces arrive: every 3rd support, each deck block, the first upper block of each level
    for k, r in enumerate(SUPPORT):
        if k % 3 == 0:
            loc = bottom(r)
            burst(SUPPORT_F[r['id']] + 16, loc, 0.5, sound=k % 6 == 0, note='%s in place' % GROUP[r['id']])
    for k, r in enumerate(DECK):
        burst(DECK_F[r['id']] + 16, centre(r), 0.7, sound=True, note='deck block lands')
    levels = {}
    for r in UPPER:
        levels.setdefault(round(r['lo'][2] / 60.0), r)
    for r in levels.values():
        burst(UPPER_F[r['id']] + 12, bottom(r), 0.45, note='upper works up')
    for k in range(0, len(BAGS), max(len(BAGS) // 6, 1)):
        r = BAGS[k]
        burst(BAG_F[r['id']] + 5, bottom(r), 0.3, note='bag course')
    # gun cover: a small smoke ring at every turret (they appear at 1.0, go at the start of the pack-up)
    for g in CONFIG.get('wp_guns', []):
        x, y, z = g['loc']
        for f, rad, sc, n in ((169, 70.0, 0.14, 4), (180, 55.0, 0.12, 4)):
            for j in range(n):
                a = math.tau * j / n + (0.0 if f < 180 else math.pi / 4)
                burst(f, (x + rad * math.cos(a), y + rad * math.sin(a), z + 40), sc, system='smoke',
                      note='gun cover %s' % g['kind'])
    # at-rest check on the last frame
    sc = bpy.context.scene
    bad = []
    pose = {}
    for f in (FRAME_END - 1, FRAME_END):
        sc.frame_set(f)
        for ob in objects:
            loc, q, s = ob.matrix_world.decompose()
            pose.setdefault(ob['piece_id'], []).append((loc.copy(), q.copy(), s.copy()))
    for pid, ((l0, q0, s0), (l1, q1, s1)) in pose.items():
        ob = [o for o in objects if o['piece_id'] == pid][0]
        off = (l1 - Vector(ob['rest'])).length * 100.0
        ang = math.degrees(q1.rotation_difference(Quaternion()).angle)
        jump = (l1 - l0).length * 100.0
        if off > 0.5 or ang > 0.2 or abs(s1.x - 1.0) > 1e-3 or jump > 8.0:
            bad.append((pid, GROUP[pid], round(off, 2), round(ang, 2), round(s1.x, 3), round(jump, 1)))
    print('wall platform at-rest check:', 'OK' if not bad else 'FAIL %s' % bad[:20])
    out = [{'progress': round(f / N, 5), 'frame': f, 'location': loc, 'scale': s, 'system': sys_, 'sound': snd,
            '_note': note} for f, loc, s, sys_, snd, note in sorted(BURSTS, key=lambda b: b[0])]
    json.dump(out, open(os.path.join(work, 'choreo_bursts.json'), 'w'), indent=1)
    print('wall platform bursts', len(out))
