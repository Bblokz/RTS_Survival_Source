"""net_table.py <folder with host.log and client.log>: how the tracks lie on the ground on the host and on the guest."""
import re
import sys
from collections import defaultdict

LINE = re.compile(r'RTS_RUNNING_GEAR net side=(\w+) (.*)')


def read(path):
    rows = []
    for text in open(path, encoding='utf-8', errors='ignore'):
        found = LINE.search(text)
        if found:
            rows.append({k: float(v) for k, v in re.findall(r'(\w+)=(-?[\d.]+)', found[2])})
    return rows


def mean(values):
    return sum(values) / len(values) if values else float('nan')


def show(name, rows):
    gaps = sorted(r['gap'] for r in rows)
    print(f"  {name:16} samples {len(rows):5}  gap avg {mean(gaps):6.2f} cm  p95 {gaps[int(.95 * (len(gaps) - 1))]:6.2f}"
          f"  worst wheel {max(r['worst'] for r in rows):6.1f}  at stop {100 * mean([r['at_stop'] / max(1, r['wheels']) for r in rows]):5.1f} %"
          f"  steepest lean {max(max(abs(r['pitch']), abs(r['roll'])) for r in rows):5.1f}")


SHOW_ROW_Y = 20000  # the tanks that always stand on the test map are beyond this
everything = {'host': read(sys.argv[1] + '/host.log'), 'guest': read(sys.argv[1] + '/client.log')}
sides = {side: [r for r in rows if r['y'] < SHOW_ROW_Y] for side, rows in everything.items()}
for side, rows in sides.items():
    print(side)
    for name, part in (('driving', [r for r in rows if r['speed'] > 50]), ('standing', [r for r in rows if r['speed'] <= 50])):
        show(name, part) if part else print(f'  {name:16} no samples')

# The same place driven over on both sides: does the hull of the guest lean like the one of the host?
cells = defaultdict(list)
for r in sides['host']:
    cells[round(r['x'] / 100), round(r['y'] / 100)].append(r)
errors = {'pitch': [], 'roll': [], 'z': []}
for r in sides['guest']:
    near = [h for dx in (-1, 0, 1) for dy in (-1, 0, 1) for h in cells.get((round(r['x'] / 100) + dx, round(r['y'] / 100) + dy), [])
            if abs((h['yaw'] - r['yaw'] + 180) % 360 - 180) < 10]
    if near:
        h = min(near, key=lambda h: (h['x'] - r['x']) ** 2 + (h['y'] - r['y']) ** 2)
        for key in errors:
            errors[key].append(abs(h[key] - r[key]))
print('guest against host at the same place (within 1.5 m, same heading):', len(errors['z']), 'pairs')
for key, values in errors.items():
    if values:
        values.sort()
        print(f"  {key:6} off by avg {mean(values):6.2f}  p95 {values[int(.95 * (len(values) - 1))]:6.2f}  max {values[-1]:6.2f}")
for side, rows in everything.items():
    last = {round(r['x'], -2): r for r in rows if r['y'] >= SHOW_ROW_Y}
    if last:
        print(f"{side}: tanks of the map, height over the ground at the end:", ', '.join(
            f"{'live' if r['wheels'] else 'regular'} {r.get('over_ground', float('nan')):.1f}" for _, r in sorted(last.items())))
