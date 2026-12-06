"""Turns the -RTSMemLog CSVs of a soak run into an HTML report with charts, slopes and the classes that grow.

usage: python memory_soak_report.py <RTSMemLog.csv> [--external external.csv] [--warmup-minutes 15] [--out report.html]

Reads <name>.csv (one row per sample) and <name>_classes.csv (object count per class after each forced full GC),
both written by UMemoryLogSubsystem. No third-party packages: the charts are inline SVG.

How to read it: memory grows on purpose for a while (streaming, pools, corpses, holes). After the warm-up the
post_gc rows should level off. A steady slope in used virtual memory (the process commit, private bytes) or in
the UObject count that keeps going while gameplay repeats is a leak; the class table names the UObject kinds that
pile up.

Compressed runs (-Fast: higher game speed, a map reload every few minutes) are judged per reload: the game forces a
full GC at the same game time after every load (post_gc_reload rows). A world that is released completely gives the
same commit, UObject and actor counts at that point every time; a leak adds a step per reload.
"""
import argparse
import csv
import html
import os
import sys

SECONDS_PER_HOUR = 3600.0
# Thresholds for the verdict; a soak of a few hours with steady gameplay should stay well below them.
LEAK_MB_PER_HOUR = 60.0
LEAK_UOBJECTS_PER_HOUR = 3000.0
LEAK_ACTORS_PER_HOUR = 150.0
LEAK_HANDLES_PER_HOUR = 500.0
# The bot's own load (units alive) must stay level for the memory trend to mean anything.
LOAD_UNITS_PER_HOUR = 15.0
# Per-reload thresholds, compared at the same point after each map load (post_gc_reload rows).
LEAK_MB_PER_RELOAD = 20.0
LEAK_UOBJECTS_PER_RELOAD = 400.0
LEAK_ACTORS_PER_RELOAD = 30.0
# The first loads warm caches (shaders, pools, streaming); the per-reload trend skips them.
RELOADS_TO_SKIP = 1
MIN_RELOADS_FOR_VERDICT = 3
# LLM tags shown in the per-reload table (largest growth first).
LLM_TAGS_IN_TABLE = 30
# A class counts as steadily growing when it rose in at least this share of the forced-GC intervals.
STEADY_GROWTH_SHARE = 0.75
CLASSES_IN_TABLE = 40
CHART_WIDTH = 1000
CHART_HEIGHT = 260
CHART_MARGIN = 50


def read_rows(path):
    with open(path, newline='', encoding='utf-8') as handle:
        rows = list(csv.DictReader(handle))
    numeric = ['real_s', 'game_s', 'map_loads', 'used_phys_mb', 'used_virt_mb', 'peak_phys_mb', 'avail_phys_mb',
               'uobjects', 'worlds', 'actors', 'player_units', 'enemy_units', 'gc_runs', 'gc_runs_since',
               'gc_last_ms', 'gc_max_ms_since']
    for row in rows:
        for key in numeric:
            try:
                row[key] = float(row.get(key, 0) or 0)
            except ValueError:
                row[key] = 0.0
    return rows


def read_class_counts(path):
    """Returns [(real_s, {class: count})] in time order, one entry per forced GC."""
    if not os.path.exists(path):
        return []
    snapshots = {}
    with open(path, newline='', encoding='utf-8') as handle:
        for row in csv.DictReader(handle):
            time = float(row['real_s'])
            snapshots.setdefault(time, {})[row['class']] = int(row['count'])
    return sorted(snapshots.items())


def read_external(path):
    """Rows the run script sampled from outside the game (private bytes, working set, handles, GPU memory)."""
    if not path or not os.path.exists(path):
        return []
    rows = []
    with open(path, newline='', encoding='utf-8-sig') as handle:
        for row in csv.DictReader(handle):
            parsed = {}
            for key, value in row.items():
                try:
                    parsed[key] = float(value)
                except (TypeError, ValueError):
                    parsed[key] = 0.0
            rows.append(parsed)
    return rows


def linear_slope(points):
    """Least-squares slope of (x, y) points; 0 with fewer than two points."""
    if len(points) < 2:
        return 0.0
    count = len(points)
    mean_x = sum(x for x, _ in points) / count
    mean_y = sum(y for _, y in points) / count
    denominator = sum((x - mean_x) ** 2 for x, _ in points)
    if denominator == 0:
        return 0.0
    return sum((x - mean_x) * (y - mean_y) for x, y in points) / denominator


def slope_per_hour(rows, key):
    return linear_slope([(row['real_s'], row[key]) for row in rows]) * SECONDS_PER_HOUR


def svg_chart(title, rows, series, markers):
    """series: [(label, key, colour)]; markers: [(real_s, label)] drawn as vertical lines."""
    if not rows:
        return ''
    x_max = max(row['real_s'] for row in rows) or 1.0
    values = [row[key] for row in rows for _, key, _ in series]
    y_min, y_max = min(values), max(values)
    if y_max == y_min:
        y_max = y_min + 1.0
    padding = (y_max - y_min) * 0.05
    y_min -= padding
    y_max += padding
    plot_width = CHART_WIDTH - 2 * CHART_MARGIN
    plot_height = CHART_HEIGHT - 2 * CHART_MARGIN

    def to_x(seconds):
        return CHART_MARGIN + seconds / x_max * plot_width

    def to_y(value):
        return CHART_HEIGHT - CHART_MARGIN - (value - y_min) / (y_max - y_min) * plot_height

    parts = [f'<svg width="{CHART_WIDTH}" height="{CHART_HEIGHT}" xmlns="http://www.w3.org/2000/svg">',
             f'<text x="{CHART_MARGIN}" y="20" font-size="14" font-weight="bold">{html.escape(title)}</text>',
             f'<rect x="{CHART_MARGIN}" y="{CHART_MARGIN}" width="{plot_width}" height="{plot_height}" '
             'fill="none" stroke="#bbb"/>']
    for fraction in (0.0, 0.5, 1.0):
        value = y_min + fraction * (y_max - y_min)
        parts.append(f'<text x="4" y="{to_y(value) + 4:.0f}" font-size="11">{value:,.0f}</text>')
    hours = x_max / SECONDS_PER_HOUR
    for step in range(0, int(hours * 4) + 1):
        seconds = step * SECONDS_PER_HOUR / 4
        parts.append(f'<line x1="{to_x(seconds):.1f}" x2="{to_x(seconds):.1f}" y1="{CHART_MARGIN}" '
                     f'y2="{CHART_HEIGHT - CHART_MARGIN}" stroke="#eee"/>')
        parts.append(f'<text x="{to_x(seconds) - 10:.1f}" y="{CHART_HEIGHT - CHART_MARGIN + 16}" '
                     f'font-size="11">{seconds / SECONDS_PER_HOUR:.2f}h</text>')
    for seconds, label in markers:
        parts.append(f'<line x1="{to_x(seconds):.1f}" x2="{to_x(seconds):.1f}" y1="{CHART_MARGIN}" '
                     f'y2="{CHART_HEIGHT - CHART_MARGIN}" stroke="#d33" stroke-dasharray="4,3"/>')
        parts.append(f'<text x="{to_x(seconds) + 3:.1f}" y="{CHART_MARGIN + 12}" font-size="10" fill="#d33">'
                     f'{html.escape(label)}</text>')
    legend_x = CHART_MARGIN + 260
    for label, key, colour in series:
        points = ' '.join(f'{to_x(row["real_s"]):.1f},{to_y(row[key]):.1f}' for row in rows)
        parts.append(f'<polyline points="{points}" fill="none" stroke="{colour}" stroke-width="1.5"/>')
        parts.append(f'<text x="{legend_x}" y="20" font-size="12" fill="{colour}">{html.escape(label)}</text>')
        legend_x += 9 * len(label) + 20
    parts.append('</svg>')
    return '\n'.join(parts)


def growing_classes(snapshots, warmup_seconds):
    usable = [snapshot for snapshot in snapshots if snapshot[0] >= warmup_seconds]
    if len(usable) < 2:
        usable = snapshots
    if len(usable) < 2:
        return []
    first_counts = usable[0][1]
    last_counts = usable[-1][1]
    results = []
    for class_name in set(first_counts) | set(last_counts):
        series = [counts.get(class_name, 0) for _, counts in usable]
        growth = series[-1] - series[0]
        if growth <= 0:
            continue
        rises = sum(1 for before, after in zip(series, series[1:]) if after > before)
        steady = rises / (len(series) - 1) >= STEADY_GROWTH_SHARE
        hours = (usable[-1][0] - usable[0][0]) / SECONDS_PER_HOUR or 1.0
        results.append((class_name, series[0], series[-1], growth, growth / hours, steady, series))
    results.sort(key=lambda result: (not result[5], -result[3]))
    return results[:CLASSES_IN_TABLE]


def verdict_line(label, value, threshold, unit):
    state = 'SUSPECT' if value > threshold else 'ok'
    colour = '#c00' if state == 'SUSPECT' else '#080'
    return (f'<tr><td>{label}</td><td>{value:,.1f} {unit}</td><td>{threshold:,.0f} {unit}</td>'
            f'<td style="color:{colour};font-weight:bold">{state}</td></tr>')


def slope_per_reload(rows, key):
    return linear_slope([(index, row[key]) for index, row in enumerate(rows)])


def per_reload_section(rows):
    """Returns (verdict rows, table rows) from the post_gc_reload samples; empty when the run did not reload."""
    reload_rows = [row for row in rows if row['kind'] == 'post_gc_reload']
    table_rows = []
    previous = None
    for index, row in enumerate(reload_rows):
        delta_virt = row['used_virt_mb'] - previous['used_virt_mb'] if previous else 0.0
        delta_objects = row['uobjects'] - previous['uobjects'] if previous else 0.0
        skipped = ' (warm-up, skipped)' if index < RELOADS_TO_SKIP else ''
        table_rows.append(f'<tr><td>{index + 1}{skipped}</td><td>{row["real_s"] / 60:.1f}</td>'
                          f'<td>{row["map_loads"]:.0f}</td><td>{row["used_virt_mb"]:,.0f}</td>'
                          f'<td>{delta_virt:+,.0f}</td><td>{row["used_phys_mb"]:,.0f}</td>'
                          f'<td>{row["uobjects"]:,.0f}</td><td>{delta_objects:+,.0f}</td><td>{row["actors"]:,.0f}</td>'
                          f'<td>{row["worlds"]:.0f}</td></tr>')
        previous = row
    judged = reload_rows[RELOADS_TO_SKIP:]
    if len(judged) < MIN_RELOADS_FOR_VERDICT:
        return [], table_rows
    verdict_rows = [
        verdict_line('Per reload: virtual (commit) MB', slope_per_reload(judged, 'used_virt_mb'),
                     LEAK_MB_PER_RELOAD, 'MB/reload'),
        verdict_line('Per reload: UObjects', slope_per_reload(judged, 'uobjects'), LEAK_UOBJECTS_PER_RELOAD,
                     '/reload'),
        verdict_line('Per reload: actors', slope_per_reload(judged, 'actors'), LEAK_ACTORS_PER_RELOAD, '/reload'),
    ]
    worlds_after_load = max(row['worlds'] for row in judged)
    world_state = 'ok' if worlds_after_load <= 1 else 'SUSPECT: an old world is still alive after the GC'
    verdict_rows.append(f'<tr><td>Per reload: worlds alive after the GC</td><td>{worlds_after_load:.0f}</td>'
                        f'<td>1</td><td>{html.escape(world_state)}</td></tr>')
    return verdict_rows, table_rows


def read_llm_reload_series(path):
    """Returns {(tracker, tag): [mb per post_gc_reload sample]} from <name>_llm.csv; empty without an LLM run."""
    if not os.path.exists(path):
        return {}
    samples = {}
    with open(path, newline='', encoding='utf-8') as handle:
        for row in csv.DictReader(handle):
            if row['kind'] != 'post_gc_reload':
                continue
            samples.setdefault(float(row['real_s']), {})[(row['tracker'], row['tag'])] = float(row['mb'])
    ordered = [amounts for _, amounts in sorted(samples.items())]
    keys = set(key for amounts in ordered for key in amounts)
    return {key: [amounts.get(key, 0.0) for amounts in ordered] for key in keys}


def llm_section(path):
    """LLM tags by growth per reload, compared at the same point after each map load."""
    series_per_tag = read_llm_reload_series(path)
    if not series_per_tag:
        return ''
    table_rows = []
    ranked = []
    for (tracker, tag), series in series_per_tag.items():
        judged = series[RELOADS_TO_SKIP:]
        if len(judged) < 2:
            continue
        slope = linear_slope(list(enumerate(judged)))
        ranked.append((slope, tracker, tag, series))
    ranked.sort(key=lambda entry: -entry[0])
    for slope, tracker, tag, series in ranked[:LLM_TAGS_IN_TABLE]:
        trail = ' '.join(f'{value:,.0f}' for value in series)
        table_rows.append(f'<tr><td>{html.escape(tracker)}</td><td>{html.escape(tag)}</td><td>{slope:+,.1f}</td>'
                          f'<td>{series[-1]:,.0f}</td><td style="font-size:11px">{trail}</td></tr>')
    return ('<h2>LLM memory per tag, same point after each map load</h2><p>Unreal low level memory tracker '
            '(Development build run with -llm). Sorted by growth per reload after the warm-up; "default" counts '
            'engine allocations by what they are for, "platform" counts what the OS gave the process.</p>'
            '<table><tr><th>Tracker</th><th>Tag</th><th>MB/reload</th><th>Last MB</th><th>MB at each reload</th></tr>'
            + ''.join(table_rows) + '</table>')


def build_report(csv_path, warmup_minutes, external_path=None):
    rows = read_rows(csv_path)
    external = read_external(external_path)
    if not rows:
        sys.exit(f'No rows in {csv_path}')
    base, _ = os.path.splitext(csv_path)
    snapshots = read_class_counts(base + '_classes.csv')
    warmup_seconds = warmup_minutes * 60.0
    post_gc_kinds = ('post_gc', 'post_gc_reload')
    post_gc = [row for row in rows if row['kind'] in post_gc_kinds and row['real_s'] >= warmup_seconds]
    samples_after_warmup = [row for row in rows if row['kind'] in ('sample',) + post_gc_kinds
                            and row['real_s'] >= warmup_seconds]
    trend_rows = post_gc if len(post_gc) >= 3 else samples_after_warmup
    trend_source = 'post-GC rows' if trend_rows is post_gc else 'all samples (fewer than 3 post-GC rows)'
    # Second half only: a leak keeps its slope, a warm-up that ran long flattens out.
    half_time = (trend_rows[0]['real_s'] + trend_rows[-1]['real_s']) / 2 if trend_rows else 0
    second_half = [row for row in trend_rows if row['real_s'] >= half_time]
    map_loads = [(row['real_s'], 'map load') for row in rows if row['kind'] == 'map_loaded']
    run_hours = rows[-1]['real_s'] / SECONDS_PER_HOUR

    verdict_rows = [
        verdict_line('Virtual (commit) MB/h, whole trend', slope_per_hour(trend_rows, 'used_virt_mb'),
                     LEAK_MB_PER_HOUR, 'MB/h'),
        verdict_line('Virtual (commit) MB/h, second half', slope_per_hour(second_half, 'used_virt_mb'),
                     LEAK_MB_PER_HOUR, 'MB/h'),
        verdict_line('Physical MB/h, second half', slope_per_hour(second_half, 'used_phys_mb'),
                     LEAK_MB_PER_HOUR, 'MB/h'),
        verdict_line('UObjects/h, second half', slope_per_hour(second_half, 'uobjects'),
                     LEAK_UOBJECTS_PER_HOUR, '/h'),
        verdict_line('Actors/h, second half', slope_per_hour(second_half, 'actors'), LEAK_ACTORS_PER_HOUR, '/h'),
    ]
    load_slope = slope_per_hour(second_half, 'player_units') + slope_per_hour(second_half, 'enemy_units')
    load_state = ('NOT steady: the number of units alive kept changing, so a memory slope may be the load, '
                  'not a leak' if abs(load_slope) > LOAD_UNITS_PER_HOUR else 'steady')
    verdict_rows.append(f'<tr><td>Load: player + enemy units/h, second half</td><td>{load_slope:,.1f} /h</td>'
                        f'<td>{LOAD_UNITS_PER_HOUR:,.0f} /h</td><td>{html.escape(load_state)}</td></tr>')
    external_after_warmup = [row for row in external if row['real_s'] >= warmup_seconds]
    if len(external_after_warmup) >= 4:
        external_half = (external_after_warmup[0]['real_s'] + external_after_warmup[-1]['real_s']) / 2
        external_second_half = [row for row in external_after_warmup if row['real_s'] >= external_half]
        verdict_rows.append(verdict_line('Outside: private bytes MB/h, second half',
                                         slope_per_hour(external_second_half, 'private_mb'), LEAK_MB_PER_HOUR, 'MB/h'))
        # nvidia-smi reports the whole card: other programs (editors, renders) move it, so it is shown, not judged.
        gpu_slope = slope_per_hour(external_second_half, 'gpu_used_mb')
        verdict_rows.append(f'<tr><td>Outside: GPU memory MB/h, second half (whole card, all programs)</td>'
                            f'<td>{gpu_slope:,.1f} MB/h</td><td>-</td><td>info only</td></tr>')
        verdict_rows.append(verdict_line('Outside: handles/h, second half',
                                         slope_per_hour(external_second_half, 'handles'), LEAK_HANDLES_PER_HOUR, '/h'))
    reload_verdict_rows, reload_table_rows = per_reload_section(rows)
    if reload_verdict_rows:
        # With reloads the per-reload rows are the verdict; the hourly slopes include each map's own build-up.
        verdict_rows = reload_verdict_rows + verdict_rows
    class_rows = []
    for class_name, first, last, growth, per_hour, steady, series in growing_classes(snapshots, warmup_seconds):
        trail = ' '.join(str(value) for value in series[-8:])
        class_rows.append(f'<tr><td>{html.escape(class_name)}</td><td>{first:,}</td><td>{last:,}</td>'
                          f'<td>{growth:+,}</td><td>{per_hour:,.0f}</td>'
                          f'<td>{"yes" if steady else ""}</td><td style="font-size:11px">{trail}</td></tr>')
    max_worlds = max(row['worlds'] for row in rows)
    gc_rows = [row for row in rows if row['kind'] == 'sample']
    worst_gc = max((row['gc_max_ms_since'] for row in gc_rows), default=0)
    charts = [
        svg_chart('Process memory (MB)', rows, [('virtual/commit', 'used_virt_mb', '#1f5fbf'),
                                                ('physical', 'used_phys_mb', '#2a9d4b')], map_loads),
        svg_chart('Live UObjects', rows, [('uobjects', 'uobjects', '#8a3ab9')], map_loads),
        svg_chart('Actors and units', rows, [('actors', 'actors', '#555'), ('player units', 'player_units', '#1f5fbf'),
                                             ('enemy units', 'enemy_units', '#c0392b')], map_loads),
        svg_chart('Longest GC between samples (ms)', gc_rows or rows,
                  [('gc max ms', 'gc_max_ms_since', '#d35400')], map_loads),
    ]
    if external:
        charts.append(svg_chart('Outside the game: process + GPU memory (MB)', external,
                                [('private bytes', 'private_mb', '#1f5fbf'), ('working set', 'working_set_mb', '#2a9d4b'),
                                 ('GPU used (whole card)', 'gpu_used_mb', '#d35400')], []))
        charts.append(svg_chart('Outside the game: handles and threads', external,
                                [('handles', 'handles', '#555'), ('threads', 'threads', '#8a3ab9')], []))
    reload_html = ''
    if reload_table_rows:
        reload_html = ('<h2>Same point after each map load (forced full GC)</h2><p>A released world gives the same '
                       'numbers every time; a leak adds a step per reload. The first '
                       f'{RELOADS_TO_SKIP} reload(s) warm caches and are skipped by the verdict.</p>'
                       '<table><tr><th>Reload</th><th>Real min</th><th>Map loads</th><th>Commit MB</th><th>Step</th>'
                       '<th>Physical MB</th><th>UObjects</th><th>Step</th><th>Actors</th><th>Worlds</th></tr>'
                       + ''.join(reload_table_rows) + '</table>')
    page = f"""<!DOCTYPE html><html><head><meta charset="utf-8"><title>Memory soak report</title>
<style>body{{font-family:Segoe UI,Arial,sans-serif;margin:24px;max-width:1100px}}
table{{border-collapse:collapse;margin:8px 0 20px}}td,th{{border:1px solid #ccc;padding:4px 8px;text-align:left}}
th{{background:#f3f3f3}}</style></head><body>
<h1>Memory soak report</h1>
<p>{html.escape(csv_path)}<br>Run length {run_hours:.2f} h, {len(rows)} rows, {len(map_loads)} map loads,
warm-up skipped {warmup_minutes:.0f} min, trend from {trend_source}. Most worlds alive at once: {max_worlds:.0f}.
Longest GC: {worst_gc:.1f} ms.</p>
<h2>Verdict</h2>
<table><tr><th>Trend</th><th>Measured</th><th>Leak threshold</th><th>State</th></tr>{''.join(verdict_rows)}</table>
{reload_html}
{llm_section(base + '_llm.csv')}
{''.join(f'<div>{chart}</div>' for chart in charts)}
<h2>Growing UObject classes (after forced full GC)</h2>
<p>First and last count after the warm-up. "Steady" = rose in at least {STEADY_GROWTH_SHARE:.0%} of the GC intervals,
the classic leak shape. The trail shows the last counts.</p>
<table><tr><th>Class</th><th>First</th><th>Last</th><th>Growth</th><th>Per hour</th><th>Steady</th><th>Trail</th></tr>
{''.join(class_rows) or '<tr><td colspan="7">No class grew (or too few forced GCs).</td></tr>'}</table>
</body></html>"""
    return page


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('csv_path')
    parser.add_argument('--external', default=None, help='external.csv from run_memory_soak_rrtest.ps1')
    parser.add_argument('--warmup-minutes', type=float, default=15.0)
    parser.add_argument('--out', default=None)
    arguments = parser.parse_args()
    output_path = arguments.out or os.path.splitext(arguments.csv_path)[0] + '_report.html'
    with open(output_path, 'w', encoding='utf-8') as handle:
        handle.write(build_report(arguments.csv_path, arguments.warmup_minutes, arguments.external))
    print(f'Report written to {output_path}')


if __name__ == '__main__':
    main()
