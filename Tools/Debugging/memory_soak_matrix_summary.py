"""One table over several soak runs (run_memory_soak_matrix_rrtest.ps1): per-reload memory steps, crashes, bot result.

usage: python memory_soak_matrix_summary.py <matrix_<stamp>.txt> [--out matrix.html]

The list file has one "name<TAB>run folder" line per run. Each run folder holds RTSMemLog.csv (+ _classes.csv,
_llm.csv), game.log and run.txt from run_memory_soak_rrtest.ps1. The per-reload numbers compare the forced GC at the
same game time after every map load (post_gc_reload rows), so they are the leak signal for compressed runs.
"""
import argparse
import html
import os
import re
import sys
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import memory_soak_report as report  # noqa: E402

CRASH_MARKERS = ('Fatal error', 'Unhandled Exception', 'Assertion failed', 'Pure virtual function')
ERRORS_TO_LIST = 5


def read_run_list(path):
    runs = []
    with open(path, encoding='utf-8-sig') as handle:
        for line in handle:
            if '\t' in line:
                name, folder = line.rstrip('\n').split('\t', 1)
                runs.append((name.strip(), folder.strip()))
    return runs


def scan_game_log(folder):
    """Returns (result line, crash marker or '', top error messages) from game.log."""
    result, crash = '', ''
    errors = Counter()
    log_path = os.path.join(folder, 'game.log')
    if not os.path.exists(log_path):
        return 'no game.log', '', []
    with open(log_path, encoding='utf-8', errors='replace') as handle:
        previous_was_error = False
        for line in handle:
            if 'RTS_SOAK RESULT' in line:
                result = line.split('RTS_SOAK RESULT', 1)[1].strip()
            if not crash:
                crash = next((marker for marker in CRASH_MARKERS if marker in line), '')
            if 'LogRTS: Error:' in line:
                message = line.split('LogRTS: Error:', 1)[1].strip()
                previous_was_error = True
                errors[re.sub(r'_C_\d+|\d+', '#', message)[:140]] += 1
            elif previous_was_error and line.startswith(' ') and errors:
                previous_was_error = False
    run_text = os.path.join(folder, 'run.txt')
    if not crash and os.path.exists(run_text) and 'stalled' in open(run_text, encoding='utf-8-sig').read():
        crash = 'stalled (no CSV rows for 10 min)'
    return result or 'no RESULT (crashed or stopped)', crash, errors.most_common(ERRORS_TO_LIST)


def per_reload_numbers(rows):
    reload_rows = [row for row in rows if row['kind'] == 'post_gc_reload'][report.RELOADS_TO_SKIP:]
    if len(reload_rows) < 2:
        return None
    return {
        'reloads': len(reload_rows) + report.RELOADS_TO_SKIP,
        'commit': report.slope_per_reload(reload_rows, 'used_virt_mb'),
        'physical': report.slope_per_reload(reload_rows, 'used_phys_mb'),
        'uobjects': report.slope_per_reload(reload_rows, 'uobjects'),
        'actors': report.slope_per_reload(reload_rows, 'actors'),
        'worlds': max(row['worlds'] for row in reload_rows),
        'last_commit': reload_rows[-1]['used_virt_mb'],
    }


def steady_classes(folder, csv_path):
    snapshots = report.read_class_counts(os.path.splitext(csv_path)[0] + '_classes.csv')
    grown = [entry for entry in report.growing_classes(snapshots, 0) if entry[5]]
    return ', '.join(f'{name} +{growth}' for name, _, _, growth, _, _, _ in grown[:4]) or '-'


def top_llm_tags(csv_path):
    series = report.read_llm_reload_series(os.path.splitext(csv_path)[0] + '_llm.csv')
    ranked = []
    for (tracker, tag), values in series.items():
        judged = values[report.RELOADS_TO_SKIP:]
        if len(judged) >= 2 and tracker == 'default':
            ranked.append((report.linear_slope(list(enumerate(judged))), tag))
    ranked.sort(reverse=True)
    return ', '.join(f'{tag} {slope:+.0f}' for slope, tag in ranked[:4]) or '-'


def mark(value, threshold):
    colour = '#c00' if value > threshold else '#080'
    return f'<td style="color:{colour}">{value:+,.1f}</td>'


def build_summary(runs):
    table_rows = []
    error_sections = []
    for name, folder in runs:
        csv_path = os.path.join(folder, 'RTSMemLog.csv')
        result, crash, errors = scan_game_log(folder)
        numbers = per_reload_numbers(report.read_rows(csv_path)) if os.path.exists(csv_path) else None
        cells = [f'<td>{html.escape(name)}<br><span style="font-size:11px">{html.escape(folder)}</span></td>',
                 f'<td>{html.escape(result[:60])}</td>',
                 f'<td style="color:#c00">{html.escape(crash)}</td>' if crash else '<td>-</td>']
        if numbers:
            cells += [f'<td>{numbers["reloads"]}</td>', mark(numbers['commit'], report.LEAK_MB_PER_RELOAD),
                      f'<td>{numbers["physical"]:+,.1f}</td>', mark(numbers['uobjects'], report.LEAK_UOBJECTS_PER_RELOAD),
                      mark(numbers['actors'], report.LEAK_ACTORS_PER_RELOAD),
                      f'<td>{numbers["worlds"]:.0f}</td>', f'<td>{numbers["last_commit"]:,.0f}</td>']
        else:
            cells += ['<td colspan="7">too few reloads for a per-reload trend</td>']
        cells += [f'<td style="font-size:11px">{html.escape(steady_classes(folder, csv_path))}</td>',
                  f'<td style="font-size:11px">{html.escape(top_llm_tags(csv_path))}</td>']
        table_rows.append('<tr>' + ''.join(cells) + '</tr>')
        if errors:
            items = ''.join(f'<li>{count}x {html.escape(message)}</li>' for message, count in errors)
            error_sections.append(f'<h3>{html.escape(name)}</h3><ul>{items}</ul>')
    return f"""<!DOCTYPE html><html><head><meta charset="utf-8"><title>Memory soak matrix</title>
<style>body{{font-family:Segoe UI,Arial,sans-serif;margin:24px}}table{{border-collapse:collapse}}
td,th{{border:1px solid #ccc;padding:4px 8px;text-align:left;vertical-align:top}}th{{background:#f3f3f3}}</style>
</head><body><h1>Memory soak matrix</h1>
<p>Per reload = slope of the forced-GC sample at the same game time after each map load (first reload skipped).
Red = above the leak threshold ({report.LEAK_MB_PER_RELOAD:.0f} MB, {report.LEAK_UOBJECTS_PER_RELOAD:.0f} UObjects,
{report.LEAK_ACTORS_PER_RELOAD:.0f} actors per reload).</p>
<table><tr><th>Variant</th><th>Bot result</th><th>Crash</th><th>Reloads</th><th>Commit MB/reload</th>
<th>Physical MB/reload</th><th>UObjects/reload</th><th>Actors/reload</th><th>Worlds</th><th>Last commit MB</th>
<th>Steadily growing classes</th><th>Top LLM tags MB/reload</th></tr>{''.join(table_rows)}</table>
<h2>Most frequent game errors per run</h2>{''.join(error_sections) or '<p>None.</p>'}
</body></html>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('run_list')
    parser.add_argument('--out', default=None)
    arguments = parser.parse_args()
    output_path = arguments.out or os.path.splitext(arguments.run_list)[0] + '.html'
    with open(output_path, 'w', encoding='utf-8') as handle:
        handle.write(build_summary(read_run_list(arguments.run_list)))
    print(f'Matrix summary written to {output_path}')


if __name__ == '__main__':
    main()
