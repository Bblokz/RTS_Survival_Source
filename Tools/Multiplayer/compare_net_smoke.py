# Compares what the host and the client of a net smoke run logged (run_net_smoke.ps1): which units each side has,
# how far the client's view of a shared unit is from the host's, which actor classes differ and what the client's
# log complained about. Reads <output directory>/results.txt, prints the report and writes it to compare.txt.
# Also judges the three state channel checks, which need the STATE lines of both sides, and prints one
# RTS_NET_SMOKE STATE_CHECK PASS|FAIL line for each (run_net_smoke.ps1 fails the run on a FAIL or a missing line).
# compare_net_smoke_squads.py and compare_net_smoke_runtime.py add the checks of the squad drive and of what
# appears and disappears during the match.
# Usage: python compare_net_smoke.py D:\UE5Projects\RTS_Survival\Saved\Multiplayer\<Label>
import bisect
import math
import os
import sys
from collections import defaultdict

import compare_net_smoke_runtime
import compare_net_smoke_scale
import compare_net_smoke_squads

MARKER = 'RTS_NET_SMOKE '
KINDS = ['vehicle', 'building', 'aircraft', 'soldier', 'squad', 'bxp', 'other']
# A client sample is compared with the host sample closest in time, when one lies within this many seconds.
PAIR_WINDOW_SECONDS = 0.75
HEALTH_TOLERANCE = 0.5
LIST_LIMIT = 25

# State channel checks (Docs/Multiplayer/NetStateChannel_Clock_Acks_Step4Slice1_Multiplayer.md).
# state_pawns_arrive: looks at the client's samples of its last seconds.
STATE_PAWN_WINDOW_SECONDS = 10.0
# state_clock_within_ms: the client's host clock is judged from this long after its first stamp. Each line holds
# the clock as it stood at the time of the line (est_local_t is the line's own t), not at the arrival of a batch.
# Both processes read the same clock of one PC, so the error is exact. The estimate may lag by the travel time of
# the fastest stamp (rest of the host's frame + the client's frame + 1 ms of stamp rounding) and may never lead.
# Measured on loopback (runs s4_slice1, s4_slice1b): -2.2 to -1.2 ms; the limits leave room for a slow host
# frame, not for a wrong clock. The worst-sample limit is what catches a clock that starts late and slews in:
# such a run had -65.5 ms one second after the first stamp, which the 95% limit alone lets through.
STATE_CLOCK_SETTLE_SECONDS = 1.0
# The lines are a second apart, give or take a frame: the line one second after the first stamped one must not
# drop out of the judged stretch over a few milliseconds.
STATE_CLOCK_SETTLE_SLACK_SECONDS = 0.1
STATE_CLOCK_BEHIND_LIMIT_MS = 20.0
STATE_CLOCK_WORST_BEHIND_LIMIT_MS = 50.0
STATE_CLOCK_AHEAD_LIMIT_MS = 2.0
STATE_CLOCK_MIN_SAMPLES = 5
# The client writes a STATE line every second. A line that comes later than this after its second is the first
# line after a client frame at least that long (the engine spawning replicated actors with their classes, run
# s4_slice3f: 1.38 s): the stamps of that frame were all read late, the clock is behind for that one line and
# right again at the next. Such a sample is left out and counted; more of them than the limit fail the check.
STATE_LINE_INTERVAL_SECONDS = 1.0
STATE_CLOCK_LONG_FRAME_SECONDS = 0.25
STATE_CLOCK_MAX_SKIPPED = 2
# That allowance is only for a run in which classes are loaded on the spot: one started with -NoAsyncClassLoad
# (the client's WORLD line says class loads were switched off and the engine's background loading too), or a
# run from before the WORLD line. Every other run has no client frame that long and may skip none.
STATE_CLOCK_MAX_SKIPPED_NORMAL = 0
STATE_MIN_STAMPS_PER_SECOND = 5.0
# state_ack_round_trip: batches and round trips of the first seconds of the channel are left out. The host sends
# from the moment the client logs in, about a second before the client has begun play in the host's map: those
# first batches are all answered in one burst when it has (s4_slice1: 13 batches, 1267 ms for the first).
STATE_ACK_SKIP_SECONDS = 3.0
STATE_ACK_MIN_SHARE = 0.9
STATE_ACK_MIN_BATCHES = 20
STATE_ROUND_TRIP_LIMIT_MS = 100.0
# A run with packet emulation (-PktLag= and its kin; compare_net_smoke_scale.read_emulation) is judged against
# bounds moved by what the emulation does, each named in the check's line. A run without is judged as before.
# Lag: the client cannot tell the way of a packet from its clock, so its estimate of the host clock is behind by
# the lag of the host's packets, and it draws that much later; the round trip grows by the lag of both ways.
# Loss: a lost batch is never acknowledged and its stamp never arrives.
# Lag that varies: the client's render delay follows it up to this (FRTSNetRenderDelayRule::MaxDelaySeconds).
RENDER_DELAY_ADAPTIVE_MAX_MS = 300.0
STATE_CHECK_NAMES = ('state_pawns_arrive', 'state_clock_within_ms', 'state_ack_round_trip', 'state_wire_matches')
# The vehicle drive (-NetSmokeDriveVehicles on the host): vehicles spawned while the match runs, driven up and
# down lanes. Both sides log TRACK lines ten times a second; the checks below are only made when the host
# logged DRIVE lines.
DRIVE_CHECK_NAMES = ('state_runtime_vehicles_arrive', 'state_vehicle_position_cm', 'state_movement_bytes',
                     'state_no_engine_movement', 'state_render_delay_ms')
# Made only when the host parked a vehicle for the attach case (not with -NetSmokeNoAttachCase).
DETACH_CHECK_NAME = 'state_detach_reaches_client'
# A spawned vehicle must show in the client's TRACK lines this soon after the host spawned it.
DRIVE_ARRIVE_SECONDS = 5.0
# The engine's default cull distance of a pawn. One vehicle at least must stand further from the joined player's
# view: without one, relevancy by distance alone would have brought every vehicle to the client.
DRIVE_CULL_DISTANCE_CM = 15000.0
# Nothing is judged this long after a vehicle's spawn: its chassis settles and its first prediction arrives.
DRIVE_SETTLE_SECONDS = 5.0
# "Moving": the host's vehicle is faster than this at both track points around the compared moment.
DRIVE_MOVING_SPEED = 50.0
# Host track points further apart than this are not interpolated between (10 per second are logged).
DRIVE_MAX_TRACK_GAP_SECONDS = 0.35
# The send rule lets the client's drawing drift 20 cm (3 degrees) before it corrects; on top come the wire
# grid (1 cm), the clock estimate (a few ms at 6 m/s is a few cm), the straight line between two host track
# points and the blend into a correction. 50 cm and 5 degrees leave about as much room again as the tolerance.
DRIVE_POSITION_P95_CM = 50.0
DRIVE_YAW_P95_DEGREES = 5.0
DRIVE_MIN_SAMPLES = 100
DRIVE_MIN_SAMPLES_PER_VEHICLE = 20
# What a moving vehicle costs is the product of three things, reported apart (move_entry_model.py):
# - bytes per entry: 24 for the two keyframes of a drive behind a one-byte id, 25 behind a two-byte id, 14 or 15
#   for the one keyframe of a stop. More on average means predictions of three or four keyframes went out.
# - entries per second a vehicle moves: the replay of recorded drives gave 2.3 to 2.6; the first two-process run
#   3.5. The MOVEWHY line says which rule sent them.
# - entries per batch: every batch costs 9 header bytes, so few vehicles pay about 8 bytes more per entry.
# At the replay's rate that is 75 to 84 bytes a second with these headers, at the first run's rate 114.
# Protocol 6 writes the second keyframe against the first: 20 to 22 bytes behind a one-byte id, 25 at most.
DRIVE_ENTRY_BYTES_EXPECTED = 21.0
DRIVE_ENTRY_BYTES_LIMIT = 26.0
DRIVE_ENTRIES_PER_SECOND_EXPECTED = '2.3-2.6'
DRIVE_ENTRIES_PER_SECOND_LIMIT = 4.5
DRIVE_BYTES_EXPECTED = '75-84'
DRIVE_BYTES_LIMIT = 150.0
BATCH_HEADER_BYTES = 9
# The client draws 100 ms behind its estimate of the host's time; the estimate may run 20 ms behind, and a TRACK
# line is written up to a frame after the draw it reports. Outside 80 to 200 ms the delay is not the one the
# keyframes were sent for: units would be drawn past their last keyframe, or needlessly late.
RENDER_DELAY_MIN_MS = 80.0
RENDER_DELAY_MAX_MS = 200.0
RENDER_DELAY_SETTLE_SECONDS = 2.0
# The attach case: the engine carries the vehicle while it hangs on another and for a second after; this long
# after the host took it off, the client must draw it from keyframes again, loose, where the host has it.
DETACH_SETTLE_SECONDS = 3.0
DETACH_ATTACH_GRACE_SECONDS = 2.0
DETACH_MIN_ROWS = 10
DETACH_POSITION_LIMIT_CM = 60.0
DRIVE_MIN_MOVING_UNIT_SECONDS = 10.0
DRIVE_MIN_ROWS = 50
DRIVE_MIN_DRAWN_SHARE = 0.98


def parse_fields(text):
    fields = {}
    for token in text.split(' '):
        if '=' in token:
            name, value = token.split('=', 1)
            fields[name] = value
    return fields


def read_results(path):
    sides = {'host': defaultdict(list), 'client': defaultdict(list)}
    with open(path, encoding='utf-8-sig') as handle:
        for raw in handle:
            line = raw.rstrip('\r\n')
            side, _, rest = line.partition(': ')
            if side not in sides or not rest.startswith(MARKER):
                continue
            kind, _, body = rest[len(MARKER):].partition(' ')
            sides[side][kind].append(body)
    return sides


def number(fields, name, default=0.0):
    try:
        return float(fields.get(name, default))
    except ValueError:
        return default


def percentile(values, share):
    if not values:
        return 0.0
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(math.ceil(share * len(ordered))) - 1)]


def yaw_difference(left, right):
    return abs((left - right + 180.0) % 360.0 - 180.0)


def units_by_key(lines):
    by_key = defaultdict(list)
    for body in lines:
        fields = parse_fields(body)
        if 'key' in fields:
            by_key[fields['key']].append(fields)
    return by_key


def last_digest_fields(lines):
    return parse_fields(lines[-1]) if lines else {}


def counts_of_last_digest(count_lines):
    """Owner -> kind -> units, from the COUNT lines of the last digest."""
    parsed = [parse_fields(body) for body in count_lines]
    if not parsed:
        return {}
    last_index = max(int(number(fields, 'i')) for fields in parsed)
    return {int(number(fields, 'owner')): {kind: int(number(fields, kind)) for kind in KINDS}
            for fields in parsed if int(number(fields, 'i')) == last_index}


def compare_units(host_units, client_units, out):
    host_keys, client_keys = set(host_units), set(client_units)
    shared = sorted(host_keys & client_keys)
    host_only = sorted(host_keys - client_keys)
    client_only = sorted(client_keys - host_keys)
    out.append('== Sampled units by key (M: map actor by name, N: replicated actor by net id)')
    out.append(f'   on both sides: {len(shared)}   host only: {len(host_only)}   client only: {len(client_only)}')
    for title, keys, units in (('host only', host_only, host_units), ('client only', client_only, client_units)):
        for key in keys[:LIST_LIMIT]:
            fields = units[key][-1]
            out.append(f'   {title}: {key} class={fields.get("class")} kind={fields.get("kind")} '
                       f'owner={fields.get("owner")} origin={fields.get("origin")}')
        if len(keys) > LIST_LIMIT:
            out.append(f'   {title}: ... and {len(keys) - LIST_LIMIT} more')

    per_kind = defaultdict(lambda: defaultdict(list))
    per_unit_error = []
    origins = defaultdict(int)
    for key in shared:
        host_samples = sorted(host_units[key], key=lambda fields: number(fields, 't'))
        errors = []
        for sample in client_units[key]:
            time = number(sample, 't')
            nearest = min(host_samples, key=lambda fields: abs(number(fields, 't') - time))
            if abs(number(nearest, 't') - time) > PAIR_WINDOW_SECONDS:
                continue
            distance = math.dist([number(sample, axis) for axis in 'xyz'], [number(nearest, axis) for axis in 'xyz'])
            stats = per_kind[sample.get('kind', '?')]
            stats['distance'].append(distance)
            stats['yaw'].append(yaw_difference(number(sample, 'yaw'), number(nearest, 'yaw')))
            stats['health'].append(abs(number(sample, 'hp') - number(nearest, 'hp')) > HEALTH_TOLERANCE)
            stats['alive'].append(sample.get('alive') != nearest.get('alive'))
            stats['hidden'].append(sample.get('hidden') != nearest.get('hidden'))
            stats['owner'].append(sample.get('owner') != nearest.get('owner'))
            errors.append(distance)
        last = client_units[key][-1]
        origins[last.get('origin', '?')] += 1
        if errors:
            per_unit_error.append((sum(errors) / len(errors), max(errors), key, last.get('class'), last.get('origin')))

    out.append('')
    out.append('== Client view of the shared units against the host (samples paired by time)')
    out.append('   client origin of the shared units: ' + (', '.join(
        f'{name}={count}' for name, count in sorted(origins.items())) or 'none'))
    out.append('   "map" = the client simulates its own copy of a map actor; "replicated" = the host drives it')
    out.append(f'   {"kind":<10}{"samples":>8}{"pos avg cm":>12}{"pos 95%":>10}{"pos max":>10}{"yaw avg":>9}'
               f'{"hp differs":>12}{"alive differs":>15}{"hidden differs":>16}{"owner differs":>15}')
    for kind in sorted(per_kind):
        stats = per_kind[kind]
        samples = len(stats['distance'])

        def share(name):
            return f'{100.0 * sum(stats[name]) / samples:.1f}%'

        out.append(f'   {kind:<10}{samples:>8}{sum(stats["distance"]) / samples:>12.1f}'
                   f'{percentile(stats["distance"], 0.95):>10.1f}{max(stats["distance"]):>10.1f}'
                   f'{sum(stats["yaw"]) / samples:>9.1f}{share("health"):>12}{share("alive"):>15}'
                   f'{share("hidden"):>16}{share("owner"):>15}')
    if not per_kind:
        out.append('   no unit was sampled on both sides at the same time')
    for average, worst, key, class_name, origin in sorted(per_unit_error, reverse=True)[:10]:
        out.append(f'   furthest off: {key} class={class_name} origin={origin} avg={average:.0f} cm max={worst:.0f} cm')


def compare_squad_soldiers(host_units, client_units, out):
    """Soldiers each side's squad controller holds, per squad key, from the last sample of each."""
    def squads(units):
        return {key: samples[-1] for key, samples in units.items() if samples[-1].get('kind') == 'squad'}

    host, client = squads(host_units), squads(client_units)
    out.append('')
    out.append('== Soldiers per squad in the last sample (host / client); "-" = that side has no such squad')
    if not host and not client:
        out.append('   no squad was sampled')
        return
    out.append(f'   {"squad key":<48}{"class":<40}{"owner":>6}{"host":>6}{"client":>8}')
    host_total = client_total = differing = 0
    for key in sorted(set(host) | set(client)):
        fields = host.get(key) or client.get(key)
        host_count = int(number(host[key], 'soldiers', -1)) if key in host else None
        client_count = int(number(client[key], 'soldiers', -1)) if key in client else None
        host_total += max(0, host_count or 0)
        client_total += max(0, client_count or 0)
        differs = host_count != client_count
        differing += differs
        out.append(f'   {key[:47]:<48}{str(fields.get("class"))[:39]:<40}{fields.get("owner", "?"):>6}'
                   f'{"-" if host_count is None else host_count:>6}{"-" if client_count is None else client_count:>8}'
                   + (' *' if differs else ''))
    out.append(f'   total soldiers held by sampled squads: host {host_total}, client {client_total}; '
               f'squads that differ: {differing} of {len(set(host) | set(client))}')
    out.append('   target: the client spawns no soldiers of its own; its squads show the soldiers the host sends')


def compare_counts(host_counts, client_counts, out):
    out.append('')
    out.append('== Units per owner in the last digest (host / client)')
    out.append('   ' + f'{"owner":<7}' + ''.join(f'{kind:>13}' for kind in KINDS))
    for owner in sorted(set(host_counts) | set(client_counts)):
        cells = []
        for kind in KINDS:
            host_value = host_counts.get(owner, {}).get(kind, 0)
            client_value = client_counts.get(owner, {}).get(kind, 0)
            cells.append(f'{f"{host_value}/{client_value}":>12}' + (' ' if host_value == client_value else '*'))
        out.append(f'   {owner:<7}' + ''.join(cells))
    out.append('   * = differs')


def compare_classes(host_lines, client_lines, out):
    host = {fields['class']: fields for fields in map(parse_fields, host_lines) if 'class' in fields}
    client = {fields['class']: fields for fields in map(parse_fields, client_lines) if 'class' in fields}
    rows = []
    for name in set(host) | set(client):
        host_total = int(number(host.get(name, {}), 'total'))
        client_fields = client.get(name, {})
        client_total = int(number(client_fields, 'total'))
        client_local = int(number(client_fields, 'local'))
        if host_total != client_total or client_local > 0:
            rows.append((abs(host_total - client_total), name, host_total, client_total,
                         int(number(client_fields, 'map')), int(number(client_fields, 'replicated')), client_local))
    out.append('')
    out.append('== Actor classes that differ, or that the client spawned by itself (at the end of the run)')
    out.append(f'   classes on host: {len(host)}   on client: {len(client)}   listed: {len(rows)}')
    out.append(f'   {"class":<56}{"host":>6}{"client":>8}{"c.map":>7}{"c.repl":>8}{"c.local":>9}')
    for _, name, host_total, client_total, client_map, client_replicated, client_local in sorted(
            rows, key=lambda row: (-row[0], row[1]))[:60]:
        out.append(f'   {name[:55]:<56}{host_total:>6}{client_total:>8}{client_map:>7}{client_replicated:>8}'
                   f'{client_local:>9}')
    if len(rows) > 60:
        out.append(f'   ... and {len(rows) - 60} more')


def write_log_counts(sides, directory, out):
    out.append('')
    out.append('== Errors and warnings per log category (host / client)')
    host = {fields['category']: fields for fields in map(parse_fields, sides['host']['LOG']) if 'category' in fields}
    client = {fields['category']: fields for fields in map(parse_fields, sides['client']['LOG']) if 'category' in fields}
    names = sorted(set(host) | set(client), key=lambda name: -int(number(client.get(name, {}), 'errors')))
    for name in names[:25]:
        out.append(f'   {name:<34} errors {int(number(host.get(name, {}), "errors")):>6} / '
                   f'{int(number(client.get(name, {}), "errors")):>6}   warnings '
                   f'{int(number(host.get(name, {}), "warnings")):>6} / '
                   f'{int(number(client.get(name, {}), "warnings")):>6}')
    errors_file = os.path.join(directory, 'errors_client.txt')
    if os.path.exists(errors_file):
        with open(errors_file, encoding='utf-8-sig') as handle:
            kinds = [line.rstrip('\r\n') for line in handle if line.strip()]
        out.append(f'   client error kinds: {len(kinds)} (errors_client.txt), most frequent:')
        for line in kinds[:15]:
            out.append('   ' + line[:170])


def state_lines(lines):
    """The STATE lines of one side that have a state channel, in the order they were logged."""
    return [fields for fields in map(parse_fields, lines) if fields.get('channel') == '1']


def judge_pawns_arrive(host_lines, client_lines):
    """The client holds an open actor channel for as many vehicle and aircraft pawns as the host replicates.
    Soldiers are not counted: they do not reach a client as replicated actors."""
    if not host_lines or not client_lines:
        return False, f'no STATE lines with a channel: host {len(host_lines)}, client {len(client_lines)}'
    last_time = number(client_lines[-1], 't')
    pairs = []
    for sample in client_lines:
        time = number(sample, 't')
        if time < last_time - STATE_PAWN_WINDOW_SECONDS:
            continue
        nearest = min(host_lines, key=lambda fields: abs(number(fields, 't') - time))
        if abs(number(nearest, 't') - time) <= PAIR_WINDOW_SECONDS:
            pairs.append((int(number(nearest, 'unit_pawns_replicating')), int(number(sample, 'unit_pawns_with_channel'))))
    if not pairs:
        return False, 'no client sample of the last seconds has a host sample close in time'
    equal = sum(1 for host_count, client_count in pairs if host_count == client_count)
    host_last, client_last = pairs[-1]
    details = (f'host_replicating={host_last} client_with_channel={client_last} equal_samples={equal} '
               f'of={len(pairs)} (last {STATE_PAWN_WINDOW_SECONDS:.0f} s; pass = equal in half or more, host > 0)')
    if max(host_count for host_count, _ in pairs) <= 0:
        return False, 'the host replicates no vehicle or aircraft pawn: nothing could arrive; ' + details
    return 2 * equal >= len(pairs), details


def allowed_clock_skips(client_world_lines):
    """How many clock samples a run may skip, from the client's last WORLD line."""
    if not client_world_lines:
        return STATE_CLOCK_MAX_SKIPPED
    world = parse_fields(client_world_lines[-1])
    # A line from before engine_background_load was written is of a run whose only switch was -NoAsyncClassLoad.
    loads_on_the_spot = number(world, 'loads_switched_off') > 0 and number(world, 'engine_background_load') == 0
    return STATE_CLOCK_MAX_SKIPPED if loads_on_the_spot else STATE_CLOCK_MAX_SKIPPED_NORMAL


def judge_clock(host_lines, client_lines, max_skipped=STATE_CLOCK_MAX_SKIPPED, emulation=None):
    """The client's estimate of the host clock against the host clock itself."""
    if not host_lines or not client_lines:
        return False, f'no STATE lines with a channel: host {len(host_lines)}, client {len(client_lines)}'
    host_start = number(host_lines[-1], 'host_start')
    stamped = [fields for fields in client_lines if fields.get('has_clock') == '1']
    if host_start <= 0.0 or not stamped:
        return False, f'host_start={host_start:.3f} client_samples_with_clock={len(stamped)}'
    first_time = number(stamped[0], 't')
    errors, skipped = [], []
    line_time_before = {id(line): number(before, 't') for before, line in zip(client_lines, client_lines[1:])}
    for sample in stamped:
        local = number(sample, 'est_local_t')
        if number(sample, 't') < first_time + STATE_CLOCK_SETTLE_SECONDS - STATE_CLOCK_SETTLE_SLACK_SECONDS:
            continue
        error = (number(sample, 'est_host_time') - (local - host_start)) * 1000.0
        late = number(sample, 't') - line_time_before.get(id(sample), number(sample, 't')) - STATE_LINE_INTERVAL_SECONDS
        if late > STATE_CLOCK_LONG_FRAME_SECONDS:
            skipped.append(f'{error:.1f}ms@{number(sample, "t"):.1f}:line_late={late:.2f}s')
            continue
        errors.append(error)
    seconds = number(client_lines[-1], 't') - number(client_lines[0], 't')
    received = number(client_lines[-1], 'received') - number(client_lines[0], 'received')
    rate = received / seconds if seconds > 0.0 else 0.0
    loss, _, lag = emulation.host_to_client() if emulation else (0, 0, 0)
    min_rate = STATE_MIN_STAMPS_PER_SECOND * (1.0 - loss / 100.0)
    if len(errors) < STATE_CLOCK_MIN_SAMPLES:
        return False, (f'only {len(errors)} clock samples from {STATE_CLOCK_SETTLE_SECONDS:.0f} s after the first stamp, '
                       f'stamps_per_s={rate:.1f}')
    ahead = max(errors)
    behind = percentile([-error for error in errors], 0.95)
    details = (f'samples={len(errors)} error_ms avg={sum(errors) / len(errors):.1f} min={min(errors):.1f} '
               f'max={ahead:.1f} behind_95%={behind:.1f} stamps_per_s={rate:.1f} skipped={len(skipped)} '
               f'[{" ".join(skipped) or "none"}] (pass = never more than '
               f'{STATE_CLOCK_AHEAD_LIMIT_MS:.0f} ms ahead, 95% within {STATE_CLOCK_BEHIND_LIMIT_MS:.0f} ms behind, '
               f'none more than {STATE_CLOCK_WORST_BEHIND_LIMIT_MS:.0f} ms behind, '
               f'{STATE_MIN_STAMPS_PER_SECOND:.0f} stamps/s or more, judged from {STATE_CLOCK_SETTLE_SECONDS:.0f} s '
               f'after the first stamp; negative = behind the host; skipped = samples whose STATE line came more than '
               f'{STATE_CLOCK_LONG_FRAME_SECONDS:.2f} s late, the first line after a client frame that long: not '
               f'judged, at most {max_skipped} of them: {STATE_CLOCK_MAX_SKIPPED} in a run that loads classes on '
               f'the spot (-NoAsyncClassLoad) or has no client WORLD line, else {STATE_CLOCK_MAX_SKIPPED_NORMAL})')
    if emulation:
        details += (f' [{emulation.describe()}: the host\'s packets are up to {lag} ms late and {loss}% lost, so both '
                    f'behind limits are {lag} ms wider and {min_rate:.2f} stamps/s are enough]')
    passed = (len(skipped) <= max_skipped and ahead <= STATE_CLOCK_AHEAD_LIMIT_MS
              and behind <= STATE_CLOCK_BEHIND_LIMIT_MS + lag
              and -min(errors) <= STATE_CLOCK_WORST_BEHIND_LIMIT_MS + lag and rate >= min_rate)
    return passed, details


def judge_ack_round_trip(host_lines, emulation=None):
    """The host saw the acknowledgement of nearly every batch whose fate is known."""
    if not host_lines:
        return False, 'no host STATE line with a channel'
    first_time = number(host_lines[0], 't')
    later = [fields for fields in host_lines if number(fields, 't') >= first_time + STATE_ACK_SKIP_SECONDS]
    if len(later) < 2:
        return False, f'the host channel lived less than {STATE_ACK_SKIP_SECONDS:.0f} s past its first line'
    base, last = later[0], later[-1]
    sent = int(number(last, 'settled_sent') - number(base, 'settled_sent'))
    acked = int(number(last, 'settled_acked') - number(base, 'settled_acked'))
    share = acked / sent if sent > 0 else 0.0
    # The mean of the judged stretch, from the cumulative sum and count; -1 when no round trip fell into it.
    round_trips = number(last, 'rtt_count') - number(base, 'rtt_count')
    round_trip = (number(last, 'rtt_sum_ms') - number(base, 'rtt_sum_ms')) / round_trips if round_trips > 0 else -1.0
    if 'rtt_count' not in last:
        # A run from before the sum and count were logged: only the mean since the channel's start is known.
        round_trips, round_trip = number(last, 'acks_received'), number(last, 'rtt_avg_ms')
    details = (f'batches={sent} acked={acked} share={100.0 * share:.1f}% rtt_avg_ms={round_trip:.1f} '
               f'round_trips={int(round_trips)} since_channel_start:rtt_avg_ms={number(last, "rtt_avg_ms"):.1f},'
               f'rtt_max_ms={number(last, "rtt_max_ms"):.1f} held_not_ready={last.get("held_not_ready")} '
               f'held_over_budget={last.get("held_over_budget")} saturated_frames={last.get("saturated_frames")} '
               f'net_speed={last.get("net_speed")} (pass = {STATE_ACK_MIN_BATCHES} batches or more, '
               f'{100.0 * STATE_ACK_MIN_SHARE:.0f}% acked, average round trip under {STATE_ROUND_TRIP_LIMIT_MS:.0f} ms, '
               f'all three without the first {STATE_ACK_SKIP_SECONDS:.0f} s of the channel)')
    loss, _, lag = emulation.host_to_client() if emulation else (0, 0, 0)
    back_loss, _, back_lag = emulation.client_to_host() if emulation else (0, 0, 0)
    if emulation:
        # A lost acknowledgement costs nothing: each repeats the 64 batches before it. A lost batch is lost.
        details += (f' [{emulation.describe()}: {loss}% of the batches are lost on the way out, so '
                    f'{100.0 * STATE_ACK_MIN_SHARE - loss:.0f}% acked is enough; the round trip may be '
                    f'{lag + back_lag} ms longer (lag out up to {lag} ms, back up to {back_lag} ms; '
                    f'{back_loss}% of the acknowledgements lost, each covered by the next)]')
    passed = (sent >= STATE_ACK_MIN_BATCHES and share >= STATE_ACK_MIN_SHARE - loss / 100.0
              and 0.0 <= round_trip < STATE_ROUND_TRIP_LIMIT_MS + lag + back_lag)
    return passed, details


def drive_lines(lines, kind):
    """The DRIVE lines of one kind (the first word of the line), as fields."""
    return [parse_fields(body) for body in lines if body.split(' ', 1)[0] == kind]


def tracks_by_key(lines, side):
    by_key = defaultdict(list)
    for fields in map(parse_fields, lines):
        if fields.get('side') == side and 'key' in fields:
            by_key[fields['key']].append(fields)
    return by_key


def judge_vehicles_arrive(spawned, client_tracks):
    """Every vehicle the host spawned during the match shows on the client soon after, also one beyond the
    cull distance."""
    if not spawned:
        return False, 'the host logged no spawned vehicle'
    late, parts, far_arrived = [], [], 0
    for vehicle in spawned:
        key, spawn_time = vehicle.get('key', 'N:0'), number(vehicle, 'lt')
        rows = client_tracks.get(key, [])
        delay = number(rows[0], 'lt') - spawn_time if rows else -1.0
        arrived = key != 'N:0' and bool(rows) and delay <= DRIVE_ARRIVE_SECONDS
        is_far = number(vehicle, 'view_dist', -1.0) > DRIVE_CULL_DISTANCE_CM
        far_arrived += 1 if arrived and is_far else 0
        if not arrived:
            late.append(key)
        parts.append(f'{key}:{vehicle.get("class")}:p{vehicle.get("owner")}:{vehicle.get("lane")}:'
                     f'view={number(vehicle, "view_dist", -1.0):.0f}cm:'
                     + (f'after={delay:.1f}s' if rows else 'never'))
    details = (f'spawned={len(spawned)} arrived={len(spawned) - len(late)} beyond_cull_distance_arrived={far_arrived} '
               f'[{" ".join(parts)}] (pass = every vehicle the host spawned during the match is in the client\'s '
               f'TRACK lines within {DRIVE_ARRIVE_SECONDS:.0f} s, one of them at least further than '
               f'{DRIVE_CULL_DISTANCE_CM:.0f} cm from the joined player\'s view)')
    return not late and far_arrived > 0, details


def host_track_at(track, times, time):
    """The host's vehicle at a host time, on the straight line between the two track points around it; None when
    the track has no two points close around that time."""
    index = bisect.bisect_right(times, time)
    if index <= 0 or index >= len(track):
        return None
    before, after = track[index - 1], track[index]
    span = times[index] - times[index - 1]
    if span <= 0.0 or span > DRIVE_MAX_TRACK_GAP_SECONDS:
        return None
    share = (time - times[index - 1]) / span
    position = [number(before, axis) + (number(after, axis) - number(before, axis)) * share for axis in 'xyz']
    turn = (number(after, 'yaw') - number(before, 'yaw') + 180.0) % 360.0 - 180.0
    return position, number(before, 'yaw') + turn * share, min(number(before, 'spd'), number(after, 'spd'))


def lane_of(spawned, key):
    return next((vehicle.get('lane') for vehicle in spawned if vehicle.get('key') == key), None)


def judged_client_rows(spawned, client_tracks):
    """Per spawned vehicle its client TRACK lines from the settle time on."""
    rows_by_key = {}
    for vehicle in spawned:
        start = number(vehicle, 'lt') + DRIVE_SETTLE_SECONDS
        rows_by_key[vehicle.get('key')] = [row for row in client_tracks.get(vehicle.get('key'), [])
                                           if number(row, 'lt') >= start]
    return rows_by_key


def judge_vehicle_position(spawned, host_tracks, client_tracks):
    """Where the client draws a moving vehicle against where the host had it at the host time the client drew."""
    if not spawned:
        return False, 'the host logged no spawned vehicle'
    all_errors, all_yaw_errors, parts, starved = [], [], [], []
    for key, rows in judged_client_rows(spawned, client_tracks).items():
        if lane_of(spawned, key) == 'carried':
            # Carried by the engine for a while and then set down: state_detach_reaches_client judges it.
            continue
        track = sorted(host_tracks.get(key, []), key=lambda fields: number(fields, 't'))
        times = [number(fields, 't') for fields in track]
        errors, yaw_errors = [], []
        for row in rows:
            if row.get('driven') != '1' or row.get('has_t') != '1':
                continue
            host = host_track_at(track, times, number(row, 't'))
            if host is None or host[2] <= DRIVE_MOVING_SPEED:
                continue
            errors.append(math.dist(host[0], [number(row, axis) for axis in 'xyz']))
            yaw_errors.append(yaw_difference(host[1], number(row, 'yaw')))
        lane = next(vehicle.get('lane') for vehicle in spawned if vehicle.get('key') == key)
        if lane in ('near', 'far') and len(errors) < DRIVE_MIN_SAMPLES_PER_VEHICLE:
            starved.append(key)
        all_errors += errors
        all_yaw_errors += yaw_errors
        parts.append(f'{key}:{lane}:n={len(errors)}:p95={percentile(errors, 0.95):.1f}cm:max={max(errors, default=0.0):.1f}cm:'
                     f'yaw_p95={percentile(yaw_errors, 0.95):.1f}')
    position_p95, yaw_p95 = percentile(all_errors, 0.95), percentile(all_yaw_errors, 0.95)
    details = (f'samples={len(all_errors)} p50={percentile(all_errors, 0.5):.1f}cm p95={position_p95:.1f}cm '
               f'max={max(all_errors, default=0.0):.1f}cm yaw_p95={yaw_p95:.1f}deg '
               f'yaw_max={max(all_yaw_errors, default=0.0):.1f}deg too_few_samples={",".join(starved) or "none"} '
               f'[{" ".join(parts)}] (the host track, straight between its 10 points a second, at the host time the '
               f'client drew for, while the host\'s vehicle is faster than {DRIVE_MOVING_SPEED:.0f} cm/s and from '
               f'{DRIVE_SETTLE_SECONDS:.0f} s after its spawn; pass = p95 <= {DRIVE_POSITION_P95_CM:.0f} cm and yaw p95 <= '
               f'{DRIVE_YAW_P95_DEGREES:.0f} deg over {DRIVE_MIN_SAMPLES} samples or more, '
               f'{DRIVE_MIN_SAMPLES_PER_VEHICLE} or more of every vehicle on a lane)')
    passed = (len(all_errors) >= DRIVE_MIN_SAMPLES and not starved and position_p95 <= DRIVE_POSITION_P95_CM
              and yaw_p95 <= DRIVE_YAW_P95_DEGREES)
    return passed, details


def judge_movement_bytes(host_move_lines):
    """What the host's movement batches cost per second a vehicle moved, and the three things it is made of."""
    if len(host_move_lines) < 2:
        return False, 'fewer than two host MOVE lines'
    base, last = host_move_lines[0], host_move_lines[-1]

    def grown(name):
        return number(last, name) - number(base, name)

    sent_bytes, moving, entries, batches = grown('move_bytes'), grown('moving_unit_s'), grown('move_entries'), grown('move_batches')
    rate = sent_bytes / moving if moving > 0.0 else -1.0
    entry_bytes = grown('entry_bytes') / entries if entries > 0.0 else -1.0
    entries_per_second = entries / moving if moving > 0.0 else -1.0
    entries_per_batch = entries / batches if batches > 0.0 else -1.0
    header_share = BATCH_HEADER_BYTES * batches / sent_bytes if sent_bytes > 0.0 else 0.0
    details = (f'bytes_per_moving_vehicle_second={rate:.1f} expected_about={DRIVE_BYTES_EXPECTED} '
               f'bytes_per_entry={entry_bytes:.1f} expected_about={DRIVE_ENTRY_BYTES_EXPECTED:.0f} '
               f'entries_per_moving_vehicle_second={entries_per_second:.2f} expected_about={DRIVE_ENTRIES_PER_SECOND_EXPECTED} '
               f'entries_per_batch={entries_per_batch:.2f} header_share={100.0 * header_share:.0f}% '
               f'move_bytes={sent_bytes:.0f} moving_vehicle_seconds={moving:.1f} entries={entries:.0f} '
               f'batches={batches:.0f} resends={last.get("resends")} '
               f'passes_cut_short={last.get("passes_cut_short")} outside_box={last.get("outside_box")} '
               f'measured_velocity={last.get("measured_velocity")} teleports={last.get("teleports")} '
               f'(payload bytes of the movement batches with their {BATCH_HEADER_BYTES}-byte headers, standing vehicles '
               f'included, the engine\'s own bytes around each batch not; pass = {DRIVE_MIN_MOVING_UNIT_SECONDS:.0f} '
               f'vehicle seconds of movement or more, at {DRIVE_BYTES_LIMIT:.0f} bytes each or fewer, '
               f'{DRIVE_ENTRY_BYTES_LIMIT:.0f} bytes or fewer per entry and {DRIVE_ENTRIES_PER_SECOND_LIMIT:.1f} entries or '
               f'fewer per moving vehicle second; the MOVEWHY line says which rule sent the entries)')
    passed = (moving >= DRIVE_MIN_MOVING_UNIT_SECONDS and 0.0 <= rate <= DRIVE_BYTES_LIMIT
              and 0.0 <= entry_bytes <= DRIVE_ENTRY_BYTES_LIMIT
              and 0.0 <= entries_per_second <= DRIVE_ENTRIES_PER_SECOND_LIMIT)
    return passed, details


def judge_no_engine_movement(spawned, host_tracks, client_tracks):
    """The spawned vehicles are moved by the keyframes alone: the engine's movement replication is off on both
    sides, no chassis simulates on the client, and the client draws them from their timelines."""
    spawned = [vehicle for vehicle in spawned if vehicle.get('lane') != 'carried']
    if not spawned:
        return False, 'the host logged no spawned vehicle'
    rows = [row for rows_of_key in judged_client_rows(spawned, client_tracks).values() for row in rows_of_key
            if row.get('attached') != '1']
    engine_moved = sum(1 for row in rows if row.get('repl_move') == '1')
    simulating = sum(1 for row in rows if row.get('phys') == '1')
    drawn = sum(1 for row in rows if row.get('driven') == '1')
    host_rows = [row for vehicle in spawned for row in host_tracks.get(vehicle.get('key'), [])
                 if row.get('attached') != '1']
    host_engine_moved = sum(1 for row in host_rows if row.get('repl_move') == '1')
    share = drawn / len(rows) if rows else 0.0
    details = (f'client_rows={len(rows)} engine_moved={engine_moved} simulating_physics={simulating} '
               f'drawn_from_keyframes={100.0 * share:.1f}% host_rows={len(host_rows)} '
               f'host_engine_moved={host_engine_moved} (TRACK lines of the spawned vehicles that are not attached, '
               f'without the vehicle of the attach case, '
               f'the client\'s from {DRIVE_SETTLE_SECONDS:.0f} s after the spawn; pass = {DRIVE_MIN_ROWS} client lines '
               f'or more, none with movement replication on or a simulating chassis, '
               f'{100.0 * DRIVE_MIN_DRAWN_SHARE:.0f}% or more drawn from keyframes, no host line with movement '
               f'replication on)')
    passed = (len(rows) >= DRIVE_MIN_ROWS and engine_moved == 0 and simulating == 0 and host_engine_moved == 0
              and share >= DRIVE_MIN_DRAWN_SHARE)
    return passed, details


def judge_render_delay(host_state_lines, client_track_lines, emulation=None):
    """How far behind the host's clock the client draws: its local time, on the host's time base, less the host
    time it drew for. Both processes run on one PC, so their local clocks are the same clock."""
    if not host_state_lines:
        return False, 'no host STATE line with a channel'
    host_start = number(host_state_lines[-1], 'host_start')
    draws = sorted({(number(row, 'lt'), number(row, 't')) for row in map(parse_fields, client_track_lines)
                    if row.get('side') == 'client' and row.get('has_t') == '1'})
    if not draws:
        return False, 'no client TRACK line with a render time'
    first = draws[0][0] + RENDER_DELAY_SETTLE_SECONDS
    delays = [(local - host_start - host_time) * 1000.0 for local, host_time in draws if local >= first]
    if len(delays) < DRIVE_MIN_ROWS:
        return False, f'draws={len(delays)} (fewer than {DRIVE_MIN_ROWS} after the settle time)'
    _, least_lag, lag = emulation.host_to_client() if emulation else (0, 0, 0)
    # A steady lag shifts the whole window; a lag that varies also lets the client raise its delay.
    delay_max = RENDER_DELAY_MAX_MS + lag + (RENDER_DELAY_ADAPTIVE_MAX_MS - 100.0 if lag > least_lag else 0.0)
    delay_min = RENDER_DELAY_MIN_MS + least_lag
    outside = sum(1 for delay in delays if not delay_min <= delay <= delay_max)
    details = (f'draws={len(delays)} delay_ms min={min(delays):.1f} p50={percentile(delays, 0.5):.1f} '
               f'p95={percentile(delays, 0.95):.1f} max={max(delays):.1f} outside={outside} '
               f'(client local time - host clock start - host time drawn for, per client frame with TRACK lines, from '
               f'{RENDER_DELAY_SETTLE_SECONDS:.0f} s after the first; same-PC only; pass = every one within '
               f'{RENDER_DELAY_MIN_MS:.0f} to {RENDER_DELAY_MAX_MS:.0f} ms)')
    if emulation:
        details += (f' [{emulation.describe()}: the host\'s packets are {least_lag} to {lag} ms late, so the window is '
                    f'{delay_min:.0f} to {delay_max:.0f} ms]')
    return outside == 0, details


def judge_detach(drive, host_tracks, client_tracks):
    """The vehicle the host hung on another one and took off again: the client saw it attached, and afterwards
    draws it from keyframes again, loose, where the host has it."""
    attaches, detaches = drive_lines(drive, 'attach'), drive_lines(drive, 'detach')
    if not attaches or not detaches:
        failed = drive_lines(drive, 'attach_failed')
        return False, (f'attach_lines={len(attaches)} detach_lines={len(detaches)} attach_failed={len(failed)} '
                       f'(the host did not both attach and detach the parked vehicle; the run may be too short: '
                       f'the detach comes about 20 s after the drive starts)')
    key = attaches[0].get('key')
    attach_time, detach_time = number(attaches[0], 'lt'), number(detaches[0], 'lt')
    rows = client_tracks.get(key, [])
    during = [row for row in rows if attach_time + DETACH_ATTACH_GRACE_SECONDS <= number(row, 'lt') <= detach_time]
    seen_attached = sum(1 for row in during if row.get('attached') == '1')
    host_during = [row for row in host_tracks.get(key, []) if attach_time < number(row, 'lt') < detach_time]
    host_engine_moved = sum(1 for row in host_during if row.get('repl_move') == '1' and row.get('attached') == '1')
    after = [row for row in rows if number(row, 'lt') >= detach_time + DETACH_SETTLE_SECONDS]
    still_attached = sum(1 for row in after if row.get('attached') == '1')
    engine_moved = sum(1 for row in after if row.get('repl_move') == '1')
    not_drawn = sum(1 for row in after if row.get('driven') != '1')
    loose_after = next((number(row, 'lt') - detach_time for row in rows
                        if number(row, 'lt') >= detach_time and row.get('attached') != '1'), -1.0)
    drawn_after = next((number(row, 'lt') - detach_time for row in rows
                        if number(row, 'lt') >= detach_time and row.get('attached') != '1'
                        and row.get('driven') == '1'), -1.0)
    track = sorted(host_tracks.get(key, []), key=lambda fields: number(fields, 't'))
    times = [number(fields, 't') for fields in track]
    errors = []
    for row in after:
        host = host_track_at(track, times, number(row, 't')) if row.get('has_t') == '1' else None
        if host is not None:
            errors.append(math.dist(host[0], [number(row, axis) for axis in 'xyz']))
    worst = max(errors, default=-1.0)
    details = (f'key={key} attached_for={detach_time - attach_time:.1f}s client_rows_while_attached={len(during)} '
               f'seen_attached={seen_attached} host_rows_attached_and_engine_moved={host_engine_moved} of={len(host_during)} '
               f'client_loose_after={loose_after:.2f}s client_drawn_from_keyframes_after={drawn_after:.2f}s '
               f'rows_after={len(after)} still_attached={still_attached} engine_moved={engine_moved} '
               f'not_drawn={not_drawn} position_samples={len(errors)} position_max={worst:.1f}cm '
               f'(pass = the client had the vehicle attached in half or more of its lines from '
               f'{DETACH_ATTACH_GRACE_SECONDS:.0f} s after the attach, the host carried it by the engine\'s movement '
               f'replication meanwhile, and from {DETACH_SETTLE_SECONDS:.0f} s after the detach {DETACH_MIN_ROWS} client '
               f'lines or more, all loose, without movement replication, drawn from keyframes and within '
               f'{DETACH_POSITION_LIMIT_CM:.0f} cm of the host\'s vehicle)')
    passed = (bool(during) and seen_attached * 2 >= len(during) and bool(host_during)
              and host_engine_moved == len(host_during)
              and len(after) >= DETACH_MIN_ROWS and still_attached == 0 and engine_moved == 0 and not_drawn == 0
              and len(errors) >= DETACH_MIN_ROWS and worst <= DETACH_POSITION_LIMIT_CM)
    return passed, details


DRIVE_SITE_CHECK_NAME = 'state_drive_site'
# The middle of the host's screen may lie this far from the site in any of the samples the host takes each
# second for as long as a drive runs.
DRIVE_SITE_CAMERA_LIMIT_CM = 1500.0
# The drive puts the camera pawn back when the game moved it. With the edge scroll switched off nothing should
# move it; more put-backs than this means the game and the drive fight over the camera, and the host's view
# was off the site for a frame each time.
DRIVE_SITE_MAX_PUT_BACKS = 5
# What the checks that need the host's view say when this check failed.
DRIVE_SITE_FAIL_REASON = 'host camera was not on the site'


def judge_drive_site(lines):
    """The DRIVESITE lines of the host: the drives stand on a site out of reach of hostile units (the drive's
    own started line carries the distance), and the host's camera went there and stayed: judged on the worst
    of the samples taken each second, and on how often the drive had to put the camera back."""
    events = {}
    for body in lines:
        word, _, rest = body.partition(' ')
        events.setdefault(word, []).append(parse_fields(rest))
    failed = events.get('failed', []) + events.get('host_camera_failed', [])
    placed, samples = events.get('host_camera_placed', []), events.get('host_camera', [])
    chosen, stays = events.get('chosen', []), events.get('host_camera_stays', [])
    put_back_lines = events.get('host_camera_put_back', [])
    # The samples carry the running count; the put-back lines themselves stop after the first few.
    put_backs = max([int(number(row, 'put_back', 0.0)) for row in samples] + [len(put_back_lines)])
    no_ground = [row for row in samples if row.get('has_ground') != '1']
    offsets = [number(row, 'off_cm', -1.0) for row in samples if row.get('has_ground') == '1']
    worst = max(samples, key=lambda row: number(row, 'off_cm', -1.0) if row.get('has_ground') == '1' else 1.0e12,
                default=None)
    reasons = [f'FAILED reason={row.get("reason")}' for row in failed]
    if not stays:
        if not placed:
            reasons.append('no camera was placed')
        elif not samples:
            reasons.append('no host_camera sample')
        if no_ground:
            reasons.append(f'{len(no_ground)} of {len(samples)} samples had no ground under the middle of the screen '
                           f'(first at lt={no_ground[0].get("lt")}, camera={no_ground[0].get("camera")})')
        if offsets and max(offsets) > DRIVE_SITE_CAMERA_LIMIT_CM:
            over = sum(1 for value in offsets if value > DRIVE_SITE_CAMERA_LIMIT_CM)
            reasons.append(f'{over} of {len(samples)} samples lay over {DRIVE_SITE_CAMERA_LIMIT_CM:.0f} cm from the site')
        if put_backs > DRIVE_SITE_MAX_PUT_BACKS:
            reasons.append(f'the game moved the camera off the site {put_backs} times (allowed '
                           f'{DRIVE_SITE_MAX_PUT_BACKS}): the drive and the game fight over the camera')
    details = ' | '.join(
        [f'site anchor={row.get("anchor")} hostile_cm={row.get("hostile_cm")} safe_cm={row.get("safe_cm")} '
         f'spots={row.get("spots")}/{row.get("of")} safe_sites={row.get("safe_sites")} of {row.get("sites_of_map")}'
         for row in chosen]
        + [f'camera of drive {row.get("drive")} put on {row.get("ground")}, moved {row.get("moved_cm")} cm'
           for row in placed]
        + ([f'{len(samples)} samples of the middle of the host\'s screen, worst at lt={worst.get("lt")}: '
            f'looks_at={worst.get("looks_at")} has_ground={worst.get("has_ground")} off_cm={worst.get("off_cm")}, '
            f'camera put back {put_backs} times'] if worst is not None else [])
        + [f'put back {row.get("n")} at lt={row.get("lt")} ({row.get("why")}): the pawn stood at {row.get("pawn_moved_to")}, '
           f'{row.get("off_cm")} cm off, edge_scroll_was_off={row.get("edge_scroll_was_off")} '
           f'mouse={row.get("mouse")}' for row in put_back_lines[:3]]
        + ['the host\'s camera was left where the game put it (-NetSmokeScaleHostCameraStays)' for _ in stays])
    if reasons:
        details = f'{DRIVE_SITE_FAIL_REASON if not failed else "the drive found no site"}: ' + '; '.join(reasons) + ' | ' + details
    details += (f' (pass = no failure, the camera was placed, every sample taken each second of the drives has the '
                f'middle of the host\'s screen within {DRIVE_SITE_CAMERA_LIMIT_CM:.0f} cm of the site and the camera '
                f'was put back at most {DRIVE_SITE_MAX_PUT_BACKS} times; a site is only looked for further than '
                f'safe_cm from every hostile unit that can fight)')
    return not reasons, details


def write_drive_site_check(sides, out):
    """Returns whether the host's view can be trusted by the checks that need it: True without a drive."""
    lines = sides['host']['DRIVESITE']
    if not lines:
        return True
    out.append('')
    out.append('== Drive site (where the drives stand and where the host looks; chosen over the whole map)')
    shown = {False: 0, True: 0}
    for body in lines:
        # One sample a second for the whole run: the first three on the site and the first forty off it are written.
        if body.startswith('host_camera '):
            row = parse_fields(body.partition(' ')[2])
            is_off = row.get('has_ground') != '1' or number(row, 'off_cm', -1.0) > DRIVE_SITE_CAMERA_LIMIT_CM
            shown[is_off] += 1
            if shown[is_off] > (40 if is_off else 3):
                continue
        out.append(f'   host: DRIVESITE {body}')
    passed, details = judge_drive_site(lines)
    out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {DRIVE_SITE_CHECK_NAME} {details}')
    return passed


def write_drive_checks(sides, out, emulation=None):
    drive = sides['host']['DRIVE']
    out.append('')
    if not drive:
        out.append('== Vehicle drive checks: not judged (the host ran without -NetSmokeDriveVehicles)')
        return
    out.append('== Vehicle drive checks (vehicles spawned during the match, moved on the client by keyframes)')
    for body in drive:
        if body.split(' ', 1)[0] != 'order':
            out.append(f'   host: DRIVE {body}')
    spawned = drive_lines(drive, 'spawned')
    host_tracks = tracks_by_key(sides['host']['TRACK'], 'host')
    client_tracks = tracks_by_key(sides['client']['TRACK'], 'client')
    host_move_lines = list(map(parse_fields, sides['host']['MOVE']))
    for body in sides['host']['MOVE'][-1:] + sides['client']['MOVE'][-1:]:
        out.append(f'   last MOVE {body}')
    for body in sides['host']['MOVEWHY'][-1:]:
        out.append(f'   last MOVEWHY {body}')
    out.append(f'   orders: {len(drive_lines(drive, "order"))}, TRACK lines: host {len(sides["host"]["TRACK"])}, '
               f'client {len(sides["client"]["TRACK"])}')
    results = (judge_vehicles_arrive(spawned, client_tracks),
               judge_vehicle_position(spawned, host_tracks, client_tracks),
               judge_movement_bytes(host_move_lines),
               judge_no_engine_movement(spawned, host_tracks, client_tracks),
               judge_render_delay(state_lines(sides['host']['STATE']), sides['client']['TRACK'], emulation))
    for name, (passed, details) in zip(DRIVE_CHECK_NAMES, results):
        out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {name} {details}')
    has_attach_case = (any(vehicle.get('lane') == 'carried' for vehicle in spawned)
                       or bool(drive_lines(drive, 'attach')) or bool(drive_lines(drive, 'attach_failed')))
    if not has_attach_case:
        out.append(f'   {DETACH_CHECK_NAME}: not judged (the host parked no vehicle for the attach case)')
        return
    passed, details = judge_detach(drive, host_tracks, client_tracks)
    out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {DETACH_CHECK_NAME} {details}')


def judge_wire_matches(host_lines, client_lines):
    """Neither side says the client cannot read the host's state stream (another protocol version or no
    position grid; wire_mismatch= in the STATE lines). Logs of a build without the field pass."""
    host_flags = [int(number(fields, 'wire_mismatch')) for fields in host_lines if 'wire_mismatch' in fields]
    client_flags = [int(number(fields, 'wire_mismatch')) for fields in client_lines if 'wire_mismatch' in fields]
    if not host_flags and not client_flags:
        return True, 'no wire_mismatch field in the STATE lines (a build before the field)'
    unread = max((int(number(fields, 'unread_for_wire')) for fields in client_lines), default=0)
    details = (f'host_lines_with_mismatch={sum(host_flags)} of={len(host_flags)} '
               f'client_lines_with_mismatch={sum(client_flags)} of={len(client_flags)} client_unread_for_wire={unread}')
    return sum(host_flags) == 0 and sum(client_flags) == 0, details


def write_state_checks(sides, out, emulation=None):
    host_lines, client_lines = state_lines(sides['host']['STATE']), state_lines(sides['client']['STATE'])
    results = (judge_pawns_arrive(host_lines, client_lines), judge_clock(host_lines, client_lines, allowed_clock_skips(sides['client']['WORLD']), emulation),
               judge_ack_round_trip(host_lines, emulation), judge_wire_matches(host_lines, client_lines))
    out.append('')
    out.append('== State channel checks (host batches with clock stamp and acknowledgements; vehicle and aircraft pawns arriving)')
    out.append(f'   STATE lines with a channel: host {len(host_lines)} of {len(sides["host"]["STATE"])}, '
               f'client {len(client_lines)} of {len(sides["client"]["STATE"])}')
    for name, (passed, details) in zip(STATE_CHECK_NAMES, results):
        out.append(f'{MARKER}STATE_CHECK {"PASS" if passed else "FAIL"} {name} {details}')


def main():
    if len(sys.argv) != 2:
        print(__doc__ or 'usage: compare_net_smoke.py <output directory>')
        return 2
    directory = sys.argv[1]
    sides = read_results(os.path.join(directory, 'results.txt'))
    out = []
    out.append('== Result lines')
    for side in ('host', 'client'):
        for body in sides[side]['RESULT'] or ['(no RESULT line)']:
            out.append(f'   {side}: RESULT {body}')
    for side in ('host', 'client'):
        for kind in ('CHECK', 'NOTE'):
            for body in sides[side][kind]:
                out.append(f'   {side}: {kind} {body}')

    host_digest = last_digest_fields(sides['host']['DIGEST'])
    client_digest = last_digest_fields(sides['client']['DIGEST'])
    out.append('')
    out.append('== Last digest (host / client)')
    for name in ('actors', 'pawns', 'possessed_pawns', 'ai_controllers', 'nav', 'units', 'units_map',
                 'units_replicated', 'units_local', 'units_with_controller', 'sampled', 'truncated',
                 'map_units_moved', 'weapons', 'shots', 'net_bytes', 'channels'):
        out.append(f'   {name:<24}{host_digest.get(name, "-"):>12} / {client_digest.get(name, "-"):>12}')
    out.append(f'   digests logged: host {len(sides["host"]["DIGEST"])}, client {len(sides["client"]["DIGEST"])}')

    compare_counts(counts_of_last_digest(sides['host']['COUNT']), counts_of_last_digest(sides['client']['COUNT']), out)
    out.append('')
    host_units, client_units = units_by_key(sides['host']['UNIT']), units_by_key(sides['client']['UNIT'])
    compare_units(host_units, client_units, out)
    compare_squad_soldiers(host_units, client_units, out)
    compare_classes(sides['host']['CLASS'], sides['client']['CLASS'], out)
    write_log_counts(sides, directory, out)
    emulation = compare_net_smoke_scale.read_emulation(directory)
    write_state_checks(sides, out, emulation)
    is_host_camera_on_site = write_drive_site_check(sides, out)
    write_drive_checks(sides, out, emulation)
    compare_net_smoke_squads.write_squad_checks(
        sides, out, None if is_host_camera_on_site else DRIVE_SITE_FAIL_REASON)
    compare_net_smoke_runtime.write_runtime_checks(sides, out, directory)
    compare_net_smoke_scale.write_scale_checks(sides, out, directory)

    out.append('')
    out.append('== Where the numbers have to go')
    out.append('   client units_map -> 0 and units_local -> 0 (every unit the client shows is driven by the host),')
    out.append('   client units_replicated -> host units, "host only" and "client only" keys -> 0,')
    out.append('   hp / alive / owner "differs" -> 0%, position error small, client errors and ensures -> 0.')

    text = '\n'.join(out)
    print(text)
    with open(os.path.join(directory, 'compare.txt'), 'w', encoding='utf-8') as handle:
        handle.write(text + '\n')
    return 0


if __name__ == '__main__':
    sys.exit(main())
