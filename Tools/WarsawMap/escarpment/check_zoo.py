"""Clear distance from every zoo enclosure (outer wall) to every road of the layout."""
import json, math, sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/escarpment')
import esc_line as E
L = json.load(open(E.LAYOUT))
def walk(o):
    if isinstance(o, dict):
        if any(k in o for k in ('path', 'points', 'line')) and ('width_m' in o or 'width' in o or 'w' in o):
            yield o
        for v in o.values():
            yield from walk(v)
    elif isinstance(o, list):
        for v in o:
            yield from walk(v)
roads = list(walk(L))
print(len(roads), 'paths; example keys', list(roads[0]) if roads else None)
for r in roads:
    if 'targowa' in str(r.get('id', '')):
        print(r)
for x, y, rx, ry, dp, k in E.PITS:
    best = []
    for r in roads:
        p = next(r[q] for q in ('path', 'points', 'line') if q in r)
        w = r.get('width_m', 0) * 100 or r.get('width', 0) or r.get('w', 0)
        try:
            d = E.line_dist((x, y), [tuple(q[:2]) for q in p]) - w / 2 - max(rx, ry) - 60
        except Exception:
            continue
        best.append((round(d), r.get('id'), w))
    print((x, y, k), sorted(best, key=lambda t: t[0])[:2])
