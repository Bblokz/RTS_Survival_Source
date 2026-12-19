"""S1 cross-process checks. All cross-peer time comparisons use host microseconds."""
import argparse
import json
from collections import Counter
import re
from pathlib import Path
from compare_net_smoke_slots import CASES as SLOT_CASES, compare_slots, compare_pair, fixture_digest
from compare_net_smoke_lobby import compare_lobby

FIELDS = 'protocol format count checksum classes loaded mode epoch package setup manifest'.split()
FROZEN = 'world physics timers spawns ai pool events begun missions'.split()
FAULTS = dict(Protocol='protocol', Format='format', MapCount='count', Checksum='checksum',
              MissingClass='loaded', Clock='samples', EventMode='mode')
GAME = re.compile(r'^(?:DIGEST|UNIT|MOVE\w*|STATE|TRACK|SQUAD\w*|SOLDIERS|SCALE|WORLD|POOL\w*|'
                  r'EVT_\w+|FIGHT_(?:EVENT|TOTAL|UNIT)|RTACTOR\w*|SIM\w*) ')


def require(ok, label):
    if not ok:
        raise ValueError(label)


def fields(line):
    return dict(re.findall(r'(\w+)=([^\s]+)', line))


def one(rows, name):
    hits = [row for row in rows if row['check'] == name]
    require(len(hits) == 1, f'{name}_count={len(hits)} expected=1')
    return hits[0]


def check_side(lines, side, case, run, fault):
    rows, results = [], []
    released = first = listening = False
    for line in lines:
        if line.startswith('HOST_LISTENING '):
            require(side == 'host' and not listening and not released and fields(line)['run'] == run, 'listening')
            listening = True
        if line.startswith('RESULT '):
            results.append(fields(line))
            require(line.startswith('RESULT PASS '), 'summary')
        if GAME.match(line):
            require(released, f'early_{side}_{line.split()[0]}')
        if line.startswith('MOVEWHY ') and side == 'host':
            first |= int(fields(line)['sent_first']) > 0
        if line.startswith('MOVE ') and side == 'client':
            first |= int(fields(line)['applied']) > 0
        if not line.startswith('M3 '):
            continue
        row = fields(line)
        require(row['run'] == run and row['side'] == side and row['case'] == case, 'identity')
        require(row['round'] == row['generation'] == '1' and int(row['sequence']) == len(rows)+1,
                f"round={row['round']} generation={row['generation']} expected=1 sequence={row['sequence']} expected={len(rows)+1}")
        kind = row['check']
        if case in SLOT_CASES and kind.startswith('Slot'):
            require(released and int(row['tick']) > 0, 'early_slots')
            rows.append(row)
            continue
        require(kind in {'Frozen', 'Ping', 'Hold', 'Ready', 'Commit', 'Release', 'Simulation', 'BeginPlay',
                         'TickZero', 'Applied', 'SecondAdmission', 'Refusal', 'Seed', 'LobbyApplied'}, kind)
        if kind in {'LobbyApplied', 'Simulation', 'BeginPlay', 'TickZero', 'Applied', 'SecondAdmission'}:
            require(released and (kind == 'SecondAdmission' or row['observed'] == '1'), 'early_or_failed_'+kind)
        elif kind == 'Release':
            require(not released and not fault, 'release')
            released = True
        else:
            require(not released and row['tick'] == '0', 'prestart')
        rows.append(row)
    require(len(results) == 1 and results[0]['run'] == run and results[0]['side'] == side
            and results[0]['ensures'] == results[0]['checks_failed'] == '0', 'result_'+side)
    require(listening == (side == 'host'), 'missing_listening')
    frozen = [r for r in rows if r['check'] == 'Frozen']
    require(len(frozen) >= 10, f'frozen_samples={len(frozen)} minimum=10')
    for row in frozen:
        require(row['observed'] == '0' and all(float(row[k]) == 0 for k in FROZEN), f'frozen_{side} observed={row} expected=all_zero')
    times = [int(r['local_us']) for r in frozen]
    for before, after in zip(times, times[1:]):
        require(after > before, f'sample_order before_us={before} after_us={after} min_delta_us=1')
    ping = one(rows, 'Ping')['observed']
    require(ping == '0', f'ping observed={ping} expected=0')
    hold = 12000000 if (case, side) == ('Start', 'client') else 5000000 if (case, side) == ('StartHost', 'host') else 0
    held = int(one(rows, 'Hold')['observed'])
    require(held >= hold and len(times) >= hold // 120000,
            f'hold_us={held} minimum={hold} samples={len(times)} minimum_samples={hold // 120000}')
    ready = one(rows, 'Ready')
    ready['seed'] = one(rows, 'Seed')['observed']
    if fault:
        refusal = one(rows, 'Refusal')
        require(refusal['expected'] == refusal['observed'] == fault and float(refusal['world']) == 0
                and refusal['begun'] == refusal['fires'] == '0' and results[0]['digests'] == '0', 'refusal')
        require(not any(r['check'] == 'Commit' for r in rows), 'committed_refusal')
        return ready, 0, 0
    require(not any(r['check'] == 'Refusal' for r in rows), 'unexpected_refusal')
    require(first, 'first_keyframe_'+side)
    require(int(ready['protocol']) == 15 and int(ready['format']) == 6 and int(ready['mask']) == 15
            and int(ready['classes']) == int(ready['loaded']) > 0 and int(ready['count']) > 0,
            f"report observed={ready} expected=protocol15_format6_mask15_classes=loaded>0_count>0")
    require(int(ready['samples']) >= 12 and 0 <= int(ready['rtt']) <= 2*int(ready['error']) <= 100000,
            f"clock samples={ready['samples']} min=12 rtt_us={ready['rtt']} error_us={ready['error']} "
            "expected=0<=rtt<=2*error<=100000")
    if case == 'Lobby':
        tick = one(rows, 'LobbyApplied')['tick']
        require(tick == '1', f'lobby_applied tick={tick} expected=1')
    if case == 'Lobby' or case in SLOT_CASES:
        require(ready['seats'] == fixture_digest(case), 'frozen_slot_projection')
        require(ready['viewer'] == ('1' if side == 'host' else '2'), 'admitted_viewer')
    if case == 'StartOff':
        require(ready['mode'] == '0', f"events_off observed={ready['mode']} expected=0")
    if case in ('Start', 'StartHost'):
        require(ready['mode'] == '1', f"events_on observed={ready['mode']} expected=1")
        one(rows, 'TickZero' if side == 'host' else 'Applied')
    release = one(rows, 'Release')
    target = int(one(rows, 'Commit')['observed'])
    actual = int(release['observed'])
    require(int(release['expected']) == target > 0 and actual >= target, f'early_release actual_us={actual} min_us={target} expected_us={release["expected"]}')
    order = [int(row['sequence']) for row in (ready, one(rows, 'Commit'), release)]
    require(order[0] < order[1] < order[2], f'order observed={order} expected=ready<commit<release')
    for key in ('BeginPlay', 'Simulation'):
        stamp = float(one(rows, key)['host_ms']) * 1000
        require(stamp >= target - 0.5, f'early_{key} actual_us={stamp} min_us={target - 0.5}')
    if side == 'host':
        require(one(rows, 'SecondAdmission')['observed'] == 'MatchRunning', 'late_admission')
    if case in SLOT_CASES:
        ready['slots'] = compare_slots(rows, case, side, ready['mode'])
    simulation = one(rows, 'Simulation')
    first_tick = round(float(simulation['host_ms']) * 1000)
    require(simulation['tick'] == '1' and actual <= first_tick <= target + 750000,
            f"first_tick_{side} tick={simulation['tick']} expected_tick=1 lateness_us={first_tick-target} "
            f"min_us={actual-target} max_us=750000 after_release_us={first_tick-actual}")
    ready['first_tick'] = first_tick
    return ready, target, actual


def compare(host, client, case, run, loss=False):
    if case in ('Lobby', 'LobbyBadHash'):
        detail = compare_lobby(host, client, case, run)
        if case == 'LobbyBadHash':
            require(not any(GAME.match(line) or line.startswith('HOST_LISTENING ') for line in host + client),
                    'simulation_after_unlock')
            return detail
        host = [line for line in host if not line.startswith('M3 stage=Lobby ')]
        client = [line for line in client if not line.startswith('M3 stage=Lobby ')]
    fault = case[8:] if case.startswith('StartBad') else ''
    require(case in ('Standard', 'Start', 'StartHost', 'StartOff', 'Lobby') + SLOT_CASES or fault in FAULTS, 'unknown_case')
    left, start, host_us = check_side(host, 'host', case, run, fault)
    right, other, guest_us = check_side(client, 'client', case, run, fault)
    if case in SLOT_CASES:
        compare_pair(left['slots'], right['slots'])
    changed = {key for key in FIELDS + ['samples', 'seed'] if left[key] != right[key]}
    require(changed == ({FAULTS[fault]} if fault else set()), 'report_difference_' + ','.join(sorted(changed)))
    require(start == other, f'common_start host_us={start} guest_us={other} max_difference_us=0')
    skew = abs(host_us - guest_us)
    limit = 100000 if loss else 50000
    require(skew <= limit, f'skew_us={skew} max_us={limit} host_us={host_us} guest_us={guest_us}')
    tick_skew = 0 if fault else abs(left['first_tick'] - right['first_tick'])
    ticks = (f"first_tick_skew_us={tick_skew} max_skew_us=300000 host_late_us={left.get('first_tick', 0)-start} "
             f"guest_late_us={right.get('first_tick', 0)-start} max_late_us=750000")
    require(tick_skew <= 300000, ticks)
    return f'case={case} skew_us={skew} {ticks} refusal={fault or "none"}'


CLOSURE = re.compile(
    r'\[\d{4}\.\d\d\.\d\d-\d\d\.\d\d\.\d\d:\d{3}\]\[ *(\d+)\]LogNet: Error: '
    r'UEngine::BroadcastNetworkFailure: FailureType = '
    r'(FailureReceived, ErrorString = Host closed the connection\.|'
    r'ConnectionLost, ErrorString = Your connection to the host has been lost\.), '
    r'Driver = (Name:GameNetDriver Def:GameNetDriver IpNetDriver_\d+)')


LOG_HEADER = re.compile(r'^\[\d{4}\.\d\d\.\d\d-\d\d\.\d\d\.\d\d:\d{3}\]\[ *\d+\]')


def limits():
    path = Path(__file__).with_name('m3_m2_known_errors.txt')
    return dict(json.loads(line) for line in path.read_text(encoding='utf8').splitlines())


def normalize(block):
    return re.sub(r'(?m)(?<=_C)_\d+$|(?<=WeaponStateLaser)_\d+$', '_#', block.strip())


def read(directory, side, known, case='', run='', fixture='match', excess=None):
    if case in ('Lobby', 'LobbyBadHash', 'Slots', 'SlotsOff', 'SlotsCamo', 'Start', 'StartHost'):
        fixture = case
    counts = Counter()
    diagnostic = []

    def check_error():
        if not diagnostic:
            return
        signature = normalize('\n'.join(diagnostic))
        diagnostic.clear()
        counts[signature] += 1

    fault = case[8:] if side == 'client' and case.startswith('StartBad') else ''
    refused = False
    closed = None
    callbacks = set()
    lines = []
    with (directory / (side + '.log')).open(encoding='utf-8-sig', errors='replace') as source:
        for line in source:
            require(not re.search(r'Fatal error:|Unhandled Exception|Assertion failed:|Ensure condition failed', line), 'crash')
            if diagnostic and not LOG_HEADER.match(line):
                diagnostic.append(line.rstrip('\r\n'))
                continue
            check_error()
            error = re.search(r'\](Log\w+: Error: .*)$', line)
            if error:
                closure = CLOSURE.fullmatch(line.rstrip()) if refused else None
                if closure:
                    # UE can emit either callback, or both across a millisecond boundary in one frame.
                    frame, reason, driver = closure.groups()
                    require(closed in (None, (frame, driver)) and reason not in callbacks, 'extra_disconnect')
                    closed = (frame, driver)
                    callbacks.add(reason)
                    continue
                diagnostic.append(error[1])
            if 'RTS_NET_SMOKE ' in line:
                event = line.split('RTS_NET_SMOKE ', 1)[1].strip()
                lines.append(event)
                if fault in FAULTS and event.startswith('M3 ') and 'check=Refusal' in event:
                    row = fields(event)
                    refused = (row['check'] == 'Refusal' and row['side'] == side and row['run'] == run
                               and row['case'] == case and row['expected'] == row['observed'] == fault)
    check_error()
    profile = fixture+'.'+side
    unknown = []
    for signature, count in counts.items():
        limit = known.get(signature, {}).get(profile, 0) if known else 0
        detail = f"{profile} observed={count} limit={limit} " + signature.replace('\n', ' | ')
        if not limit:
            unknown.append(detail)
        elif count > limit:
            if excess is None:
                raise ValueError('error_count ' + detail)
            excess.append(detail)
    require(not unknown, 'unexpected_error ' + ' / '.join(unknown))
    return lines


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('folder', type=Path)
    parser.add_argument('--run', required=True)
    parser.add_argument('--case', required=True)
    parser.add_argument('--loss', action='store_true')
    parser.add_argument('--fixture', choices=('match', 'combined', 'fight', 'refusal'), default='match')
    args = parser.parse_args()
    excess, failures, logs = [], [], []
    baseline = limits()
    profile = 'refusal' if args.case.startswith('StartBad') else args.fixture
    for side in ('host', 'client'):
        try:
            logs.append(read(args.folder, side, baseline, args.case, args.run, profile, excess))
        except (OSError, KeyError, ValueError, IndexError) as exc:
            failures.append(str(exc))
    if len(logs) == 2:
        try:
            detail = compare(*logs, args.case, args.run, args.loss)
        except (KeyError, ValueError, IndexError) as exc:
            failures.append(str(exc))
    print('RTS_NET_SMOKE STATE_CHECK', 'FAIL' if failures else 'PASS', 'm3_start',
          ' / '.join(failures) if failures else detail)
    print('RTS_NET_SMOKE STATE_CHECK', 'FAIL' if excess else 'PASS', 'm3_error_counts',
          ' / '.join(excess) if excess else 'over_limit=0 limit=0')
    raise SystemExit(int(bool(failures or excess)))
