"""Compare host and guest evidence from the local Merge pair, including shown slot generations."""
from collections import defaultdict
import math
from pathlib import Path
import re


def require(condition, why):
    if not condition:
        raise ValueError(why)


def fields(line):
    return {k: v.strip('"') for k, v in re.findall(r'(\w+)=("[^"]*"|\S+)', line)}


def key(row, names):
    return tuple(row[name] for name in names.split())


def read(path, case, role, seat):
    rows = defaultdict(list)
    wire = {}
    ready = set()
    with Path(path).open(encoding="utf-8", errors="replace") as log:
        for i, line in enumerate(log, 1):
            where = f"{path.name}:{i}"
            if 'RTS_NET_SMOKE M3 ' in line and 'check=Ready ' in line:
                r = fields(line)
                if r['expected'] == r['observed'] == '1':
                    ready.add(key(r, 'run epoch protocol setup manifest seats'))
            elif 'PD_MERGE_EVIDENCE ' in line:
                r = fields(line.split('PD_MERGE_EVIDENCE ', 1)[1])
                require(key(r, 'case role seat') == (case, role, seat), f"{where} wrong case or driver")
                rows[r['event']].append(r)
            elif 'PD_MERGE_WIRE ' in line:
                r = fields(line.split('PD_MERGE_WIRE ', 1)[1])
                ident = key(r, 'address facet revision')
                require(r['side'] == ('sent' if role == 'host' else 'installed'), f'{where} wrong direction')
                body = bytes.fromhex(r['bytes'])
                require(body and wire.setdefault(ident, body) == body, f'{where} conflicting projection {ident}')
    require(len(ready) == len(rows['start']) == 1, f"{role} needs one matching start")
    start = rows['start'][0]
    require(all(row['epoch'] == start['epoch'] for group in rows.values() for row in group)
            and next(iter(ready))[1] == start['epoch'], f'{role} mixed epochs')
    return rows, ready, wire


def verify_payment_timing(guest, server):
    identity = 'lane host_key squad slot slot_gen'
    sources = {key(r, identity): r['source_key'] for r in server['roster']}
    fields = identity + ' paid source_key'
    expected = {key(r, identity + ' paid') + (sources[key(r, identity)],) for r in server['debit']}
    samples = guest['payment_removal']
    require(len(expected) == len(samples) == 24 and {key(r, fields) for r in samples} == expected,
            'guest payment/removal rows do not match all 24 authority debits and original puppets')
    gaps = {}
    for row in samples:
        paid, removed = int(row['paid_us']), int(row['removed_us'])
        gap = max(0, removed - paid)
        ident = key(row, fields)
        require(min(paid, removed) >= 0 and gap <= 300000 and row['gap_ms'] == f'{gap/1000:.3f}',
                f'guest payment/removal {ident} has invalid times or excessive lead {gap} us')
        gaps[ident] = gap
    require(len(guest['payment_removal_summary']) == 1, 'need one guest gap summary')
    summary = guest['payment_removal_summary'][0]
    errors = 'missing_payments missing_donors missing_removals unexpected_removals conflicted unknown_donor anchor_lost'
    worst = max(gaps.values())
    require(summary['samples'] == summary['expected'] == '24' and all(v == '0' for v in key(summary, errors))
            and gaps.get(key(summary, fields)) == worst and summary['max_gap_ms'] == f'{worst/1000:.3f}',
            'guest timing summary contradicts the measured gaps or reports incomplete evidence')
    print(f'24 guest payment/removal pairs, longest lead {worst/1000:.3f} ms')


def compare(folder, case):
    server, ready, sent = read(folder / 'host.log', case, 'host', '1')
    guest, other, installed = read(folder / 'client.log', case, 'guest', '2')
    require(ready == other, 'base Ready setup, protocol, epoch, seats or run differs')
    start = 'epoch map build ready_digest merge_digest connection_gen attempt'
    require(key(server['start'][0], start) == key(guest['start'][0], start), 'start proposal or table differs')
    for ident, body in installed.items():
        require(sent.get(ident) == body, f"guest projection differs at {ident}")
    seen = {address for address, _, _ in installed}
    roster = 'lane host_key source_key squad slot slot_gen shown hp paid'
    # The wire carries whole hit points: the guest must hold the host's value rounded, nothing else.
    for row in server['roster']:
        row['hp'] = f"{math.floor(float(row['hp']) + 0.5):.2f}"
    originals = {key(r, roster) for r in server['roster']}
    require(len(originals) == len(server['roster']) == len(guest['roster']) == 36
            and originals == {key(r, roster) for r in guest['roster']}, 'initial shown rosters or HP differ')
    for lane, driver in (('0', server), ('1', guest)):
        def part(data, event):
            return [r for r in data[event] if r['lane'] == lane]

        initial = part(server, 'roster')
        hosts = {r['host_key'] for r in initial}
        sources = {r['source_key'] for r in initial}
        require(len(hosts) == 1 and len(sources) == 3 and len(initial) == 18, f'lane {lane} wrong initial actors')
        host = next(iter(hosts))
        require(host in seen and (lane == '0' or sources <= seen), f'lane {lane} missing installed host or owned sources')
        receipts = {r['request']: r for r in driver['receipt']}
        require(len(receipts) == len(driver['receipt']) >= 2 and
                all(r['accepted'] == '1' and r['reason'] == '0' for r in receipts.values()), f'lane {lane} bad receipts')
        ordinary = part(driver, 'ordinary')
        require(len(ordinary) == 1 and ordinary[0]['stop_request'] in receipts, f'lane {lane} ordinary Stop')
        if case == 'Start':
            continue
        kind = 'Walker' if (lane == '1') != (case == 'FeedReverse') else 'Ram'
        complete = part(driver, 'complete')
        require(len(complete) == 1 and complete[0]['unit'] == kind and complete[0]['host_key'] == host,
                f'lane {lane} missing completion on {kind}')
        identity = 'squad slot slot_gen'
        bodies = {key(r, identity): r['source_key'] for r in initial}
        offers = defaultdict(set)
        for r in part(driver, 'consent'):
            req = r['request']
            member = key(r, identity)
            require(req in receipts and key(receipts[req], 'source_key host_key') == (r['source_key'], host)
                    and bodies.get(member) == r['source_key'] and member not in offers[req],
                    f'lane {lane} consent mismatch request {req} member {member}')
            offers[req].add(member)
            require(len(offers[req]) <= int(r['limit']), f'lane {lane} exceeds ceiling for {req}')
        require([len(o) for o in offers.values()] == [6, 3, 6, 3], f'lane {lane} wrong offer sequence')
        allowed = list(offers.values())
        contacts = {key(r, identity + ' feed_due') for r in part(server, 'contact')}
        debits = part(server, 'debit')
        require(len(debits) == 12, f'lane {lane} expected 12 payments')
        consumed = set()
        for paid, r in enumerate(debits, 1):
            member = key(r, identity)
            req = list(offers)[(paid-1)//3]
            require(int(r['paid']) == paid and member in offers[req] and member not in consumed
                    and key(r, identity + ' feed_due') in contacts and r['host_key'] == host
                    and int(r['tracked_originals_alive']) == 18-paid
                    and float(r['server_game_s']) + .002 >= float(r['feed_due']),
                    f'lane {lane} payment {paid}, receipt {req}, original {member}')
            consumed.add(member)
        require(allowed[1] < allowed[0] and len(allowed[0] | allowed[2] | allowed[3]) == 15,
                f'lane {lane} resume or third offer used wrong pack')
        left = part(driver, 'survivor')
        require(len(left) == 3 and {key(r, identity) for r in left} ==
                {m for m, source in bodies.items() if source == left[0]['source_key']} - consumed,
                f'lane {lane} wrong exit members')
        require([r['paid'] for r in part(driver, 'stop')] == ['3', '9']
                and [r['active'] for r in part(server, 'queue')] == ['move', 'merge']
                and len(part(driver, 'selection')) == 1, f'lane {lane} missing Stop, queue or handoff')
        updates = part(guest, 'installed')
        require(updates and updates[-1]['paid'] == '12' and updates[-1]['room'] == lane and all(
            (host, 'host', r['host_rev']) in installed and r['host_key'] == host
            and int(r['ripe_milli']) <= 1000*int(r['paid']) and (lane == '1' or r['room'] == '0')
            and (lane != '0' or r['reserved'] == '0') for r in updates),
            f'lane {lane} missing, private or incorrect guest view')
    if case != 'Start':
        verify_payment_timing(guest, server)
    print(f'{case} compared 36 originals and {len(installed)} installed projections')
