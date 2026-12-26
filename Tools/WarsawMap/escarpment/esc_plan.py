"""Where every piece of the escarpment stands, and the nav boxes of the slope. Plain Python; cm, Unreal axes.

    python esc_plan.py     checks the plan, writes Saved/Warsaw/escarpment/{placement.json, nav_line.json, plan.png}
"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import esc_line as E  # noqa: E402

HOME = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Escarpment'
KIT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawEscarpment/'
SPURS = [dict(name='S1', south=(500, 1500), north=(4500, 5500)), dict(name='S2', south=(-28000, -27000), north=(-24000, -23000))]


def bp(name):
    return '%s/BP_WAR_%s.BP_WAR_%s_C' % (HOME, name, name)


def norm(a, b):
    l = math.hypot(b[0] - a[0], b[1] - a[1])
    return (b[0] - a[0]) / l, (b[1] - a[1]) / l, l


def slope_pieces():
    """The slope is one system without gaps (gen_slope.py); every piece knows its own place."""
    return json.load(open(KIT + 'pieces.json'))


def spur_walls():
    out = []
    for s in SPURS:
        fronty = E.foot_y((s['south'][1] + s['north'][0]) / 2) - 700
        corner = []
        for side in ('south', 'north'):
            xa, xb = s[side]
            inner, outer = (xb, xa) if side == 'south' else (xa, xb)      # inner = at the front
            f0, f1 = (inner, E.foot_y(inner)), (outer, E.foot_y(outer))
            ux, uy, _ = norm(f0, f1)
            nx, ny = (uy, -ux) if side == 'north' else (-uy, ux)          # into the spur
            if (nx > 0) != (side == 'south'):
                nx, ny = -nx, -ny
            p = (f0[0] + nx * 166, f0[1] + ny * 166)
            t = (fronty - p[1]) / uy
            C = (p[0] + ux * t, fronty)
            top = (outer, E.top_y(outer))
            B = (top[0] + (-70 if side == 'south' else 70), top[1])
            corner.append(C)
            a, b = (B, C) if side == 'south' else (C, B)                  # local x so that local +y looks out of the spur
            vx, vy, ln = norm(a, b)
            n = max(1, round(ln / 930))
            for i in range(n):
                f = (i + 0.5) / n
                out.append(dict(name='Spur_Flank_' + ('B' if (i * 2 + len(out)) % 5 == 2 else 'A'), at=(a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f),
                                yaw=math.degrees(math.atan2(vy, vx)), scale=[ln / n / 930, 1, 1], group=s['name']))
            out.append(dict(name='Spur_Turret_' + ('B' if (side == 'south') == (s['name'] == 'S1') else 'A'), at=C, yaw=0.0 if side == 'north' else 90.0, group=s['name']))
        (x0, y0), (x1, y1) = corner
        # the front's outside is +y: local x runs towards north (yaw 0)
        for i in range(2):
            out.append(dict(name='Spur_Front', at=(x0 + (x1 - x0) * (i + 0.5) / 2, y0), yaw=0.0, scale=[(x1 - x0) / 2 / 1524, 1, 1], group=s['name']))
    return out


def stairs():
    return [dict(name='Stairs_' + n, at=E.frame(x)[:2], yaw=E.frame(x)[2]) for n, x in E.STAIRS.items()]


STAIR_BOX = {'North': (-310, 310), 'Mid': (-310, 310), 'South': (-310, 310)}
NORTH_END = 1800                         # the terrace of stair North reaches this far along the cliff (local x); infantry walks on it at normal cost
STRIP = (-9330.0, -8230.0, 330.0)        # x from, x to, depth up the slope: infantry walks here behind the power station wall


# ---------------------------------------------------------------------------- nav boxes
def world(fr, lx, d):
    """Slope frame (x along, d uphill) -> map."""
    x, y, yaw = fr[:3]
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return x + c * lx + s * d, y + s * lx - c * d


def local(fr, px, py):
    """Map -> slope frame (x along, d uphill)."""
    c, s = math.cos(math.radians(fr[2])), math.sin(math.radians(fr[2]))
    dx, dy = px - fr[0], py - fr[1]
    return c * dx + s * dy, s * dx - c * dy


def box(cx, cy, hx, hy, yaw, z0, z1, area):
    return dict(at=[round(cx, 1), round(cy, 1), (z0 + z1) / 2], half=[round(hx, 1), round(hy, 1), (z1 - z0) / 2], yaw=round(yaw, 3), area=area)


def raster(x0, x1, cell, keep):
    """Rectangles over the cells of the slope in x0..x1 for which keep(x, y) holds; merged greedily."""
    ys = [E.foot_y(x) for x in (x0, x1)] + [E.top_y(x) for x in (x0, x1)] + [p[1] for p in E.TOP + E.FOOT if x0 <= p[0] <= x1]
    y0, y1 = math.floor(min(ys) / cell) * cell, math.ceil(max(ys) / cell) * cell
    nx, ny = int(round((x1 - x0) / cell)), int(round((y1 - y0) / cell))
    g = [[E.top_y(x0 + (i + .5) * cell) - cell * .5 < y0 + (j + .5) * cell < E.foot_y(x0 + (i + .5) * cell) + cell * .5 and keep(x0 + (i + .5) * cell, y0 + (j + .5) * cell) for j in range(ny)] for i in range(nx)]
    out = []
    for i in range(nx):
        for j in range(ny):
            if not g[i][j]:
                continue
            best = None
            jmax = ny
            for i2 in range(i, nx):
                k = j
                while k < jmax and g[i2][k]:
                    k += 1
                jmax = k
                if jmax == j:
                    break
                area = (i2 - i + 1) * (jmax - j)
                if best is None or area > best[0]:
                    best = (area, i2, jmax)
            _, i2, j2 = best
            for a in range(i, i2 + 1):
                for b in range(j, j2):
                    g[a][b] = False
            out.append((x0 + i * cell, x0 + (i2 + 1) * cell, y0 + j * cell, y0 + j2 * cell))
    return out


RAMP_WINDOWS = [(-23600, -20350), (-8000, -5150), (10700, 14350)]
FLANKS = [(400, 5600), (-28100, -22900)]
BRINK_GAP = 35
# Tanks keep off the parapets of a ramp. HEAVY: how far from the centre line the middle of a heavy tank may come on the inside of a bend.
# The spinning Tiger was not caused by these boxes: the path points lay too high above the tank (gen_ways.py, ramp()).
MODE = {'karowa': 'long', 'ksiazeca': 'long'}                      # one long edge per straight stretch: without it a Tiger climbs the broken parapet of Karowa
MODE.update(m.split('=') for m in os.environ.get('ESC_MODE', '').split(',') if m)      # trials: karowa=none
HEAVY, INNER_MIN, OUTER, WALL_FACE, POST = {'karowa': 210, 'mostowa': 210, 'ksiazeca': 260}, 90, 110, 50, 70
HEAVY.update({k: int(v) for k, v in (m.split('=') for m in os.environ.get('ESC_HEAVY', '').split(',') if m)})
INNER = {k: r['width'] / 2 - 50 - HEAVY[k] - 200 for k, r in E.ramps().items()}


def ramp_side(rid):
    """Side (+1 / -1) of the inside of the bend."""
    R = E.ramps()[rid]
    h = [E.ramp_at(rid, s)[2] for s in range(0, int(R['length']), 100)]
    return 1 if sum((b - a + math.pi) % (2 * math.pi) - math.pi for a, b in zip(h, h[1:])) > 0 else -1


def off(rid, s, o):
    x, y, _ = E.ramp_at(rid, s)
    (xa, ya, _), (xb, yb, _) = E.ramp_at(rid, s - 160), E.ramp_at(rid, s + 160)
    a = math.atan2(yb - ya, xb - xa)
    return x - math.sin(a) * o, y + math.cos(a) * o


def inner_corners(rid):
    """Positions s of the corners on the inside: as few as possible with every side at least INNER_MIN off the wall face, evenly spread."""
    R, sd = E.ramps()[rid], ramp_side(rid)
    o, far, L = R['width'] / 2 - WALL_FACE - INNER[rid], R['width'] / 2 - WALL_FACE - INNER_MIN, R['length']
    L -= max(0.0, E.OPEN_SIDE.get((rid, sd), 0.0))

    def ok(a, b):
        p, q = off(rid, a, o * sd), off(rid, b, o * sd)
        for k in range(1, 12):
            m = (p[0] + (q[0] - p[0]) * k / 12, p[1] + (q[1] - p[1]) * k / 12)
            if E.ramp_near(m)[1] > far:
                return False
        return True
    step = 50.0
    n = int(L / step)
    best = {0: (0, 0.0, None)}                                       # fewest corners, then the most even sides
    for j in range(1, n + 1):
        c = [(best[i][0] + 1, best[i][1] + (j - i) ** 2, i) for i in range(max(0, j - 90), j) if i in best and ok(i * step, j * step)]
        if c:
            best[j] = min(c)
    out, j = [], n
    while j is not None:
        out.append(j * step)
        j = best[j][2]
    return out[::-1]


def ramp_edges():
    out = []
    for k, R in E.ramps().items():
        inner, hw = ramp_side(k), R['width'] / 2 - WALL_FACE
        n = round(R['length'] / 330)
        for i in range(n):                                           # the outside: a chain along the wall
            s = R['length'] * (i + 0.5) / n
            if s > R['length'] - E.OPEN_SIDE.get((k, -inner), -1.0) - 100:
                continue
            x, y = off(k, s, -inner * (hw - OUTER / 2))
            (xa, ya), (xb, yb) = off(k, s - 100, -inner * hw), off(k, s + 100, -inner * hw)
            h = E.deck_height(k, s)
            out.append(box(x, y, R['length'] / n / 2 + 45, OUTER / 2, math.degrees(math.atan2(yb - ya, xb - xa)), h - 120, h + 260, 'edge'))
        L = R['length']
        mode = MODE.get(k, 'posts')
        C = inner_corners(k)
        if mode == 'long':                                           # one long box per straight stretch of the inside
            e = HEAVY[k] + 200 + 5
            for a, b in zip(C, C[1:]):
                (xa, ya), (xb, yb) = off(k, a, inner * (e + 40)), off(k, b, inner * (e + 40))
                h = E.deck_height(k, (a + b) / 2)
                out.append(box((xa + xb) / 2, (ya + yb) / 2, math.hypot(xb - xa, yb - ya) / 2 + 20, 40, math.degrees(math.atan2(yb - ya, xb - xa)), h - 320, h + 460, 'edge'))
        spots = [(q, inner) for q in C[1:-1]] if mode == 'posts' else []
        spots += [(q, sd) for q in (30.0, L - 30.0) for sd in (-1, 1) if q < L - E.OPEN_SIDE.get((k, sd), 0.0)]
        for q, sd in spots:
            tip = min(HEAVY[k] + 200 * 1.4142, hw - 60) if sd == inner else hw - 110
            if (k, sd) == ('mostowa', inner) and q > L / 2:           # flush with the wall: 1.6 m further in it made a corner in the way to the street, where tanks lost 15 s
                tip = hw
            x, y = off(k, q, sd * (tip + POST * 1.4142))
            (xa, ya), (xb, yb) = off(k, q - 100, 0), off(k, q + 100, 0)
            h = E.deck_height(k, q)
            out.append(box(x, y, POST, POST, math.degrees(math.atan2(yb - ya, xb - xa)) + 45, h - 120, h + 260, 'edge'))
    return out


def tank_path(rid, radius):
    """Shortest way of a tank's middle along the ramp between the grown boxes (corners of the inside only): turn and distance per corner."""
    R, sd = E.ramps()[rid], ramp_side(rid)
    o = (R['width'] / 2 - WALL_FACE - INNER[rid] - radius) * sd
    P = [off(rid, s, o) for s in inner_corners(rid)]
    turn = []
    for a, b, c in zip(P, P[1:], P[2:]):
        t = math.atan2(c[1] - b[1], c[0] - b[0]) - math.atan2(b[1] - a[1], b[0] - a[0])
        turn.append(round(math.degrees((t + math.pi) % (2 * math.pi) - math.pi)))
    return turn, [round(math.hypot(b[0] - a[0], b[1] - a[1]) / 100, 1) for a, b in zip(P, P[1:])]


def nav_line():
    """Boxes: 'slope' = closed for vehicles, dear for infantry; 'stairs' = infantry only at normal cost."""
    out = []
    windows = sorted(RAMP_WINDOWS + [(400, 5600), (-28100, -23600)])
    stops = [(E.STAIRS[n] + a, E.STAIRS[n] + b, n) for n, (a, b) in STAIR_BOX.items()]
    x = -33000.0
    cuts = sorted(windows + [(a, b) for a, b, _ in stops])
    spans = []
    for a, b in cuts + [(33000.0, 33000.0)]:
        if a > x:
            spans.append((x, a))
        x = max(x, b)
    terrace = E.STAIRS['North'] + NORTH_END * math.cos(math.radians(E.frame(E.STAIRS['North'])[2]))
    kinks = sorted([p[0] for p in E.FOOT] + [terrace])
    for a, b in spans:
        pts = [a] + [k for k in kinks if a < k < b] + [b]
        for p, q in zip(pts, pts[1:]):
            n = max(1, round((q - p) / 6000))
            for i in range(n):
                u, v = p + (q - p) * i / n, p + (q - p) * (i + 1) / n
                m = (u + v) / 2
                fr = E.frame(m)
                # d from -20 to BRINK_GAP short of the brink: the navmesh adds the radius of the agent, and infantry needs the strip before the houses
                top = 1950 if E.STAIRS['North'] < m < terrace else fr[3] - BRINK_GAP       # below the terrace of stair North
                cx, cy = world(fr, 0, (top - 20) / 2)
                # the ends are cut square to the cliff; stairs need them exact, so the box is as long as the span on the cliff line
                out.append(box(cx, cy, (v - u) / 2 / math.cos(math.radians(fr[2])) + (0 if a in [s[1] for s in stops] or b in [s[0] for s in stops] else 40), (top + 20) / 2, fr[2], -200, 1500, 'slope'))
    for a, b in RAMP_WINDOWS + FLANKS:
        ramp = (a, b) in RAMP_WINDOWS

        def keep(px, py):
            k, d, s = E.ramp_near((px, py))
            inside_ramp = d < E.ramps()[k]['width'] / 2 + 60
            for n, x in list(E.STAIRS.items()):                     # not on the stairs and the strip behind the power station
                fr = E.frame(x)
                lx, d = local(fr, px, py)
                if abs(lx) < 380 or (n == 'South' and 0 < lx < 2300 and d < STRIP[2] + 60 and px < STRIP[1] + 40):
                    return False
            if 7000 < px < 10700 and py < E.top_y(px) + 50:          # beside the north stair the long box alone makes the edge
                return False
            return not inside_ramp
        for x0, x1, y0, y1 in raster(a - 900, b + 900, 100 if ramp else 200, keep):
            out.append(box((x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2, 0, -200, 1500, 'slope'))
    for n, x in E.STAIRS.items():
        fr = E.frame(x)
        d0 = 30 if n == 'South' else -430
        cx, cy = world(fr, 0, (d0 + 2700) / 2)
        out.append(box(cx, cy, 310, (2700 - d0) / 2, fr[2], -200, 1500, 'stairs'))
    fr = E.frame(E.STAIRS['North'])
    cx, cy = world(fr, (330 + NORTH_END) / 2, (1962 + 2780) / 2)
    out.append(box(cx, cy, (NORTH_END - 330) / 2, 409, fr[2], 700, 1500, 'stairs'))
    a, b, dep = STRIP                                                # the way out behind the power station wall
    fr = E.frame((a + b) / 2)
    cx, cy = world(fr, 0, dep / 2 - 10)
    out.append(box(cx, cy, (b - a) / 2 / math.cos(math.radians(fr[2])), dep / 2 + 10, fr[2], -200, 520, 'stairs'))
    fr = E.frame(E.STAIRS['South'])                                  # the flight that turns north
    cx, cy = world(fr, 310 + 350, 180)
    out.append(box(cx, cy, 350, 170, fr[2], -200, 900, 'stairs'))
    # nobody walks outside the parapet of that flight: a dead end between it and the power station, and its pier caught soldiers
    cx, cy = world(fr, 310 + 280, -260)
    out.append(box(cx, cy, 420, 240, fr[2], -200, 400, 'closed'))
    return out + ramp_edges()


def cut_strip(boxes):
    """The slope box over the strip starts behind it (areas of the same place would fight)."""
    out = []
    a, b, dep = STRIP
    for q in boxes:
        if q['area'] == 'slope' and q['yaw'] != 0 and abs(q['at'][0] - (a + b) / 2) < q['half'][0] + 400 and q['half'][0] > 300 and -10000 < q['at'][0] < -7900:
            t = math.radians(q['yaw'])                               # the near side moves uphill by the depth of the strip
            k = (dep + 30) / 2
            q = dict(q, at=[round(q['at'][0] + math.sin(t) * k, 1), round(q['at'][1] - math.cos(t) * k, 1), q['at'][2]], half=[q['half'][0], q['half'][1] - k, q['half'][2]])
        out.append(q)
    return out


# ---------------------------------------------------------------------------- goods yard (existing meshes only; tracks and points: package vault)
QUARRY, YARD, HANGAR = '/Game/QuarryEnv/Meshes/SM_Warehouse_', '/Game/RTS_Survival/Blueprints/Environment/Berlin/RailYardTarget/', '/Game/Hangar/Meshes/SM_TrainBoxCar'
# Blueprint: mesh, offset that puts the middle of the footprint on the pivot, footprint half sizes, extra turn of the mesh
GOODS_BP = {
    'Goods_Shed': (QUARRY + '3', (595, 1215, 0), (680, 1270), {}),
    'Goods_ShedLong': (QUARRY + '1', (379, 2007, 0), (435, 2055), {}),
    'Goods_Ramp': (YARD + 'SM_Berlin_RailRamp', (0, 0, 0), (505, 1126), {}),
    'Goods_Tower': (YARD + 'SM_Berlin_SwitchTower', (0, 0, 0), (416, 504), {}),
    'Goods_CarBody': (HANGAR + 'Rad', (0, 0, -80), (693, 172), {}),
    'Goods_CarTipped': (HANGAR + 'Green', (0, 230, 110), (693, 215), {'roll': 82.0})}
GOODS = [('Goods_Shed', (-18330, 28900), 0.0), ('Goods_ShedLong', (-27000, 34650), 95.7), ('Goods_Ramp', (-23200, 35050), 109.0), ('Goods_Tower', (-30100, 28650), 5.4),
         ('Goods_CarBody', (-20250, 27250), 12.0), ('Goods_CarBody', (-28900, 27700), -24.0), ('Goods_CarTipped', (-29700, 34250), 9.0)]


JUNCTION = (-18999.9, 32799.8, 21.7)                        # BP_WAR_RailJunction of Vault; positions below in its own space
YARD_PIECES = [('Goods_SignalBridge', (-1900, -377), 0.0), ('Goods_Coal_A', (-3000, 900), 15.0), ('Goods_Coal_B', (1900, 950), -30.0)]


def goods_json():
    return {'BP_WAR_' + n: dict(half=h, parts=[dict(comp='Mesh', mesh=m, loc=list(o), **t)]) for n, (m, o, h, t) in GOODS_BP.items()}


def check_goods():
    """Distance of every piece to the tracks, the roads, the station, the junction and the spawn of the late division."""
    L = json.load(open(E.LAYOUT))
    lines = [(p['id'], p['points'], 300 if p.get('wa') == 'rail' else p['width'] / 2 + 60) for p in L['paths'] if p.get('wa') == 'rail' or p['kind'] == 'road']
    bad = 0
    for n, (x, y), yaw in GOODS:
        hx, hy = GOODS_BP[n][2]
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        P = [(x + c * a * hx - s * b * hy, y + s * a * hx + c * b * hy) for a in (-1, -.5, 0, .5, 1) for b in (-1, -.5, 0, .5, 1)]
        near = min((E.line_dist(q, pts) - w, i) for i, pts, w in lines for q in P)
        a = math.radians(6)
        st = min(max(abs((q[0] + 15300) * math.cos(a) + (q[1] - 29000) * math.sin(a)) - 1500, abs(-(q[0] + 15300) * math.sin(a) + (q[1] - 29000) * math.cos(a)) - 2700) for q in P)
        spots = min(min(math.hypot(q[0] + 19000, q[1] - 32800) - 900, math.hypot(q[0] + 29500, q[1] - 31500) - 1000) for q in P)
        ok = near[0] > 0 and st > 400 and spots > 0
        bad += not ok
        print('goods %-16s nearest %s %.0f, station %.0f, junction or spawn %.0f%s' % (n, near[1], near[0], st, spots, '' if ok else '  BAD'))
    return bad


# ---------------------------------------------------------------------------- all actors
def actors():
    out = []

    def add(label, name, at, yaw=0.0, z=0.0, ground=False, scale=1.0, tags=(), **kw):
        out.append(dict({'label': 'WAR_ESC_' + label, 'class': bp(name), 'at': [round(at[0], 1), round(at[1], 1), z], 'yaw': round(yaw, 3), 'scale': scale,
                         'ground': ground, 'tags': list(tags), 'props': {}}, **kw))
    for n, m in slope_pieces().items():
        add('Slope_%s_%s' % (n, m['kind']), 'Esc_' + n, m['at'])
    for i, m in enumerate(spur_walls()):
        add('%s_%02d_%s' % (m['group'], i, m['name'][5:]), 'Esc_' + m['name'], m['at'], m['yaw'], scale=m.get('scale', 1.0))
    for m in stairs():
        add(m['name'], 'Esc_' + m['name'], m['at'], m['yaw'])
    for rid, n in (('karowa', 'Karowa'), ('mostowa', 'Mostowa'), ('ksiazeca', 'Ksiazeca')):
        x, y, _ = E.ramp_at(rid, E.ramps()[rid]['length'] / 2)
        add('Ramp_' + n, 'Ramp_' + n, (round(x / 100) * 100, round(y / 100) * 100))
    add('NavLine', 'Esc_NavLine', (0, 0))
    add('Church', 'Florian_Church', (2500, 23600), ground=True, tags=['WAR_Church'])
    add('Station', 'PragaStation', (-15300, 29000), yaw=6.0, ground=True, tags=['WAR_PragaStation'])
    for i, (x, y, rx, ry, dp, k) in enumerate(E.PITS):
        add('Zoo_%d' % (i + 1), 'Zoo_%d' % (i + 1), (x, y))
    for i, (n, at, yaw) in enumerate(GOODS):
        add('%s_%d' % (n, i), n, at, yaw=yaw, ground=True)
    for i, t in enumerate(json.load(open(E.OUT + 'goods_tracks.json'))):      # gen_goods.py: worn tracks on the lines of the package Vault
        add('Goods_Track_' + t['name'].split('_')[-1], t['name'][7:], t['at'], ground=True)
    for n, (x, y), turn in YARD_PIECES:
        c, s = math.cos(math.radians(JUNCTION[2])), math.sin(math.radians(JUNCTION[2]))
        add(n, n, (JUNCTION[0] + c * x - s * y, JUNCTION[1] + s * x + c * y), JUNCTION[2] + turn, ground=True)
    add('PalmHouse', 'PalmHouse', (-23700, -35800), ground=True, tags=['WAR_PalmHouse'])
    return out


# ---------------------------------------------------------------------------- checks
def covered(q, x, y, grow=0.0):
    c, s = math.cos(math.radians(q['yaw'])), math.sin(math.radians(q['yaw']))
    dx, dy = x - q['at'][0], y - q['at'][1]
    return abs(c * dx + s * dy) <= q['half'][0] + grow and abs(-s * dx + c * dy) <= q['half'][1] + grow


def check_nav(N):
    """Every point of the slope that is no ramp must lie in a box (15 cm holes do not matter); no box may lie on a carriageway;
    'slope' may not lie on the stairs."""
    holes, on_ramp, on_stairs = [], 0, 0
    S = [q for q in N if q['area'] == 'slope']
    T = [q for q in N if q['area'] == 'stairs']
    for k, R in E.ramps().items():                                   # what is left for the middle of a heavy tank
        hw = R['width'] / 2 - WALL_FACE - 200
        print('nav: %s, middle of a heavy tank from %.0f cm (inside) to %.0f cm (outside) of the centre line; corners turn %s degrees, %s m apart' % ((k, hw - INNER[k], hw - OUTER) + tank_path(k, 200)))
        assert hw - INNER[k] > 100
    for x in range(-31000, 31001, 100):
        for y in range(int(E.top_y(x)) + 50, int(E.foot_y(x)) - 49, 100):
            k, d, _ = E.ramp_near((x, y))
            w = E.ramps()[k]['width'] / 2
            sl, st = any(covered(q, x, y, 8) for q in S), any(covered(q, x, y, 8) for q in T)
            if d < w - 60:
                on_ramp += sl or st
            elif d > w + 260 and not sl and not st:
                holes.append((x, y))
            on_stairs += any(covered(q, x, y, -10) for q in S) and any(covered(q, x, y, -10) for q in T)
    print('nav: open slope cells %d %s, boxes on a carriageway %d, slope boxes on the stairs %d' % (len(holes), holes[:6], on_ramp, on_stairs))
    flat = [q for q in N if min(q['half']) < 10]
    if flat:
        print('nav: empty boxes', flat[:3])
    return len(holes) + on_ramp + on_stairs + len(flat)


def check():
    """The crown line must run without a gap from the south end to the north end, except where a ramp, a stair or a spur stands."""
    P, bad, wall = list(slope_pieces().values()), 0, 0.0
    allowed = [(x - 760, x + (1840 if n == 'North' else 760)) for n, x in E.STAIRS.items()] + [(sp['south'][0] - 300, sp['north'][1] + 300) for sp in SPURS]
    for a, b in zip(P, P[1:]):
        x0, x1 = a['crown'][2], b['crown'][0]
        k, d, _ = E.ramp_near(((x0 + x1) / 2, E.top_y((x0 + x1) / 2) + 800))
        ok = x1 - x0 < 15 or d < E.ramps()[k]['width'] / 2 + 100 or any(p - 400 <= x0 and x1 <= q + 400 for p, q in allowed)
        if not ok:
            bad += 1
            print('CROWN gap', a['kind'], b['kind'], x0, x1)
    wall = sum(math.hypot(m['crown'][2] - m['crown'][0], m['crown'][3] - m['crown'][1]) for m in P)
    print('slope pieces %d, crown wall %.0f m, triangles %d, gaps %d' % (len(P), wall / 100, sum(m['tris'] for m in P), bad))
    return bad


def draw(N):
    """plan.png: the whole slope in two strips, 1 px = 20 cm."""
    from PIL import Image, ImageDraw
    K, H = 20.0, 15500
    im = Image.new('RGB', (int(32500 / K), int(2 * H / K)), 'white')
    dr = ImageDraw.Draw(im)
    for k, x0 in enumerate((-32000, 0)):
        T = lambda p: ((p[0] - x0) / K, (p[1] + 12800) / K + k * H / K)
        see = lambda x: x0 - 500 < x < x0 + 33000
        for q in N:
            if see(q['at'][0]):
                c, s = math.cos(math.radians(q['yaw'])), math.sin(math.radians(q['yaw']))
                P = [T((q['at'][0] + c * a * q['half'][0] - s * b * q['half'][1], q['at'][1] + s * a * q['half'][0] + c * b * q['half'][1])) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
                dr.polygon(P, fill=(240, 205, 190) if q['area'] == 'slope' else (150, 215, 150) if q['area'] == 'stairs' else (240, 220, 120), outline=(190, 130, 110))
        for L in (E.TOP, E.FOOT):
            dr.line([T(q) for q in L], fill='black', width=2)
        for n, m in slope_pieces().items():
            c = m['crown']
            if see(c[0]):
                dr.line([T(c[:2]), T(c[2:])], fill='blue', width=4)
                dr.text(T((m['at'][0] - 300, m['at'][1])), n + ' ' + m['kind'], fill='blue')
        for m in spur_walls():
            if see(m['at'][0]):
                a, h = math.radians(m['yaw']), 465 * (m.get('scale') or [1])[0] if 'Flank' in m['name'] else 762 if 'Front' in m['name'] else 60
                u, v = (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))
                x, y = m['at']
                dr.line([T((x - u[0] * h, y - u[1] * h)), T((x + u[0] * h, y + u[1] * h))], fill='red', width=4)
                dr.line([T((x, y)), T((x + v[0] * 250, y + v[1] * 250))], fill='red', width=2)
        for r in E.ramps().values():
            dr.line([T(q) for q in r['line']], fill='green', width=3)
        L = json.load(open(E.LAYOUT))
        for f in L.get('features', L.get('objects', [])):
            if isinstance(f, dict) and all(q in f for q in ('x', 'y')) and see(f['x']) and -12800 < f['y'] < 2700:
                w, h = f.get('w', 200) or 200, f.get('h', 200) or 200
                a, b = T((f['x'] - w / 2, f['y'] - h / 2)), T((f['x'] + w / 2, f['y'] + h / 2))
                dr.rectangle([a, b], outline=(130, 130, 130))
    im.save(E.OUT + 'plan.png')


if __name__ == '__main__':
    if len(sys.argv) > 1:                                # a trial: only the boxes, into another file
        json.dump(cut_strip(nav_line()), open(sys.argv[1], 'w'), indent=0)
        sys.exit()
    bad = check()
    A = actors()
    N = cut_strip(nav_line())
    # the terrain agent reads placement.json at any time: it may only name Blueprints that are in Unreal already
    content = E.ROOT + 'Content/RTS_Survival/Blueprints/Environment/Warsaw/Escarpment/'
    missing = sorted({a['class'].split('.')[0].rsplit('/', 1)[1] for a in A if not os.path.exists(content + a['class'].split('.')[0].rsplit('/', 1)[1] + '.uasset')})
    target = 'placement_next.json' if missing else 'placement.json'
    print('writes', target, 'not imported yet: %d %s' % (len(missing), missing[:4]) if missing else '')
    json.dump(dict(package='Escarpment', prefix='WAR_ESC_', actors=A), open(E.OUT + target, 'w'), indent=1)
    json.dump(N, open(E.OUT + 'nav_line.json', 'w'), indent=0)
    bad += check_nav(N) + check_goods()
    json.dump(goods_json(), open(E.OUT + 'goods.json', 'w'), indent=1)
    print('actors', len(A), 'nav boxes', len(N), {a: sum(1 for q in N if q['area'] == a) for a in ('slope', 'stairs', 'edge', 'closed')})
    draw(N)
    sys.exit(1 if bad else 0)
