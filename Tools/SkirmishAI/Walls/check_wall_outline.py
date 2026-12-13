"""Cross-checks the C++ stepped wall layout against wall_outline_proto.py, ring by ring.

Each showcase checkpoint (Saved/SkirmishAI/Showcase/<run>/*.json) carries per ring its lattice origin, its cells and
its gates' lattice edges. This lays every ring out again with the prototype and compares it piece by piece with the
plan the game made and with the actors that stand: kind, pivot and yaw. It also checks that every joint closes, that
the outline steps (inner corners) where the cells do, and that each gate stands one slot clear of the corners.
A straight's slot the game cut into halves and quarters (blocked ground) must be tiled by them exactly, end to end; it
is then compared as the straight it replaces.

python check_wall_outline.py <showcase folder> [--checkpoint t0900] [--tolerance 0.2]
Exit code 1 when any ring disagrees.
"""
import argparse
import glob
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wall_outline_proto as proto  # noqa: E402

KIND = {'straight': 'Straight', 'flag_straight': 'Straight', 'corner': 'Corner', 'inner_corner': 'InnerCorner',
        'gate': 'Gate', 'giant_gate': 'GiantGate'}
STEP_TO_DIR = {(1, 0): 0, (0, 1): 1, (-1, 0): 2, (0, -1): 3}
PART_LENGTH = {'half_straight': proto.PITCH / 2.0, 'quarter_straight': proto.PITCH / 4.0}


def merge_parts(name, actual, tolerance, problems):
    """Replaces each run of halves and quarters on one slot by the straight they stand for, after checking they tile it."""
    merged, index = [], 0
    while index < len(actual):
        rec = actual[index]
        if rec['kind'] not in PART_LENGTH:
            merged.append(rec)
            index += 1
            continue
        group = [rec]
        while index + len(group) < len(actual) and actual[index + len(group)]['kind'] in PART_LENGTH \
                and actual[index + len(group)].get('edge') == rec.get('edge'):
            group.append(actual[index + len(group)])
        index += len(group)
        walk = (-rec['outward'][1], rec['outward'][0])
        front = group[-1]['plan_pivot']
        covered = 0.0
        for part in reversed(group):
            want = (front[0] - walk[0] * covered, front[1] - walk[1] * covered)
            if math.hypot(part['plan_pivot'][0] - want[0], part['plan_pivot'][1] - want[1]) > tolerance:
                problems.append('%s: %s at %s does not meet its neighbour on slot %s' % (name, part['kind'], part['plan_pivot'],
                                                                                    rec.get('edge')))
            covered += PART_LENGTH[part['kind']]
        if abs(covered - proto.PITCH) > tolerance:
            problems.append('%s: parts on slot %s cover %.2f cm, not one straight' % (name, rec.get('edge'), covered))
        merged.append(dict(rec, kind='straight', plan_pivot=front, actor_transform=None,
                           parts=['%s:%s' % (part['kind'], part['status']) for part in group]))
    return merged


def wrap180(angle):
    return (angle + 180.0) % 360.0 - 180.0


def gate_slots(cells, gates):
    """Maps each gate's lattice edge to the prototype's (run, slot); returns the map and the edges it could not place."""
    verts = proto.walk_outline(cells)
    by_edge = {}
    for k in range(len(verts)):
        (p0, _), (p1, _) = verts[k], verts[(k + 1) % len(verts)]
        step = (int(math.copysign(1, p1[0] - p0[0])) if p1[0] != p0[0] else 0,
                int(math.copysign(1, p1[1] - p0[1])) if p1[1] != p0[1] else 0)
        n = abs(p1[0] - p0[0]) + abs(p1[1] - p0[1])
        for m in range(n):
            by_edge[(p0[0] + step[0] * m, p0[1] + step[1] * m, STEP_TO_DIR[step])] = (k, m, n, verts[k][1])
    slots, unplaced = {}, []
    for x, y, d, giant in gates:
        found = by_edge.get((int(x), int(y), int(d)))
        if found is None:
            unplaced.append((x, y, d, giant))
            continue
        slots[(found[0], found[1])] = 'GiantGate' if giant else 'Gate'
    return slots, unplaced, by_edge


def check_ring(name, ring, tolerance):
    problems = []
    cells = {(int(c[0]), int(c[1])) for c in ring.get('cells', [])}
    if not cells:
        return ['%s: no cells in the checkpoint' % name]
    origin = tuple(ring['origin'])
    try:
        slots, unplaced, by_edge = gate_slots(cells, ring.get('gates', []))
        _, expected = proto.layout(cells, origin, slots)
    except AssertionError as error:
        return ['%s: the cells do not make one outline (%s)' % (name, error)]
    problems += ['%s: gate edge %s is not on the outline' % (name, edge) for edge in unplaced]
    actual = merge_parts(name, ring.get('pieces', []), tolerance, problems)
    parts = sum(len(rec.get('parts', [])) for rec in actual)
    if len(actual) != len(expected):
        problems.append('%s: %d pieces planned, prototype lays %d' % (name, len(actual), len(expected)))
    worst = 0.0
    for index, (rec, want) in enumerate(zip(actual, expected)):
        kind = KIND.get(rec['kind'], rec['kind'])
        offset = math.hypot(rec['plan_pivot'][0] - want['pivot'][0], rec['plan_pivot'][1] - want['pivot'][1])
        turn = abs(wrap180(rec['plan_yaw'] - want['yaw']))
        worst = max(worst, offset)
        if kind != want['kind'] or offset > tolerance or turn > 0.1:
            problems.append('%s piece %d: %s at %s yaw %.1f, prototype %s at (%.1f, %.1f) yaw %.1f'
                            % (name, index, kind, rec['plan_pivot'], rec['plan_yaw'], want['kind'], want['pivot'][0],
                               want['pivot'][1], want['yaw']))
        actor = (rec.get('actor_transform') or {}).get('location')
        if actor and math.hypot(actor[0] - want['pivot'][0], actor[1] - want['pivot'][1]) > tolerance:
            problems.append('%s piece %d: actor %s stands %.1f cm off its place'
                            % (name, index, rec.get('actor'), math.hypot(actor[0] - want['pivot'][0], actor[1] - want['pivot'][1])))
    joint = proto.check_joints(cells, slots) if not unplaced else float('nan')
    for (k, m), kind in slots.items():
        run = next(v for v in by_edge.values() if v[0] == k)
        n, start_kind = run[2], run[3]
        first = 2 if start_kind == 'concave' else 1
        last = m + (1 if kind == 'GiantGate' else 0)
        if m < first or last > n - 2:
            problems.append('%s: %s on run %d slot %d of %d stands next to a corner' % (name, kind, k, m, n))
    inner = sum(1 for _, kind in proto.walk_outline(cells) if kind == 'concave')
    print('%-28s cells %3d pieces %3d parts %2d inner_corners %2d gates %d worst_pivot_cm %.2f worst_joint_cm %.4f %s'
          % (name, len(cells), len(actual), parts, inner, len(slots), worst, joint, 'OK' if not problems else 'FAIL'))
    return problems


def rings_of(player):
    out = []
    for key in ('walls', 'keep'):
        if player.get(key):
            out.append((player[key].get('name') or key, player[key]))
    for annex in player.get('annexes') or []:
        out.append((annex.get('name') or 'annex', annex))
    return out


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('folder')
    parser.add_argument('--checkpoint', default='')
    parser.add_argument('--tolerance', type=float, default=0.2)
    args = parser.parse_args()
    files = sorted(glob.glob(os.path.join(args.folder, '*%s*.json' % args.checkpoint)))
    problems = []
    for path in files:
        data = json.load(open(path))
        for player in data.get('players', []):
            for name, ring in rings_of(player):
                if not ring.get('has_ring', True) or not ring.get('pieces'):
                    continue
                label = '%s p%s %s' % (os.path.basename(path)[:-5], player.get('player'), name)
                problems += check_ring(label, ring, args.tolerance)
    for line in problems:
        print('  ' + line)
    print('RESULT', 'PASS' if not problems and files else 'FAIL', '(%d files, %d problems)' % (len(files), len(problems)))
    sys.exit(0 if not problems and files else 1)


if __name__ == '__main__':
    main()
