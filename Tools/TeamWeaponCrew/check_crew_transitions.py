"""Measure reload-to-idle pose changes on the operators in a 30 fps crew audit capture."""
import argparse
import csv
import json
import math
from pathlib import Path


def operator_point(row, bone, scale):
    x, y, z = [(float(row[f'{bone}_{k}']) - float(row[f'actor_{k}'])) * s
               for k, s in zip('xyz', scale)]
    # actor_yaw is actor yaw relative to the weapon, in degrees.
    angle = math.radians(float(row['actor_yaw']))
    c, s = math.cos(angle), math.sin(angle)
    return (c*x + s*y, c*y - s*x, z)


def summarize(csv_path, sources):
    tracks = {}
    scales = {}
    result = {}
    with csv_path.open(newline='') as stream:
        for row in csv.DictReader(stream):
            if row['role'] not in ('Loader', 'AdditionalLoader'):
                continue
            subject = row['subject']
            if subject not in scales:
                spec = json.loads((sources / subject / 'spec.json').read_text())
                scales[subject] = spec['actor_scale']
            key = f"{subject}/operator_{row['op']}"
            track = tracks.setdefault(key, {'previous': None, 'samples': None})
            previous = track['previous']
            track['previous'] = row
            kind = row['kind']
            full = float(row['weight']) >= .99
            if kind.startswith('React_') and full:
                track['samples'] = []
                continue
            samples = track['samples']
            if samples is None or previous is None:
                continue
            if not (kind.startswith(('React_', 'IdleLoop_')) or kind in ('None', 'Other', '')):
                track['samples'] = None
                continue
            dt = float(row['t']) - float(previous['t'])
            # Packing or movement can suspend the pose audit until the next deployment.
            if abs(dt - 1/30) > .003:
                track['samples'] = None
                continue
            sample = {bone: math.dist(operator_point(row, bone, scales[subject]),
                                      operator_point(previous, bone, scales[subject]))
                      for bone in ('pelvis', 'head', 'foot_l', 'foot_r')}
            sample['prop_absent'] = not row['prop']
            samples.append(sample)
            if kind.startswith('IdleLoop_') and full:
                if samples:
                    out = result.setdefault(key, {'completed_returns': 0, 'frames': 0,
                                                  'frames_without_prop': 0, 'max_joint_step_cm': {}})
                    out['completed_returns'] += 1
                    out['frames'] += len(samples)
                    out['frames_without_prop'] += sum(v['prop_absent'] for v in samples)
                    for bone in ('pelvis', 'head', 'foot_l', 'foot_r'):
                        step = max(v[bone] for v in samples)
                        out['max_joint_step_cm'][bone] = max(out['max_joint_step_cm'].get(bone, 0), round(step, 3))
                track['samples'] = None
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sources', type=Path, help='Directory containing deployed squad spec.json files.')
    parser.add_argument('capture', type=Path, nargs='+', help='One or more crew_pose.csv files.')
    args = parser.parse_args()
    print(json.dumps({str(p): summarize(p, args.sources) for p in args.capture}, indent=2))
