"""Live S4-S7 checks on RTS_ToCopySmall. Timestamps use the same machine's monotonic clock."""
import math
import re

from compare_net_smoke import HEALTH_TOLERANCE, DRIVE_POSITION_P95_CM, DRIVE_YAW_P95_DEGREES

PROCESS_CASES = ('ResumeProcess', 'ResumeTakeover')
LIVE_CASES = ('OrdersLive', 'OwnerLive', 'VisionLive') + PROCESS_CASES
SCRIPT = 'foreign stale move shift stop attack ability build train'.split()


def need(ok, message):
    if not ok:
        raise ValueError(message)


def parse(text):
    return dict(re.findall(r'(\w+)=(\S+)', text))


def rows(lines, event):
    return [parse(line) for line in lines if line.startswith('LIVE ' + event + ' ')]


def single(lines, event):
    values = rows(lines, event)
    need(len(values) == 1, f'{event} count={len(values)} expected=1')
    return values[0]


def keyed(lines, event, field):
    values = rows(lines, event)
    result = {int(row[field]): row for row in values}
    need(len(result) == len(values), f'duplicate {event} {field} rows={len(values)} unique={len(result)}')
    return result


def mirrors(host, guest):
    left, right = (keyed(side, 'frame', 'rev') for side in (host, guest))
    need(len(right) >= 10, f'private samples={len(right)} minimum=10')
    for rev, row in right.items():
        source = left.get(rev, {})
        for key in ('digest', 'balances', 'metal', 'jobs', 'orders', 'pending', 'done', 'leaks'):
            need(source.get(key) == row[key], f'revision={rev} {key} host={source.get(key)} guest={row[key]}')
        need(row['matches'] == source['matches'] == '1', f'wallet/technology readback revision={rev} expected=1 guest={row["matches"]} host={source["matches"]}')
        need(row['leaks'] == '0', f'P1 research leaked revision={rev} count={row["leaks"]} limit=0')
    drift = rows(guest, 'drift')
    need(not drift, f'local wallet writes={len(drift)} limit=0 first={drift[:1]}')
    wallets = rows(guest, 'wallet')
    need(len(wallets) >= 30, f'wallet samples={len(wallets)} minimum=30')
    for sample in wallets:
        need(int(sample['rev']) in right and int(sample['checked']) >= 3 and sample['drift'] == '0',
             f'wallet={sample} expected=host revision with >=3 resources and zero drift')
    samples = list(right.values())
    metal = [int(x['metal']) for x in samples]
    need(min(metal) >= 0 and max(metal)-min(metal) >= 37, f'metal={min(metal)}..{max(metal)} min_change=37')
    for field, minimum in [('jobs', 1), ('orders', 2), ('pending', 1), ('done', 1)]:
        peak = max(int(x[field]) for x in samples)
        need(peak >= minimum, f'{field} peak={peak} minimum={minimum}')
    study = single(host, 'research')
    need(study['paid'] == study['private'] == '1', f'research={study} expected=both started')
    return right


def commands(host, guest, names, limit, frames):
    sent = keyed(host, 'sent', 'id')
    effects = keyed([x for x in host if 'seat=2 ' in x], 'effect', 'id')
    local = [row for row in rows(guest, 'receipt') if row.get('local') == '1']
    need(not local, f'client preflight refused before transmission {local}')
    replies = keyed(guest, 'receipt', 'id')
    need([row['name'] for row in sent.values()] == names, f'orders={list(sent.values())} expected={names}')
    need(sent.keys() == effects.keys() == replies.keys(),
         f'order ids sent={list(sent)} executed={list(effects)} receipts={list(replies)}')
    worst = 0
    for request, item in sent.items():
        name = item['name']
        result, reply = effects[request], replies[request]
        reason = {'foreign': 3, 'stale': 4, 'missing_apartment': 12}.get(name, 0)
        need(all(result[k] == reply[k] for k in ('tick', 'reason', 'accepted', 'rev')),
             f'{name} host={result} guest={reply}')
        rev = int(reply['rev'])
        need(int(result['reason']) == reason and int(result['accepted']) == int(reason == 0)
             and (rev > 0) == (reason == 0) and int(result['tick']) > 0,
             f'{name} result={result} expected_reason={reason} accepted={int(reason == 0)}')
        begin, effect, end = int(item['at']), int(result['at']), int(reply['at'])
        need(begin <= effect <= end, f'{name} sent={begin} effect={effect} received={end}')
        if rev:
            visible = next((x for i, x in frames.items() if i >= rev and int(x['at']) >= effect), None)
            need(visible, f'{name} missing guest revision >= {rev}')
            end = max(end, int(visible['at']))
        worst = max(worst, end-begin)
        need(end-begin <= limit, f'{name} visible_us={end-begin} limit={limit}')
    return f'orders={len(sent)} max_visible_us={worst} limit={limit}'


def vision(host, guest, limit):
    reveal = int(single(host, 'reveal')['at'])
    for side in (host, guest):
        for row in rows(side, 'registering'):
            need(int(row['at']) < reveal and row['mine'] == '0', f'missing tank source or premature reveal {row}')
    truth = rows(host, 'cells')
    need(truth, 'host cell samples=0 minimum=1')
    seen = [0, 0]
    for sample in rows(guest, 'cells'):
        stamp = int(sample['at'])
        if reveal <= stamp <= reveal + limit:
            continue
        # A nearby host sample across the disclosure boundary is a different visibility state.
        candidates = [x for x in truth if (int(x['at']) >= reveal) == (stamp >= reveal)]
        need(candidates, f'no host observation in phase at={stamp} reveal={reveal}')
        expected = min(candidates, key=lambda x: abs(int(x['at'])-stamp))
        need(abs(int(expected['at'])-stamp) <= 750000, f'unpaired cell host={expected} guest={sample} limit_us=750000')
        phase = int(stamp >= reveal)
        need(expected['mine'] == sample['mine'] == str(phase), f'mine host={expected} guest={sample} expected={phase}')
        need(expected['bits'] == sample['bits'] and int(sample['bits']) == 7
             and expected['sources'] == sample['sources'] == '3'
             and all(abs(float(expected[k])-float(sample[k])) <= 5 for k in ('x', 'y')),
             f'cells host={expected} guest={sample} required_sources=3 minimum_visible_mask=7 location_limit_cm=5')
        seen[phase] += 1
    need(min(seen) >= 5, f'vision hidden/revealed={seen} minimum=5 each')
    return f'cells=5 hidden={seen[0]} revealed={seen[1]}'


def end_units(host, guest, release):
    latest = []
    for lines, origin in ((host, 'local'), (guest, 'replicated')):
        units = {}
        cutoff = max(float(parse(x)['t']) for x in lines if x.startswith('DIGEST '))
        for line in lines:
            if not line.startswith('UNIT '):
                continue
            row = parse(line)
            if (row['class'] == 'Ger_Vehicle_PanzerII_Luchs_C' and row['origin'] == origin
                    and float(row['t']) * 1e6 > release and float(row['t']) >= cutoff - 1):
                units[row['key']] = row
        need({x['owner'] for x in units.values()} == {'1', '2'},
             f'end {origin} keys={list(units)} expected=both tanks within 1s of {cutoff}')
        latest.append(units)
    left, right = latest
    need(left.keys() == right.keys(), f'end host={list(left)} guest={list(right)}')
    for key, a in left.items():
        b = right[key]
        distance = math.dist([float(a[k]) for k in 'xyz'], [float(b[k]) for k in 'xyz'])
        yaw = abs((float(a['yaw'])-float(b['yaw'])+180) % 360-180)
        need(a['owner'] == b['owner'] and a['alive'] == b['alive'] == '1' and abs(float(a['hp'])-float(b['hp'])) <= HEALTH_TOLERANCE
             and distance <= DRIVE_POSITION_P95_CM and yaw <= DRIVE_YAW_P95_DEGREES,
             f'end {key} distance_cm={distance} limit={DRIVE_POSITION_P95_CM} yaw={yaw} '
             f'limit={DRIVE_YAW_P95_DEGREES} hp_limit={HEALTH_TOLERANCE} host={a} guest={b}')


def restored_pits(lines):
    pits = rows(lines, 'pit')
    need(int(single(lines, 'pits')['count']) == len(pits), f'incomplete pit audit {pits}')
    for pit in pits:
        need(int(pit['expected']) < 0 or pit['owner'] == pit['expected'], f'pit owner mismatch {pit}')
    return sorted((pit['owner'], pit['expected']) for pit in pits)


def resume(host, guest, case, folder, run, limit):
    process = parse((folder / 'process.txt').read_text(encoding='ascii'))
    first, pause, release = single(guest, 'initial'), single(host, 'paused'), single(host, 'release')
    single(host, 'kill')
    need(process['run'] == first['run'] == run and process['pid'] == first['pid'] and int(first['checks']) > 0
         and int(first['digests']) >= 18 and first['failures'] == '0', f'first={first} process={process} expected=clean kill')
    delay = (int(pause['utc'])-int(process['utc']))/10000
    need(0 <= delay <= 5500, f'kill_to_pause_ms={delay} limit=5500')
    need(release['tick'] == pause['tick'] and release['sim'] == release['world'] == pause['sim'],
         f'frozen tick and world changed pause={pause} release={release}')
    progress = rows(host, 'continued')
    distance = max([float(row['distance']) for row in progress] or [0])
    need(distance > 300 and int(progress[-1]['tick']) > int(pause['tick']),
         f'continued distance_cm={distance} minimum_exclusive=300 tick={pause["tick"]}')
    if case == 'ResumeTakeover':
        late = int(release['at'])-int(pause['deadline'])
        need(0 <= late <= 300000 and release['proof'] == 'delegated' and not rows(guest, 'recovery'),
             f'takeover late_us={late} range=0..300000 release={release}')
        single(host, 'takeover')
        need(any(row['seat'] == '1' and row['accepted'] == '1' and int(row['tick']) > int(pause['tick'])
                 for row in rows(host, 'effect')), 'no accepted host takeover order')
    else:
        recovery = single(guest, 'recovery')
        need(recovery['ok'] == '1' and recovery['pid'] == process['replacement'] != first['pid'],
             f'new credential recovery={recovery} process={process}')
        snapshot = rows(guest, 'snapshot')
        need(release['proof'] != 'delegated' and len(rows(guest, 'release')) == 1,
             f"return did not release host={release} last_snapshot={snapshot[-1:]} "
             f"last_dependency={rows(guest, 'dependency')[-1:]}")
        expected = dict(tick=pause['tick'], sim=pause['sim'], valid='1', schema='1')
        for side in (host, guest):
            actual = single(side, 'mission')
            need(actual == expected, f'mission readback={actual} expected={expected}')
        other = single(guest, 'release')
        need(all(other[k] == release[k] for k in ('target', 'generation', 'tick', 'sim', 'proof'))
             and int(other['generation']) > 1 and other['complete'] == release['complete'] == '1'
             and len(other['proof']) >= 32 and int(other['target']) > 0, f'barrier host={release} guest={other}')
        skew = abs(int(other['at'])-int(release['at']))
        need(skew <= 100000, f'return skew_us={skew} limit=100000')
        left, right = restored_pits(host), restored_pits(guest)
        need(left == right, f'pit owners host={left} guest={right}')
        end_units(host, guest, int(release['at']))
        post = [x for x in guest if x.startswith('LIVE frame ') and int(parse(x)['at']) >= int(other['at'])]
        after = guest[next(i for i, line in enumerate(guest) if line.startswith('LIVE release '))+1:]
        need(dict(generation=other['generation'], enabled='1') in rows(after, 'input'),
             'returned guest input disabled or missing after release')
        commands(host, guest, ['return'], limit, keyed(post, 'frame', 'rev'))
    return f'pause_ms={delay} limit=5500 distance_cm={distance}'


def windows(host, guest, limit):
    world = [parse(line) for line in guest if line.startswith('WORLD side=client ')]
    refused = max((int(row['refused']) for row in world), default=-1)
    need(refused == 0, f'world records refused={refused} expected=0 samples={len(world)}')

    def states(lines):
        result = {}
        for row in rows(lines, 'window'):
            key = int(row['soldier']), int(row['version'])
            need(key not in result, f'duplicate socket state {key}')
            result[key] = int(row['building']), int(row['socket']), int(row['at'])
        return result
    sent, applied = states(host), states(guest)
    need(sent and sent.keys() == applied.keys(), f'occupancy host={sent} guest={applied}')
    occupied = {}
    entered = set()
    for key, (building, socket, at) in sent.items():
        remote = applied[key]
        need(remote[:2] == (building, socket) and 0 <= remote[2]-at <= limit,
             f'window {key} host={sent[key]} guest={remote} limit_us={limit}')
        soldier = key[0]
        if building:
            need(socket > 0 and (building, socket) not in occupied.values(), f'occupied {building}/{socket}')
            occupied[soldier] = building, socket
            entered.add(soldier)
        else:
            need(not socket and soldier in occupied, f'invalid departure {key}')
            del occupied[soldier]
    need(entered and not occupied, f'entered={entered} remaining={occupied}')
    return f' occupants={len(entered)}'


def compare_live(host, guest, case, folder, run, loss):
    limit = 2000000 if loss else 1000000
    for side, lines in (('host', host), ('guest', guest)):
        for cost in rows(lines, 'cost'):
            need(float(cost['paint_budget_us']) == 15 and 0 <= float(cost['paint_p95_us']) <= 15,
                 f"{side} paint p95_us={cost.get('paint_p95_us')} limit_us=15 frames={cost.get('frames')}")
    if case in PROCESS_CASES:
        return resume(host, guest, case, folder, run, limit)
    if case == 'VisionLive':
        return vision(host, guest, limit)
    frames = mirrors(host, guest)
    names = SCRIPT + ['enter', 'evacuate', 'missing_apartment'] if case == 'OrdersLive' else SCRIPT
    result = commands(host, guest, names, limit, frames)
    if case == 'OrdersLive':
        result += windows(host, guest, limit)
    return result + f' private_revisions={len(frames)}'
