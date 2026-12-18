# Copyright (C) Bas Blokzijl - All rights reserved.
"""The checks of the net smoke test on the actors the host makes during a match and the copies the client shows
of them (Docs/Multiplayer/RuntimeActors_ClientCopies_Step4Slice6_Multiplayer.md). Reads the RTACTOR, RTACTORS
and RTDRIVE lines of <output directory>/results.txt (run_net_smoke.ps1 -DriveRuntimeActors), prints one
RTS_NET_SMOKE STATE_CHECK PASS|FAIL line per check and writes the report to compare_runtime_actors.txt.

    python compare_net_smoke_runtime_actors.py <output directory>
    python compare_net_smoke_runtime_actors.py --self-test     judges made-up lines, no run needed"""
import os
import sys
from collections import defaultdict

MARKER = 'RTS_NET_SMOKE '

# state_rtactors_appear. Both sides write an RTACTOR line per actor every second. An actor of the host must be
# in the client's lines, with the same class, this long after the host's first line of it at most: one frame
# until the host reads it, one reliable world message, the class loading in the background on the client (a
# class took 0.1 to 0.4 s when it was loaded on the spot, slice 4) and up to a second until each side's next line.
APPEAR_SECONDS = 5.0
# The place of a copy that stands: the wire has whole centimetres, so anything over a few is a wrong place.
PLACE_LIMIT_CM = 5.0
# state_rtactors_state_follows. The last state the host holds of an actor must be the state the client shows,
# this long after the host's last change of it at most.
STATE_SECONDS = 3.0
# state_rtactors_removed. An actor the host stopped writing lines of (destroyed) has no client line from this
# long after the host's last line.
REMOVED_SECONDS = 4.0
# state_rtactors_bytes. What the host spent on runtime actor records, per second of the run. The drive makes
# under ten actors: more than this means a state is sent over and over.
BYTES_PER_SECOND_LIMIT = 600.0
# Allow the initial class/layout burst and a batch of 200 mines, but catch repeated full layouts.
PEAK_SECOND_LIMIT = 8192
DRIVEN = {'expansion_built_over_time': '1', 'expansion_built_at_once': '1', 'standalone_turret': '2',
          'mine': '5', 'field_construction': '5', 'supply_crate': '6', 'trench': '11',
          'barrier_line': '12', 'parachute_drop': '13'}
NOT_DRIVABLE = {'dig_in_wall', 'team_weapon_dig_in_wall', 'aircraft_wreck', 'glider', 'air_dropped_mine', 'owner_change'}


def parse_fields(text):
    fields = {}
    for token in text.split(' '):
        if '=' in token:
            name, value = token.split('=', 1)
            fields[name] = value
    return fields


def number(fields, name, default=0.0):
    try:
        return float(fields.get(name, default))
    except ValueError:
        return default


def read_results(path):
    sides = {'host': defaultdict(list), 'client': defaultdict(list)}
    with open(path, encoding='utf-8-sig') as handle:
        for raw in handle:
            line = raw.rstrip('\r\n')
            side, _, rest = line.partition(': ')
            if side not in sides or not rest.startswith(MARKER):
                continue
            kind, _, body = rest[len(MARKER):].partition(' ')
            sides[side][kind].append(parse_fields(body))
    return sides


def lines_by_id(lines):
    by_id = defaultdict(list)
    for fields in lines:
        by_id[fields.get('id', '?')].append(fields)
    for entries in by_id.values():
        entries.sort(key=lambda f: number(f, 'lt'))
    return by_id


STATE_FIELDS = ('actor_owner', 'actor_status', 'actor_progress', 'actor_level', 'actor_hidden', 'actor_looks', 'actor_scale')


def state_of(fields):
    return tuple(fields.get(name, '') for name in STATE_FIELDS)


def judge_bytes(host_rows, client_rows, has_actor_lines):
    if len(host_rows) < 2:
        return False, 'the host wrote fewer than two RTACTORS lines'
    # The ledger outlives the connection. Older logs print an empty feed after disconnect.
    counters = ('body_bytes', 'class_records', 'spawned_records', 'state_records', 'removed_records', 'owner_records')
    feed = next((row for row in reversed(host_rows) if row.get('feed_present') == '1'
                 or ('feed_present' not in row and any(number(row, key) for key in counters))), None)
    if feed is None:
        return False, 'no host feed sample with runtime actor records or bytes'
    seconds = number(host_rows[-1], 'lt') - number(host_rows[0], 'lt')
    if seconds <= 0:
        return False, 'host RTACTORS lines do not span a positive interval'
    body_bytes = number(feed, 'body_bytes')
    peak = max(number(row, 'peak_second_bytes') for row in host_rows)
    rate = body_bytes / seconds
    failures = []
    copies = has_actor_lines or any(number(row, key) > 0 for row in client_rows
                                     for key in ('copies', 'spawned', 'removed'))
    if copies and not number(feed, 'spawned_records') > 0:
        failures.append('client copies without host spawned_records')
    if any(number(row, 'removed') > 0 for row in client_rows) and not number(feed, 'removed_records') > 0:
        failures.append('client removals without host removed_records')
    if not body_bytes > 0:
        failures.append('missing or zero body_bytes')
    if not 0 < peak <= PEAK_SECOND_LIMIT:
        failures.append('missing peak or over peak-second budget')
    if not rate <= BYTES_PER_SECOND_LIMIT:
        failures.append('over byte budget')
    counts = ' '.join(f'{key}={feed.get(key, "-")}' for key in (*counters[1:], 'never_told'))
    reads = ' '.join(f'{key}={host_rows[-1].get(key, "-")}' for key in ('reads', 'timed_reads', 'notes'))
    reason = f'failed=[{", ".join(failures)}] ' if failures else ''
    return not failures, (f'{reason}body_bytes={body_bytes:g} over {seconds:.3f} s = {rate:.2f} B/s '
                          f'(limit {BYTES_PER_SECOND_LIMIT:g}) peak_second_bytes={peak:g} (limit {PEAK_SECOND_LIMIT}) {counts} {reads} feed_lt={feed.get("lt")}')


def judge(sides):
    """@return A list of (check name, passed, details) and a list of report lines."""
    report = []
    checks = []
    host = lines_by_id(sides['host']['RTACTOR'])
    client = lines_by_id(sides['client']['RTACTOR'])
    host_end = max((number(f, 'lt') for f in sides['host']['RTACTORS']), default=0.0)
    client_end = max((number(f, 'lt') for f in sides['client']['RTACTORS']), default=0.0)
    end = min(host_end, client_end)
    report.append('== Runtime actors (host id: class, first line, last line / client first line, last line)')

    drive = sides['host']['RTDRIVE']
    skipped = [row.get('what') for row in drive if row.get('step') == 'skipped' and row.get('what') not in NOT_DRIVABLE]
    created = {row.get('what'): row.get('name') for row in drive if row.get('step') == 'created'}
    missing = set(DRIVEN)
    # A kill alone cannot prove that the remnant path works.
    wrecks = {row.get('name') for row in drive if row.get('what') == 'vehicle_remnant' and row.get('step') == 'created'}
    missing.add('vehicle_remnant')
    late, wrong_class, wrong_place, judged, too_young = [], [], [], 0, 0
    worst_place_cm, worst_wait = 0.0, 0.0
    stale, state_judged = [], 0
    not_gone, removed_judged = [], 0
    for actor_id, host_lines in sorted(host.items(), key=lambda item: int(item[0]) if item[0].isdigit() else 0):
        first, last = number(host_lines[0], 'lt'), number(host_lines[-1], 'lt')
        client_lines = client.get(actor_id, [])
        client_first = number(client_lines[0], 'lt') if client_lines else None
        report.append('   %s: %s host %.1f..%.1f client %s' % (
            actor_id, host_lines[0].get('class', '?'), first, last,
            'none' if client_first is None else '%.1f..%.1f' % (client_first, number(client_lines[-1], 'lt'))))
        kind = host_lines[0].get('kind')
        matching = [row for row in client_lines if row.get('kind') == kind and row.get('class') == host_lines[0].get('class')
                    and number(row, 'lt') <= first + APPEAR_SECONDS and all(key in row for key in STATE_FIELDS)]
        if matching and kind == '8' and host_lines[0].get('name') in wrecks and any(row.get('step') == 'killed' and row.get('what') == 'vehicle_to_kill'
                                            and number(row, 'lt') <= first for row in drive):
            missing.discard('vehicle_remnant')
        for step, expected in DRIVEN.items():
            if expected != kind or not created.get(step) or created[step] != host_lines[0].get('name') or not matching:
                continue
            if step == 'standalone_turret' and (host_lines[0].get('actor_owner') != '2'
                                                or not any(row.get('actor_owner') == '2' for row in matching)):
                continue
            missing.discard(step)
        was_removed = last < end - 2.0
        if last - first < APPEAR_SECONDS and was_removed:
            # Gone on the host before it had to be there on the client.
            too_young += 1
        else:
            judged += 1
            if client_first is None or client_first - first > APPEAR_SECONDS:
                late.append(actor_id)
            else:
                worst_wait = max(worst_wait, client_first - first)
                if client_lines[0].get('class') != host_lines[0].get('class'):
                    wrong_class.append(actor_id)
        # Place: each client line against the host line nearest in time.
        for fields in client_lines:
            at = number(fields, 'lt')
            nearest = min(host_lines, key=lambda f: abs(number(f, 'lt') - at))
            if abs(number(nearest, 'lt') - at) > 1.5 or fields.get('actor_hidden') == '1':
                continue
            error = max(abs(number(fields, axis) - number(nearest, axis)) for axis in ('x', 'y', 'z'))
            # The lines of the two sides are up to a second apart: an actor on its way (a falling payload, a
            # wreck that settles) is somewhere else by then, so its place is judged once it stands.
            if nearest.get('moving') == '1' or fields.get('moving') == '1':
                continue
            limit = PLACE_LIMIT_CM
            # Loose pieces of an aircraft wreck (kind 9) lie where they fell on each side; a trench or a line
            # (11, 12) is judged by its pieces, which the state carries.
            if fields.get('kind') == '9':
                continue
            worst_place_cm = max(worst_place_cm, error)
            if error > limit:
                wrong_place.append('%s(%.0fcm at %.1f)' % (actor_id, error, at))
                break
        # During construction the two animations need not be at the same frame. Check against the
        # range on the host over the allowed lag, plus one sample and the deploy animation's 10% lead.
        if kind == '1' and client_lines:
            for row in client_lines:
                at = number(row, 'lt')
                if at < first + STATE_SECONDS or at > last:
                    continue
                nearby = [f for f in host_lines if at - STATE_SECONDS <= number(f, 'lt') <= at + 1.0]
                same_phase = [f for f in nearby if all(f.get(k) == row.get(k) for k in
                                                      ('actor_owner', 'actor_status', 'actor_hidden', 'actor_level'))]
                progress = [number(f, 'actor_progress') for f in same_phase]
                if not progress or not min(progress) - 26 <= number(row, 'actor_progress') <= max(progress) + 26:
                    stale.append(actor_id)
                    break
        # State: the host's last state, and when it first held it.
        if client_lines and (not was_removed or last - first >= STATE_SECONDS):
            if any(not all(key in row for key in STATE_FIELDS) for row in host_lines + client_lines):
                stale.append(actor_id)
            final = state_of(host_lines[-1])
            since = last
            for fields in reversed(host_lines):
                if state_of(fields) != final:
                    break
                since = number(fields, 'lt')
            deadline = since + STATE_SECONDS
            # Sampling slack admits a trailing client row. It cannot extend the host's observed lifetime.
            observed_until = min(end, last)
            window = [f for f in client_lines if since <= number(f, 'lt') <= min(end, last + 1.5)]
            shown = [f for f in window if number(f, 'lt') >= deadline]
            if not shown and deadline > observed_until and window and state_of(window[-1]) == final:
                # The actor or run ended early, but the client already showed the final state.
                shown = window[-1:]
                report.append(f'      id={actor_id} matched before deadline at {number(shown[0], "lt"):.3f}')
            if not shown and deadline > observed_until:
                report.append(f'      id={actor_id} final state unjudged, observations ended before {deadline:.3f}')
            else:
                state_judged += 1
                mismatch = next((f for f in shown if state_of(f) != final), None)
                if not shown or mismatch is not None:
                    stale.append(actor_id)
                    diff = [k for k in STATE_FIELDS if mismatch and mismatch.get(k) != host_lines[-1].get(k)]
                    report.append(f'      id={actor_id} deadline={deadline:.3f} stale={diff or "no sample"}')
        if was_removed:
            removed_judged += 1
            if any(number(f, 'lt') > last + REMOVED_SECONDS for f in client_lines):
                not_gone.append(actor_id)

    passed = not (missing or skipped or late or wrong_class or wrong_place)
    checks.append(('state_rtactors_appear', passed,
                   f'judged={judged} missing={sorted(missing)} skipped={skipped} late_or_missing={late} '
                   f'wrong_class={wrong_class} wrong_place={wrong_place} worst_wait_s={worst_wait:.1f} '
                   f'worst_standing_place_cm={worst_place_cm:.1f} gone_too_soon_to_judge={too_young}'))
    checks.append(('state_rtactors_state_follows', state_judged > 0 and not stale,
                   'judged=%d stale=%s (the host\'s last shown owner, status, progress, level, visibility, scale and meshes must be the client\'s '
                   'within %.0f s)' % (state_judged, stale or 'none', STATE_SECONDS)))

    # Construction seen under way: the expansion that was built over time showed more than one progress value.
    progress_seen = defaultdict(set)
    for actor_id, client_lines in client.items():
        for fields in client_lines:
            if fields.get('kind') == '1' and host.get(actor_id) and host[actor_id][0].get('name') == created.get('expansion_built_over_time'):
                progress_seen[actor_id].add(fields.get('actor_progress'))
    most_steps = max((len(values) for values in progress_seen.values()), default=0)
    checks.append(('state_rtactors_construction_seen', most_steps >= 3,
                   'most_progress_steps_of_one_expansion_copy=%d (need 3: under construction at two points, then built)'
                   % most_steps))

    checks.append(('state_rtactors_removed', removed_judged > 0 and not not_gone,
                   'removed_on_host=%d still_on_client=%s (limit %.0f s after the host\'s last line)'
                   % (removed_judged, not_gone or 'none', REMOVED_SECONDS)))

    extra = sorted(set(client) - set(host))
    checks.append(('state_rtactors_nothing_extra', not extra and bool(client),
                   'client_ids_the_host_never_had=%s client_ids=%d' % (extra or 'none', len(client))))

    last_client = max(sides['client']['RTACTORS'], key=lambda f: number(f, 'lt'), default={})
    refused = sum(int(number(last_client, name)) for name in ('records_refused', 'records_unreadable', 'spawns_given_up'))
    paths = sum(max((number(row, 'paths_refused', 1) for row in side['RTACTORS']), default=1) for side in sides.values())
    probes = [row for row in sides['client']['CHECK'] if 'spawned_by_copy_code' in row]
    violations = max((number(row, 'spawned_by_copy_code', 1) for row in probes + sides['client']['RTACTORS']), default=-1)
    copy_classes = sorted({row.get('class', '?') for row in sides['client']['RTCOPY']})
    checks.append(('state_rtactors_no_copy_gameplay', bool(probes) and violations == 0 and not copy_classes,
                   f'spawned_by_copy_code={violations:g} gate5_samples={len(probes)} classes={copy_classes}'))
    checks.append(('state_rtactors_client_clean', bool(last_client) and refused == 0 and paths == 0,
                   f'paths_refused={paths:g} '
                   'records_refused=%s records_unreadable=%s spawns_given_up=%s copies=%s spawned=%s removed=%s '
                   'removed_before_spawn=%s longest_spawn_wait_ms=%s copies_ticking=%s'
                   % tuple(last_client.get(name, '-') for name in (
                       'records_refused', 'records_unreadable', 'spawns_given_up', 'copies', 'spawned', 'removed',
                       'removed_before_spawn', 'longest_spawn_wait_ms', 'copies_ticking'))))

    host_summaries = sorted(sides['host']['RTACTORS'], key=lambda f: number(f, 'lt'))
    checks.append(('state_rtactors_bytes', *judge_bytes(host_summaries, sides['client']['RTACTORS'], bool(client))))

    report.append('')
    report.append('== What the host drove')
    for fields in sides['host']['RTDRIVE']:
        report.append('   ' + ' '.join('%s=%s' % item for item in fields.items()))
    return checks, report


def write(sides, out):
    checks, report = judge(sides)
    out.extend(report)
    out.append('')
    for name, passed, details in checks:
        out.append('%sSTATE_CHECK %s %s %s' % (MARKER, 'PASS' if passed else 'FAIL', name, details))
    return checks


def self_test():
    """Made-up lines: a mine that arrives, an expansion that is built, a turret that is destroyed."""
    sides = {'host': defaultdict(list), 'client': defaultdict(list)}

    def actor(side, at, actor_id, kind, cls, x, status=0, progress=0, hidden=0):
        sides[side]['RTACTOR'].append(parse_fields(
            'side=%s lt=%.1f id=%d kind=%d class=%s x=%.1f y=0.0 z=0.0 owner=1 status=%d progress=%d level=0 hidden=%d '
            'moving=0 extra_crc=00000000' % (side, at, actor_id, kind, cls, x, status, progress, hidden)))

        row = sides[side]['RTACTOR'][-1]
        row.update(name={1: 'mine', 2: 'expansion_built_over_time', 4: 'standalone_turret'}.get(actor_id, cls),
                   actor_owner='2' if kind == 2 else '1', actor_status=str(status), actor_progress=str(progress),
                   actor_hidden=str(hidden), actor_level='0', actor_looks='abcdef', actor_scale='1000,1000,1000')

    sides['client']['CHECK'].append(dict(spawned_by_copy_code='0'))
    for step in DRIVEN:
        sides['host']['RTDRIVE'].append(dict(step='created', what=step, name=step))
    sides['host']['RTDRIVE'].append(dict(step='created', what='vehicle_remnant', name='wreck'))
    sides['host']['RTDRIVE'].append(dict(step='killed', what='vehicle_to_kill', lt='2'))
    for second in range(0, 30):
        for side, delay in (('host', 0), ('client', 1)):
            at = float(second)
            sides[side]['RTACTORS'].append(parse_fields(
                'side=%s lt=%.1f body_bytes=%d spawned_records=4 removed_records=1 records_refused=0 records_unreadable=0 spawns_given_up=0 paths_refused=0 peak_second_bytes=20 spawned_by_copy_code=0' % (side, at, second * 20)))
            if second >= 2 + delay:
                actor(side, at, 1, 5, 'Mine_C', 100.0)
                for index, (step, kind) in enumerate({**DRIVEN, 'wreck': '8'}.items(), 20):
                    if step not in ('mine', 'expansion_built_over_time', 'standalone_turret'):
                        actor(side, at, index, int(kind), step, 0)
                built = second - 2 - delay
                actor(side, at, 2, 1, 'Pit_C', 900.0, 3 if built < 10 else 4, min(built * 25, 255) if built < 10 else 255)
                actor(side, at, 4, 2, 'Turret_C', 2700.0)
            if 2 + delay <= second < 15 + delay:
                actor(side, at, 3, 2, 'Turret_C', 1800.0)
    checks, _ = judge(sides)
    failed = [name for name, passed, _ in checks if not passed]
    print('self-test, all lines right: %s' % ('ok' if not failed else 'FAILED ' + ','.join(failed)))
    result = 1 if failed else 0
    rows = sides['host']['RTACTORS']
    client_rows = [dict(spawned='4', removed='1')]
    empty = dict(lt='30', body_bytes='0', spawned_records='0', removed_records='0')
    for label, sample, expected in (
            ('legacy disconnect', empty, True),
            ('disconnect', dict(empty, feed_present='0'), True),
            ('empty live feed', dict(empty, feed_present='1'), False),
            ('no spawns', dict(empty, body_bytes='580'), False),
            ('no removals', dict(empty, body_bytes='580', spawned_records='4'), False),
            ('peak', dict(rows[-1], lt='30', peak_second_bytes='9000'), False),
            ('over budget', dict(rows[-1], lt='30', body_bytes='18001'), False)):
        passed, detail = judge_bytes(rows + [sample], client_rows, True)
        if passed != expected:
            print(f'self-test FAILED {label} {detail}')
            result = 1
    # Keep the told fields intact. Only the client actor is wrong.
    from copy import deepcopy
    # Reproduce the loss run. The turret's meshes disappear on both sides, then the turret
    # disappears before another sample can be taken at or beyond the three-second deadline.
    short = deepcopy(sides)
    for side, offset in (('host', 0.0), ('client', 0.192)):
        short[side]['RTACTOR'] = [row for row in short[side]['RTACTOR'] if row['id'] != '3']
        for second in range(6):
            row = next(row for row in sides[side]['RTACTOR'] if row['id'] == '3').copy()
            row.update(lt=str(3 + second + offset), actor_looks='abcdef' if second < 3 else '00000000')
            short[side]['RTACTOR'].append(row)
    for case in ('early match', 'overdue mismatch', 'missing overdue sample'):
        sample = deepcopy(short)
        if case != 'early match':
            sample['host']['RTACTOR'].append(dict(short['host']['RTACTOR'][-1], lt='10'))
        if case == 'overdue mismatch':
            sample['client']['RTACTOR'].append(dict(short['client']['RTACTOR'][-1], lt='9.192', actor_looks='abcdef'))
        checks, report = judge(sample)
        follows = next(ok for name, ok, _ in checks if name == 'state_rtactors_state_follows')
        if follows != (case == 'early match') or (follows and not any('id=3 matched' in line for line in report)):
            print('self-test FAILED', case)
            result = 1
    for label, check in [('owner', 'state_rtactors_state_follows'), ('mesh', 'state_rtactors_state_follows'),
                         ('progress', 'state_rtactors_construction_seen'), ('missing', 'state_rtactors_appear'),
                         ('skipped', 'state_rtactors_appear'), ('path', 'state_rtactors_client_clean'),
                         ('gameplay', 'state_rtactors_no_copy_gameplay'), ('no gate', 'state_rtactors_no_copy_gameplay')]:
        bad = deepcopy(sides)
        if label == 'missing':
            bad['client']['RTACTOR'] = [row for row in bad['client']['RTACTOR'] if row['kind'] != '12']
        elif label == 'skipped':
            bad['host']['RTDRIVE'].append(dict(step='skipped', what='trench'))
        elif label == 'path':
            bad['client']['RTACTORS'][-1]['paths_refused'] = '1'
        elif label == 'gameplay':
            bad['client']['CHECK'][0]['spawned_by_copy_code'] = '1'
        elif label == 'no gate':
            bad['client']['CHECK'].clear()
        else:
            for row in bad['client']['RTACTOR']:
                if row['id'] == '2':
                    row[{'owner': 'actor_owner', 'mesh': 'actor_looks', 'progress': 'actor_progress'}[label]] = '0'
        if dict((name, passed) for name, passed, _ in judge(bad)[0])[check]:
            print('self-test FAILED', label)
            result = 1
    # The same run with the mine's copy 30 cm off, the turret's copy never removed and a copy of nothing.
    for fields in sides['client']['RTACTOR']:
        if fields['id'] == '1':
            fields['x'] = '130.0'
    actor('client', 29.0, 3, 2, 'Turret_C', 1800.0)
    actor('client', 29.0, 9, 5, 'Mine_C', 5.0)
    checks, _ = judge(sides)
    outcome = {name: passed for name, passed, _ in checks}
    expected_fail = ('state_rtactors_appear', 'state_rtactors_removed', 'state_rtactors_nothing_extra')
    wrong = [name for name in expected_fail if outcome.get(name)]
    print('self-test, three faults planted: %s' % ('ok' if not wrong else 'NOT CAUGHT ' + ','.join(wrong)))
    return 1 if wrong else result


def main():
    if '--self-test' in sys.argv:
        return self_test()
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    directory = sys.argv[1]
    sides = read_results(os.path.join(directory, 'results.txt'))
    out = []
    write(sides, out)
    text = '\n'.join(out)
    print(text)
    with open(os.path.join(directory, 'compare_runtime_actors.txt'), 'w', encoding='utf-8') as handle:
        handle.write(text + '\n')
    return 0


if __name__ == '__main__':
    sys.exit(main())
