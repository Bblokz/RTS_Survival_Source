"""Compare the two raw smoke logs. Missing combat or counter coverage fails the run."""
import argparse
import csv
import statistics
import math
import re
from collections import Counter, defaultdict
from fractions import Fraction
from pathlib import Path

from fight_launch_checks import assured_launches
from fight_pose_checks import pose_checks, quiet_window


def parse(lines):
    rows = defaultdict(list)
    time = 0.0
    for ordinal, line in enumerate(lines):
        if 'RTS_NET_SMOKE ' not in line:
            continue
        tag, _, body = line.split('RTS_NET_SMOKE ', 1)[1].partition(' ')
        if not (tag.startswith('FIGHT_') or tag in ('SND', 'STATE', 'OBJ', 'OBJ_UNRESOLVED', 'EVT_OWN_FIRE', 'STRACK',
                                                     'MAP_IDS_FAILED', 'EVENT_MODE_FAILED', 'PAWN_WAIT_TIMEOUT')):
            continue
        row = dict(re.findall(r'(\w+)=([^\s]+)', body))
        if tag == 'FIGHT_TOTAL':
            time = float(row['t'])
        row['_time'] = time
        row['_ordinal'] = ordinal
        rows[tag].append(row)
    return rows


def health(value):
    raw = bytes.fromhex(value)
    if len(raw) not in (2, 3) or len(raw) != 2 + (raw[1] >> 7):
        raise ValueError('bad health')
    return (int.from_bytes(raw[:2], 'little') & 32767) + (raw[2] << 15 if len(raw) == 3 else 0)


def peak(rows, field):
    rates = [(int(b[field]) - int(a[field])) / (float(b['t']) - float(a['t']))
             for a, b in zip(rows, rows[1:])]
    if not rates or min(rates) < 0:
        raise ValueError('missing or reset ' + field)
    return max(rates)


def burst_minimum(host, loss, count):
    if not loss:
        return math.ceil(count * Fraction(97, 100)), 'clean=97%'
    states = [r for r in host['STATE'] if r.get('side') == 'host' and r.get('channel') == '1']
    state = states[-1] if states else {}
    sent, acked = (int(state.get(k, -1)) for k in ('settled_sent', 'settled_acked'))
    if sent <= 0 or not 0 <= acked <= sent:
        raise ValueError(f'batch_loss[settled_sent={sent},settled_acked={acked}]')
    measured = Fraction(sent - acked, sent)
    threshold = max(Fraction(85, 100), 1 - Fraction(5, 2) * measured)
    return math.ceil(count * threshold), (f'max(85%,1-2.5*batch_loss)={float(threshold):.3%},'
                                          f'batch_loss={sent-acked}/{sent}={float(measured):.3%}')


def off_camera(row, switches):
    return len(switches) != 2 or switches[0]['_ordinal'] < row['_ordinal'] < switches[1]['_ordinal']


def compare(host, client, loss=False, soldiers=300, vehicles=60, rendered=False):
    from compare_net_smoke_scale import (position_errors, tracks_by_key, VEHICLE_P95_CM,
                                         SOLDIER_P95_CM, percentile)
    errors, info = [], []

    def require(ok, label, detail):
        if not ok:
            errors.append(f'{label}[{detail}]')

    def counters(rows):
        counts = Counter()
        for row in rows['FIGHT_COUNT']:
            counts[row['name']] += int(row['delta'])
        return counts

    orders = host['FIGHT_ORDER']
    forces = [r for r in orders if int(r['first']) and int(r['second']) and int(r['hostile'])
              and int(r['vehicles']) >= vehicles and int(r['soldiers']) >= soldiers]
    require(forces, 'forces', f'orders={len(orders)},qualified={len(forces)},need={soldiers}s/{vehicles}v')
    totals, received = host['FIGHT_TOTAL'], client['FIGHT_TOTAL']
    if not totals or not received:
        raise ValueError(f'no fight telemetry host={len(totals)} client={len(received)}')
    for label in ('MAP_IDS_FAILED', 'EVENT_MODE_FAILED', 'PAWN_WAIT_TIMEOUT'):
        require(not host[label] and not client[label], label, f"host={len(host[label])},client={len(client[label])}")
    end = totals[-1]
    wire_fields = {'batch', 'move', 'roster', 'world', 'objects', 'wire', 't'}
    absent_fields = set().union(*(wire_fields - row.keys() for row in totals))
    if absent_fields or len(totals) < 2:
        raise ValueError(f'wire_peak[missing={sorted(absent_fields)},rows={len(totals)}]')
    for tag in ('FIGHT_HOLD', 'FIGHT_DEATH_BEGIN'):
        if any(row.get('hidden') not in ('0', '1') for row in client[tag]):
            raise ValueError(f'removals_before_death[missing hidden on {tag}]')
    last = received[-1]
    require(last.get('playback') == '2', 'playback', f"version={last.get('playback')}")
    require(last.get('impact_trace') == '1', 'impact_playback', 'missing trace')
    draw_frames = int(last.get('presentation_frames', 0))
    draw_ms = float(last.get('presentation_ms', -1))
    require(draw_frames > 0 and 0 <= draw_ms <= .05, 'client_presentation',
            f'frames={draw_frames},ms={draw_ms:.6f}/0.05')
    info.append(f'client_presentation_ms={draw_ms:.6f},frames={draw_frames}')
    require(min(float(end['t']), float(received[-1]['t'])) >= 118, 'duration',
            f"host={end['t']},client={received[-1]['t']},min=118")
    drain = [int(end['waiting']), int(received[-1]['waiting']), int(received[-1]['held'])]
    require(not any(drain), 'not_drained', f'pending_host/client/held={drain},'
            f"host={end.get('queues','unknown')},client={received[-1].get('queues','unknown')}")
    require(end.get('aim_closed') == '1', 'aim_drain', f"closed={end.get('aim_closed')}")
    require(received[-1].get('stalled_states') == '0', 'stalled_states',
            f"count={received[-1].get('stalled_states')}")
    info.append(f"unresolved={received[-1].get('unresolved','missing')}")
    unresolved = client['FIGHT_UNRESOLVED']
    if unresolved:
        kinds = Counter((r['type'], r['gone']) for r in unresolved)
        info.append(f"unresolved_type_gone={dict(kinds)}")
        timed_out = [r for r in unresolved if r['gone'] == '0' and r['type'] in ('4','5','17','18','19')]
        require(not timed_out, 'unresolved_live_state', f"count={len(timed_out)},first={timed_out[:1]}")
    wire, movement = peak(totals, 'wire'), peak(totals, 'move')
    mean = int(end['m2']) / float(end['t'])
    require(wire <= 90000 and int(totals[0]['wire']) >= 0, 'peak_wire', f'{wire:.1f}/90000')
    require(movement <= 60000, 'peak_movement', f'{movement:.1f}/60000')
    # Require activity on the combat paths this drive actually exercises.
    traffic = [int(value) for value in end.get('types', '').strip(',').split(',') if value]
    entries = [int(value) for value in end.get('entries', '').strip(',').split(',') if value]
    required = {1, 2, 3, 4, 17, 18, 19}
    active = {index for index, (size, count) in enumerate(zip(traffic, entries)) if size > 0 and count > 0}
    require(0 < mean <= 12000 and required <= active, 'm2',
            f'{mean:.1f}/12000,missing={sorted(required-active)},active={sorted(active)}')

    def cpu(events, total, label):
        detail = f'events_ms={events:.6f}/0.08,total_ms={total:.6f}/0.40'
        require(0 <= events <= .08 and 0 <= total <= .40, label, detail)
        info.append(f'{label}={events:.6f}/{total:.6f}ms')

    cpu(float(end['events_ms']), float(end['total_ms']), 'host_cpu')
    start = float(orders[0].get('stamp', orders[0]['_time'])) if orders else 0
    shots = [int(r['stamp']) / 1000 for r in host['FIGHT_EVENT'] if r['type'] in ('1', '2', '3') and
             int(r['stamp']) / 1000 >= start]
    stop = next((float(r.get('stamp', r['_time'])) for r in orders
                 if not int(r['first']) and not int(r['second']) and float(r.get('stamp', r['_time'])) > start),
                max(shots, default=start))
    # Both peers log cumulative frame-weighted averages. Gate active combat independently of drain.
    first_draw = next((r for r in reversed(received) if float(r['t']) <= start), received[0])
    last_draw = next((r for r in received if float(r['t']) >= stop), last)
    draw_fields = {'presentation_frames', 'presentation_ms'}
    if all(draw_fields <= r.keys() for r in (first_draw, last_draw)):
        low, high = (int(r['presentation_frames']) for r in (first_draw, last_draw))
        elapsed = float(last_draw['presentation_ms']) * high - float(first_draw['presentation_ms']) * low
        active_ms = elapsed / (high - low) if high > low >= 0 else -1
        require(0 <= active_ms <= .05, 'combat_presentation', f'frames={high-low},ms={active_ms:.6f}/0.05')
        info.append(f'combat_presentation_ms={active_ms:.6f}')
    else:
        require(False, 'combat_presentation', 'missing boundary timers')

    before = next((r for r in reversed(totals) if float(r['t']) <= start), totals[0])
    after = next((r for r in totals if float(r['t']) >= stop), end)
    a, b = float(before.get('frames', 0)), float(after.get('frames', 0))
    require(b > a and stop > start, 'combat_window', f't={start:.2f}..{stop:.2f},frames={b-a:.0f}')
    if b > a:
        cpu(*[(float(after[k])*b - float(before[k])*a)/(b-a) for k in ('events_ms', 'total_ms')], 'combat_cpu')

    if b > a and 'poll_ms' in before and 'poll_ms' in after:
        poll_ms = (float(after['poll_ms'])*b - float(before['poll_ms'])*a)/(b-a)
        info.append(f"combat_poll_ms={poll_ms:.6f} burst_copy_bytes={end['copy_bytes']}")
        if all({'post_move_ms', 'copy_ms', 'resends'} <= row.keys() for row in (before, after)):
            post, copy, events = [(float(after[k])*b - float(before[k])*a)/(b-a)
                                  for k in ('post_move_ms', 'copy_ms', 'events_ms')]
            info.append(f"combat_stage_assured_ms={events-poll_ms-post:.6f} combat_copy_ms={copy:.6f} "
                        f"combat_state_burst_ms={post-copy:.6f} resends={int(after['resends'])-int(before['resends'])}")
        if 'units_ms' in before and 'squads_ms' in after:
            units_ms, squads_ms = [(float(after[k])*b - float(before[k])*a)/(b-a)
                                   for k in ('units_ms', 'squads_ms')]
            info.append(f'poll_units/squads/rest_ms={units_ms:.6f}/{squads_ms:.6f}/'
                        f'{poll_ms-units_ms-squads_ms:.6f}')
    span = float(after['t']) - float(before['t'])
    if span > 0:
        for field in ('types', 'entries'):
            if field in before and field in after:
                pairs = zip(before[field].rstrip(',').split(','), after[field].rstrip(',').split(','))
                info.append(field + '/s=' + ','.join(f'{(int(y)-int(x))/span:.2f}' for x, y in pairs))
    for label, lo, hi in [('before', 2, start), ('combat', start, stop)]:
        durations = [float(ms) for row in client['FIGHT_FRAMES'] if lo <= float(row['t']) <= hi
                     for ms in row['ms'].rstrip(',').split(',')]
        if durations:
            info.append(f'{label}_frame_ms={percentile(durations,.5):.2f}/{percentile(durations,.95):.2f}')

    drawn = [r for r in client['STRACK'] if start <= float(r['t']) <= stop]
    tracks = tracks_by_key(host['STRACK'])
    positions, _, keys, _, undrawn, unmatched = position_errors(tracks, drawn, -math.inf, math.inf)
    from compare_net_smoke_scale import steps_of_track, host_at
    steps = {k: steps_of_track(v) for k, v in tracks.items()}
    reasons = Counter()
    for row in drawn:
        if row['driven'] != '1':
            continue
        if row['key'] not in steps:
            reasons['absent_'+row['cls']] += 1
            continue
        track, times, gap = steps[row['key']]
        time = float(row['t'])
        if host_at(track, times, time, gap) is None:
            reasons['after' if time > times[-1] else 'before' if time < times[0] else 'gap'] += 1
    info.append(f'unpaired_by_reason={dict(reasons)}')
    for kind, bound in (('s', SOLDIER_P95_CM), ('v', VEHICLE_P95_CM)):
        values = positions[kind, 'watched']
        p95 = percentile(values, .95) if values else math.inf
        detail = f'n={len(values)},units={len(keys[kind,"watched"])},p95={p95:.1f}/{bound:.0f}cm'
        min_rows, min_keys = (100, 10) if kind == 's' else (50, 5)
        detail += f',min_rows={min_rows},min_units={min_keys}'
        require(len(values) >= min_rows and len(keys[kind, 'watched']) >= min_keys and p95 <= bound, 'watched_' + kind, detail)
        info.append('watched_' + kind + '=' + detail)
    deaths_at = {'N:'+str(int(r['key'])//4): int(r['stamp'])/1000 for r in client['FIGHT_EVENT']
                 if r['type']=='4' and int(r['key'])%4==0}
    retired = sum(r['driven']!='1' and float(r['t']) >= deaths_at.get(r['key'], math.inf) for r in drawn)
    info.append(f'undrawn={undrawn},after_death={retired} unpaired={unmatched}')

    def identities(rows):
        return [(r['type'], r['seq'], r['key'], r['crc']) for r in rows if r['type'] != '1']

    sent = identities(host['FIGHT_EVENT'])
    admitted = identities(client['FIGHT_ADMITTED'])
    played = identities(client['FIGHT_EVENT'])
    absent = identities(client['FIGHT_NEVER_BUILT'])
    types = Counter(k[0] for k in sent)
    require(types['4'] and types['3'], 'no_death_or_impact', f"deaths={types['4']},impacts={types['3']}")
    for name, actual in [('assured_exactly_once', admitted), ('assured_outcome', played + absent)]:
        missing = Counter(sent) - Counter(actual)
        extra = Counter(actual) - Counter(sent)
        duplicates = len(actual) - len(set(actual))
        require(not (missing or extra or duplicates), name,
                f'missing={sum(missing.values())},extra={sum(extra.values())},duplicates={duplicates},'
                f'first={list(missing)[:3]}')
    gone = Counter((r['key'], r['stamp']) for r in unresolved if r['type'] == '4' and r['gone'] == '1')
    never_built = Counter((r['key'], r['stamp']) for r in client['FIGHT_NEVER_BUILT'])
    require(gone == never_built and all(k[0] == '4' and int(k[2]) & 3 == 1 for k in absent),
            'unplayed_death', f'gone={gone},never_built={never_built}')
    info.append(f'never_built={len(absent)},assured_played={len(played)}')
    require(all('shot' in r for r in host['FIGHT_EVENT'] if r['type'] == '3') and
            all('shot' in r for r in client['FIGHT_IMPACT']), 'impact_playback', 'missing shot id')
    contacts = Counter((r['seq'], r.get('shot')) for r in host['FIGHT_EVENT'] if r['type'] == '3')
    rendered_hits = Counter((r['seq'], r.get('shot')) for r in client['FIGHT_IMPACT'])
    paths = Counter(r['path'] for r in client['FIGHT_IMPACT'])
    detail = (f"missing={sum((contacts-rendered_hits).values())},extra={sum((rendered_hits-contacts).values())},"
              f"fallback={paths['fallback']},expired_launch={counters(client)['expired_launch']}")
    require(contacts == rendered_hits, 'impact_playback', detail)
    info.append(f"contacts={sum(rendered_hits.values())}/{types['3']},{detail}")
    timed = [r for r in client['FIGHT_EVENT'] if r.get('saturated','0') == '0']
    info.append(f"saturated_age={len(client['FIGHT_EVENT'])-len(timed)}")
    late = sorted(float(r['late']) for r in timed if r['type'] != '1')
    p95 = late[math.ceil(.95 * len(late)) - 1] if late else math.inf
    limit = .15 if loss else .02
    require(p95 <= limit, 'assured_p95', f'{p95:.5f}/{limit}')
    holds = Counter((r['key'], r['actor']) for r in client['FIGHT_HOLD'])
    begun = Counter((r['key'], r['actor']) for r in client['FIGHT_DEATH_BEGIN'])
    deaths = [float(r['late']) * 1000 for r in timed if r['type'] == '4']
    timing = client['FIGHT_DEATH_TIMING']
    if any(r.get('missed') not in ('0', '1') or 'seq' not in r for r in timing):
        raise ValueError('death_timing[missing sequence or missed flag]')
    missed = sum(int(r['missed']) for r in timing) if timing else 'unknown'
    info.append(f'deaths_late={missed}/{len(deaths)},max_dispatch_offset_ms={max(deaths,default=0):.2f},'
                f'hold_requests={sum(holds.values())},matched={sum((holds & begun).values())}')
    require(timing and Counter(r['seq'] for r in timing) == Counter(r['seq'] for r in client['FIGHT_EVENT'] if r['type']=='4'),
            'death_timing', f'timed={len(timing)},events={len(deaths)}')
    visible = Counter((r['key'], r['actor']) for r in client['FIGHT_HOLD'] if r['hidden']=='0')
    present = Counter((r['key'], r['actor']) for r in client['FIGHT_DEATH_BEGIN'] if r['hidden']=='0')
    overtaken = sum((visible - present).values())
    require(visible and not overtaken, 'removals_before_death', f'visible={sum(visible.values())},count={overtaken}')
    info.append(f'removals_before_death={overtaken}')
    through = counters(client)
    require('fire_through' in through and through['fire_through']==0 and not client['FIGHT_FIRE_THROUGH'],
            'fire_through', f"count={through.get('fire_through')},lines={len(client['FIGHT_FIRE_THROUGH'])}")
    bp = Counter(r['class'] for r in client['FIGHT_BP_FIRE'])
    info.append(f'blocked_from_blueprint={sum(bp.values())},classes={dict(bp)}')
    recent = sum(r['type'] in ('1','2') and int(r['stamp']) > (float(end['t'])-5)*1000 for r in host['FIGHT_EVENT'])
    require(end.get('cease')=='1' and not recent, 'cease_fire', f"cease={end.get('cease')},last_5s={recent}")
    left, right = max(zip(totals, totals[1:]), key=lambda p:
                      (int(p[1]['wire'])-int(p[0]['wire']))/(float(p[1]['t'])-float(p[0]['t'])))
    def rate(k):
        return (int(right[k])-int(left[k]))/(float(right['t'])-float(left['t']))
    info.append('wire_peak_Bps=' + ','.join(f'{k}={rate(k):.1f}' for k in ('batch','move','roster','world','objects'))
                + f",engine_and_headers={wire-rate('batch')-rate('world')-rate('roster'):.1f}")
    require(holds and not (holds - begun), 'unplayed_holds', f'holds={sum(holds.values())},count={sum((holds-begun).values())}')
    views = client['FIGHT_VIEW']
    phases = [r['phase'] for r in views]
    require(phases == ['0', '1', '2'], 'camera', f'phases={phases}')
    away = next((float(r['render']) for r in views if r['phase'] == '1'), 0)
    back = next((float(r['render']) for r in views if r['phase'] == '2'), 0)
    require(abs(back - away - 30) < .5, 'camera_interval', f'{back-away:.3f}/30')
    bursts = [r for r in client['FIGHT_EVENT'] if r['type'] == '1']
    relevant = [r for r in host['FIGHT_EVENT'] if r['type'] == '1']
    minimum, formula = burst_minimum(host, loss, len(relevant))
    info.append(f'burst_rule={formula},need={minimum}')
    require(bursts and relevant and len(bursts) >= minimum, 'bursts',
            f'{len(bursts)}/{len(relevant)},need={minimum},{formula}')
    assured_launches(host, client, require, info, rendered)
    for label, code in [('shell_launch','2'), ('shell_impact','3')]:
        info.append(f'{label}={sum(k[0]==code for k in played)}/{types[code]}')
    rendered = client['FIGHT_BURST_PLAY']
    # These three synchronous client callbacks share a log. The view changes only after
    # SetActorLocation, even when a rounded render clock ties a burst earlier in the frame.
    switches = [r for r in views if r['phase'] in ('1', '2')]
    require([r['phase'] for r in switches] == ['1', '2'], 'camera_order', str(switches))
    outside_render = sum(off_camera(row, switches) for row in rendered)
    surplus_plays = Counter(round(float(r['stamp']) * 1000) for r in rendered) - Counter(int(r['stamp']) for r in bursts)
    require(rendered and len(rendered) >= minimum and not surplus_plays and not outside_render,
            'burst_playback', f'played={len(rendered)}/{len(relevant)},need={minimum},{formula},'
            f'away={outside_render},extra={sum(surplus_plays.values())}')
    death_keys = Counter(r['key'] for r in client['FIGHT_EVENT'] if r['type']=='4')
    require(death_keys == Counter(r['key'] for r in client['FIGHT_DEATH_BEGIN']), 'death_playback',
            f'dispatched={len(deaths)},begun={sum(begun.values())}')
    info.append(f"played={len(rendered)} cancellations={len(client['FIGHT_CANCEL'])}/{len(host['FIGHT_CANCEL'])}")
    drops = Counter(r['reason'] for r in client['FIGHT_BURST_DROP'])
    info.append(f"anchored={sum(int(r.get('anchor',0)) for r in bursts)}/"
                f"{sum(int(r.get('anchor',0)) for r in relevant)} drops={dict(drops)}")
    surplus = Counter((r['key'], r['crc']) for r in bursts) - Counter((r['key'], r['crc']) for r in relevant)
    require(not surplus, 'unmatched_burst', f'extra={sum(surplus.values())}')
    outside = sum(off_camera(row, switches) for row in bursts)
    stale = sum(float(r['late']) > .25 for r in bursts)
    require(not (outside or stale), 'stale_or_away', f'stale={stale},away={outside},window={away}..{back}')

    def units(rows, sample):
        return {r['key']: r for r in rows['FIGHT_UNIT'] if r['sample'] == sample}

    origin, copy = units(host, '2'), units(client, '2')
    require(origin and origin.keys() == copy.keys() and '0' not in origin, 'alive',
            f'host={len(origin)},client={len(copy)},different={len(origin.keys() ^ copy.keys())},zero={int("0" in origin)}')
    hp_bad, level_bad = [], []
    for key in origin.keys() & copy.keys():
        left, right = origin[key], copy[key]
        if '-' in (left['hp'], right['hp']) or abs(health(left['hp']) - health(right['hp'])) > 1:
            hp_bad.append(key)
        if any(left[k] != right[k] for k in ('level', 'modules')):
            level_bad.append(key)
    for name, bad in [('health', hp_bad), ('level_modules', level_bad)]:
        require(not bad, name, f'count={len(bad)},keys={sorted(bad)[:5]}')

    quiet_window(host, require)
    other = pose_checks(host, client, require, info)

    # Match the transient trigger separately from the durable state. Client stamps round up by up to 1 ms.
    triggers = defaultdict(list)
    for row in host['FIGHT_EVENT']:
        if row['type'] == '1' and int(row['key']) & 3 == 1:
            triggers[row['key'], row['crc']].append(int(row['stamp']))
    for row in client['FIGHT_EVENT']:
        if row['type'] != '1' or int(row['key']) & 3 != 1:
            continue
        stamps = triggers[row['key'], row['crc']]
        if stamps:
            stamp = int(row['stamp'])
            stamps.remove(min(stamps, key=lambda value: abs(value - stamp)))
    missing = [(key, stamp) for (key, _), stamps in triggers.items() for stamp in stamps]
    affected = {key for key, stamp in missing}
    dead = {r['key']: int(r['stamp']) for r in client['FIGHT_EVENT'] if r['type'] == '4'}
    unknown = {key for key, stamp in missing if key not in other and dead.get(key, -1) < stamp}
    require(not unknown, 'lost_burst_state', f'missing_final_or_death={sorted(unknown)[:5]}')
    info.append(f'soldier_bursts_missing={len(missing)},keys={len(affected)},'
                f'survivors={len(affected & other.keys())},without_final_evidence={len(unknown)}')

    def objects(rows, when):
        return {(r['key'], r['facet']): r['checksum'] for r in rows['OBJ']
                if float(r.get('t', r['_time'])) <= when and int(r['key']) & 3 == 3}

    # The fixture must genuinely change an addressed map prop during the absence.
    driven = {r['key'] for r in host['FIGHT_BREAK'] if int(r['key']) > 3}
    during = {r['key'] for r in host['OBJ'] if away <= float(r.get('t', r['_time'])) < back}
    for label, when in [('return_breaks', back + .5), ('facets', math.inf)]:
        source, target = objects(host, when), objects(client, when)
        covered = driven & during & {k for k, facet in source if facet == '0'}
        require(source and source == target and (label != 'return_breaks' or covered), label,
                f'host={len(source)},client={len(target)},different={len(source.items() ^ target.items())},driven={len(covered)}')
    require(not client['OBJ_UNRESOLVED'], 'unresolved_object', f"count={len(client['OBJ_UNRESOLVED'])}")

    def runtime_deaths(rows):
        return Counter((r['key'], r['checksum']) for r in rows['OBJ']
                       if int(r['key']) & 3 == 2 and r['facet'] == '0')

    source, target = runtime_deaths(host), runtime_deaths(client)
    require(source == target, 'runtime_deaths',
            f'host={sum(source.values())},client={sum(target.values())},missing={sum((source-target).values())},'
            f'extra={sum((target-source).values())}')

    def wrecks(rows):
        return Counter(tuple(r[k] for k in ('id', 'variant', 'seed', 'flags', 'yaw', 'hidden'))
                       for r in rows['FIGHT_WRECK'])

    left, right = wrecks(host), wrecks(client)
    hidden = sum(r['hidden'] != '0' for r in client['FIGHT_WRECK'])
    require(left and left == right and not hidden, 'wrecks',
            f'host={sum(left.values())},client={sum(right.values())},missing={sum((left-right).values())},'
            f'extra={sum((right-left).values())},hidden={hidden}')
    calls = client['EVT_OWN_FIRE']
    sources = Counter(r.get('entry', 'unknown') for r in calls)
    require(not calls, 'own_fire_calls', f'count={len(calls)},top={sources.most_common(5)}')
    for rows, names in [(client, ('damage_applied', 'kills', 'gameplay_rolls', 'shells_alive')),
                        (host, ('client_radio',))]:
        counts = counters(rows)
        for name in names:
            require(name in counts and counts[name] == 0, name, f'present={int(name in counts)},value={counts[name]}')

    def sounds(rows, kind):
        return sum(kind in r['kind'].lower() and not away <= float(r['t']) < back
                   if 't' in r else kind in r['kind'].lower() and not 60 <= r['_time'] < 90 for r in rows['SND'])

    count, actual = sounds(host, 'impact'), sounds(client, 'impact')
    require(count and abs(actual - count) <= .05 * count, 'impact', f'host={count},client={actual},delta={actual-count}')
    info.append(f"impact={actual}/{count} informational_all_launch_calls={sounds(client,'launch')}/{sounds(host,'launch')}")
    info.append('informational=return_state,frame_percentiles,late_counts,unpaired,undrawn,'
                'per_kind_rates,wire_breakdown,poll_breakdown,copy_bytes,burst_drops,unresolved_counts')
    summary = (f'wire={wire:.1f} move={movement:.1f} mean={mean:.1f} types={end.get("types","missing")} '
               f'assured={len(admitted)}/{len(sent)} p95={p95:.4f} bursts={len(bursts)}/{len(relevant)} ' + ' '.join(info))
    if errors:
        raise ValueError(' '.join(errors) + ' ' + summary)
    return summary


def standalone(rows, reference, current):
    samples = rows['FIGHT_SP']
    if not samples or float(samples[-1]['t']) < 119 or rows['FIGHT_SP_COLLECT']:
        raise ValueError('incomplete standalone run or unexpected Collect')
    if any(int(r['storage']) or int(r['channel']) for r in samples):
        raise ValueError('standalone M2 storage or live channel')
    if not any(int(r['hostile']) and int(r['first']) and int(r['second']) for r in rows['FIGHT_ORDER']):
        raise ValueError('no standalone fight')
    results = []
    for field in ('frame_avg', 'gt_avg'):
        base = [float(r[field]) for r in reference if int(r['frames']) > 0]
        run = [float(r[field]) for r in current if int(r['frames']) > 0]
        if len(base) < 3 or len(base) != len(run) or not all(math.isfinite(x) and x > 0 for x in base + run):
            raise ValueError('need matching baseline windows')
        # Use the measured variation of the reference windows as the noise allowance.
        mean = statistics.mean(base)
        noise = statistics.stdev(base)
        measured = statistics.mean(run)
        if measured > mean + noise:
            raise ValueError(f'{field} {measured} above baseline {mean} plus {noise}')
        results.append(f'{field}={measured:.4f} baseline={mean:.4f} noise={noise:.4f}')
    return ' '.join(results)


def self_test():
    common = [
        'FIGHT_TOTAL t=0 stamp=0 presentation_ms=0 presentation_frames=0 wire=0 move=0 frames=0 events_ms=0 total_ms=0 batch=0 roster=0 world=0 objects=0',
        'FIGHT_EVENT type=4 key=1 seq=2 stamp=1000 late=.01 crc=1',
        'FIGHT_EVENT type=3 key=0 seq=3 shot=44 stamp=2000 late=.02 crc=2',
        'FIGHT_EVENT type=2 key=4 seq=4 stamp=3000 late=.01 crc=4 shot=44 course=0',
        'FIGHT_LAUNCH shot=44 sounds=1 requested=1 created=1 assets=/Game/A',
        'FIGHT_EVENT type=1 key=1 seq=0 stamp=5000 late=.01 crc=3',
        'FIGHT_UNIT sample=1 key=129 combat=00 applied=00',
        'FIGHT_UNIT sample=3 key=129 combat=00 applied=00 sample_t=105 applied_ms=89000',
        'FIGHT_UNIT sample=2 key=129 combat=00 applied=00 sample_t=119 applied_ms=89000 hp=1200 level=- modules=-',
        'OBJ key=7 facet=0 checksum=23 t=75',
        'FIGHT_WRECK id=10 variant=1 seed=100 flags=1 yaw=23 hidden=0',
        'SND kind=launch', 'SND kind=impact',
        'FIGHT_TOTAL t=119 frames=6000 wire=99999 move=2000 m2=2000 waiting=0 held=0 events_ms=.05 total_ms=.3 '
        'batch=1000 roster=12 world=4 objects=1 playback=2 impact_trace=1 cease=1 aim_closed=1 '
        'presentation_ms=.012 presentation_frames=9000 unresolved=0 stalled_states=0 types=' + '1,' * 20 + ' entries=' + '1,' * 20
    ]
    first = common + ['FIGHT_ORDER stamp=0 first=15 second=20 hostile=1 soldiers=300 vehicles=60',
                      'FIGHT_COUNT name=client_radio delta=0']
    second = common + [f'FIGHT_VIEW phase={p} render={t}' for p, t in enumerate((10, 60, 90))]
    second.extend(['FIGHT_DEATH_TIMING seq=2 missed=0', 'FIGHT_COUNT name=fire_through delta=0',
                   'FIGHT_BP_FIRE class=Test_C blocked_from_blueprint=1', 'FIGHT_IMPACT seq=3 shot=44 path=shell',
                   'FIGHT_HOLD key=1 actor=20 hidden=0'])
    second.extend(['FIGHT_DEATH_BEGIN key=1 actor=20 hidden=0', 'FIGHT_BURST_PLAY stamp=5 late=.01 rounds=2'])
    second += [f'FIGHT_COUNT name={name} delta=0' for name in ('kills', 'damage_applied', 'gameplay_rolls', 'shells_alive')]

    def read(lines):
        return parse('RTS_NET_SMOKE ' + row for row in lines)

    launches = ['FIGHT_EVENT type=2 shot=26 course=0', 'FIGHT_EVENT type=2 shot=28 course=0',
                'FIGHT_LAUNCH shot=26 sounds=1 requested=1 created=1 assets=/Game/A',
                'FIGHT_LAUNCH shot=28 sounds=1 requested=1 created=1 assets=/Game/B']
    headless = [line.replace('created=1', 'created=0') for line in launches[2:]]
    swapped = [headless[0][:-1] + 'B', headless[1][:-1] + 'A']
    for client, rendered, expected in [(headless, False, []), (swapped, False, ['launch_by_shot']),
                                        (launches[2:], True, []), (headless, True, ['launch_created'] * 2)]:
        failures = []
        assured_launches(read(launches), read(client),
                         lambda ok, label, detail: None if ok else failures.append(label), [], rendered)
        assert failures == expected, failures
    first.extend(['FIGHT_BREAK key=7', 'FIGHT_STOP stamp=100 ordered=5', 'FIGHT_HISTORY through=129',
                  'FIGHT_SENT key=129 stamp=89000 combat=00'])
    second[0:0] = [line.replace('FIGHT_EVENT', 'FIGHT_ADMITTED') for line in common[1:4]]
    for kind in ('s', 'v'):
        for index in range(10):
            row = f'STRACK cls={kind} key={kind}{index} w=1 spd=500 y=0 z=0 lt=1 driven=1 '
            for tick in range(12):
                first.append(row + f't={1+tick/10:.2f} x={tick*50}')
                second.append(row + f't={1.05+tick/10:.2f} x={tick*50+25}')
    compare(read(first), read(second + ['SND kind=launch t=20']))
    for acked, needed in [(100, 100), (95, 88), (94, 85), (80, 85)]:
        data = read([f'STATE channel=1 side=host settled_sent=100 settled_acked={acked}'])
        assert burst_minimum(data, True, 100)[0] == needed
    loss_host = first + ['STATE channel=1 side=host settled_sent=100 settled_acked=95']
    assert 'batch_loss=5/100' in compare(read(loss_host), read(second), True)
    for source, failed in [(first, second), (loss_host, [r for r in second if 'FIGHT_BURST_PLAY' not in r])]:
        try:
            compare(read(source), read(failed), True)
        except ValueError as exc:
            assert 'batch_loss' in str(exc)
        else:
            raise AssertionError('missing loss or playback evidence passed')
    try:
        compare(read(first), read([s.replace('sample=2 key=129 combat=00 applied=00', 'sample=2 key=129 combat=01 applied=00')
                                   for s in second]))
    except ValueError as error:
        assert 'end_state' in str(error)
    else:
        raise AssertionError('wrong final soldier state passed')
    returning = [line.replace('sample=1 key=129 combat=00', 'sample=1 key=129 combat=8002') for line in second]
    assert 'return_state=' in compare(read(first), read(returning))
    for sample, label in [('3', 'settled_state'), ('2', 'end_state')]:
        for change in ['combat=01 applied=00', 'combat=00 applied=01', 'combat=01 applied=01']:
            altered = [line.replace('combat=00 applied=00', change) if f'sample={sample} ' in line else line
                       for line in second]
            try:
                compare(read(first), read(altered))
            except ValueError as exc:
                assert label in str(exc)
            else:
                raise AssertionError(f'{label} accepted {change}')
    # A death delivered before a first puppet build needs a positive terminal verdict.
    lost = 'type=4 key=5 seq=5 stamp=1100'
    host_absent = first + [f'FIGHT_EVENT {lost} crc=1']
    absent = second + [f'FIGHT_ADMITTED {lost} crc=1', f'FIGHT_UNRESOLVED {lost} gone=1',
                       f'FIGHT_NEVER_BUILT {lost} crc=1']
    assert 'never_built=1' in compare(read(host_absent), read(absent))
    for bad in (absent[:-1], absent + [common[1]], absent + [absent[-1]],
                [s for s in absent if not s.startswith('FIGHT_ADMITTED type=4')]):
        try:
            compare(read(host_absent), read(bad))
        except ValueError:
            continue
        raise AssertionError('missing admission or conflicting terminal outcome accepted')
    closed, drained = first, second
    assert 'blocked_from_blueprint=1' in compare(read(first), read(second))
    for label, bad_host, bad_client in [
            ('impact_playback', first, [s for s in second if not s.startswith('FIGHT_IMPACT')]),
            ('combat_presentation', first, [s.replace('presentation_frames=0','presentation_frames=8000') for s in second]),
            ('impact_playback', first, [s.replace('FIGHT_IMPACT seq=3 shot=44','FIGHT_IMPACT seq=3') for s in second]),
            ('presentation', first, [s.replace('presentation_ms=.012','presentation_ms=.051') for s in second]),
            ('presentation', first, [s.replace('presentation_frames=9000','') for s in second]),
            ('launch_sounds', first, [s.replace('sounds=1', 'sounds=0') for s in second]),
            ('launch_requested', first, [s.replace('requested=1 created=1 assets=/Game/A', 'requested=0 created=0 assets=-') for s in second]),
            ('launch_by_shot', first, [s.replace('FIGHT_LAUNCH shot=44', 'FIGHT_LAUNCH shot=45') for s in second]),
            ('wire_peak', [s.replace('batch=0','') for s in first], second),
            ('m2', [s.replace('1,' * 20, '0,' * 20) for s in first], second),
            ('unplayed_holds', first, [s for s in second if not s.startswith('FIGHT_HOLD')]),
            ('death_timing', first, [s for s in second if not s.startswith('FIGHT_DEATH_TIMING')]),
            ('watched_s', first, [s for s in second if 'cls=s' not in s or 'key=s0 ' in s]),
            ('fire_through', first, [s for s in second if 'name=fire_through' not in s]),
            ('cease_fire', [s.replace('cease=1','') for s in first], second),
            ('aim_drain', [s.replace('aim_closed=1', 'aim_closed=0') for s in closed], drained),
            ('stalled_states', closed, [s.replace('stalled_states=0', 'stalled_states=1') for s in drained]),
            ('not_drained', [s.replace('waiting=0', 'waiting=1') for s in closed], drained)]:
        try:
            compare(read(bad_host), read(bad_client))
        except ValueError as error:
            assert label in str(error)
        else:
            raise AssertionError(f'{label} passed')
    for fault in ['FIGHT_COUNT name=fire_through delta=1', 'FIGHT_FIRE_THROUGH entry=Fire', 'EVT_OWN_FIRE calls=1',
                  'MAP_IDS_FAILED mismatch', 'EVENT_MODE_FAILED mismatch', 'PAWN_WAIT_TIMEOUT key=3',
                  'FIGHT_UNRESOLVED type=17 gone=0 key=7 stamp=1']:
        try:
            compare(read(first), read(second+[fault]))
        except ValueError:
            continue
        raise AssertionError(fault)
    for bad in ([s for s in second if not s.startswith('FIGHT_BURST_PLAY')],
                [s for s in second if not s.startswith('FIGHT_DEATH_BEGIN')],
                [s.replace('x=25','x=825') for s in second], second + ['FIGHT_LAUNCH shot=45 sounds=1 requested=1 created=1 assets=/Game/A'],
                second + ['FIGHT_HOLD actor=1 key=1'], second + [common[1]], [s for s in second if not s.startswith("STRACK")], [s for s in second if "name=kills" not in s], second + ['EVT_OWN_FIRE calls=1'],
                [s.replace('stamp=5000', 'stamp=65000') for s in second],
                [s.replace('hp=1200', 'hp=1500') for s in second],
                [s.replace('checksum=23', 'checksum=22') for s in second],
                [s.replace('hidden=0', 'hidden=1') for s in second],
                second + ['FIGHT_COUNT name=kills delta=1']):
        try:
            compare(read(first), read(bad))
        except ValueError:
            continue
        raise AssertionError('bad run accepted')
    for field in ('events_ms=.05', 'total_ms=.3'):
        try:
            compare(read([s.replace(field, field.split('=')[0]+'=1') for s in first]), read(second))
        except ValueError as error:
            assert 'combat_cpu' in str(error)
        else:
            raise AssertionError('slow combat accepted')
    sp = read(first + ['FIGHT_SP t=120 storage=0 channel=0'])
    windows = [dict(frames=30, frame_avg=n, gt_avg=n) for n in (10, 11, 12)]
    standalone(sp, windows, windows)
    sp['FIGHT_SP'][0]['storage'] = '8'
    try:
        standalone(sp, windows, windows)
    except ValueError:
        pass
    else:
        raise AssertionError('standalone storage accepted')
    print('ev_fight comparator self-test passed')


def pose_rates(directories):
    """Report raw snapshots without stamp alignment. Dashes mark missing archive coverage."""
    print('run return_n live_applied applied_host settled_n live_applied applied_host end_n live_applied applied_host')
    for directory in directories:
        sides = []
        for name in ('host.log', 'client.log'):
            with (directory / name).open(encoding='utf-8-sig', errors='replace') as stream:
                rows = parse(line for line in stream if 'FIGHT_UNIT ' in line)['FIGHT_UNIT']
            soldiers = [r for r in rows if int(r['key']) & 3 == 1]
            table = {(r['sample'], r['key']): r for r in soldiers}
            if len(table) != len(soldiers):
                raise ValueError(f'{directory}/{name} duplicate soldier sample')
            sides.append(table)
        host, client = sides
        if host.keys() != client.keys():
            raise ValueError(f'{directory} roster difference {host.keys() ^ client.keys()}')
        result = []
        for sample in ('1', '3', '2'):
            keys = [key for key in host if key[0] == sample]
            if not keys:
                result.extend(('-', '-', '-'))
                continue
            result.extend((len(keys), sum(client[k]['combat'] != client[k]['applied'] for k in keys),
                           sum(client[k]['applied'] != host[k]['combat'] for k in keys)))
        print(directory.name, *result)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('directory', nargs='?', type=Path)
    parser.add_argument('--pose-rates', nargs='+', type=Path)
    parser.add_argument('--render-fight', action='store_true')
    parser.add_argument('--loss', action='store_true')
    parser.add_argument('--soldiers', type=int, default=300)
    parser.add_argument('--vehicles', type=int, default=60)
    parser.add_argument('--self-test', action='store_true')
    parser.add_argument('--standalone', nargs=3, type=Path, metavar=('LOG', 'BASELINE_CSV', 'RUN_CSV'))
    args = parser.parse_args()
    if args.self_test:
        self_test()
    elif args.pose_rates:
        pose_rates(args.pose_rates)
    elif args.standalone:
        log, baseline, run = args.standalone
        try:
            rows = parse(log.read_text(encoding='utf-8-sig', errors='replace').splitlines())
            with baseline.open(encoding='utf-8-sig') as first, run.open(encoding='utf-8-sig') as second:
                result = standalone(rows, list(csv.DictReader(first)), list(csv.DictReader(second)))
            print('RTS_NET_SMOKE STATE_CHECK PASS ev_fight_sp', result)
        except (ValueError, KeyError, OSError, ArithmeticError) as error:
            print('RTS_NET_SMOKE STATE_CHECK FAIL ev_fight_sp', error)
            raise SystemExit(1)
    elif args.directory:
        try:
            logs = [parse((args.directory / name).read_text(encoding='utf-8-sig', errors='replace').splitlines())
                    for name in ('host.log', 'client.log')]
            print('RTS_NET_SMOKE STATE_CHECK PASS ev_fight', compare(*logs, args.loss, args.soldiers, args.vehicles, args.render_fight))
        except (ValueError, KeyError, OSError, ArithmeticError) as error:
            print('RTS_NET_SMOKE STATE_CHECK FAIL ev_fight', error)
            raise SystemExit(1)
    else:
        parser.error('directory required')
