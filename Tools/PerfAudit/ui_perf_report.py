"""Medians per HUD state and variant from Saved/UiPerf/<name>/profile.csv (see run_ui_perf.sh)."""
import collections, csv, os, re, statistics, sys

csv.field_size_limit(10 ** 9)
ROOT = 'D:/UE5Projects/RTS_Survival/Saved/UiPerf'
COLUMNS = ['Exclusive/GameThread/UI', 'Slate/GameThread/DrawPrePass', 'Slate/GameThread/DrawWindows_Private',
           'Slate/GameThread/PaintFastPath', 'Exclusive/RenderThread/Slate', 'DrawCall/SlateUI', 'GPU/SlateUI',
           'FrameTime', 'GameThreadTime', 'GPUTime']


def main(name, extra):
    rows = list(csv.reader(open(f'{ROOT}/{name}/profile.csv', encoding='utf-8', errors='replace')))
    header_index = max(i for i, r in enumerate(rows) if 'UiPerf/Step' in r)
    header = rows[header_index]
    step_column = header.index('UiPerf/Step')
    log = open(f'D:/UE5Projects/RTS_Survival/Saved/Logs/UiPerf_{name}.log', encoding='utf-8', errors='replace').read()
    names = {int(m[2]): f'{m[1]}:{m[3]}' for m in re.finditer(r'UIPERF state=(\S+) step=(\d+) variant=(\S+)', log)}
    samples = collections.defaultdict(lambda: collections.defaultdict(list))
    columns = COLUMNS + [c for c in header if extra and re.search(extra, c)]
    for index, row in enumerate(rows):
        if index in (0, header_index) or len(row) <= step_column:
            continue
        try:
            step = int(float(row[step_column]))
        except ValueError:
            continue
        for column in columns:
            if step > 0 and column in header and header.index(column) < len(row):
                samples[step][column].append(float(row[header.index(column)] or 0))
    for column in columns:
        print('\n' + column)
        for step in sorted(samples):
            values = samples[step][column]
            if values:
                print(f'  {names.get(step, step):42} median {statistics.median(values):9.4f}  '
                      f'mean {statistics.fmean(values):9.4f}  frames {len(values)}')


main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else '')
