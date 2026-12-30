"""S1 cross-process checks. All cross-peer time comparisons use host microseconds."""
import argparse
import json
import math

from collections import Counter
import re
from pathlib import Path
from compare_net_smoke_slots import CASES as SLOT_CASES, compare_slots, compare_pair, fixture_digest
from compare_net_smoke_lobby import compare_lobby
from compare_net_smoke_owner import compare_owner, compare_owner_pair
from compare_net_smoke_vision import compare_vision
from compare_net_smoke_live import LIVE_CASES, PROCESS_CASES, compare_live

# The version of the game itself, as run_net_smoke.ps1 reads it.
PROTOCOL = int(re.search(r'CurrentProtocolVersion\s*=\s*(\d+)', (Path(__file__).resolve().parents[2] / 'RTS_Survival/Game/Net/State/RTSNetMoveEntry.h').read_text(encoding='utf-8', errors='ignore'))[1])

VERIFIED_VOICE = json.loads(Path(__file__).with_name("m3_voice_rates.json").read_text())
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
        if case == 'Orders' and kind in ('OrderRequest', 'OrderReceipt', 'OrderRejected', 'OrderEffect', 'OrderLimiter'):
            require(released, 'early_orders')
            if kind == 'OrderLimiter':
                require(side == 'host' and int(row['observed']) >= 20, 'order_quota')
            else:
                require(row['request'] == row['observed'] and int(row['request']) > 0, 'order_id')
            rows.append(row)
            continue
        if case == 'Vision' and kind.startswith('Vision'):
            require(released and int(row['tick']) > 0, 'early_vision')
            rows.append(row)
            continue
        if case == 'OwnerWire' and kind in ('WalletApplied', 'WalletGap', 'AlliedSource'):
            require(released and int(row['tick']) > 0, 'early_wallet')
            rows.append(row)
            continue
        if case == 'OrderGuard' and kind in ('GuardDenial', 'GuardRequest', 'GuardFlood'):
            require(released and int(row['tick']) > 0, 'early_guard')
            rows.append(row)
            continue
        if (case == 'Owner' and kind.startswith('Owner')) or (case in SLOT_CASES and kind.startswith('Slot')):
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
    if case == 'ResumeTakeover' and side == 'client':
        initial = [fields(line) for line in lines if line.startswith('LIVE initial ')]
        require(len(initial) == 1 and not results and initial[0]['failures'] == '0' and initial[0]['run'] == run,
                f'first_guest_report={initial} expected=1 clean initial report')
    else:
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
    require(int(ready['protocol']) == PROTOCOL and int(ready['format']) == 7 and int(ready['mask']) == 15
            and int(ready['classes']) == int(ready['loaded']) > 0 and int(ready['count']) > 0,
            f"report observed={ready} expected=protocol{PROTOCOL}_format7_mask15_classes=loaded>0_count>0")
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
    if case == 'OwnerWire':
        require(one(rows, 'AlliedSource')['observed'] == '1', 'no_allied_source_' + side)
        wallet = [(r['check'], int(r['observed']), int(r['metal']), int(r['capacity']), r['digest'])
                  for r in rows if r['check'].startswith('Wallet')]
        expected = [('WalletApplied', 1), ('WalletGap', 1), ('WalletApplied', 3), ('WalletApplied', 4)]
        require([entry[:2] for entry in wallet] == expected, f'{side} wallet={wallet} expected={expected}')
        initial = wallet[0][2]
        capacity = wallet[0][3]
        require(initial >= 10000 and capacity >= initial and all(entry[3] == capacity for entry in wallet)
                and [entry[2] for entry in wallet] == [initial, initial, initial-37, initial]
                and wallet[0][4] == wallet[1][4] and all(re.fullmatch('[a-fA-F0-9]{64}', entry[4]) for entry in wallet),
                f'{side} wallet={wallet} min=10000 debit=37 refund=37 capacity_change=0')
        ready['wallet'] = wallet
    if case == 'OrderGuard':
        denial = one(rows, 'GuardDenial')
        require(denial['expected'] == denial['observed'] == 'Foreign' and denial['request'] == '1'
                and denial.get('reason') == '3' and denial['accepted'] == '0' and int(denial['effect_tick']) > 0, f'guard_{side} observed={denial}')
        ready['effect_tick'] = denial['effect_tick']
        if side == 'client':
            require(one(rows, 'GuardFlood')['observed'] == 'bounded', 'guard_flood')
            request = one(rows, 'GuardRequest')
            require(request['observed'] == '1' and int(request['sequence']) < int(denial['sequence']), 'guard_request')
        else:
            require(not any(row['check'] == 'GuardRequest' for row in rows), 'guard_wrong_side')
    if case == 'Vision':
        compare_vision(rows, case, side, ready['mode'])
    if case == 'Owner':
        ready['owner'] = compare_owner(rows, side)
    simulation = one(rows, 'Simulation')
    first_tick = round(float(simulation['host_ms']) * 1000)
    require(simulation['tick'] == '1' and actual <= first_tick <= target + 750000,
            f"first_tick_{side} tick={simulation['tick']} expected_tick=1 lateness_us={first_tick-target} "
            f"min_us={actual-target} max_us=750000 after_release_us={first_tick-actual}")
    ready['first_tick'] = first_tick
    return ready, target, actual


def compare(host, client, case, run, loss=False):
    from compare_net_smoke_resume import CASES, compare_resume
    if case in CASES:
        return compare_resume(host, client, case, run, loss)
    if case in ('Lobby', 'LobbyBadHash'):
        detail = compare_lobby(host, client, case, run)
        if case == 'LobbyBadHash':
            require(not any(GAME.match(line) or line.startswith('HOST_LISTENING ') for line in host + client),
                    'simulation_after_unlock')
            return detail
        host = [line for line in host if not line.startswith('M3 stage=Lobby ')]
        client = [line for line in client if not line.startswith('M3 stage=Lobby ')]
    if case in PROCESS_CASES:
        # The second guest proves release against the snapshot instead of a fresh S1 countdown.
        host = [line for line in host if not line.startswith('M3 stage=Lobby ')]
        client = [line for line in client if not line.startswith('M3 stage=Lobby ')]
        cut = next((i for i, line in enumerate(client) if line.startswith('LIVE recovery ')), len(client))
        client = client[:cut] + [line for line in client[cut:] if not line.startswith('M3 ')]
    fault = case[8:] if case.startswith('StartBad') else ''
    require(case in ('Standard', 'Start', 'StartHost', 'StartOff', 'Lobby', 'Orders', 'Owner', 'Vision', 'OrderGuard', 'OwnerWire') + SLOT_CASES + LIVE_CASES or fault in FAULTS, 'unknown_case')
    left, start, host_us = check_side(host, 'host', case, run, fault)
    right, other, guest_us = check_side(client, 'client', case, run, fault)
    if case == 'Owner':
        compare_owner_pair(left['owner'], right['owner'])
    if case == 'OwnerWire':
        require(left['wallet'] == right['wallet'], f"wallet host={left['wallet']} guest={right['wallet']}")
    if case == 'OrderGuard':
        require(left['effect_tick'] == right['effect_tick'], f"guard_ticks host={left['effect_tick']} guest={right['effect_tick']}")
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


RETURN_ERROR = re.compile(
    r'\[\d{4}\.\d\d\.\d\d-\d\d\.\d\d\.\d\d:\d{3}\]\[ *(\d+)\]LogNet: Error: '
    r'UEngine::BroadcastNetworkFailure: FailureType = FailureReceived, ErrorString = (Reservation|MatchRunning), '
    r'Driver = Name:PendingNetDriver Def:GameNetDriver IpNetDriver_\d+')


def return_callback(line):
    retry = RETURN_ERROR.fullmatch(line.rstrip())
    if retry:
        return retry.groups()
    closure = CLOSURE.fullmatch(line.rstrip())
    if closure:
        return closure[1], 'Lost' if closure[2].startswith('ConnectionLost') else 'Closed'
    return None


def limits():
    result = {}
    for filename in ('m3_fixture_errors.txt', 'm3_m2_known_errors.txt'):
        for line in Path(__file__).with_name(filename).read_text(encoding='utf8').splitlines():
            signature, bounds = json.loads(line)
            require(signature not in result, 'duplicate allowance ' + signature)
            result[signature] = bounds
    return result


def normalize(block):
    return re.sub(r'(?m)(?<=_C)_\d+$|(?<=WeaponStateLaser)_\d+$', '_#', block.strip())


def read(directory, side, known, case='', run='', fixture='match', excess=None, filename=None, diagnostics=None, coop=None):
    if case == 'ResumeProcess' and side == 'client' and filename is None:
        return [event for name in ('client-first.log', 'client-return.log')
                for event in read(directory, side, known, case, run, fixture, excess, name, diagnostics, coop)]
    if case in ('Lobby', 'LobbyBadHash', 'Slots', 'SlotsOff', 'SlotsCamo', 'Start', 'StartHost'):
        fixture = case
    from compare_net_smoke_resume import CASES
    returning = case in CASES and side == 'client'
    engine_callbacks, expected_callbacks = Counter(), Counter()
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
    with (directory / (filename or side + '.log')).open(encoding='utf-8-sig', errors='replace') as source:
        for line in source:
            require(not re.search(r'Fatal error:|Unhandled Exception|Assertion failed:|Ensure condition failed', line), 'crash')
            if diagnostic and not LOG_HEADER.match(line):
                diagnostic.append(line.rstrip('\r\n'))
                continue
            check_error()
            error = re.search(r'\](Log\w+: Error: .*)$', line)
            if error:
                callback = return_callback(line) if returning else None
                if callback:
                    engine_callbacks[callback] += 1
                    continue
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
                if returning and event.startswith('RETURN_CALLBACK '):
                    row = fields(event)
                    require(row['run'] == run and row['case'] == case, 'return_callback_identity')
                    frame = re.match(r'\[[^\]]+\]\[ *(\d+)\]', line)
                    require(frame is not None, 'return_callback_frame')
                    expected_callbacks[frame[1], row['kind']] += 1
                if fault in FAULTS and event.startswith('M3 ') and 'check=Refusal' in event:
                    row = fields(event)
                    refused = (row['check'] == 'Refusal' and row['side'] == side and row['run'] == run
                               and row['case'] == case and row['expected'] == row['observed'] == fault)
    check_error()
    require(engine_callbacks == expected_callbacks,
            f'return_callbacks observed={engine_callbacks} expected={expected_callbacks}')
    profile = fixture+'.'+side
    unknown = []
    for signature, count in counts.items():
        limit = known.get(signature, {}).get(profile, 0) if known else 0
        if case in LIVE_CASES and known:
            limit = known.get(signature, {}).get(case+'.'+side, limit)
        if coop and known:
            limit = known.get(signature, {}).get(coop+'.'+side, limit)
        if coop == 'CoopLoad' and signature in VERIFIED_VOICE:
            # Same verified combat content and per-minute rates as Fight. Both humans
            # receive combat cues in Load. Count only the recorded ActiveWar interval.
            war = next((fields(row) for row in lines if row.startswith('LOAD_END ')), None)
            active = min(180., int(war['ms']) / 1000.) if war else min(180., max((
                float(fields(row)['t']) - 31. for row in lines if row.startswith('FIGHT_TOTAL ')), default=0.))
            limit = math.ceil(VERIFIED_VOICE[signature] * max(0., active) / 60.)
        if fixture == 'fight' and limit and signature in VERIFIED_VOICE:
            # FIGHT_TOTAL measures simulation seconds. Only the first 100s precede stand-down.
            active = min(100., max((float(fields(row)['stamp']) for row in lines
                                    if row.startswith('FIGHT_TOTAL ')), default=0.))
            limit = math.ceil(VERIFIED_VOICE[signature] * active / 60.)
        detail = f"{filename or profile} observed={count} limit={limit} " + signature.replace('\n', ' | ')
        if not limit:
            unknown.append(detail)
        elif count > limit:
            if excess is None:
                raise ValueError('error_count ' + detail)
            excess.append(detail)
    if unknown and diagnostics is not None:
        diagnostics.append('unexpected_error ' + ' / '.join(unknown))
        return lines
    require(not unknown, 'unexpected_error ' + ' / '.join(unknown))
    return lines


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('folder', type=Path)
    parser.add_argument('--run', required=True)
    parser.add_argument('--case', required=True)
    parser.add_argument('--loss', action='store_true')
    parser.add_argument('--fixture', choices=('match', 'combined', 'fight', 'refusal'), default='match')
    parser.add_argument('--coop')
    args = parser.parse_args()
    excess, failures, logs = [], [], []
    baseline = limits()
    profile = 'refusal' if args.case.startswith('StartBad') else args.fixture
    for side in ('host', 'client'):
        try:
            logs.append(read(args.folder, side, baseline, args.case, args.run, profile, excess, diagnostics=failures, coop=args.coop))
        except (OSError, KeyError, ValueError, IndexError) as exc:
            failures.append(str(exc))
    if len(logs) == 2:
        try:
            detail = compare(*logs, args.case, args.run, args.loss)
            if args.case == 'Orders':
                from compare_orders import compare as compare_orders
                detail = (detail, compare_orders(*[(args.folder / name).read_text(encoding='utf-8-sig', errors='replace')
                                                   for name in ('host.log', 'client.log')]))
        except (KeyError, ValueError, IndexError) as exc:
            failures.append(str(exc))
    if args.coop:
        from compare_coop import compare_coop
        try:
            if len(logs) != 2:
                raise ValueError('missing logs')
            compare_coop(*logs, args.coop, args.run)
            if args.coop == 'CoopLoad':
                from compare_coop_load import compare_load
                print('CoopLoad', compare_load(*logs))
            print('RTS_NET_SMOKE STATE_CHECK PASS coop_match', args.coop)
        except (ValueError, KeyError, IndexError) as exc:
            failures.append(str(exc))
            print('RTS_NET_SMOKE STATE_CHECK FAIL coop_match', exc)
    live_failed = False
    if args.coop or args.case in LIVE_CASES:
        from compare_match_costs import compare_costs
        try:
            if len(logs) != 2:
                raise ValueError('missing cost logs')
            print('RTS_NET_SMOKE STATE_CHECK PASS m3_cost', compare_costs(*logs, bool(args.coop)))
        except ValueError as exc:
            print('RTS_NET_SMOKE STATE_CHECK FAIL m3_cost', exc)
            live_failed = True
    if args.case in LIVE_CASES:
        try:
            if len(logs) != 2:
                logs = [[line.split('RTS_NET_SMOKE ', 1)[1].strip() for line in
                         (args.folder / name).read_text(encoding='utf-8-sig', errors='replace').splitlines()
                         if 'RTS_NET_SMOKE ' in line] for name in ('host.log', 'client.log')]
            summary = compare_live(*logs, args.case, args.folder, args.run, args.loss)
            print('RTS_NET_SMOKE STATE_CHECK PASS m3_live', summary)
        except (OSError, KeyError, ValueError, IndexError) as exc:
            print('RTS_NET_SMOKE STATE_CHECK FAIL m3_live', exc)
            live_failed = True
    print('RTS_NET_SMOKE STATE_CHECK', 'FAIL' if failures else 'PASS', 'm3_start',
          ' / '.join(failures) if failures else detail)
    print('RTS_NET_SMOKE STATE_CHECK', 'FAIL' if excess else 'PASS', 'm3_error_counts',
          ' / '.join(excess) if excess else 'over_limit=0 limit=0')
    raise SystemExit(int(bool(failures or excess or live_failed)))
