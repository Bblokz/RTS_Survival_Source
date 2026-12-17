# Compares what the host and the client of a net smoke run logged (run_net_smoke.ps1): which units each side has,
# how far the client's view of a shared unit is from the host's, which actor classes differ and what the client's
# log complained about. Reads <output directory>/results.txt, prints the report and writes it to compare.txt.
# Also judges the three state channel checks, which need the STATE lines of both sides, and prints one
# RTS_NET_SMOKE STATE_CHECK PASS|FAIL line for each (run_net_smoke.ps1 fails the run on a FAIL or a missing line).
# Usage: python compare_net_smoke.py D:\UE5Projects\RTS_Survival\Saved\Multiplayer\<Label>
import math
import os
import sys
from collections import defaultdict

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
STATE_MIN_STAMPS_PER_SECOND = 5.0
# state_ack_round_trip: batches and round trips of the first seconds of the channel are left out. The host sends
# from the moment the client logs in, about a second before the client has begun play in the host's map: those
# first batches are all answered in one burst when it has (s4_slice1: 13 batches, 1267 ms for the first).
STATE_ACK_SKIP_SECONDS = 3.0
STATE_ACK_MIN_SHARE = 0.9
STATE_ACK_MIN_BATCHES = 20
STATE_ROUND_TRIP_LIMIT_MS = 100.0
STATE_CHECK_NAMES = ('state_pawns_arrive', 'state_clock_within_ms', 'state_ack_round_trip')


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


def judge_clock(host_lines, client_lines):
    """The client's estimate of the host clock against the host clock itself."""
    if not host_lines or not client_lines:
        return False, f'no STATE lines with a channel: host {len(host_lines)}, client {len(client_lines)}'
    host_start = number(host_lines[-1], 'host_start')
    stamped = [fields for fields in client_lines if fields.get('has_clock') == '1']
    if host_start <= 0.0 or not stamped:
        return False, f'host_start={host_start:.3f} client_samples_with_clock={len(stamped)}'
    first_time = number(stamped[0], 't')
    errors = []
    for sample in stamped:
        local = number(sample, 'est_local_t')
        if number(sample, 't') < first_time + STATE_CLOCK_SETTLE_SECONDS - STATE_CLOCK_SETTLE_SLACK_SECONDS:
            continue
        errors.append((number(sample, 'est_host_time') - (local - host_start)) * 1000.0)
    seconds = number(client_lines[-1], 't') - number(client_lines[0], 't')
    received = number(client_lines[-1], 'received') - number(client_lines[0], 'received')
    rate = received / seconds if seconds > 0.0 else 0.0
    if len(errors) < STATE_CLOCK_MIN_SAMPLES:
        return False, (f'only {len(errors)} clock samples from {STATE_CLOCK_SETTLE_SECONDS:.0f} s after the first stamp, '
                       f'stamps_per_s={rate:.1f}')
    ahead = max(errors)
    behind = percentile([-error for error in errors], 0.95)
    details = (f'samples={len(errors)} error_ms avg={sum(errors) / len(errors):.1f} min={min(errors):.1f} '
               f'max={ahead:.1f} behind_95%={behind:.1f} stamps_per_s={rate:.1f} (pass = never more than '
               f'{STATE_CLOCK_AHEAD_LIMIT_MS:.0f} ms ahead, 95% within {STATE_CLOCK_BEHIND_LIMIT_MS:.0f} ms behind, '
               f'none more than {STATE_CLOCK_WORST_BEHIND_LIMIT_MS:.0f} ms behind, '
               f'{STATE_MIN_STAMPS_PER_SECOND:.0f} stamps/s or more, judged from {STATE_CLOCK_SETTLE_SECONDS:.0f} s '
               f'after the first stamp; negative = behind the host)')
    passed = (ahead <= STATE_CLOCK_AHEAD_LIMIT_MS and behind <= STATE_CLOCK_BEHIND_LIMIT_MS
              and -min(errors) <= STATE_CLOCK_WORST_BEHIND_LIMIT_MS and rate >= STATE_MIN_STAMPS_PER_SECOND)
    return passed, details


def judge_ack_round_trip(host_lines):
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
    passed = (sent >= STATE_ACK_MIN_BATCHES and share >= STATE_ACK_MIN_SHARE
              and 0.0 <= round_trip < STATE_ROUND_TRIP_LIMIT_MS)
    return passed, details


def write_state_checks(sides, out):
    host_lines, client_lines = state_lines(sides['host']['STATE']), state_lines(sides['client']['STATE'])
    results = (judge_pawns_arrive(host_lines, client_lines), judge_clock(host_lines, client_lines),
               judge_ack_round_trip(host_lines))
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
    write_state_checks(sides, out)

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
