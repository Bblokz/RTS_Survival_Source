"""Analyses one run of run_net_battle_spike.ps1.

    python analyse_net_battle.py <output directory>

Reads host_samples.csv / client_samples.csv (unit positions on both sides, stamped with the same clock because both
processes run on one PC), host_stats.csv / client_stats.csv (one row per second) and the two logs. Prints, per phase:
bandwidth, host frame time, and how far the client's view of each unit is from the host's.
"""
import bisect
import csv
import math
import os
import re
import sys
from collections import Counter, defaultdict

MOVING_SPEED = 20.0  # cm/s; above this the host's unit counts as moving
DELAY_STEPS = [x / 100.0 for x in range(0, 61, 2)]  # candidate view delays in seconds


def read_phases(host_log):
    """Phase markers the host printed: (name, start time)."""
    phases = []
    pattern = re.compile(r'RTS_NETBATTLE host phase name=(\S+) t=([\d.]+) seconds=(\d+)')
    marks = re.compile(r'RTS_NETBATTLE host (listening|client_connected|join_done)\b.* t=([\d.]+)')
    events = {}
    with open(host_log, encoding='utf-8', errors='replace') as handle:
        for line in handle:
            match = pattern.search(line)
            if match:
                phases.append((match.group(1), float(match.group(2)), float(match.group(3))))
            match = marks.search(line)
            if match:
                events[match.group(1)] = (float(match.group(2)), line.strip()[line.find('RTS_NETBATTLE'):])
    return phases, events


def phase_of(phases, t, end_time):
    # A phase lasts its own length; the wait for the client and the join burst lie between two phases.
    for phase_name, start, seconds in phases:
        if start <= t < start + seconds:
            return phase_name
    return None


def read_samples(path):
    """id -> sorted list of (t, x, y, z, yaw, speed, hp, hidden, kind, owner)."""
    tracks = defaultdict(list)
    if not os.path.exists(path):
        return tracks
    with open(path, encoding='utf-8', errors='replace') as handle:
        for row in csv.DictReader(handle):
            try:
                tracks[row['id']].append((float(row['t']), float(row['x']), float(row['y']), float(row['z']),
                                          float(row['yaw']), float(row['speed']), float(row['hp']),
                                          int(row['hidden']), row['kind'], int(row['owner'])))
            except (ValueError, KeyError, TypeError):
                continue  # a row cut off when the process ended
    for track in tracks.values():
        track.sort()
    return tracks


def host_at(track, times, t):
    """Host position and yaw at time t, linear between the two samples around it; None outside the track."""
    index = bisect.bisect_right(times, t)
    if index == 0 or index >= len(track):
        return None
    before, after = track[index - 1], track[index]
    span = after[0] - before[0]
    if span <= 0 or span > 0.5:
        return None
    alpha = (t - before[0]) / span
    yaw_delta = (after[4] - before[4] + 180.0) % 360.0 - 180.0
    return (before[1] + (after[1] - before[1]) * alpha, before[2] + (after[2] - before[2]) * alpha,
            before[3] + (after[3] - before[3]) * alpha, before[4] + yaw_delta * alpha, before[5], before[6])


def percentile(values, share):
    if not values:
        return float('nan')
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(share * len(ordered)))]


def summarise(values):
    if not values:
        return 'n=0'
    return 'n=%d avg=%.1f p50=%.1f p95=%.1f max=%.1f' % (
        len(values), sum(values) / len(values), percentile(values, 0.5), percentile(values, 0.95), max(values))


def view_errors(host_tracks, client_tracks, phases, end_time):
    host_times = {unit_id: [sample[0] for sample in track] for unit_id, track in host_tracks.items()}
    # (phase, kind, moving) -> list of errors in cm, at the same instant.
    same_instant = defaultdict(list)
    yaw_errors = defaultdict(list)
    # (phase, kind) -> delay -> [sum error, count], moving units only: finds the delay that fits best.
    by_delay = defaultdict(lambda: defaultdict(lambda: [0.0, 0]))
    hp_mismatch = Counter()
    hp_compared = Counter()
    hidden_on_client = Counter()
    owner_mismatch = Counter()
    for unit_id, client_track in client_tracks.items():
        host_track = host_tracks.get(unit_id)
        if not host_track:
            continue
        times = host_times[unit_id]
        host_owner = host_track[0][9]
        for sample in client_track:
            t = sample[0]
            phase = phase_of(phases, t, end_time)
            if phase is None:
                continue
            now = host_at(host_track, times, t)
            if now is None:
                continue
            kind = host_track[0][8]
            moving = now[4] > MOVING_SPEED
            error = math.dist((sample[1], sample[2], sample[3]), now[:3])
            same_instant[(phase, kind, moving)].append(error)
            yaw_errors[(phase, kind, moving)].append(abs((sample[4] - now[3] + 180.0) % 360.0 - 180.0))
            hp_compared[(phase, kind)] += 1
            if abs(sample[6] - now[5]) > 0.5:
                hp_mismatch[(phase, kind)] += 1
            if sample[7]:
                hidden_on_client[(phase, kind)] += 1
            if sample[9] != host_owner:
                owner_mismatch[kind] += 1
            if moving:
                for delay in DELAY_STEPS:
                    earlier = host_at(host_track, times, t - delay)
                    if earlier is None:
                        continue
                    cell = by_delay[(phase, kind)][delay]
                    cell[0] += math.dist((sample[1], sample[2], sample[3]), earlier[:3])
                    cell[1] += 1
    return same_instant, yaw_errors, by_delay, hp_mismatch, hp_compared, hidden_on_client, owner_mismatch


def read_stats(path):
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, encoding='utf-8', errors='replace') as handle:
        for row in csv.DictReader(handle):
            try:
                rows.append({key: (value if key == 'phase' else float(value)) for key, value in row.items()})
            except (ValueError, TypeError):
                continue
    return rows


def print_stats(host_rows, phases, end_time):
    print('\n== host per phase (one client) ==')
    print('%-26s %5s %9s %9s %8s %8s %9s %6s %5s %5s %5s %6s %6s' % (
        'phase', 'secs', 'KB/s avg', 'KB/s max', 'frame ms', 'max ms', 'repl ms', 'satur', 'veh', 'sold', 'bld',
        'mov v', 'mov s'))
    by_phase = defaultdict(list)
    for row in host_rows:
        name = row['phase']
        by_phase[name].append(row)
    order = []
    for row in host_rows:
        if row['phase'] not in order:
            order.append(row['phase'])
    seen = set()
    for name in order:
        if name in seen or name not in by_phase:
            continue
        seen.add(name)
        rows = by_phase[name]
        if len(rows) < 2:
            continue
        rates = [(rows[i]['out_total_bytes'] - rows[i - 1]['out_total_bytes']) /
                 max(1e-6, rows[i]['t'] - rows[i - 1]['t']) / 1000.0 for i in range(1, len(rows))]
        average = lambda key: sum(row[key] for row in rows) / len(rows)
        print('%-26s %5.0f %9.1f %9.1f %8.2f %8.1f %9.3f %6.0f %5.0f %5.0f %5.0f %6.0f %6.0f' % (
            name, rows[-1]['t'] - rows[0]['t'], sum(rates) / len(rates), max(rates), average('frame_ms_avg'),
            max(row['frame_ms_max'] for row in rows), average('replicate_ms_avg'),
            sum(row['saturated_frames'] for row in rows), average('vehicles'), average('soldiers'),
            average('buildings'), average('moving_vehicles'), average('moving_soldiers')))


def print_log_errors(path, label):
    if not os.path.exists(path):
        return
    category = re.compile(r'\]\s*(Log\w+): (Error|Warning): (.*)')
    errors = Counter()
    warnings = Counter()
    examples = {}
    with open(path, encoding='utf-8', errors='replace') as handle:
        for line in handle:
            match = category.search(line)
            if not match:
                continue
            # Numbers and instance suffixes removed so repeats of one message group together.
            text = re.sub(r'\d+', '#', match.group(3))[:110]
            key = (match.group(1), text)
            (errors if match.group(2) == 'Error' else warnings)[key] += 1
            examples.setdefault(key, match.group(3)[:200])
    print('\n== %s log: %d error lines in %d kinds, %d warning lines in %d kinds ==' % (
        label, sum(errors.values()), len(errors), sum(warnings.values()), len(warnings)))
    for (log_category, _), count in errors.most_common(25):
        print('  %6d  %-24s %s' % (count, log_category, examples[(log_category, _)]))


def main():
    directory = sys.argv[1]
    host_log = os.path.join(directory, 'host.log')
    phases, events = read_phases(host_log)
    host_rows = read_stats(os.path.join(directory, 'host_stats.csv'))
    client_rows = read_stats(os.path.join(directory, 'client_stats.csv'))
    end_time = host_rows[-1]['t'] if host_rows else 0.0
    for name in ('listening', 'client_connected', 'join_done'):
        if name in events:
            print(events[name][1])
    print_stats(host_rows, phases, end_time)
    if client_rows:
        tracked = [row['vehicles'] + row['soldiers'] + row['buildings'] for row in client_rows]
        print('\nclient: frame ms avg %.2f, replicated units held max %d, last phase field: %s' % (
            sum(row['frame_ms_avg'] * row['frames'] for row in client_rows if row['vehicles'] > 0) / max(1, sum(row['frames'] for row in client_rows if row['vehicles'] > 0)), max(tracked),
            client_rows[-1]['phase']))

    host_tracks = read_samples(os.path.join(directory, 'host_samples.csv'))
    client_tracks = read_samples(os.path.join(directory, 'client_samples.csv'))
    matched = len(set(host_tracks) & set(client_tracks))
    print('\nunits: host %d, client %d, matched by id %d' % (len(host_tracks), len(client_tracks), matched))
    results = view_errors(host_tracks, client_tracks, phases, end_time)
    same_instant, yaw_errors, by_delay, hp_mismatch, hp_compared, hidden_on_client, owner_mismatch = results

    print('\n== client view error at the same instant, cm (position) ==')
    for (phase, kind, moving) in sorted(same_instant, key=lambda key: ([n for n, _, _ in phases].index(key[0]), key[1], key[2])):
        print('%-26s %-9s %-8s %s | yaw deg %s' % (
            phase, kind, 'moving' if moving else 'still', summarise(same_instant[(phase, kind, moving)]),
            summarise(yaw_errors[(phase, kind, moving)])))

    print('\n== moving units: delay that fits best, and the error left after removing it ==')
    for (phase, kind) in sorted(by_delay, key=lambda key: ([n for n, _, _ in phases].index(key[0]), key[1])):
        cells = by_delay[(phase, kind)]
        best_delay, best = min(((delay, cell[0] / cell[1]) for delay, cell in cells.items() if cell[1] > 0),
                               key=lambda item: item[1])
        zero = cells[0.0][0] / max(1, cells[0.0][1])
        print('%-26s %-9s view is %3.0f ms behind; avg error %.1f cm at same instant, %.1f cm after the delay' % (
            phase, kind, best_delay * 1000.0, zero, best))

    print('\n== health shown on the client differs from the host (share of samples) ==')
    for key in sorted(hp_compared, key=lambda key: ([n for n, _, _ in phases].index(key[0]), key[1])):
        print('%-26s %-9s %5.1f%% of %d   hidden on client %5.1f%%' % (
            key[0], key[1], 100.0 * hp_mismatch[key] / hp_compared[key], hp_compared[key],
            100.0 * hidden_on_client[key] / hp_compared[key]))
    if owner_mismatch:
        print('owner differs on client (samples per kind):', dict(owner_mismatch))

    print_log_errors(host_log, 'host')
    print_log_errors(os.path.join(directory, 'client.log'), 'client')


if __name__ == '__main__':
    main()
