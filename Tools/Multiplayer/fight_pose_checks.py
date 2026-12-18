"""Compare each soldier with the last host publication due at the client's render time."""
from collections import Counter, defaultdict


def soldiers(rows, sample):
    entries = [r for r in rows['FIGHT_UNIT'] if r['sample'] == sample and int(r['key']) & 3 == 1]
    return {r['key']: r for r in entries}, len(entries)


SETTLE_MS = 3000
MAX_FOLLOW_UPS = 3


def last_change(sent, time):
    previous = None
    changed = -1
    for stamp in sorted(sent):
        if stamp > time * 1000:
            break
        if sent[stamp] != previous:
            changed = stamp
            previous = sent[stamp]
    return changed


def judged_pair(host, client, key, sample, sent, source, copy, through, start, follows):
    # Derive every deadline independently. A missing follow-up cannot end the chain early.
    for attempt in range(MAX_FOLLOW_UPS + 1):
        times = [float(row.get('sample_t', -1)) for row in (source, copy)]
        if not all(start <= time < start + (1 if not attempt else .1) for time in times):
            return None, f'{key}:sample_time={times},due={start}'
        if sample == '1':
            break
        if max(times) > through:
            return None, f'{key}:history_ended={through}'
        changed = last_change(sent, times[0])
        if changed < 0:
            return None, f'{key}:no_publication'
        due = changed + SETTLE_MS
        if due <= times[0] * 1000:
            break
        if attempt == MAX_FOLLOW_UPS:
            return None, f'{key}:still_changing@{changed}'
        follow = sample + str(attempt + 1)
        matches = [[r for r in side['FIGHT_UNIT'] if r['sample'] == follow and r['key'] == key]
                   for side in (host, client)]
        if any(len(rows) != 1 for rows in matches):
            return None, f'{key}:missing_or_duplicate_follow={follow}@{due}'
        source, copy = (rows[0] for rows in matches)
        start = due / 1000
        follows.append(f'{key}@{due}')
    return (source, copy), None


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
        follows = []
        live_diff = order_diff = raw_diff = 0
        for key in sorted(source.keys() & copies.keys()):
            pair, problem = judged_pair(host, client, key, sample, history[key], source[key], copies[key],
                                        through, start, follows)
            if problem:
                bad.append(problem)
                continue
            original, row = pair
            live, applied = row.get('combat', '-'), row.get('applied', '-')
            time = float(row.get('sample_t', -1))
            stamp = int(row.get('applied_ms', -1))
            sent = history[key]
            due = max((ms for ms in sent if ms <= time * 1000), default=-1)
            published = sent.get(due, '-')
            raw = original.get('combat', '-')
            host_time = float(original.get('sample_t', -1))
            host_due = max((ms for ms in sent if ms <= host_time * 1000), default=-1)
            raw_diff += raw != sent.get(host_due)
            live_diff += live != applied
            order_diff += applied != published
            if (live == applied == published == sent.get(stamp) and published != '-' and raw == sent.get(host_due) and raw != '-'
                    and 0 <= stamp <= due and raw == published):
                continue
            writers[row.get('writer', '?')] += 1
            trace = '/'.join(row.get(k, '-') for k in ('writer', 'stance_writer', 'activity_writer', 'weapon_writer',
                                                      'montage', 'pos', 'decision', 'decision_t', 'body'))
            bad.append(f'{key}:{live}/{applied}@{stamp}/{published}@{due}/host={raw}/{sent.get(host_due)}@{host_due}/t={time}/{trace}')
        detail = (f'host={n},client={m},missing={sorted(missing)[:5]},live_applied={live_diff},'
                  f'applied_published={order_diff},host_raw_published={raw_diff},bad={len(bad)},followups={follows},writers={writers.most_common(5)}')
        info.append(f'{label}={detail}')
        if sample != '1':
            require(n and n == len(source) and m == len(copies) and not missing and not bad,
                    label, f'{detail},trace={bad[:5]}')
    require(through >= 129, 'publication_history', f'through={through}')
    return copies


def quiet_window(host, require):
    stops = host['FIGHT_STOP']
    stand = float(stops[0].get('stamp', -1)) if len(stops) == 1 else -1
    orders = [r for r in host['FIGHT_ORDER'] if float(r.get('stamp', -1)) >= 100]
    shots = [r for r in host['FIGHT_EVENT'] if r['type'] in ('1', '2', '9', '11') and int(r['stamp']) >= 100000]
    require(100 <= stand < 101 and int(stops[0]['ordered']) > 0 and not orders and not shots,
            'stand', f'stops={stops},orders={len(orders)},shots={len(shots)},first={shots[:1]}')
