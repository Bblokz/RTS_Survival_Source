"""Authors the Side and Door crew escape clips (see CLIP_AGENT_BRIEF.md, VehicleCrewEscape.md):

  AN_CrewEscape_Emerge_Side    crouched on the side-hatch sill (root = origin), turns to face the hull, lowers himself
                               down the hull side (GrabWall_From_Top), pushes off and turns away (Wall_Jump_Out), lands
                               and drops flat (Run_To_Prone tail) -> P_Prone facing out (+Y).
  AN_CrewEscape_Emerge_Side_B  crouched on the sill, hops down outward (legs tucked), lands in a squat
                               (Grappel_Land), drops flat (Run_To_Prone tail) -> P_Prone. Works for any sill height.
  AN_CrewEscape_Emerge_Door    hunched in the doorway on the sill, lunges out and down in a stumbling run, throws
                               himself flat (Run_To_Prone) -> P_Prone.
  AN_CrewEscape_Emerge_Door_B  hunched in the doorway, springs out head first (Grappel_Jump push-off), hits the ground
                               with his hands and rolls forward (LandRoll_R), drops flat from the low crouch -> P_Prone.
  AN_CrewEscape_Emerge_Door_C  hunched in the doorway, hops down, staggers and beats at himself as if on fire
                               (AS_Hit2), collapses onto his belly (anim_Stand_To_Prone) -> P_Prone.

Contract: first key's root at the origin (the sill, where his feet are), mesh forward +Y = out of the vehicle, root
yaw 0 on every key (turns are baked into the body, so C++ never turns the proxy and the crawl goes straight out),
root Z held at the sill (0) while he is on it and at the last key's Z from his first ground contact on (C++ scales
the negative root Z so the last key lands on the ground).

Headless:  bash run_side_door_headless.sh author_side_door.py author
  env SD_ONLY=Side,Door_B   builds only those (default: all)
  env SD_AS_BASE=Door_B     also writes that variant under its base name (filming aid: C++ only lists base names)
Writes Saved/CrewEscape/Anims/side_door/author.json (seams, root tracks, floor, metrics) and dumps for sd_sheets.py.
"""
import json
import math
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402
import sd_common as S  # noqa: E402

OUT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/side_door/'
GRAVITY = 980.0
# Authored drops (cm, sill to ground). C++ rescales the negative root Z to the real drop.
DOOR_DROP = 75.0          # real: Sd.Kfz. 251 rear 39, BA-11 113
SIDE_DROP = 170.0         # real: SMK 167, T-35 182
DECK_DROP = 15.0          # Side_B: fender / skirt deck under the side hatch sill (real: SMK 26, T-35 8)
DECK_WIDTH = 48.0         # Side_B: deck edge this far out from the sill
SIDE_JUMP_OUT = 150.0     # Side: forward travel of the jump (clears the ~45-50 cm deck)
TAIL_BLEND_FRAMES = 8


def rel_z(key, bone):
    p = S.comp_positions(key, [bone, T.ROOT])
    return p[bone][2] - p[T.ROOT][2]


def comp(key, bone):
    return S.comp_positions(key, [bone])[bone]


def seg(clip, t0, t1, rate=1.0, turn=0.0):
    keys = S.bake_root_yaw(T.sample(T.load(clip), t0, t1, rate))
    if turn:
        keys = S.rotate_segment(keys, turn)
    return keys


def set_root_z(keys, start, end, values):
    """Sets the root Z of keys[start:end] to values (body moves with the root)."""
    offs = [(0.0, 0.0, 0.0)] * len(keys)
    for i, v in zip(range(start, end), values):
        offs[i] = (0.0, 0.0, v - keys[i][T.ROOT].translation.z)
    return S.move_root(keys, offs)


def flight(keys, f0, f1, drop, forward=0.0, track='pelvis'):
    """Airborne stretch: keys >= f1 move down by `drop` (and forward by `forward`); between f0 and f1 the root is set so
    the tracked bone follows a ballistic arc (gravity) from its place at f0 to its place at f1, and the forward
    travel is spread evenly. Keys before f0 are untouched (on the sill)."""
    n = len(keys)
    offs = [(0.0, 0.0, 0.0)] * n
    for i in range(f1, n):
        offs[i] = (0.0, forward, -drop)
    for i in range(f0 + 1, f1):
        offs[i] = (0.0, forward * (i - f0) / float(f1 - f0), 0.0)
    keys = S.move_root(keys, offs)
    z0 = comp(keys[f0], track)[2]
    z1 = comp(keys[f1], track)[2]
    duration = (f1 - f0) / float(T.FPS)
    v0 = (z1 - z0 + 0.5 * GRAVITY * duration * duration) / duration
    values = []
    for i in range(f0 + 1, f1):
        t = (i - f0) / float(T.FPS)
        want = z0 + v0 * t - 0.5 * GRAVITY * t * t
        values.append(keys[i][T.ROOT].translation.z + (want - comp(keys[i], track)[2]))
    return set_root_z(keys, f0 + 1, f1, values)


def match_prone_root(keys, frames):
    """Before the tail blend: shifts the root (body fixed) so the last key's pelvis sits over the root like P_Prone's,
    ramped over the last `frames` keys, so the blend does not drag the body along the ground."""
    target = T.boundary_key('P_Prone')['pelvis'].translation
    last = keys[-1]['pelvis'].translation
    d = (last.x - target.x, last.y - target.y, last.z - target.z)
    n = len(keys)
    offs = []
    for i in range(n):
        w = T._smooth(1.0 - (n - 1 - i) / float(frames)) if i >= n - 1 - frames else 0.0
        offs.append((d[0] * w, d[1] * w, d[2] * w))
    return S.shift_root(keys, offs)


def finish(keys):
    keys = match_prone_root(keys, TAIL_BLEND_FRAMES)
    keys = T.blend_to_pose(keys, T.boundary_key('P_Prone'), TAIL_BLEND_FRAMES, 'tail')
    keys = S.rebake_ik(keys)
    return T.rebase_root(keys, 'start')


JOIN_BONES = ['pelvis', 'head', 'hand_l', 'hand_r', 'calf_l', 'calf_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r',
              'spine_03', 'lowerarm_l', 'lowerarm_r']


def _join_shape(key):
    """Body shape for matching: bone positions relative to the pelvis in XY, height above the root in Z."""
    p = S.comp_positions(key, JOIN_BONES + [T.ROOT])
    px, py, rz = p['pelvis'][0], p['pelvis'][1], p[T.ROOT][2]
    return {b: (p[b][0] - px, p[b][1] - py, p[b][2] - rz) for b in JOIN_BONES}


def best_join(clip_a, a_range, clip_b, b_range, step=1.0 / 15.0):
    """(ta, tb, err cm): the pair of times whose poses match best (largest bone difference), for a cut A->B."""
    def times(r):
        n = int(round((r[1] - r[0]) / step))
        return [r[0] + i * step for i in range(n + 1)]
    anim_a, anim_b = T.load(clip_a), T.load(clip_b)
    shapes_a = [(t, _join_shape(S.bake_root_yaw([T.local_key(anim_a, t)])[0])) for t in times(a_range)]
    shapes_b = [(t, _join_shape(S.bake_root_yaw([T.local_key(anim_b, t)])[0])) for t in times(b_range)]
    best = (0.0, 0.0, 1e9)
    for ta, sa in shapes_a:
        for tb, sb in shapes_b:
            err = max(math.dist(sa[b], sb[b]) for b in JOIN_BONES)
            if err < best[2]:
                best = (round(ta, 3), round(tb, 3), round(err, 1))
    return best


def crouch_start(seconds):
    """Hunched on the sill: the start of anim_Crouch_Idle (no boundary required at the start of Side/Door)."""
    return seg('RT_anim_Crouch_Idle', 0.0, seconds)


# --------------------------------------------------------------------------------------------------------------------
# Builders. Each returns (keys, info dict).
# Real sockets (wreck agent, sills): SMK side sill 167 cm over the ground with a fender deck 26 cm below it and ~45-50 cm
# wide; T-35 side sill 182 cm, skirt deck 8 cm below, ~45-50 cm wide; BA-11 doors 113 cm; Sd.Kfz. 251 rear door 39 cm.
# --------------------------------------------------------------------------------------------------------------------

def layer(lower, upper):
    """Lower body (root, pelvis, legs) from `lower`, spine_01 and everything above it from `upper`, key by key."""
    par = S.parents()

    def under(b, top):
        while b in par:
            if b == top:
                return True
            b = par[b]
        return b == top
    upper_bones = [b for b in upper[0] if under(b, 'spine_01')]
    out = []
    for lk, uk in zip(lower, upper):
        k = dict(lk)
        for b in upper_bones:
            k[b] = uk[b]
        out.append(k)
    return out


def jump_out(drop, out, hold, land_clip, land_from, land_to, touch_at, land_rate=1.0, crouch=0.2):
    """Crouched on the sill -> launch -> tucked in the air (crouch shape, feet under him) -> the landing clip from
    `land_from`; the root flies a ballistic arc `out` cm forward and `drop` cm down, touching down at landing-clip
    time `touch_at`. Returns (keys, leave_frame, touchdown_frame, landing segment length)."""
    a = crouch_start(crouch)
    tuck = a[0]
    land = seg(land_clip, land_from, land_to, rate=land_rate)
    launch = T.blend_to_pose(T.hold(a[-1], 0.27), tuck, 8, 'tail')
    keys = T.concat(a, launch)
    f0 = len(a) - 1 + 2                              # leaves the sill 2 frames into the launch
    keys = T.crossfade(T.concat(keys, T.hold(tuck, hold)), land, 5)
    touchdown = len(keys) - len(land) + int(round((touch_at - land_from) / land_rate * T.FPS))
    keys = flight(keys, f0, touchdown, drop, forward=out)
    return keys, f0, touchdown


def build_side():
    """Crouched on the sill, jumps out over the fender deck with his legs tucked, lands in a squat (Grappel_Land),
    drops flat (Run_To_Prone tail)."""
    keys, f0, touchdown = jump_out(SIDE_DROP, float(os.environ.get('SD_OUT', SIDE_JUMP_OUT)),
                                   float(os.environ.get('SD_TUCK_HOLD', '0.4')), 'RT_AS_Grappel_Land', 0.14, 0.32,
                                   0.25)
    c = seg('RT_anim_Run_To_Prone_02_R', 0.85, 1.85, rate=1.0)
    keys = T.crossfade(keys, c, 6)
    return finish(keys), {'leave_sill_frame': f0, 'touchdown_frame': touchdown}


def landroll_prone(keys_before, land_from, xfade_in, roll_rate, roll_cut=(1.55, 1.85), stp_cut=(0.35, 0.9),
                   stp_rate=2.0):
    """LandRoll_R from land_from, cut at the best-matching pose into a lie-down: anim_Stand_To_Prone (default; the
    roll comes up into a squat/stand) or Run_To_Prone's crouch (SD_PRONE_SRC=rtp)."""
    if os.environ.get('SD_PRONE_SRC', 'stp') == 'rtp':
        target, t_range, t_end, t_rate = 'RT_anim_Run_To_Prone_02_R', (0.40, 1.40), 1.85, 1.0
    else:
        target, t_range, t_end, t_rate = 'RT_anim_Stand_To_Prone', stp_cut, 2.45, stp_rate
    ta, tb, err = best_join('RT_anim_LandRoll_R', roll_cut, target, t_range)
    roll = seg('RT_anim_LandRoll_R', land_from, ta, rate=roll_rate)
    c = seg(target, tb, t_end, rate=t_rate)
    keys = T.crossfade(keys_before, roll, xfade_in) if keys_before else roll
    start_roll = len(keys) - len(roll)
    keys = T.crossfade(keys, c, 5)
    return keys, start_roll, {'roll_cut': [ta, tb, err, target]}


def build_side_b():
    """Crouched on the sill, jumps out over the fender deck, lands hard in a squat (Grappel_Land), pitches forward
    onto his hands and lies down (anim_Stand_To_Prone, cut at the best-matching pose)."""
    ta, tb, err = best_join('RT_AS_Grappel_Land', (0.24, 0.50), 'RT_anim_Stand_To_Prone', (0.40, 1.20))
    keys, f0, touchdown = jump_out(SIDE_DROP, float(os.environ.get('SD_OUT_B', SIDE_JUMP_OUT)),
                                   float(os.environ.get('SD_TUCK_HOLD', '0.4')), 'RT_AS_Grappel_Land', 0.14, ta,
                                   0.25)
    c = seg('RT_anim_Stand_To_Prone', tb, 2.45, rate=float(os.environ.get('SD_STP_RATE', '1.7')))
    keys = T.crossfade(keys, c, 9)
    return finish(keys), {'leave_sill_frame': f0, 'touchdown_frame': touchdown, 'land_cut': [ta, tb, err]}


def build_door():
    """Hunched in the doorway, lunges out and down in a stumbling run, throws himself flat."""
    a = crouch_start(0.17)
    run = seg('RT_anim_Run_To_Prone_02_R', 0.15, 1.85, rate=1.0)
    keys = T.crossfade(a, run, 5)
    f0 = len(a) + 1
    touchdown = f0 + 10                              # first stride down off the sill
    keys = flight(keys, f0, touchdown, DOOR_DROP, forward=0.0)
    return finish(keys), {'leave_sill_frame': f0, 'touchdown_frame': touchdown}


def build_door_b():
    """Hunched in the doorway, dives out head first, arms reaching: Run_To_Prone's dive (kneel -> pitching forward,
    played slowly while he flies), lands on his hands and belly flops flat (Run_To_Prone tail)."""
    a = crouch_start(0.25)
    dive_from, flop_from = 1.28, 1.47
    dive = seg('RT_anim_Run_To_Prone_02_R', dive_from, flop_from, rate=0.55)
    flop = seg('RT_anim_Run_To_Prone_02_R', flop_from, 1.85, rate=1.0)
    launch = T.blend_to_pose(T.hold(a[-1], 0.27), dive[0], 8, 'tail')
    keys = T.concat(a, launch, dive)
    f0 = len(a) - 1   # leave the sill as the launch starts, before the kneeling dive pose pushes the feet below it
    n_before = len(keys)
    keys = T.concat(keys, flop)
    touchdown = n_before - 1 + int(round((1.58 - flop_from) * T.FPS))
    keys = flight(keys, f0, touchdown, DOOR_DROP, forward=float(os.environ.get('SD_DIVE_OUT', '110')),
                  track='spine_03')
    return finish(keys), {'leave_sill_frame': f0, 'touchdown_frame': touchdown}


def build_door_c():
    """Hunched in the doorway, hops down, staggers away flailing and beating at himself (AS_Hit arms on walking legs
    from Car_Driver_GetIn), collapses onto his belly (anim_Stand_To_Prone)."""
    a = crouch_start(0.1)
    walk = seg('RT_AS_Car_Driver_GetIn', 0.0, 0.40, rate=0.8, turn=-90.0)   # GetIn walks along -X: turn to +Y
    flail = seg('RT_AS_Hit', 0.45, 0.45 + (len(walk) - 1) / float(T.FPS), rate=1.0)
    stagger = layer(walk, flail)
    fall = seg('RT_anim_Stand_To_Prone', 0.25, 2.45, rate=1.8)    # knees, hands, belly
    hop_frames = int(os.environ.get('SD_C_HOP', '16'))
    hop = T.blend_to_pose(T.hold(a[-1], (hop_frames - 0.1) / T.FPS), stagger[0], hop_frames, 'tail')
    keys = T.concat(a, hop)
    f0 = len(a)
    touchdown = len(keys) - 1
    keys = T.concat(keys, stagger)
    keys = flight(keys, f0, touchdown, DOOR_DROP, forward=float(os.environ.get('SD_C_OUT', '70')))
    keys = T.crossfade(keys, fall, 6)
    return finish(keys), {'leave_sill_frame': f0, 'touchdown_frame': touchdown}


BUILDERS = {
    'Side': ('AN_CrewEscape_Emerge_Side', build_side),
    'Side_B': ('AN_CrewEscape_Emerge_Side_B', build_side_b),
    'Door': ('AN_CrewEscape_Emerge_Door', build_door),
    'Door_B': ('AN_CrewEscape_Emerge_Door_B', build_door_b),
    'Door_C': ('AN_CrewEscape_Emerge_Door_C', build_door_c),
}


def slide_metric(keys, ground_z):
    """Largest horizontal speed (cm/s) of a foot or ball that stays within 6 cm of the ground on two keys in a row,
    after the first ground contact (component space incl. root motion; drop as authored)."""
    worst = (0.0, '', 0)
    prev = None
    for i, key in enumerate(keys):
        p = S.comp_positions(key, ['ball_l', 'ball_r', 'foot_l', 'foot_r'])
        if prev is not None:
            for b in p:
                if p[b][2] - ground_z < 6.0 + (13.0 if b.startswith('foot') else 0.0) and \
                        prev[b][2] - ground_z < 6.0 + (13.0 if b.startswith('foot') else 0.0):
                    v = math.hypot(p[b][0] - prev[b][0], p[b][1] - prev[b][1]) * T.FPS
                    if v > worst[0]:
                        worst = (round(v, 1), b, i)
        prev = p
    return {'max_cm_s': worst[0], 'bone': worst[1], 'frame': worst[2]}


def ground_pen(keys, from_frame, ground_z):
    """From his first ground contact on: the lowest body bone below the ground (cm, negative = under), per clip."""
    worst = (1e9, '', 0)
    bones = [b for b in S.DRAW if b != T.ROOT] + ['lowerarm_l', 'lowerarm_r']
    for i in range(from_frame, len(keys)):
        p = S.comp_positions(keys[i], bones)
        for b in bones:
            if p[b][2] - ground_z < worst[0]:
                worst = (round(p[b][2] - ground_z, 1), b, i)
    return worst


def deck_zone_lowest(keys, width=48.0):
    """Lowest foot/ball/calf/hand Z (cm, sill = 0, drop as authored) while it is within `width` cm outside the sill
    (over the fender / skirt deck of the SMK and T-35, or the hull below a door). (z, bone, frame)."""
    worst = (1e9, '', 0)
    bones = ['foot_l', 'foot_r', 'ball_l', 'ball_r', 'calf_l', 'calf_r', 'hand_l', 'hand_r']
    for i, key in enumerate(keys):
        p = S.comp_positions(key, bones)
        for b in bones:
            if 2.0 < p[b][1] < width and p[b][2] < worst[0]:
                worst = (round(p[b][2], 1), b, i)
    return worst


def wait_unlocked(name, seconds=900):
    """Running game sessions (films) keep the clip packages open; deleting one then fails with error 32. Wait until
    nobody holds the file (exclusive open), up to `seconds`."""
    import ctypes
    import time
    path = T.CONTENT + T.CLIP_DIR[len('/Game/'):] + '/' + name + '.uasset'
    if not os.path.exists(path):
        return True
    kernel = ctypes.windll.kernel32
    kernel.CreateFileW.restype = ctypes.c_void_p
    waited = 0
    while waited <= seconds:
        handle = kernel.CreateFileW(path, 0xC0000000, 0, None, 3, 0x80, None)
        if handle not in (None, ctypes.c_void_p(-1).value):
            kernel.CloseHandle(ctypes.c_void_p(handle))
            return True
        time.sleep(10)
        waited += 10
    return False


def main():
    only = [s for s in os.environ.get('SD_ONLY', '').split(',') if s] or list(BUILDERS)
    as_base = os.environ.get('SD_AS_BASE', '')
    result = {}
    for tag in only:
        name, builder = BUILDERS[tag]
        keys, info = builder()
        yaws = [round(S.quat_yaw(S.qt(k[T.ROOT].rotation)), 2) for k in keys]
        end_root = keys[-1][T.ROOT].translation
        info.update({'frames': len(keys) - 1, 'seconds': round((len(keys) - 1) / float(T.FPS), 2),
                     'root_yaw_min_max': [min(yaws), max(yaws)],
                     'end_root': [round(end_root.x, 1), round(end_root.y, 1), round(end_root.z, 1)],
                     'slide': slide_metric(keys, end_root.z),
                     'deck_zone_lowest': deck_zone_lowest(keys),
                     'ground_pen': ground_pen(keys, info.get('touchdown_frame', 0), end_root.z)})
        if os.environ.get('SD_NOWRITE'):
            S.dump(keys, OUT + f'dump_{tag}.json', {'clip': name, 'end_root_z': end_root.z})
            print('[CE_SD]', tag, json.dumps(info, default=str))
            continue
        info['unlocked'] = wait_unlocked(name)
        info['write'] = T.write_clip(name, keys)
        S.dump(keys, OUT + f'dump_{tag}.json', {'clip': name, 'end_root_z': end_root.z})
        if as_base and tag == as_base and '_' in tag:
            base = BUILDERS[tag.split('_')[0]][0]
            wait_unlocked(base)
            info['write_as_base'] = [base, T.write_clip(base, keys)]
        info['seams'] = T.seam_report([(name, 'end', 'P_Prone')])
        info['root_track'] = T.root_track(name, 10)
        info['floor'] = T.floor_report(name)
        result[tag] = info
        print('[CE_SD]', tag, json.dumps(info, default=str))
    path = OUT + 'author.json'
    old = json.load(open(path)) if os.path.exists(path) else {}
    old.update(result)
    with open(path, 'w') as handle:
        json.dump(old, handle, indent=1, default=str)


def sweep(path):
    """Parameter sweep without writing: [{"label": .., "tag": .., "env": {..}}, ...] -> var_<label>.json dumps."""
    for entry in json.load(open(path)):
        saved = dict(os.environ)
        os.environ.update(entry['env'])
        keys, info = BUILDERS[entry['tag']][1]()
        end_root = keys[-1][T.ROOT].translation
        info.update({'seconds': round((len(keys) - 1) / float(T.FPS), 2), 'deck_zone_lowest': deck_zone_lowest(keys),
                     'ground_pen': ground_pen(keys, info.get('touchdown_frame', 0), end_root.z),
                     'slide': slide_metric(keys, end_root.z)})
        S.dump(keys, OUT + 'var_' + entry['label'] + '.json')
        print('[CE_SD] VAR', entry['label'], json.dumps(info, default=str))
        os.environ.clear()
        os.environ.update(saved)


if os.environ.get('SD_SWEEP'):
    sweep(os.environ['SD_SWEEP'])
else:
    main()
