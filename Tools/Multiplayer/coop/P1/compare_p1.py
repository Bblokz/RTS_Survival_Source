"""P1 checks after M3 read(), admission, error limits and S1 skew checks."""
import re
from collections import defaultdict

CASES = ('CoopStages', 'CoopEndHost', 'CoopEndGuest', 'CoopEndRelay',
         'CoopEndTie', 'CoopEndOptional', 'CoopRestore')


def require(condition, reason):
    if not condition:
        raise ValueError('P1 ' + reason)


def parse(lines, side, case, run):
    checks = defaultdict(list)
    sequence = previous = 0
    released = False
    summary = 0
    generation = 1
    for line in lines:
        if line.startswith('RESULT '):
            require(line.startswith('RESULT PASS '), 'summary')
            summary += 1
        if line.startswith('M3 ') and 'check=Release' in line.split():
            released = True
        if not line.startswith('P1 '):
            continue
        row = dict(re.findall(r'(\w+)=([^\s]+)', line))
        require(released and not summary, 'outside released interval')
        require((row['side'], row['case'], row['run']) == (side, case, run), 'identity')
        require(int(row['round']) == int(row['generation']), 'round')
        sequence += 1
        current = int(row['generation'])
        require(generation <= current <= (2 if case == 'CoopRestore' else 1), 'generation')
        generation = current
        stamp = int(row['ms'])
        require(int(row['sequence']) == sequence and int(row['tick']) > 0 and
                stamp >= previous, 'order')
        previous = stamp
        checks[row['check']].append((int(row['id']), int(row['value']), stamp))
    require(summary == 1 and sequence, 'missing side or drive')
    require(pairs(checks, 'Safety') == [(0, 0)], 'pre-T or guest gameplay')
    require(checks['Stage'], 'missing stages')
    if case == 'CoopRestore' and side == 'client':
        require(generation == 2, 'restore generation')
    return checks


def pairs(rows, key):
    return [(number, value) for number, value, _ in rows[key]]


def stages(rows):
    history = defaultdict(list)
    for stage, state in pairs(rows, 'Stage'):
        history[stage].append(state)
    require(set(history) == set(range(1, 17)), 'stage inventory')
    for stage in range(1, 17):
        expected = ([] if stage in (1, 3) else [1]) + [2, 4 if stage in (4, 5) else 3]
        require(history[stage] == expected, f'stage {stage} {history[stage]}')
    require(pairs(rows, 'Grant') == [(1, 2), (2, 2), (3, 1), (4, 1), (5, 1), (6, 2)], 'rewards')
    require(pairs(rows, 'Repair') == [(1, 1)], 'gap/repair')
    for key, length, start, step in [('UI', 20, 41000, 5000), ('Timer', 30, 42000, 1000)]:
        require([i for i, _, _ in rows[key]] == list(range(1, length + 1)), key + ' coverage')
        for index, value, stamp in rows[key]:
            expected = start + step * (index - 1)
            require(expected <= stamp <= expected + (100 if key == 'Timer' else 1000), key + ' late')
            require(value > 0, key + ' empty')
            if key == 'Timer':
                require(abs(value - (stamp - 2000)) <= 100, 'timer origin')


def compare_p1(host, client, case, run):
    require(case in CASES, 'unknown case')
    left, right = [parse(lines, side, case, run) for lines, side in
                   [(host, 'host'), (client, 'client')]]
    for key in ('Stage', 'Grant', 'Cue', 'Result', 'Homes'):
        require(pairs(left, key) == pairs(right, key), key + ' parity')
    cues = pairs(left, 'Cue')
    require([seq for seq, _ in cues] == list(range(1, len(cues)+1)), 'duplicate or missing cue')
    if case == 'CoopStages':
        stages(left)
        stages(right)
        # All authored fixture edges except the alternate alarm and the engaged-before-loss branch.
        expected = [key for key in range(1, 26) if key not in (7, 14)]
        require(sorted(asset for _, asset in cues) == expected, 'story cues')
        require(156000 <= left['Result'][0][2] <= 156100 if left['Result'] else False,
                'relay completion stamp')
        for key in ('UI', 'Timer'):
            for (_, a, stamp), (_, b, other) in zip(left[key], right[key]):
                require(abs(stamp-other) <= (1000 if key == 'UI' else 100), 'sample skew')
                require(a == b if key == 'UI' else abs(a-b) <= 100, key + ' difference')
    if case in ('CoopRestore', 'CoopEndOptional'):
        require(not left['Result'], 'unexpected outcome')
        if case == 'CoopEndOptional':
            require((13, 3) in pairs(left, 'Stage') and pairs(left, 'Grant') == [(1, 1)], 'optional')
            require(left['Safety'][0][2] >= 10000, 'short optional drive')
        else:
            require(len(left['Cut']) == 1 and pairs(left, 'Cut') == pairs(right, 'Cut')
                    and all(x > 0 for x in pairs(left, 'Cut')[0]), 'snapshot')
            require(pairs(left, 'Grant') == [(5, 1)] and pairs(left, 'Issued') == [(5, 1)], 'restore reward')
            require(cues and pairs(right, 'Replay') == [(0, 0)], 'resurrection or replay')
        return
    reason = 1 if case in ('CoopStages', 'CoopEndRelay') else 3
    require(len(left['Result']) == 1 and left['Result'][0][0] > 0 and
            left['Result'][0][1] == reason, 'terminal')
    require(pairs(left, 'Homes') == ([(1, 1)] if reason == 1 else [(3, 3)]), 'home states')
    if case in ('CoopEndHost', 'CoopEndGuest'):
        seat = 1 if case == 'CoopEndHost' else 2
        require(pairs(left, 'Order') == [(seat, 1)] and
                4000 <= left['Order'][0][2] < left['Result'][0][2], 'surviving order')
    if case in ('CoopEndRelay', 'CoopEndTie'):
        require((7, 3) in pairs(left, 'Stage') and pairs(left, 'EnemyHQ') == [(3, 1)], 'relay')
        require(10000 <= left['Result'][0][2] <= 10100, 'relay finish boundary')
