from collections import Counter


def assured_launches(host, client, require, info, rendered=False):
    events = [r for r in host['FIGHT_EVENT'] if r['type'] in ('2', '9')]
    # Course corrections use the launch codec but must never light the muzzle again.
    if any('shot' not in row for row in events) or any(
            not {'shot', 'sounds', 'requested', 'created', 'assets'} <= row.keys()
            for side in (host, client) for tag in ('FIGHT_LAUNCH', 'FIGHT_PREP') for row in side[tag]):
        raise ValueError('launch_trace[missing shot or cue counts]')
    initial = Counter(r['shot'] for r in events if r.get('course') == '0')
    if not initial or any(r.get('course') not in ('0', '1') for r in events):
        require(False, 'launch_trace', f'missing initial shot evidence,events={len(events)}')
        return

    # A grenade event starts the windup. A death before release cancels only that throw.
    throws = {r['shot']: r for r in events if r['type'] == '9'}
    cancelled = Counter(r['shot'] for r in host['FIGHT_THROWER_DIED'] if r['shot'] in initial)
    replica = Counter(r['shot'] for r in client['FIGHT_THROWER_DIED'])
    for side in (host, client):
        deaths = {r['key']: int(r['stamp']) for r in side['FIGHT_EVENT'] if r['type'] == '4'}
        for shot, count in cancelled.items():
            throw = throws.get(shot)
            require(count == 1 and throw and deaths.get(throw['key'], -1) >= int(throw['stamp']),
                    'thrower_death', f'shot={shot} count={count} throw={throw}')
    require(cancelled == replica, 'cancelled_throws', f'host={cancelled} guest={replica}')
    initial -= cancelled
    info.append(f'cancelled_throws={sum(cancelled.values())}')

    def calls(rows, source, tag='FIGHT_LAUNCH'):
        # The host can fire before this connection exists. Only the channel's assured shots are owed.
        records = [r for r in rows[tag] if not source or r['shot'] in initial or r['shot'] in cancelled]
        cues = Counter()
        for row in records:
            requested, created = int(row['requested']), int(row['created'])
            assets = () if row['assets'] == '-' else tuple(sorted(row['assets'].split('|')))
            require(len(assets) == requested and all(assets),
                    'launch_trace', str(row))
            if rendered:
                require(created == requested, 'launch_created', str(row))
            cues[row['shot'], int(row['sounds']), requested, assets] += 1
        side = 'host' if source else 'client'
        info.append(f"{tag}_{side}_created={sum(int(r['created']) for r in records)}")
        return cues

    expected, actual = calls(host, True), calls(client, False)
    prep, prepared = calls(host, True, 'FIGHT_PREP'), calls(client, False, 'FIGHT_PREP')
    require(prep == prepared, 'launch_prep', f'missing={sum((prep-prepared).values())},extra={sum((prepared-prep).values())}')
    traced = Counter()
    for (shot, _, _, _), quantity in expected.items():
        traced[shot] += quantity
    require(traced == initial, 'launch_trace', f'missing={sum((initial-traced).values())},extra={sum((traced-initial).values())}')
    counts = []
    for field, index in [('sounds', 1), ('requested', 2)]:
        want, got = (sum(key[index]*n for key, n in rows.items()) for rows in (expected, actual))
        require(want > 0 and got == want, 'launch_' + field, f'host={want},client={got}')
        counts.append(f'{field}={got}/{want}')
    received = Counter()
    for (shot, _, _, _), quantity in actual.items():
        received[shot] += quantity
    require(actual == expected, 'launch_by_shot',
            f'missing_ids={sum((traced-received).values())},extra_ids={sum((received-traced).values())},'
            f'host_only(shot,sounds,requested,assets)={list(expected-actual)[:3]},client_only={list(actual-expected)[:3]}')
    info.append(f'assured_launch={sum(actual.values())}/{sum(initial.values())},' + ','.join(counts))
