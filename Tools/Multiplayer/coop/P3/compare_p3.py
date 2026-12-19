"""Berlin package observations. The M3 reader handles engine errors and process exits."""
import re

GOLDENS = [
    dict(Okhotnik=5, HazmatBazooka=3, T26=4, BT7=4),
    dict(Okhotnik=5, HazmatBazooka=3, T34_76=4, SU_76=3),
    dict(Okhotnik=4, HazmatBazooka=3, T34_76=4, T34_85=3),
    dict(Okhotnik=4, HazmatBazooka=4, T34_85=4, KV_1=3, KV_2=3),
]
GOLDENS.append(GOLDENS[-1])
BERLIN = ['QuietPair', 'Alarm', 'PairedWave', 'Supply', 'Film', 'Reconnect']
CASES = dict(CoopData=[f'Roster{i}' for i in range(5)], CoopMap=['Deployment'],
             CoopBerlin=BERLIN + ['RelayWin'], CoopBerlinLoss=BERLIN + ['BothLost'])
FAULTS = {'StartBadSetup': 'Setup', 'StartBadPackage': 'Package'}


def require(condition, reason):
    if not condition:
        raise ValueError('P3 ' + reason)


def roster(index):
    return ','.join(sorted(('Squad_Rus_' if name in ('Okhotnik', 'HazmatBazooka') else 'Tank_') + name
                           for name, count in GOLDENS[index].items() for _ in range(count)))


def parse(line):
    return dict(re.findall(r'(\w+)=([^\s]+)', line))


def side_rows(lines, case, run, side):
    rows = []
    summaries = 0
    released = False
    for line in lines:
        if line.startswith('RESULT '):
            row = parse(line)
            require(line.startswith('RESULT PASS ') and row['run'] == run and row['side'] == side
                    and row['ensures'] == row['checks_failed'] == '0', 'summary')
            summaries += 1
        if line.startswith('M3 ') and parse(line).get('check') == 'Release':
            released = True
        if not line.startswith('CoopP3 '):
            continue
        row = parse(line)
        index = len(rows)
        require(released and not summaries and case in CASES and index < len(CASES[case]), 'early or extra')
        require(row['side'] == side and row['run'] == run and row['case'] == case, 'identity')
        require(int(row['sequence']) == index + 1 and row['check'] == CASES[case][index], 'order')
        require(all(row[key] == '0' for key in ('pre', 'guest', 'errors', 'violations', 'unauthorized')), 'safety')
        require(int(row['tick']) > 0 and int(row['ms']) >= 0, 'stamp')
        if rows:
            require(int(row['tick']) >= int(rows[-1]['tick']) and int(row['ms']) >= int(rows[-1]['ms']), 'stale')
        if side == 'client':
            require(row['rolls'] == row['scales'] == '0', 'guest roll')
        if case == 'CoopData':
            require(row['roster'] == roster(index), 'roster')
            require(side == 'client' or row['scales'] == '1', 'scaled twice')
        elif case == 'CoopMap':
            require([int(row[k]) for k in ('starts', 'homes', 'hqs', 'lanes', 'pads')] == [2, 1, 3, 6, 4], 'map')
            for key in ('manifest', 'package', 'inventory'):
                require(re.fullmatch('[0-9a-fA-F]{64}', row[key]), key)
        else:
            require(int(row['revision']) > 0 and int(row['results']) == int(index == len(BERLIN)), 'result')
            require(int(row['ms']) >= 480000, 'early quiet pair')
            require(not rows or int(row['revision']) >= int(rows[-1]['revision']), 'revision')
        epoch = 2 if case.startswith('CoopBerlin') and index >= BERLIN.index('Reconnect') else 1
        require(int(row['generation']) == epoch and int(row['round']) == epoch, 'generation')
        rows.append(row)
    require(summaries == 1 and len(rows) == len(CASES[case]), 'missing')
    return rows


def refusal(host, client, case, run):
    for side, lines in (('host', host), ('client', client)):
        checks = [parse(line) for line in lines if line.startswith('M3 ')]
        require(not any(line.startswith('CoopP3 ') for line in lines), 'work after refusal')
        require(not any(row['check'] in ('Commit', 'Release', 'Simulation', 'BeginPlay') for row in checks),
                'release after refusal')
        refused = [row for row in checks if row['check'] == 'Refusal']
        require(len(refused) == 1, 'refusal count')
        row = refused[0]
        require(row['case'] == case and row['side'] == side and row['run'] == run
                and row['expected'] == row['observed'] == FAULTS[case], 'wrong refusal')


def compare(host, client, case, run):
    left = side_rows(host, case, run, 'host')
    right = side_rows(client, case, run, 'client')
    for first, second in zip(left, right):
        require({k: v for k, v in first.items() if k not in ('side', 'rolls', 'scales')} ==
                {k: v for k, v in second.items() if k not in ('side', 'rolls', 'scales')}, 'replica mismatch')
    return f'P3 samples={len(left)}'
