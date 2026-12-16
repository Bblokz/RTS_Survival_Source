"""Compares single-player baseline recordings made by run_sp_baseline.ps1.

usage: python compare_sp_baseline.py <baseline label dir> [<candidate label dir>] [--tolerance 5] [--warmup 3]

With one directory it prints that label's numbers and the spread between its runs (the noise band).
With two it prints a verdict per scenario:
  performance: FAIL when the candidate's median run is slower than the slowest baseline run by more than the
               tolerance (percent); WARN when it is slower than the slowest baseline run at all.
  behaviour:   FAIL on a driver RESULT that turned FAIL, a world that was not standalone, a mission the baseline
               always reached and the candidate never did, an activity that fell to zero, or an error kind the
               baseline never logged. WARN when an activity count left the range half..double of the baseline.
Exit code 1 when any scenario fails.
"""
import csv
import glob
import os
import re
import statistics
import sys

PERF = [('gt_p50', 'game thread p50 ms'), ('gt_p95', 'game thread p95 ms'), ('gt_p99', 'game thread p99 ms'),
        ('frame_p50', 'frame p50 ms'), ('frame_p95', 'frame p95 ms'), ('rt_p50', 'render thread p50 ms'),
        ('gpu_p50', 'GPU p50 ms')]
ACTIVITY = ['spawned_p1', 'spawned_p2', 'destroyed_p1', 'destroyed_p2', 'shots']
PEAKS = ['pawns_p1', 'pawns_p2', 'soldiers_p1', 'soldiers_p2', 'structures_p1', 'structures_p2', 'active_missions']
RESULT_PATTERN = re.compile(r'(RTS_SPB|RTS_SOAK|RTS_MAP_SMOKE_TEST|RTS_MCA) RESULT (PASS|FAIL)')
ERROR_PATTERN = re.compile(r'\]Log(\w+): Error: (.*)')


def normalise_error(category, text):
    """One error kind per message shape: instance numbers and coordinates do not make a new kind."""
    text = re.sub(r'_C_\d+', '_C_N', text)
    text = re.sub(r'-?\d+(\.\d+)?', 'N', text)
    return '%s: %s' % (category, text.strip()[:140])


def read_run(run_dir):
    run = {'dir': run_dir, 'windows': [], 'results': {}, 'errors': {}, 'missions': set(), 'profile': {}}
    windows_file = os.path.join(run_dir, 'sp_baseline_windows.csv')
    if os.path.exists(windows_file):
        with open(windows_file, newline='') as handle:
            for row in csv.DictReader(handle):
                try:
                    run['windows'].append({key: float(value) for key, value in row.items()})
                except (TypeError, ValueError):
                    continue
    missions_file = os.path.join(run_dir, 'sp_baseline_missions.txt')
    if os.path.exists(missions_file):
        with open(missions_file) as handle:
            run['missions'] = {line.strip() for line in handle if line.strip()}
    log_file = os.path.join(run_dir, 'game.log')
    if os.path.exists(log_file):
        with open(log_file, encoding='utf-8', errors='replace') as handle:
            for line in handle:
                match = RESULT_PATTERN.search(line)
                if match:
                    run['results'][match.group(1)] = match.group(2)
                match = ERROR_PATTERN.search(line)
                if match:
                    kind = normalise_error(match.group(1), match.group(2))
                    run['errors'][kind] = run['errors'].get(kind, 0) + 1
    profile_file = os.path.join(run_dir, 'sp_baseline_profile.csv')
    if os.path.exists(profile_file):
        run['profile'] = read_profile(profile_file)
    return run


def read_profile(profile_file):
    """Average milliseconds per frame of every exclusive game-thread category of the CSV profiler."""
    sums, frames = {}, 0
    with open(profile_file, newline='', encoding='utf-8', errors='replace') as handle:
        reader = csv.reader(handle)
        header = next(reader, [])
        wanted = [(index, name) for index, name in enumerate(header) if name.startswith('Exclusive/GameThread/')]
        for row in reader:
            if len(row) < len(header) - 2:
                continue
            try:
                values = [(name, float(row[index] or 0)) for index, name in wanted]
            except ValueError:
                continue
            frames += 1
            for name, value in values:
                sums[name] = sums.get(name, 0.0) + value
    return {name.replace('Exclusive/GameThread/', ''): total / frames for name, total in sums.items()} if frames else {}


def run_metrics(run, warmup):
    windows = [w for w in run['windows'] if w['window'] >= warmup and w['frames'] > 0]
    metrics = {}
    if not windows:
        return metrics
    for key, _ in PERF:
        metrics[key] = statistics.median(w[key] for w in windows)
    frames = sum(w['frames'] for w in windows)
    metrics['gt_avg_weighted'] = sum(w['gt_avg'] * w['frames'] for w in windows) / frames
    real_minutes = max(1e-6, (windows[-1]['real_t'] - windows[0]['real_t']) / 60.0)
    metrics['hitches_50_per_min'] = sum(w['hitches_50'] for w in windows) / real_minutes
    metrics['hitches_100_per_min'] = sum(w['hitches_100'] for w in windows) / real_minutes
    metrics['fps'] = frames / (real_minutes * 60.0)
    all_windows = run['windows']
    for key in ACTIVITY:
        metrics[key] = sum(w[key] for w in all_windows)
    for key in PEAKS:
        metrics['max_' + key] = max(w[key] for w in all_windows)
    metrics['avg_units'] = statistics.mean(
        w['pawns_p1'] + w['pawns_p2'] + w['pawns_other'] + w['soldiers_p1'] + w['soldiers_p2'] + w['soldiers_other']
        for w in windows)
    metrics['not_standalone_windows'] = sum(1 for w in all_windows if w['net_mode'] != 0)
    metrics['max_player_controllers'] = max(w['player_controllers'] for w in all_windows)
    metrics['game_seconds'] = all_windows[-1]['game_t']
    return metrics


def read_label(label_dir, warmup):
    scenarios = {}
    for scenario_dir in sorted(glob.glob(os.path.join(label_dir, '*'))):
        runs = [read_run(run_dir) for run_dir in sorted(glob.glob(os.path.join(scenario_dir, 'run*')))]
        runs = [run for run in runs if run['windows']]
        for run in runs:
            run['metrics'] = run_metrics(run, warmup)
        if runs:
            scenarios[os.path.basename(scenario_dir)] = runs
    return scenarios


def values_of(runs, key):
    return [run['metrics'][key] for run in runs if key in run['metrics']]


def describe(values):
    if not values:
        return 'n/a'
    low, high = min(values), max(values)
    middle = statistics.median(values)
    spread = (high - low) / middle * 100.0 if middle else 0.0
    return '%8.2f  (%.2f..%.2f, spread %.0f%%, %d runs)' % (middle, low, high, spread, len(values))


def print_label(name, scenarios):
    print('== %s ==' % name)
    for scenario, runs in scenarios.items():
        print('\n-- %s: %d runs, %.0f game seconds' % (scenario, len(runs), runs[0]['metrics'].get('game_seconds', 0)))
        for key, title in PERF + [('gt_avg_weighted', 'game thread avg ms'), ('fps', 'frames per second'),
                                  ('hitches_50_per_min', 'frames over 50 ms per minute'),
                                  ('hitches_100_per_min', 'frames over 100 ms per minute'),
                                  ('avg_units', 'units alive, average')]:
            print('   %-30s %s' % (title, describe(values_of(runs, key))))
        for key in ACTIVITY + ['max_' + peak for peak in PEAKS]:
            print('   %-30s %s' % (key, describe(values_of(runs, key))))
        results = sorted({'%s=%s' % item for run in runs for item in run['results'].items()})
        print('   results: %s' % ' '.join(results))
        always = set.intersection(*[run['missions'] for run in runs]) if runs else set()
        print('   missions reached in every run: %d; error kinds in any run: %d' % (
            len(always), len(set().union(*[set(run['errors']) for run in runs]))))


def compare_scenario(scenario, base_runs, cand_runs, tolerance):
    fails, warns, lines = [], [], []
    for key, title in PERF + [('gt_avg_weighted', 'game thread avg ms')]:
        base, cand = values_of(base_runs, key), values_of(cand_runs, key)
        if not base or not cand:
            continue
        slowest, middle = max(base), statistics.median(cand)
        change = (middle - statistics.median(base)) / statistics.median(base) * 100.0 if statistics.median(base) else 0
        verdict = 'ok'
        if middle > slowest * (1.0 + tolerance / 100.0):
            verdict = 'FAIL'
            fails.append('%s %.2f against baseline up to %.2f' % (title, middle, slowest))
        elif middle > slowest:
            verdict = 'warn'
            warns.append('%s %.2f is above the slowest baseline run %.2f' % (title, middle, slowest))
        lines.append('   %-26s baseline %7.2f (%.2f..%.2f)  candidate %7.2f (%.2f..%.2f)  %+6.1f%%  %s' % (
            title, statistics.median(base), min(base), max(base), middle, min(cand), max(cand), change, verdict))
    for key in ['hitches_50_per_min', 'hitches_100_per_min']:
        base, cand = values_of(base_runs, key), values_of(cand_runs, key)
        if base and cand:
            middle = statistics.median(cand)
            verdict = 'ok'
            if middle > max(base) * 1.5 + 1.0:
                verdict = 'warn'
                warns.append('%s %.1f against baseline up to %.1f' % (key, middle, max(base)))
            lines.append('   %-26s baseline %7.2f (%.2f..%.2f)  candidate %7.2f  %s' % (
                key, statistics.median(base), min(base), max(base), middle, verdict))
    for key in ACTIVITY + ['max_' + peak for peak in PEAKS]:
        base, cand = values_of(base_runs, key), values_of(cand_runs, key)
        if not base or not cand:
            continue
        middle = statistics.median(cand)
        verdict = 'ok'
        if min(base) > 0 and max(cand) == 0:
            verdict = 'FAIL'
            fails.append('%s fell to zero (baseline %.0f..%.0f)' % (key, min(base), max(base)))
        elif middle < min(base) * 0.5 or middle > max(base) * 2.0:
            verdict = 'warn'
            warns.append('%s %.0f left half..double of baseline %.0f..%.0f' % (key, middle, min(base), max(base)))
        lines.append('   %-26s baseline %7.0f (%.0f..%.0f)  candidate %7.0f (%.0f..%.0f)  %s' % (
            key, statistics.median(base), min(base), max(base), middle, min(cand), max(cand), verdict))
    for run in cand_runs:
        if run['metrics'].get('not_standalone_windows', 0) > 0 or run['metrics'].get('max_player_controllers', 1) != 1:
            fails.append('world not standalone or more than one player controller in %s' % run['dir'])
    base_results = {name: {run['results'].get(name) for run in base_runs} for run in base_runs for name in run['results']}
    for name, outcomes in base_results.items():
        cand_outcomes = {run['results'].get(name) for run in cand_runs}
        if outcomes == {'PASS'} and cand_outcomes != {'PASS'}:
            fails.append('%s RESULT was PASS in every baseline run, candidate has %s' % (name, sorted(map(str, cand_outcomes))))
    base_always = set.intersection(*[run['missions'] for run in base_runs])
    cand_ever = set().union(*[run['missions'] for run in cand_runs])
    for mission in sorted(base_always - cand_ever):
        fails.append('mission never reached: %s' % mission)
    base_errors = set().union(*[set(run['errors']) for run in base_runs])
    cand_errors = {}
    for run in cand_runs:
        for kind, count in run['errors'].items():
            cand_errors[kind] = max(cand_errors.get(kind, 0), count)
    for kind in sorted(set(cand_errors) - base_errors):
        fails.append('new error kind (%d x): %s' % (cand_errors[kind], kind))
    base_counts = {}
    for run in base_runs:
        for kind, count in run['errors'].items():
            base_counts[kind] = max(base_counts.get(kind, 0), count)
    for kind, count in cand_errors.items():
        if kind in base_counts and count > base_counts[kind] * 3 + 10:
            warns.append('error count %d (baseline up to %d): %s' % (count, base_counts[kind], kind))
    base_profile, cand_profile = {}, {}
    for runs, target in ((base_runs, base_profile), (cand_runs, cand_profile)):
        for name in set().union(*[set(run['profile']) for run in runs]):
            target[name] = statistics.median(run['profile'].get(name, 0.0) for run in runs)
    movers = sorted(((cand_profile.get(name, 0.0) - value, name, value) for name, value in base_profile.items()),
                    reverse=True)[:6]
    print('\n-- %s: %s' % (scenario, 'FAIL' if fails else ('WARN' if warns else 'PASS')))
    print('\n'.join(lines))
    if movers and cand_profile:
        print('   game-thread categories that grew most (ms per frame): ' + ', '.join(
            '%s %+.2f (was %.2f)' % (name, delta, value) for delta, name, value in movers if delta > 0.02))
    for text in fails:
        print('   FAIL: ' + text)
    for text in warns:
        print('   warn: ' + text)
    return not fails


def main():
    arguments = [a for a in sys.argv[1:] if not a.startswith('--')]
    tolerance, warmup = 5.0, 3
    for index, argument in enumerate(sys.argv):
        if argument == '--tolerance':
            tolerance = float(sys.argv[index + 1])
        if argument == '--warmup':
            warmup = int(sys.argv[index + 1])
    arguments = [a for a in arguments if not re.fullmatch(r'[\d.]+', a)]
    if not arguments:
        print(__doc__)
        return 2
    baseline = read_label(arguments[0], warmup)
    print_label('baseline ' + arguments[0], baseline)
    if len(arguments) < 2:
        return 0
    candidate = read_label(arguments[1], warmup)
    print()
    print_label('candidate ' + arguments[1], candidate)
    print('\n== verdict (tolerance %.0f%% above the slowest baseline run) ==' % tolerance)
    all_ok = True
    for scenario, base_runs in baseline.items():
        if scenario not in candidate:
            print('\n-- %s: FAIL (no candidate runs)' % scenario)
            all_ok = False
            continue
        all_ok &= compare_scenario(scenario, base_runs, candidate[scenario], tolerance)
    print('\nOVERALL %s' % ('PASS' if all_ok else 'FAIL'))
    return 0 if all_ok else 1


if __name__ == '__main__':
    sys.exit(main())
