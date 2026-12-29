"""Where everything of the package Bridges stands on Ger_Velbert: the only source of positions. Blender and Unreal scripts import it.

    python brg_plan.py        writes V:/RR_Velbert/bridges/abutments.json (the agreement with `terrain`) and prints the stations

Axes as in the layout: x north, y east, centimetres. A local frame per piece: +x along the piece from its first to its second layout end,
+y to the right of that (south for every crossing: the side the game camera sees), z 0 = deck. Stations s are metres along +x from the centre.
"""
import json
import math

LAYOUT = 'D:/UE5Projects/RTS_Survival/MapDesigner/MissionIdeas/decoy/decoy_C.layout.json'
OUT = 'V:/RR_Velbert/bridges/'
_L = json.load(open(LAYOUT))
_F = {f['id']: f for f in _L['features'] if f.get('kind') == 'ramp'}
_PADS = _L['elevation']['pads']
RISE = 900.0
CROSSINGS = ('hb1', 'hb2', 'nb1', 'nb2', 'f1', 'f2')
RAMPS = ('r1', 'r2', 'r3', 'r4', 'r5', 'r6')
# stair: (footbridge, station of its foot on the deck line of that bridge). The layout starts the stairs over the ravine; see DECISION
STAIRS = {'s1': ('f1', -25.0), 's2': ('f1', 23.6), 's3': ('f2', -17.5), 's4': ('f2', 27.0)}
FLIGHTS, STEPS, LANDING = 5, 12, 1.8           # five flights of twelve steps of 15 cm


def frame(i):
    """centre (cm), yaw in degrees, length in metres of a layout piece."""
    if i in STAIRS:
        f, s = STAIRS[i]
        a, b = at(f, s), _F[i]['ends'][1]
    else:
        a, b = _F[i]['ends']
    return ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), math.hypot(b[0] - a[0], b[1] - a[1]) / 100


def at(i, s, v=0.0):
    """World xy (cm) of station s, offset v (metres)."""
    c, yaw, _ = frame(i)
    k, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return [round(c[0] + 100 * (s * k - v * q), 1), round(c[1] + 100 * (s * q + v * k), 1)]


def _signed(poly, p):
    best, inside = 1e18, False
    for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
        dx, dy = x1 - x0, y1 - y0
        t = max(0.0, min(1.0, ((p[0] - x0) * dx + (p[1] - y0) * dy) / max(1e-9, dx * dx + dy * dy)))
        best = min(best, math.hypot(p[0] - x0 - t * dx, p[1] - y0 - t * dy))
        if (y0 > p[1]) != (y1 > p[1]) and p[0] < dx * (p[1] - y0) / dy + x0:
            inside = not inside
    return -best if inside else best


def natural(p):
    """Ground of the layout in cm before ramps, bridges and stairs are cut in: hills, ravines, spurs with their straight sides."""
    z = 0.0
    for q in _PADS:
        k = 1 - max(0.0, _signed(q['polygon'], p)) / (100 * q['blend_m'])
        if k > 0:
            z = min(z, 100 * q['height_m'] * k) if q['height_m'] < 0 else max(z, 100 * q['height_m'] * k)
    return z


def ravine(i, v=0.0):
    """Stations of (west rim, west bed edge, east bed edge, east rim) on the line v metres beside the axis."""
    L = frame(i)[2]
    pts = [(-L / 2 + L * k / 1200, natural(at(i, -L / 2 + L * k / 1200, v))) for k in range(1201)]
    low, bed = [s for s, z in pts if z < -4], [s for s, z in pts if z < -796]
    return [round(q, 2) for q in (low[0], bed[0], bed[-1], low[-1])]


def stair_height(i, s):
    """Height in cm of the stair's walking line at station s (its foot is at -length / 2)."""
    L = frame(i)[2]
    run = (L - (FLIGHTS - 1) * LANDING) / FLIGHTS
    d, z = s + L / 2, 0.0
    for k in range(FLIGHTS):
        a = k * (run + LANDING)
        if d <= a:
            break
        z = RISE * (k + min(1.0, (d - a) / run)) / FLIGHTS
    return z


def ramp_height(i, s):
    L = frame(i)[2]
    return RISE * min(1.0, max(0.0, (s + L / 2) / L))


def rect(i, s0, s1, v0, v1):
    return [at(i, s0, v0), at(i, s1, v0), at(i, s1, v1), at(i, s0, v1)]


# ---- what terrain has to do ----------------------------------------------------------------------------------------------
def crossing(i):
    c, yaw, L = frame(i)
    wide = i[0] != 'f'
    half, body = (6.0, 7.2) if wide else (2.5, 3.0)
    rims = {str(v): ravine(i, v) for v in (-body, 0.0, body)}
    w, e = rims['0.0'][0], rims['0.0'][3]
    s0, s1 = (-L / 2, L / 2) if wide else (STAIRS['s1' if i == 'f1' else 's3'][1], STAIRS['s2' if i == 'f1' else 's4'][1])
    return dict(id=i, centre=[round(q, 1) for q in c], yaw=round(yaw, 3), length_m=round(L, 2), clear_width_m=2 * half, body_width_m=2 * body, deck_z=0,
                deck_from_to_m=[round(s0, 2), round(s1, 2)], ends_world=[at(i, s0), at(i, s1)], rim_stations_m=rims,
                abutment_faces_m=[round(w + 1.6, 2), round(e - 1.6, 2)],
                ground=([dict(why='road meets the deck flush: level, no bump', polygon=rect(i, s0 - 6, s0 + 1, -half - 1.5, half + 1.5), z=0),
                         dict(why='same, other end', polygon=rect(i, s1 - 1, s1 + 6, -half - 1.5, half + 1.5), z=0)] if wide else [])       # footbridges end on their stairs
                + [dict(why='under the deck on land, never above it', polygon=rect(i, s0 + (1 if wide else 0), w, -half - 0.6, half + 0.6), z=-25),
                   dict(why='same, other end', polygon=rect(i, e, s1 - (1 if wide else 0), -half - 0.6, half + 0.6), z=-25)])


def stair(i):
    c, yaw, L = frame(i)
    prof = [dict(s=round(-L / 2 + L * k / 60, 2), axis=at(i, -L / 2 + L * k / 60), stair_z=round(stair_height(i, -L / 2 + L * k / 60)),
                 ground_z=round(stair_height(i, -L / 2 + L * k / 60) - 30), layout_hill_z=round(natural(at(i, -L / 2 + L * k / 60)))) for k in range(0, 61, 3)]
    south = 1 if i in ('s2', 's4') else -1                # local side that looks south, to the camera
    return dict(id=i, foot=at(i, -L / 2), top=at(i, L / 2), top_z=900, yaw=round(yaw, 3), length_m=round(L, 2), clear_width_m=5.0, profile=prof,
                corridor='|v| <= 2.6 m: ground at ground_z (30 cm under the steps); from 1 m beyond the top: level at 900',
                north_side='my wall stands at 2.6 to 4.4 m beside the axis: step up to the hill inside that thickness, any height',
                south_side='my wall is only 1.6 m high there; above it lay the hill back at about 1:1 (40 to 45 degrees), else it hides the stair from the camera',
                south_is_local_y=south)


def ramp(i):
    c, yaw, L = frame(i)
    prof = []
    for k in range(0, 21):
        s = -L / 2 + L * k / 20
        prof.append(dict(s=round(s, 2), axis=at(i, s), ramp_z=round(ramp_height(i, s)), layout_side_z=[round(natural(at(i, s, v))) for v in (-9.0, 9.0)]))
    return dict(id=i, foot=at(i, -L / 2), top=at(i, L / 2), yaw=round(yaw, 3), length_m=round(L, 2), clear_width_m=13.0, profile=prof,
                corridor='|v| <= 6.8 m: ramp_z exactly, straight from foot to top, no cross fall',
                sides='my retaining walls stand at 6.6 to 8.6 m beside the axis on both sides, gutter and kerb on top: step down (or up) to the ground beside the ramp '
                      'between 7.0 and 8.2 m, any height. No bank of earth outside is needed; a low one (up to 1.5 m) is welcome')


def main():
    out = dict(
        package='Bridges', version=1, units='cm, x north, y east; stations s and offsets v in metres in the local frame of each piece (+x first to second end, +y right of it)',
        rule='Heights are finished ground. Decks, stair tops and ramps are as in the layout; collision of every deck is one flat sheet at exactly z 0.',
        ravine='Bed -800 (+-30), rims within 1 m of rim_stations_m at every crossing. Inside |v| <= body_width / 2 + 5 m of a crossing keep the plain layout slope: my abutments, wing walls and '
               'revetments stand there; no cliff kit of `heath` closer than that. Piers stand on the bed and reach 1.5 m into it.',
        navigation='My Blueprints bring their own nav boxes (width classes, edge strips, stairs and footbridges for infantry only, both states of hb2). Terrain adds none on decks, stairs and ramp '
                   'edges. The boxes of hb2 only work when the navmesh was built with BP_VEL_BrokenBridge in the map: build it after placing, state 0 is right.',
        broken_bridge='hb2 keeps its northern 7 m (local y -6 to +1); the southern 5 m are torn away between the rims.',
        decisions=['The layout starts the stairs s1..s4 over the ravine or on the footbridge. They now start on the footbridge line just behind the rim and still end exactly at their layout tops; '
                   'the footbridges end where the stairs start (the layout ends of f1 and f2 lie under the first steps).'],
        crossings=[crossing(i) for i in CROSSINGS], stairs=[stair(i) for i in STAIRS], ramps=[ramp(i) for i in RAMPS])
    for x in out['crossings']:
        print(x['id'], 'L', x['length_m'], 'yaw', x['yaw'], 'deck', x['deck_from_to_m'], 'rims', x['rim_stations_m'])
    for x in out['stairs']:
        print(x['id'], x['foot'], x['top'], 'L', x['length_m'], 'yaw', x['yaw'], [(p['s'], p['stair_z'], p['layout_hill_z']) for p in x['profile'][::2]])
    for x in out['ramps']:
        print(x['id'], 'L', x['length_m'], [(p['ramp_z'], p['layout_side_z']) for p in x['profile'][::2]])
    json.dump(out, open(OUT + 'abutments.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
