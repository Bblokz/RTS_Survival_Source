"""Compares two runs of run_sp_mission_checks.ps1 and, optionally, the player 1 spawns of two baseline labels.

Usage:
  python compare_sp_mission_checks.py <before_label_dir> <after_label_dir>
Both are folders under Saved/SinglePlayerBaseline (the ones that hold `checks/`).

Per check it prints PASS when the verdict lines are the same set (numbers inside a line are kept: a changed count is
a difference) and no new error text appeared. Error texts that only changed in count are listed, not failed.
For baseline scenarios present in both folders (berlin_chain, marder_chain, ...) it prints spawned_p1 per window of
every run, so reinforcements for player 1 can be read side by side.
"""
import csv
import pathlib
import re
import sys


def read_lines(path):
    if not path.exists():
        return None
    return [line.strip() for line in path.read_text(encoding='utf-8-sig', errors='replace').splitlines() if line.strip()]


def strip_volatile(line):
    # Seconds, milliseconds and other measured times differ per run; owner and count values are kept.
    line = re.sub(r'\d+\.\d+ ?(s|ms|seconds)\b', '<t>', line)
    line = re.sub(r'(time|t|seconds|elapsed|after)=\d+(\.\d+)?', r'\1=<t>', line)
    return line


def error_kinds(lines):
    kinds = {}
    for line in lines or []:
        parts = line.split(None, 1)
        if len(parts) == 2 and parts[0].isdigit():
            kinds[parts[1]] = int(parts[0])
    return kinds


def compare_checks(before, after):
    failed = False
    names = sorted({p.name for p in (before / 'checks').glob('*')} | {p.name for p in (after / 'checks').glob('*')})
    for name in names:
        b_res = read_lines(before / 'checks' / name / 'results.txt')
        a_res = read_lines(after / 'checks' / name / 'results.txt')
        if b_res is None or a_res is None:
            print(f'{name}: MISSING on one side')
            failed = True
            continue
        b_set = sorted({strip_volatile(x) for x in b_res})
        a_set = sorted({strip_volatile(x) for x in a_res})
        b_err = error_kinds(read_lines(before / 'checks' / name / 'errors.txt'))
        a_err = error_kinds(read_lines(after / 'checks' / name / 'errors.txt'))
        new_errors = sorted(set(a_err) - set(b_err))
        gone_errors = sorted(set(b_err) - set(a_err))
        verdict = 'PASS'
        if not a_res:
            verdict = 'FAIL (no result lines)'
        elif b_set != a_set or new_errors:
            verdict = 'FAIL'
        failed = failed or verdict != 'PASS'
        print(f'{name}: {verdict}  result_lines {len(b_res)} -> {len(a_res)}, error kinds {len(b_err)} -> {len(a_err)}')
        for line in sorted(set(b_set) - set(a_set)):
            print(f'    only before: {line[:220]}')
        for line in sorted(set(a_set) - set(b_set)):
            print(f'    only after:  {line[:220]}')
        for text in new_errors:
            print(f'    NEW error x{a_err[text]}: {text[:220]}')
        for text in gone_errors:
            print(f'    gone error x{b_err[text]}: {text[:220]}')
        for text in sorted(set(a_err) & set(b_err)):
            if a_err[text] != b_err[text]:
                print(f'    count {b_err[text]} -> {a_err[text]}: {text[:160]}')
    return failed


def spawn_rows(run_dir):
    path = run_dir / 'sp_baseline_windows.csv'
    if not path.exists():
        return None
    with path.open(newline='', encoding='utf-8-sig') as handle:
        rows = list(csv.DictReader(handle))
    return rows


def print_spawns(label_dir, scenario):
    for run_dir in sorted((label_dir / scenario).glob('run*')):
        rows = spawn_rows(run_dir)
        if not rows:
            continue
        p1 = [(i, int(float(r.get('spawned_p1', 0) or 0))) for i, r in enumerate(rows)]
        other = sum(int(float(r.get('spawned_other', 0) or 0)) for r in rows)
        nonzero = ' '.join(f'w{i}={n}' for i, n in p1 if n)
        print(f'    {label_dir.name}/{scenario}/{run_dir.name}: total_p1={sum(n for _, n in p1)} '
              f'spawned_other={other} :: {nonzero}')


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    before, after = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    failed = False
    if (before / 'checks').exists() or (after / 'checks').exists():
        failed = compare_checks(before, after)
    for scenario in ('berlin_chain', 'marder_chain', 'berlin_soak'):
        if (before / scenario).exists() and (after / scenario).exists():
            print(f'spawned_p1 per 10 s window, {scenario}:')
            print_spawns(before, scenario)
            print_spawns(after, scenario)
    print('RESULT ' + ('FAIL' if failed else 'PASS'))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
