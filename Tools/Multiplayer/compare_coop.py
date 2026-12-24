"""Compare applied P1 journal revisions, including the replacement reader after S7."""
CASES = ('CoopStart', 'CoopAlarm', 'CoopMission', 'CoopMissionLoss', 'CoopSupply', 'CoopSkip', 'CoopResume', 'CoopLoad')


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def parse(lines, case, run, side):
    rows, cuts = [], []
    for line in lines:
        if not line.startswith(('COOP ', 'COOP_CUT ')):
            continue
        tokens = line.split()
        fields = dict(token.split('=', 1) for token in tokens[1:])
        require(len(fields) == len(tokens) - 1, 'duplicate field')
        require((fields.pop('case'), fields.pop('run'), fields.pop('side')) == (case, run, side), 'identity')
        item = {key: int(value) if key != 'hash' else value for key, value in fields.items()}
        if tokens[0] == 'COOP_CUT':
            require(item['generation'] >= 2 and item['rows'] >= 20, 'replacement')
            require(item['votes'] == 1, f"paused reader votes={item['votes']} expected=1")
            require((item['bay'], item['holder'], item['preparation']) == (1, 2, 1)
                    and 0 < item['remaining'] < 45000, 'supply cut')
            cuts.append(item)
            continue
        require(item['rev'] > 0 and item['crc'] > 0 and item['seat'] == 3, 'identity/seat')
        require(item['duration'] == (45000 if case == 'CoopResume' else 220000 if case == 'CoopLoad' else 8000), 'timer duration')
        require(0 <= item['time'] <= item['duration'], 'timer bounds')
        require(len(item['hash']) == 64 and all(ch in '0123456789abcdefABCDEF' for ch in item['hash']), 'setup')
        if rows:
            require(item['hash'] == rows[0]['hash'], 'changed setup')
            require(item['rev'] > rows[-1]['rev'] or
                    (case == 'CoopResume' and cuts and item['rev'] == rows[-1]['rev']), 'revision order')
        rows.append(item)
    require(rows and rows[0]['rev'] == 1, 'missing initial journal')
    return rows, cuts


def compare_coop(host, client, case, run):
    require(case in CASES, 'unknown co-op case')
    if case in ('CoopStart', 'CoopLoad'):
        expected = [f'COOP_WALLET run={run} owner={seat} radixite=600 metal=200 parts=100' for seat in (1, 2)]
        require([line for line in host if line.startswith('COOP_WALLET ')] == expected, 'opening resources')
        require(not any(line.startswith('COOP_WALLET ') for line in client), 'guest granted resources')
    left, captured = parse(host, case, run, 'host')
    right, applied = parse(client, case, run, 'client')
    def stable(rows):
        return {row['rev']: {k: v for k, v in row.items() if k not in ('ms', 'time')} for row in rows}
    require(stable(left) == stable(right), 'guest journal differs')
    for rows in (left, right):
        first, last = rows[0], rows[-1]
        require((first['stage'], first['state'], first['result'], first['hq'], first['phase']) ==
                (1, 2, 0, 11, 0), 'initial state')
        require(any(r['stage'] == 2 and r['state'] == 2 and 3800 <= r['time'] <= 5000 for r in rows),
                'stage transition')
        if case == 'CoopLoad':
            require(any(r['phase'] == 2 for r in rows), 'ActiveWar not replicated')
        if case == 'CoopMissionLoss':
            require(all(r['result'] == 2 for r in rows if r['hq'] != 11), 'played on without an HQ')
            require((last['hq'], last['state'], last['result']) == (31, 4, 2), 'one HQ loss')
        else:
            require((last['stage'], last['state'], last['result']) == (2, 3, 1)
                    and last['time'] >= last['duration'] - 200, 'completion')
        if case in ('CoopStart', 'CoopLoad'):
            require(first['progress'] in (16, 17, 18) and first['target'] == 4, 'arrival')
        elif case == 'CoopAlarm':
            require([(r['phase'], r['progress'], r['target']) for r in rows[:3]] ==
                    [(0, 0, 0), (1, 3, 0), (2, 4, 10)], 'patrol handoff')
        elif case == 'CoopSupply':
            require(first['progress'] == 0 and first['target'] == 0, 'bay not idle')
            require([(r['progress'], r['target']) for r in rows[1:5]] ==
                    [(2, 2), (21, 2), (212, 2), (2121, 2)], 'allied bay order')
        elif case == 'CoopSkip':
            one = next((r for r in rows if r['votes'] == 1), None)
            both = next((r for r in rows if r['votes'] == 3), None)
            require(one and both and one['skip'] == 0 and both['skip'] > 0 and both['film'] == 3
                    and both['ms'] - one['ms'] >= 1000, 'retained ballot')
            require(all(r['votes'] == 1 and not r['skip'] for r in rows
                        if one['rev'] <= r['rev'] < both['rev']), 'vote cleared')
            require(any(r['film'] == 4 and r['skip'] == both['skip'] for r in rows), 'skip did not finish')
    if case == 'CoopResume':
        require(captured and applied and all(cut == captured[0] for cut in captured + applied), 'cut mismatch')
        for rows in (left, right):
            require(any(r['rev'] == captured[0]['rev'] and r['crc'] == captured[0]['crc']
                        and r['stage'] == 2 and r['votes'] == 1 and not r['result'] for r in rows), 'lost vote')
        require(right[-1]['rev'] > captured[0]['rev'], 'no continuation')
