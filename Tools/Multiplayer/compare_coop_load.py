"""CoopLoad uses the actual M1 tracks and M2 event accounting, without the scripted listener absence."""
from compare_net_smoke_fight import health, peak
from compare_net_smoke_scale import (parse_fields, tracks_by_key, position_errors, percentile,
                                    MIN_ROWS_WATCHED, MIN_KEYS_WATCHED, VEHICLE_P95_CM, SOLDIER_P95_CM)


def rows(lines, marker):
    return [parse_fields(line) for line in lines if line.startswith(marker + ' ')]


def check_cost(samples, field, limit, start, stop, frames='frames'):
    active = [r for r in samples if start <= float(r['t']) <= stop]
    if len(active) < 150:
        raise ValueError(f'{field} active samples={len(active)} minimum=150')
    first, last = active[0], active[-1]
    low, high = int(first[frames]), int(last[frames])
    if not high > low > 0:
        raise ValueError(f'{field} frames={low}..{high}')
    mean = (float(last[field])*high - float(first[field])*low)/(high-low)
    overall = float(samples[-1][field])
    if not (0 <= mean <= limit and 0 <= overall <= limit):
        raise ValueError(f'{field} active={mean:.6f} overall={overall:.6f} limit={limit}')
    return f'{field}={mean:.6f}/{limit}'


STATE_FIELDS = ('hp', 'level', 'modules', 'combat')


def state_differs(field, left, right):
    """The host rounds health when it sends it, so one point apart is the same value."""
    return abs(health(left)-health(right)) > 1 if field == 'hp' else left != right


def list_differences(left, right):
    """Every unit and field that differs, as {(key, field): (host value, guest value)}."""
    return {(key, field): (left[key][field], right[key][field]) for key in left.keys() & right.keys()
            for field in STATE_FIELDS if state_differs(field, left[key][field], right[key][field])}


def lasting(earlier, later):
    """Different in both samples while the host did not change the value: this is no delay, the guest has it wrong."""
    return {name: pair for name, pair in later.items() if name in earlier and earlier[name][0] == pair[0]}


def check_state(host, client):
    """Reports every difference of every sample before it fails, so one unit cannot hide the rest."""
    found, problems = {}, []
    for sample in ('3', '2'):
        left, right = [{r['key']: r for r in rows(lines, 'FIGHT_UNIT') if r['sample'] == sample}
                       for lines in (host, client)]
        if not left or '0' in left or left.keys() != right.keys():
            problems.append(f'sample={sample} alive={len(left)}/{len(right)} different={len(left.keys() ^ right.keys())}')
        found[sample] = list_differences(left, right)
        count = {field: sum(name[1] == field for name in found[sample]) for field in STATE_FIELDS}
        print(f'CoopLoad differences sample={sample} units={len(left)}', *(f'{k}={v}' for k, v in count.items()))
        if found[sample]:
            (key, field), (theirs, ours) = next(iter(found[sample].items()))
            problems.append(f'sample={sample} divergent={len(found[sample])} first key={key} {field} host={theirs} guest={ours}')
    stays = {**lasting(found['3'], found['2']), **lasting(found['2'], found['3'])}
    print(f'CoopLoad lasting differences={len(stays)}',
          *(f'key={key} {field} host={pair[0]} guest={pair[1]}' for (key, field), pair in sorted(stays.items())[:20]))
    if problems:
        raise ValueError('; '.join(problems) + f'; lasting={len(stays)}')


def check_force(host):
    forces = rows(host, 'LOAD_FORCE')
    if sorted(r['seat'] for r in forces) != ['1', '2'] or any(
            int(r['soldiers']) < 144 or int(r['vehicles']) < 24 for r in forces):
        raise ValueError(f'reinforcements={forces} expected 144 soldiers and 24 vehicles per seat plus arrivals')
    end = rows(host, 'LOAD_END')
    waves = rows(host, 'LOAD_WAVE')
    if len(end) != 1 or int(end[0]['ms']) < 180000 or any(
            int(end[0][field]) <= 0 for field in ('active', 'built', 'first', 'second')):
        raise ValueError(f'war={end} expected 180000ms, ActiveWar, construction and both targets')
    if len(waves) < 2 or any(int(r['resolved'])*10 != int(r['base'])*14 for r in waves):
        raise ValueError(f'waves={waves} expected multiple x1.4 departures')


def compare_load(host, client):
    check_force(host)
    end = rows(host, 'LOAD_END')[0]
    start = int(end['start'])/1000
    stop = start + int(end['ms'])/1000
    trained = sorted(row['seat'] for row in rows(host, 'LOAD_TRAINED'))
    if trained != ['1', '2'] or rows(client, 'LOAD_TRAINED'):
        raise ValueError(f'completed jobs host={trained} guest={rows(client, "LOAD_TRAINED")} expected one per seat on host')
    h, g = (rows(lines, 'FIGHT_TOTAL') for lines in (host, client))
    summary = [check_cost(h, 'events_ms', .08, start, stop), check_cost(h, 'total_ms', .40, start, stop),
               check_cost(g, 'presentation_ms', .05, start, stop, 'presentation_frames')]
    drain = (int(h[-1]['waiting']), int(g[-1]['waiting']), int(g[-1]['held']), int(g[-1]['stalled_states']))
    if any(drain) or h[-1]['cease'] != '1' or h[-1]['aim_closed'] != '1':
        raise ValueError(f"waiting host/guest/held/stalled={drain} expected zero, cease={h[-1]['cease']} "
                         f"aim_closed={h[-1]['aim_closed']} expected both one")
    if rows(client, 'OBJ_UNRESOLVED'):
        raise ValueError('unresolved object state')
    for key, limit in (('wire', 90000), ('move', 60000)):
        measured = peak(h, key)
        if measured > limit:
            raise ValueError(f'{key} peak={measured:.1f} limit={limit}')
    mean = int(h[-1]['m2'])/float(h[-1]['t'])
    if not 0 < mean <= 12000:
        raise ValueError(f'm2 bytes/s={mean} limit=12000')
    counts = [list(map(int, row['entries'].strip(',').split(','))) for row in h if start <= float(row['t']) <= stop]
    if not all(counts[-1][i] > counts[0][i] for i in (1, 2, 3, 4)):
        raise ValueError(f'missing bursts, launches, impacts or deaths {counts[0]}..{counts[-1]}')
    for side, lines in (('host', host), ('guest', client)):
        camera = rows(lines, 'DRIVESITE host_camera')
        placed = [r for r in camera if r['has_ground'] == '1' and float(r['off_cm']) <= 200]
        if len(placed) < 150:
            raise ValueError(f'{side} camera on site={len(placed)} minimum=150 within 200cm')
    views = [{int(r['ms'])//1000 for r in rows(side, 'LOAD_VIEW') if start <= int(r['ms'])/1000 <= stop}
             for side in (host, client)]
    shared = len(views[0] & views[1])
    if shared < 5:
        raise ValueError(f'combat in camera cones host/guest/shared seconds={len(views[0])}/{len(views[1])}/{shared} minimum shared=5')
    summary.append(f'combat_visible_seconds={shared}')
    tracks = tracks_by_key(rows(host, 'STRACK'))
    errors, standing, keys, *_ = position_errors(tracks, rows(client, 'STRACK'), 0, float('inf'))
    for kind, bound in (('v', VEHICLE_P95_CM), ('s', SOLDIER_P95_CM)):
        group = (kind, 'watched')
        moving = errors[group]
        p95 = percentile(moving, .95)
        rest = percentile(standing[group], .95)
        detail = f'{kind} rows={len(moving)}/{MIN_ROWS_WATCHED} keys={len(keys[group])}/{MIN_KEYS_WATCHED} p95={p95:.1f} standing={rest:.1f} limit={bound}'
        if not standing[group] or len(moving) < MIN_ROWS_WATCHED or len(keys[group]) < MIN_KEYS_WATCHED or max(p95, rest) > bound:
            raise ValueError(detail)
        summary.append(detail)
    check_state(host, client)
    return ' '.join(summary)
