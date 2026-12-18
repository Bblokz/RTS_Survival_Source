"""Compare each soldier with the last host publication due at the client's render time."""
from collections import Counter, defaultdict


def soldiers(rows, sample):
    entries = [r for r in rows['FIGHT_UNIT'] if r['sample'] == sample and int(r['key']) & 3 == 1]
    return {r['key']: r for r in entries}, len(entries)


def pose_checks(host, client, require, info):
    history = defaultdict(dict)
    for row in host['FIGHT_SENT']:
        history[row['key']][int(row['stamp'])] = row['combat']
    through = max((float(row['through']) for row in host['FIGHT_HISTORY']), default=-1)
    for sample, label, start in [('1', 'return_state', 90), ('3', 'settled_state', 105), ('2', 'end_state', 119)]:
        source, n = soldiers(host, sample)
        copies, m = soldiers(client, sample)
        missing = source.keys() ^ copies.keys()
        bad = []
        writers = Counter()
        live_diff = order_diff = raw_diff = 0
        for key in sorted(source.keys() & copies.keys()):
            row = copies[key]
            live, applied = row.get('combat', '-'), row.get('applied', '-')
            time = float(row.get('sample_t', -1))
            stamp = int(row.get('applied_ms', -1))
            sent = history[key]
            due = max((ms for ms in sent if ms <= time * 1000), default=-1)
            published = sent.get(due, '-')
            raw = source[key].get('combat', '-')
            host_time = float(source[key].get('sample_t', -1))
            host_due = max((ms for ms in sent if ms <= host_time * 1000), default=-1)
            raw_diff += raw != sent.get(host_due)
            live_diff += live != applied
            order_diff += applied != published
            if (live == applied == published == sent.get(stamp) and published != '-' and raw == sent.get(host_due) and raw != '-'
                    and 0 <= stamp <= due
                    and start <= time < start + 1 and start <= host_time < start + 1):
                continue
            writers[row.get('writer', '?')] += 1
            trace = '/'.join(row.get(k, '-') for k in ('writer', 'stance_writer', 'activity_writer', 'weapon_writer',
                                                      'montage', 'pos', 'decision', 'decision_t', 'body'))
            bad.append(f'{key}:{live}/{applied}@{stamp}/{published}@{due}/host={raw}/{sent.get(host_due)}@{host_due}/t={time}/{trace}')
        detail = (f'host={n},client={m},missing={sorted(missing)[:5]},live_applied={live_diff},'
                  f'applied_published={order_diff},host_raw_published={raw_diff},bad={len(bad)},writers={writers.most_common(5)}')
        info.append(f'{label}={detail}')
        if sample != '1':
            require(n and n == len(source) and m == len(copies) and not missing and not bad,
                    label, f'{detail},trace={bad[:5]}')
    require(through >= 120, 'publication_history', f'through={through}')
    return copies


def quiet_window(host, require):
    stops = host['FIGHT_STOP']
    stand = float(stops[0].get('stamp', -1)) if len(stops) == 1 else -1
    orders = [r for r in host['FIGHT_ORDER'] if float(r.get('stamp', -1)) >= 100]
    shots = [r for r in host['FIGHT_EVENT'] if r['type'] in ('1', '2', '9', '11') and int(r['stamp']) >= 100000]
    require(100 <= stand < 101 and int(stops[0]['ordered']) > 0 and not orders and not shots,
            'stand', f'stops={stops},orders={len(orders)},shots={len(shots)},first={shots[:1]}')
