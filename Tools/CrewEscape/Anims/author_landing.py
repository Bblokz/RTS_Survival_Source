"""Authors the jump-off and landing clips of the crew escape (owner: landing/jump agent).
  AN_CrewEscape_JumpOff   P_Crouch -> push-off -> P_Air, in place (C++ flies the arc).
  AN_CrewEscape_Land_Roll P_Air -> feet hit -> forward shoulder roll -> up in a squat -> pitches forward onto hands
                          and knees -> flat in P_Prone. Root travels forward on the ground.
  AN_CrewEscape_Land_Hard P_Air -> lands hard on the feet -> drops onto hands and knees -> flat in P_Prone. Root ~40-90.
Landings start with the root FALL_H cm above their end height: C++ ends the arc that high (BeginFlight).
Headless: bash run_landing_headless.sh author_landing.py   (env CE_LAND_ONLY=JumpOff,Land_Roll limits the clips;
CE_LAND_AS=Land_Roll:Land_Hard writes the Land_Hard keys under the Land_Roll name, for a film only).
Report: Saved/CrewEscape/Anims/landing/author_landing.json
"""
import json
import math
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402
import landing_kin as K  # noqa: E402

OUT_JSON = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing/author_landing.json'
ONLY = [s for s in os.environ.get('CE_LAND_ONLY', '').split(',') if s]
WRITE_AS = dict(p.split(':') for p in os.environ.get('CE_LAND_AS', '').split(',') if ':' in p)
FPS = T.FPS
FALL_H = 24.0          # root height of a landing's first key above its last (C++ ends the arc this high)
ARRIVE_V = 6.0         # cm per frame forward at the end of the arc (typical: ~150-250 cm over ~1 s)
IDENT_Q = (0.0, 0.0, 0.0, 1.0)

anim_cache = {}


def A(name):
    if name not in anim_cache:
        anim_cache[name] = T.load(name)
    return anim_cache[name]


BONES = T.bone_names(A('RT_MM_Fall_Loop'))
PARENTS = K.derive_parents(A('RT_anim_LandRoll_R'), T)
PARENTS.update({'ik_foot_l': 'ik_foot_root', 'ik_foot_r': 'ik_foot_root', 'ik_hand_gun': 'ik_hand_root'})
KIN = K.Kin(PARENTS)


def P(name, t):
    """Local key of a clip at time t (all bones)."""
    return T.local_key(A(name), t, BONES)


def boundary(name):
    return T.local_key(A(T.BOUNDARY[name][0]), T.BOUNDARY[name][1], BONES)


def blend(a, b, w):
    if w <= 0.0:
        return dict(a)
    if w >= 1.0:
        return dict(b)
    return {bone: T._blend(a[bone], b[bone], w) for bone in a}


def smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3.0 - 2.0 * x)


def ease_in(x, p=2.0):
    return min(max(x, 0.0), 1.0) ** p


def src_root(key):
    v = key['root'].translation
    return (v.x, v.y, v.z)


def with_root(key, t):
    out = dict(key)
    out['root'] = K.from_tq(t, IDENT_Q)
    return out


def body(key):
    """The key with the root at the origin (pose only)."""
    return with_root(key, (0.0, 0.0, 0.0))


# ------------------------------------------------------------------------------------------------ contacts

# Bone origin heights (cm above the ground) under which a bone counts as touching, and its weight as an anchor.
CONTACT = {'ball_l': (6.0, 1.0), 'ball_r': (6.0, 1.0), 'foot_l': (17.0, 1.0), 'foot_r': (17.0, 1.0),
           'calf_l': (14.0, 1.0), 'calf_r': (14.0, 1.0), 'hand_l': (8.0, 1.0), 'hand_r': (8.0, 1.0),
           'lowerarm_l': (8.0, 0.6), 'lowerarm_r': (8.0, 0.6), 'pelvis': (15.0, 0.4), 'spine_03': (18.0, 0.4)}


def positions(keys):
    """Component positions per key (root included): list of {bone: (x, y, z)}."""
    return [{b: c[0] for b, c in KIN.fk(k).items()} for k in keys]


def contacts_root(bodies, start_root, start_vel, decay=0.85, weights=None):
    """Root track for pose-only keys so grounded contacts do not slide forward/back: each frame the root moves by
    minus the weighted mean Y change of the bones grounded in both frames. Without contacts the root keeps its last
    velocity (decaying). Returns a list of root translations (Z = 0)."""
    rel = positions(bodies)
    roots = [start_root]
    vel = start_vel
    for f in range(1, len(bodies)):
        num, den = 0.0, 0.0
        for bone, (limit, weight) in CONTACT.items():
            weight = (weights or {}).get(bone, weight)
            if weight > 0.0 and rel[f][bone][2] < limit and rel[f - 1][bone][2] < limit:
                num += weight * (rel[f][bone][1] - rel[f - 1][bone][1])
                den += weight
        if den > 0.0:
            dy = -num / den
            vel = dy
        else:
            vel *= decay
            dy = vel
        r = roots[-1]
        roots.append((r[0], r[1] + dy, 0.0))
    return roots


def slide_report(keys, skip_first=0):
    """World (component) XY drift of grounded contacts between consecutive keys: worst per bone and per-frame list
    of drifts over 2 cm."""
    pos = positions(keys)
    worst = {}
    bad = []
    for f in range(max(1, skip_first), len(keys)):
        for bone, (limit, _) in CONTACT.items():
            # Ground = root Z of the last key (landings) or 0.
            z0 = pos[f - 1][bone][2]
            z1 = pos[f][bone][2]
            if z0 < limit and z1 < limit:
                d = math.hypot(pos[f][bone][0] - pos[f - 1][bone][0], pos[f][bone][1] - pos[f - 1][bone][1])
                if d > worst.get(bone, (0.0, 0))[0]:
                    worst[bone] = (round(d, 2), f)
                if d > 2.0:
                    bad.append((f, bone, round(d, 1)))
    return {'worst': worst, 'over_2cm': bad[:40], 'count_over_2cm': len(bad)}


def pin_pass(keys, chains, lock_range, skip_tail=4, ramp=3, limits=None):
    """Foot/hand lock: for each chain (upper, lower, end), each run of frames where `end` is grounded (CONTACT
    limit, or limits[end]) is pinned with IK to its XY at the run's start (Z stays natural; a foot also keeps the run
    start's rotation). After a run the leftover offset fades out over `ramp` frames (the limb is in the air then).
    Runs are clipped to lock_range (a, b) and never touch the last skip_tail keys; the last key is never changed."""
    out = [dict(k) for k in keys]
    pos = positions(out)
    a, b = lock_range
    last_editable = len(out) - 2
    b = min(b, len(out) - 1 - skip_tail)
    for upper, lower, end in chains:
        limit = (limits or {}).get(end, CONTACT[end][0])
        f = a
        while f <= b:
            if pos[f][end][2] >= limit:
                f += 1
                continue
            g = f
            while g + 1 <= b and pos[g + 1][end][2] < limit:
                g += 1
            if g > f:
                comp0 = KIN.fk(out[f])
                target, target_rot = comp0[end][0], comp0[end][1]
                for h in range(f + 1, g + 1):
                    comp = KIN.fk(out[h])
                    KIN.two_bone_ik(out[h], comp, upper, lower, end, (target[0], target[1], pos[h][end][2]),
                                    end_rot=target_rot if end.startswith('foot') else None)
                offset = (target[0] - pos[g][end][0], target[1] - pos[g][end][1])
                for h in range(g + 1, min(g + ramp, last_editable) + 1):
                    w = 1.0 - (h - g) / float(ramp + 1)
                    comp = KIN.fk(out[h])
                    natural = pos[h][end]
                    KIN.two_bone_ik(out[h], comp, upper, lower, end,
                                    (natural[0] + offset[0] * w, natural[1] + offset[1] * w, natural[2]))
            f = g + 1
    return out


def foot_lift(keys, side, f0, f1, height):
    """A step: between keys f0 and f1 the foot keeps its own XY path but is lifted by a sine bump of `height` cm
    (so a foot that moves along the ground in the blend steps instead of sliding)."""
    for f in range(f0 + 1, f1):
        comp = KIN.fk(keys[f])
        p = comp['foot_' + side][0]
        bump = height * math.sin(math.pi * (f - f0) / float(f1 - f0)) ** 0.6
        KIN.two_bone_ik(keys[f], comp, 'thigh_' + side, 'calf_' + side, 'foot_' + side, (p[0], p[1], p[2] + bump))
    return keys


def ground_clamp(keys, first, last, ball_min=0.5, foot_min=7.0):
    """Lifts a foot (IK, rotation kept) on keys first..last wherever its ball or ankle would sit under the ground."""
    for f in range(first, last + 1):
        for side in ('l', 'r'):
            comp = KIN.fk(keys[f])
            ball, foot = comp['ball_' + side][0], comp['foot_' + side][0]
            need = max(ball_min - ball[2], foot_min - foot[2], 0.0)
            if need > 0.05:
                KIN.two_bone_ik(keys[f], comp, 'thigh_' + side, 'calf_' + side, 'foot_' + side,
                                (foot[0], foot[1], foot[2] + need))
    return keys


def finish(keys):
    return [K.rebake_ik_bones(KIN, k) for k in keys]


def pelvis_z(keys):
    return [round(KIN.fk(k)['pelvis'][0][2] - K.to_tq(k['root'])[0][2], 1) for k in keys]


# ------------------------------------------------------------------------------------------------ JumpOff


def author_jumpoff():
    """P_Crouch (kneeling on the right knee, left foot forward) -> both feet pinned where they are, body loads and
    springs: the pelvis rises with an ease-in so it leaves at ~9 cm/frame (C++ launches at ~10) -> legs tuck into
    P_Air on the last keys. Root still (in place)."""
    n = JUMP_FRAMES
    crouch, air = body(boundary('P_Crouch')), body(boundary('P_Air'))
    keys = []
    for f in range(n + 1):
        tj = 0.0 if f <= 4 else min(0.13, (f - 4) / float(n - 5) * 0.13)
        jump = body(P('RT_MM_Jump', tj))
        k = blend(crouch, jump, smooth(f / 6.0))
        k = blend(k, air, ease_in((f - (n - 4)) / 4.0, 1.6) if f > n - 4 else 0.0)
        keys.append(k)
    # Pelvis height: ease-in from the crouch to P_Air, ending at ~9 cm/frame.
    z0 = KIN.fk(crouch)['pelvis'][0][2]
    z1 = KIN.fk(air)['pelvis'][0][2]
    for f, k in enumerate(keys):
        if 0 < f < n:
            t, q = K.to_tq(k['pelvis'])
            z = z0 + (z1 - z0) * ease_in(f / float(n), JUMP_EASE)
            k['pelvis'] = K.from_tq((t[0], t[1], z), q)
    # Feet stay on the roof until lift-off (pinned to the crouch's feet, rotation and toes included); on the last
    # two keys before P_Air they leave: XY drifts to the tucked pose, Z never below the roof plus a lift.
    cc = KIN.fk(crouch)
    release = {n - 2: (0.3, 5.0), n - 1: (0.65, 14.0)}
    for f, k in enumerate(keys[:-1]):
        comp = KIN.fk(k)
        for side in ('l', 'r'):
            foot = 'foot_' + side
            pin = cc[foot][0]
            if f in release:
                w, lift = release[f]
                nat = comp[foot][0]
                target = (pin[0] + (nat[0] - pin[0]) * w, pin[1] + (nat[1] - pin[1]) * w, max(nat[2], pin[2] + lift))
                rot = K.q_slerp(cc[foot][1], comp[foot][1], w)
                KIN.two_bone_ik(k, comp, 'thigh_' + side, 'calf_' + side, foot, target, end_rot=rot)
                k['ball_' + side] = T._blend(crouch['ball_' + side], k['ball_' + side], w)
            else:
                KIN.two_bone_ik(k, comp, 'thigh_' + side, 'calf_' + side, foot, pin, end_rot=cc[foot][1])
                k['ball_' + side] = crouch['ball_' + side]
    keys[0], keys[-1] = crouch, air
    keys = T.flatten_root(keys)
    return keys, {'pelvis_z': pelvis_z(keys), 'feet_z': [
        [round(c['ball_l'][0][2], 1), round(c['ball_r'][0][2], 1)] for c in (KIN.fk(k) for k in keys)]}


# ------------------------------------------------------------------------------------------------ landings


def landing_head(first_ground_key):
    """Key 0 = P_Air with the root FALL_H up; key 1 halfway down; then the first ground key. Root moves forward at
    ARRIVE_V. Returns (bodies, roots) for keys 0 and 1."""
    air = body(boundary('P_Air'))
    mid = blend(air, first_ground_key, 0.5)
    return [air, mid], [(0.0, 0.0, FALL_H), (0.0, ARRIVE_V, FALL_H * 0.42)]


def assemble(bodies, roots):
    return [with_root(b, r) for b, r in zip(bodies, roots)]


CRAWL = 'RT_anim_Prone_Fwd_Loop_R'


def crawl_tail(last_body, last_root, xf=6):
    """Ends a landing in the crawl: cross-fades the flat pose into the crawl cycle at the phase closest to it, then plays
    the cycle to its end (= P_Prone, where CrawlLoop starts), root from the cycle, so the hands reach and lift like
    the crawl instead of sliding into P_Prone. Returns (bodies, roots) to append (without last_body)."""
    def err(a, b):
        pa, pb = KIN.fk(a), KIN.fk(b)
        return max(K.v_len(K.v_sub(pa[n][0], pb[n][0])) for n in ('hand_l', 'hand_r', 'lowerarm_l', 'lowerarm_r',
                                                                   'foot_l', 'foot_r', 'head', 'calf_l', 'calf_r'))
    candidates = [0.35 + 0.05 * i for i in range(9)]
    t_best = min(candidates, key=lambda t: err(last_body, body(P(CRAWL, t))))
    crawl = T.sample(A(CRAWL), t_best, 1.0)
    crawl_src = [src_root(k) for k in crawl]
    crawl_b = [body(k) for k in crawl]
    cross = [blend(last_body, crawl_b[0], smooth((i + 1) / float(xf + 1))) for i in range(xf)]
    roots = contacts_root([last_body] + cross + [crawl_b[0]], last_root, 0.0)[1:]
    for i in range(1, len(crawl_b)):
        d = K.v_sub(crawl_src[i], crawl_src[i - 1])
        r = roots[-1]
        roots.append((r[0], r[1] + d[1], 0.0))
    return cross + crawl_b, roots, round(t_best, 2)


def tail_to_prone(keys, frames):
    prone = boundary('P_Prone')
    out = T.blend_to_pose(keys, prone, frames, 'tail')
    return out


LEGS = [('thigh_l', 'calf_l', 'foot_l'), ('thigh_r', 'calf_r', 'foot_r')]
ARMS = [('upperarm_l', 'lowerarm_l', 'hand_l'), ('upperarm_r', 'lowerarm_r', 'hand_r')]


def author_land_hard():
    """Touchdown (RT_MM_Land absorb, feet skid a little on the arrival speed) -> the right foot steps forward while the
    left knee goes down and the hands reach the ground (RT_anim_Stand_To_Prone ~1.0, left foot holds the root) ->
    legs slide back, body flat (Stand_To_Prone to the end) -> P_Prone."""
    rate_stp = 1.8
    land = [body(P('RT_MM_Land', t)) for t in (0.0, 0.033, 0.067, 0.1, 0.133)]
    head_b, head_r = landing_head(land[0])
    stp = [body(k) for k in T.sample(A('RT_anim_Stand_To_Prone'), 1.0, 2.5, rate_stp)]
    xf = 8
    cross = [blend(land[-1], stp[0], smooth((i + 1) / float(xf + 1))) for i in range(xf)]
    # Root: arrival speed decays over the absorb (a short skid), then the left foot and hands carry it.
    roots = list(head_r)
    v = ARRIVE_V
    for _ in land:
        r = roots[-1]
        roots.append((0.0, r[1] + v, 0.0))
        v *= 0.6
    # Drop to the left knee about where the feet landed: the root eases forward a little (HARD_DROP_FWD) while the
    # left leg swings back (lifted) and the right foot takes a short step.
    base = roots[-1]
    for i in range(xf):
        roots.append((0.0, base[1] + HARD_DROP_FWD * smooth((i + 1) / float(xf)), 0.0))
    roots += contacts_root([cross[-1]] + stp, roots[-1], 0.0)[1:]
    tail_b, tail_r, t_crawl = crawl_tail(stp[-1], roots[-1])
    bodies = head_b + land + cross + stp + tail_b
    roots += tail_r
    keys = assemble(bodies, roots)
    keys = tail_to_prone(keys, 4)
    c0 = len(head_b) + len(land) - 1
    keys = foot_lift(keys, 'l', c0, c0 + xf + 1, 14.0)
    keys = foot_lift(keys, 'r', c0, c0 + xf + 1, 8.0)
    keys = pin_pass(keys, LEGS + ARMS, (c0 + xf + 1, len(keys) - 1))
    keys = ground_clamp(keys, 1, len(keys) - 2)
    return keys, {'parts': {'head': len(head_b), 'land': len(land), 'cross': xf, 'stp': len(stp),
                            'crawl_tail': len(tail_b), 'crawl_from': t_crawl}}


def author_land_roll():
    """Touchdown into RT_anim_LandRoll_R (crouch, hands down, shoulder roll; root from the source, shrunk while he is
    on his back) -> up in a squat -> sprawl: hands go down forward while both feet hop back (root held by the hands)
    into hands and knees (RT_anim_Stand_To_Prone ~1.0) -> flat -> P_Prone."""
    rate_roll = 1.95
    rate_stp = 3.2
    roll_t0, roll_t1 = 0.1, 1.6
    roll = T.sample(A('RT_anim_LandRoll_R'), roll_t0, roll_t1, rate_roll)
    roll_src = [src_root(k) for k in roll]
    roll_b = [body(k) for k in roll]
    head_b, head_r = landing_head(roll_b[0])
    roots = list(head_r) + [(0.0, 2 * ARRIVE_V, 0.0)]
    roll_rel = positions(roll_b)
    limbs = ('ball_l', 'ball_r', 'foot_l', 'foot_r', 'calf_l', 'calf_r', 'hand_l', 'hand_r')
    for i in range(1, len(roll_b)):
        # Full source travel while a hand, knee or foot holds the ground; shrunk while he rolls on his back.
        held = any(roll_rel[i][b][2] < CONTACT[b][0] and roll_rel[i - 1][b][2] < CONTACT[b][0] for b in limbs)
        scale = 1.0 if held else ROLL_BACK_SCALE
        d = K.v_sub(roll_src[i], roll_src[i - 1])
        r = roots[-1]
        roots.append((r[0] + d[0] * scale * 0.5, r[1] + d[1] * scale, 0.0))
    stp = [body(k) for k in T.sample(A('RT_anim_Stand_To_Prone'), 1.0, 2.3, rate_stp)]
    xf = 7
    cross = [blend(roll_b[-1], stp[0], smooth((i + 1) / float(xf + 1))) for i in range(xf)]
    no_feet = {'foot_l': 0.0, 'foot_r': 0.0, 'ball_l': 0.0, 'ball_r': 0.0, 'calf_l': 0.0, 'calf_r': 0.0}
    roots += contacts_root([roll_b[-1]] + cross, roots[-1], 0.0, weights=no_feet)[1:]
    roots += contacts_root([cross[-1]] + stp, roots[-1], 0.0)[1:]
    tail_b, tail_r, t_crawl = crawl_tail(stp[-1], roots[-1], xf=4)
    bodies = head_b + roll_b + cross + stp + tail_b
    roots += tail_r
    keys = assemble(bodies, roots)
    keys = tail_to_prone(keys, 4)
    c0 = len(head_b) + len(roll_b) - 1
    keys = foot_lift(keys, 'l', c0, c0 + xf + 1, 16.0)
    keys = foot_lift(keys, 'r', c0, c0 + xf + 1, 12.0)
    keys = pin_pass(keys, LEGS, (c0 - 6, c0))
    keys = pin_pass(keys, LEGS + ARMS, (c0 + xf + 1, len(keys) - 1))
    keys = ground_clamp(keys, 1, len(keys) - 2)
    return keys, {'parts': {'head': len(head_b), 'roll': len(roll_b), 'cross': xf, 'stp': len(stp),
                            'crawl_tail': len(tail_b), 'crawl_from': t_crawl}}


ROLL_BACK_SCALE = 0.3
JUMP_FRAMES = 13       # 0.43 s
JUMP_EASE = 2.0        # pelvis rise exponent: leaves at ~2*57.7/13 = 8.9 cm/frame
HARD_DROP_FWD = 16.0


# ------------------------------------------------------------------------------------------------ main

result = {}
CLIPS = {'JumpOff': author_jumpoff, 'Land_Roll': author_land_roll, 'Land_Hard': author_land_hard}
SEAMS = {'JumpOff': [('start', 'P_Crouch'), ('end', 'P_Air')], 'Land_Roll': [('start', 'P_Air'), ('end', 'P_Prone')],
         'Land_Hard': [('start', 'P_Air'), ('end', 'P_Prone')]}
built = {}
for name, fn in CLIPS.items():
    if ONLY and name not in ONLY:
        continue
    try:
        keys, info = fn()
        keys = finish(keys)
        built[name] = keys
        info['slide'] = slide_report(keys, skip_first=2 if name != 'JumpOff' else 0)
        info['frames'] = len(keys) - 1
        info['root_end'] = [round(c, 1) for c in K.to_tq(keys[-1]['root'])[0]]
        result[name] = info
    except Exception:  # noqa: BLE001
        import traceback
        result[name] = {'error': traceback.format_exc()}
for name, keys in built.items():
    target = WRITE_AS.get(name, name)
    if name in WRITE_AS.values() and name not in WRITE_AS:
        pass
    result[name]['write'] = T.write_clip('AN_CrewEscape_' + target, keys)
    result[name]['written_as'] = target
rows = []
for name in built:
    clip = 'AN_CrewEscape_' + WRITE_AS.get(name, name)
    for at, boundary_name in SEAMS[name]:
        rows += T.seam_report([(clip, at, boundary_name)])
    result[name]['root_track'] = T.root_track(clip, 10)
    result[name]['floor'] = T.floor_report(clip, 30)
result['seams'] = rows
# FallLoop pose drift against P_Air over typical flight times (the landing starts in P_Air).
result['fallloop_vs_air'] = [(round(t, 2), T.seam_error('AN_CrewEscape_FallLoop', t, 'RT_MM_Fall_Loop', 0.0))
                             for t in (0.0, 0.4, 0.6, 0.8, 1.0, 1.2, 1.4, 1.6)]
text = json.dumps(result, indent=1, default=str)
print('[CE_LAND] ' + text[:3000])
with open(OUT_JSON, 'w') as handle:
    handle.write(text)
