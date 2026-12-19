"""Per-frame game-thread CPU, tenths of a microsecond rounded upward on the writer."""
from collections import defaultdict
from math import ceil

COOP = dict(mission=8, policy=8, patrol=3, wave=3, supply=4, film=3, replication=8)


def compare_costs(host, guest, coop=False):
    errors, report = [], []
    for side, lines in (('host', host), ('guest', guest)):
        budget = dict(owner=20 if side == 'host' else 30, vision=60 if side == 'host' else 50,
                      paint=15, **{key: limit if coop else 0 for key, limit in COOP.items()})
        samples = defaultdict(list)
        for line in lines:
            if not line.startswith('PERF '):
                continue
            _, key, raw = line.split()
            values = [int(x)/10 for x in raw.rstrip(',').split(',')]
            if min(values) < 0 or len(values) not in ((119, 120) if key == 'frame' else (120,)):
                raise ValueError(f'{side} malformed {key} samples={len(values)}')
            samples[key].extend(values)
        count = len(samples['owner'])
        if count < 120 or len(samples['frame']) < count * 119 // 120:
            raise ValueError(f'{side} cost frames={count} intervals={len(samples["frame"])} minimum=120 frames')
        if coop and not any(samples['mission']):
            errors.append(f'{side} mission inactive')
        report.append(f'{side} frames={count} us(mean/p95/max)')
        for key in (*budget, 'frame'):
            values = sorted(samples[key])
            if key != 'frame' and len(values) != count:
                raise ValueError(f'{side} {key} count={len(values)} expected={count}')
            avg = sum(values)/len(values)
            p95 = values[ceil(.95 * len(values))-1]
            report.append(f'{key}={avg:.2f}/{p95:.1f}/{values[-1]:.1f}')
            if key == 'frame':
                report.append(f'p50={values[(len(values)-1)//2]:.1f} p99={values[ceil(.99*len(values))-1]:.1f}')
                continue
            limit = budget[key]
            tail = limit if key == 'paint' else 3*limit
            if avg > limit or p95 > tail:
                errors.append(f'{side}.{key} mean={avg:.3f}/{limit} p95={p95:.1f}/{tail}us')
    summary = ' '.join(report)
    if errors:
        raise ValueError(' '.join(errors) + ' ' + summary)
    return summary
