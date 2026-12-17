# Compares what the host and the client of a net smoke run logged (run_net_smoke.ps1): which units each side has,
# how far the client's view of a shared unit is from the host's, which actor classes differ and what the client's
# log complained about. Reads <output directory>/results.txt, prints the report and writes it to compare.txt.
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
