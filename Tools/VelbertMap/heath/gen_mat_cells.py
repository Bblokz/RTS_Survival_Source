"""Round 6, step 1 (Blender 4.0, background): 16 cells for plants that must not read as discs from above: torn mats, combed straw, fallen fern.
Uses the builders of gen_plant_cells.py and of the Kursk set (read only).
    blender -b --factory-startup -P gen_mat_cells.py [-- --only 0,3 --samples 48]   -> V:/RR_Velbert/heath/mats/cells/cell_XX_{D,N,O}.png, mats/cells.json"""
SRC = 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/gen_plant_cells.py'
text = open(SRC, encoding='utf-8').read()
a, b_ = text.index('# name, view, metres of the cell'), text.index('def render_cell(i):')
head, tail = text[:a].replace("OUT = 'V:/RR_Velbert/heath/'", "OUT = 'V:/RR_Velbert/heath/mats/'"), text[b_:]
exec(compile(head, 'heath_cells', 'exec'), globals())

VIOLET = pal((88, 58, 84), (134, 94, 128), (170, 132, 158))
VIOLET_DRY = pal((112, 84, 84), (150, 118, 112), (180, 152, 140))
NEEDLE = pal((52, 54, 36), (80, 82, 52), (110, 108, 74))
TWIG = pal((36, 30, 27), (56, 46, 40), (80, 68, 60))
WIND = Vector((0.86, 0.5, 0))


class Blob:
    """Uneven outline: overlapping lobes with bites taken out. value(x, y) is 0 at the edge and 1 well inside."""

    def __init__(self, r, half, n, flat=0.7, bites=3, turn=0.0, bow=0.0):
        self.L, self.H = [], []
        c, s = math.cos(turn), math.sin(turn)
        for k in range(n):
            u = (k + 0.5) / n * 2 - 1 + r.uniform(-0.18, 0.18)
            x, y = u * half * 0.62, (r.uniform(-1, 1) * 0.42 * flat + bow * (u * u - 0.4)) * half
            self.L.append((x * c - y * s, x * s + y * c, half * r.uniform(0.27, 0.47)))
        for _ in range(bites):
            a, q = r.uniform(0, 6.28), half * r.uniform(0.25, 0.85)
            self.H.append((math.cos(a) * q, math.sin(a) * q * flat, half * r.uniform(0.09, 0.22)))
        self.ph = [r.uniform(0, 6.28) for _ in range(6)]
        self.half = half

    def value(self, x, y):
        k = 5.0 / self.half
        w = 0.16 * math.sin(2.1 * k * x + self.ph[0]) * math.sin(2.7 * k * y + self.ph[1]) + 0.10 * math.sin(5.2 * k * x + self.ph[2] + 2 * math.sin(k * y)) * math.sin(4.7 * k * y + self.ph[3])
        v = max(1 - math.hypot(x - a, y - b) / q for a, b, q in self.L) + w
        for a, b, q in self.H:
            v = min(v, (math.hypot(x - a, y - b) / q - 1) * 0.5 + 0.6 * w)
        m = max(abs(x), abs(y)) / self.half
        return min(1.0, v * 2.2) if m < 0.93 else -1.0

    def spot(self, r, thin=0.15):
        while True:
            x, y = r.uniform(-1, 1) * self.half, r.uniform(-1, 1) * self.half
            v = self.value(x, y)
            if v > 0 and r.random() < thin + v:
                return x, y, v

    def drift(self, x, y, i=4):
        """Slow change over the mat, -1 to 1: old parts, green parts."""
        k = 3.4 / self.half
        return math.sin(k * x + self.ph[i]) * math.cos(1.3 * k * y + self.ph[(i + 1) % 6])


def heath_mat(n_lobes, flat, bites, bow=0.0, old=0.0, density=300, turn=0.0):
    def fn(b):
        r, half = b.r, b.limit
        o = Blob(r, half, n_lobes, flat, bites, turn, bow)
        area = sum(o.value(r.uniform(-1, 1) * half, r.uniform(-1, 1) * half) > 0 for _ in range(4000)) / 4000 * (2 * half) ** 2
        for _ in range(int(area * density * 2.0)):                         # what lies under it: dead needles and twigs, nearly closed
            x, y, v = o.spot(r, 0.05)
            a, ln = r.uniform(0, 6.28), r.uniform(0.05, 0.13)
            z = 0.02 * r.random()
            d = Vector((math.cos(a), math.sin(a), 0))
            b.ribbon([Vector((x, y, z)), Vector((x, y, z)) + d * ln * 0.5, Vector((x, y, z)) + d * ln], [0.018, 0.024, 0.004], TWIG if r.random() < 0.7 else NEEDLE, Vector((-d.y, d.x, 0)), r.uniform(0.6, 1.0))
        for _ in range(int(area * density)):
            x, y, v = o.spot(r)
            k = o.drift(x, y) + r.gauss(0, 0.25)
            dead = k < -0.45 + 1.1 * old
            green = 0.16 + 0.62 * min(1, max(0, (0.25 - k) / 0.6))              # flowers in one part of the mat, bare green shoots in another
            d = Vector((r.gauss(0, 0.5), r.gauss(0, 0.5), r.uniform(0.25, 0.9))) + WIND * 0.45
            p = Vector((x, y, 0.03 + 0.16 * v * r.uniform(0.6, 1.1)))
            bells = None if r.random() < (0.8 if dead else green) else (VIOLET if r.random() < 0.78 - 0.5 * old else VIOLET_DRY)
            sprig(b, p, d, r.uniform(0.09, 0.17), ASH if dead else NEEDLE if r.random() < 0.7 else HEATH, bells, hair=0.026, n=8)
            if bells and r.random() < 0.85:                                # the flower spike lies on top: that is what is seen from 30 m
                q = p + Vector((0, 0, 0.07))
                e = d.normalized() * r.uniform(0.09, 0.15)
                e.z *= 0.3
                for t in range(4):
                    b.ball(q + e * (t / 3), 0.021 - 0.003 * t, bells, 0.35 + 0.18 * t, r.uniform(0.85, 1.15), 0.8, 0.3, 5)
        for _ in range(int(area * (10 + 30 * old))):                        # bare grey stems lie across
            x, y, v = o.spot(r)
            a, ln = r.gauss(0.5, 0.8), r.uniform(0.12, 0.34)
            e = Vector((x + math.cos(a) * ln, y + math.sin(a) * ln, 0.14))
            if o.value(e.x, e.y) > -0.2:
                b.tube([Vector((x, y, 0.08)), Vector((x, y, 0.10)).lerp(e, 0.5) + Vector((0, 0, 0.09)), e], [0.007, 0.006, 0.002], ASH, r.uniform(0.7, 1.0), 4)
    return fn


def straw_mat(n_lobes, flat, bites, density, comb=0.5, length=(0.22, 0.5), tufts=0):
    """Dead grass that the wind has laid over: all blades run more or less one way."""
    def fn(b):
        r, half = b.r, b.limit
        o = Blob(r, half * 0.92, n_lobes, flat, bites)
        seats = [o.spot(r, 0.6) for _ in range(tufts)] if tufts else None
        area = 2.2 * half * half * flat
        for _ in range(int(area * density)):
            if seats:
                x, y, v = r.choice(seats)
                x, y = x + r.gauss(0, 0.05), y + r.gauss(0, 0.05)
            else:
                x, y, v = o.spot(r)
            yaw = math.atan2(WIND.y, WIND.x) + r.gauss(0, comb) + 0.5 * o.drift(x, y)
            ln = r.uniform(*length) * (0.6 + 0.4 * v)
            pts = b.arc((x - math.cos(yaw) * ln * 0.4, y - math.sin(yaw) * ln * 0.4, 0.01), yaw, ln, r.uniform(18, 58), r.uniform(30, 80), 6, 0.10)
            pts = [q if max(abs(q.x), abs(q.y)) < half else pts[0] for q in pts]
            w = r.uniform(0.012, 0.022)
            b.ribbon(pts, [w * (1 - (i / 5) ** 2) + 0.002 for i in range(6)], (FESCUE, MEADOW, ASH)[0 if r.random() < 0.62 else 1 if r.random() < 0.7 else 2], Vector((-math.sin(yaw), math.cos(yaw), 0)), r.uniform(0.62, 1.12), 0.25)
    return fn


def fern_plant(n, spread, pale, turn=0.0):
    """Bracken from above in late autumn: fronds to one side, no two alike, some broken."""
    def fn(b):
        r, half = b.r, b.limit
        for k in range(n):
            a = turn + spread * ((k + 0.5) / n - 0.5) + r.uniform(-0.25, 0.25)
            d = Vector((math.cos(a), math.sin(a), r.uniform(-0.10, 0.15)))
            ln = half * r.uniform(0.75, 1.45)
            root = Vector((-math.cos(turn) * half * 0.42 + r.gauss(0, 0.05), -math.sin(turn) * half * 0.42 + r.gauss(0, 0.05), 0.10 + 0.05 * k))
            reach = max(abs(root.x + d.x * ln), abs(root.y + d.y * ln)) / half
            ln *= min(1.0, 0.98 / reach)
            up = Vector((r.uniform(-0.45, 0.45), r.uniform(-0.45, 0.45), 1))
            old = r.random() < pale
            frond(b, root, d, up, ln, BRACK_PALE if old else BRACK, r.uniform(0.05, 0.45 if old else 0.2), r.uniform(0.65, 1.05), r.uniform(0.05, 0.35))
    return fn


def fern_mat(b):
    """Last year's fern, laid flat by rain."""
    r, half = b.r, b.limit
    o = Blob(r, half, 4, 0.75, 2)
    for k in range(17):
        x, y, v = o.spot(r, 0.4)
        a = r.gauss(0.4, 1.0)
        ln = half * r.uniform(0.45, 0.8)
        d = Vector((math.cos(a), math.sin(a), 0.02))
        root = Vector((x, y, 0.02 + 0.012 * k)) - d * ln * 0.5
        if max(abs(root.x), abs(root.y), abs(root.x + d.x * ln), abs(root.y + d.y * ln)) > half * 0.98:
            continue
        frond(b, root, d, (r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3), 1), ln, BRACK_PALE if r.random() < 0.55 else BRACK, r.uniform(0.15, 0.55), r.uniform(0.6, 1.0), 0.05)


def row(clumps, high, dead):
    """A low uneven row of heather, seen from the side: never one round bush."""
    def fn(b):
        r = b.r
        for k in range(clumps):
            x = b.limit * ((k + r.random()) / clumps * 1.7 - 0.85)
            h = high * r.uniform(0.45, 1.0)
            for _ in range(7):
                yaw, elev = (0 if r.random() < 0.62 else math.pi) + r.uniform(-0.7, 0.7), r.uniform(28, 88)
                stem = b.arc((x, r.gauss(0, 0.05), 0), yaw, h * r.uniform(0.7, 1.1), elev, 12, 6, 0.14)
                b.tube(stem, [0.007 - 0.0008 * i for i in range(6)], ASH if dead else WOOD, 0.9, 4)
                for i in range(1, 6):
                    for _k in range(3):
                        d = (stem[i] - stem[i - 1]).normalized() + Vector((r.uniform(-0.8, 0.8), r.uniform(-0.6, 0.6), r.uniform(0, 0.7)))
                        q = r.random()
                        sprig(b, stem[i], d, r.uniform(0.06, 0.13), ASH if dead and q < 0.6 else NEEDLE, None if q < (0.8 if dead else 0.25) else VIOLET if q < 0.8 else VIOLET_DRY, hair=0.018, n=9)
    return fn


def straw_lean(b):
    r = b.r
    for k in range(26):
        yaw = (0 if r.random() < 0.82 else math.pi) + r.uniform(-0.5, 0.5)
        lock(b, (-b.limit * 0.35 + r.gauss(0, 0.07), r.gauss(0, 0.05), 0), yaw, r.uniform(0.3, 0.8), r.uniform(32, 84), r.uniform(25, 75), 0.06, 0.017, FESCUE if r.random() < 0.7 else MEADOW, blades=5)


CELLS = [
    ('HeathTopA', 'top', 3.0, heath_mat(5, 0.85, 4), 0.82), ('HeathTopB', 'top', 3.0, heath_mat(6, 0.42, 3, bow=0.45), 0.82), ('HeathTopC', 'top', 2.6, heath_mat(4, 1.0, 5, turn=0.9), 0.82), ('HeathTorn', 'top', 2.0, heath_mat(6, 1.0, 8, density=260), 0.84),
    ('HeathDead', 'top', 2.2, heath_mat(5, 0.8, 5, old=1.0, density=260), 0.88), ('HeathRow', 'side', 1.5, row(8, 0.40, False), 0.82), ('HeathDeadRow', 'side', 1.3, row(7, 0.42, True), 0.88), ('StrawTopA', 'top', 1.5, straw_mat(3, 0.7, 1, 420, 0.55, tufts=7), 0.74),
    ('StrawTopB', 'top', 1.5, straw_mat(4, 0.45, 2, 520, 0.4, (0.25, 0.6), tufts=9), 0.74), ('StrawMat', 'top', 2.4, straw_mat(5, 0.62, 0, 300, 0.5, (0.35, 0.85), tufts=26), 0.78), ('StrawLean', 'side', 0.95, straw_lean, 0.72), ('FernTopA', 'top', 1.7, fern_plant(5, 3.4, 0.35, 0.3), 0.72),
    ('FernTopB', 'top', 1.7, fern_plant(4, 2.2, 0.6, 2.4), 0.74), ('FernMat', 'top', 2.2, fern_mat, 0.78), ('Fringe', 'side', 1.16, fringe, 0.74), ('Roots', 'side', 1.10, roots, 0.86),
]
exec(compile(tail, 'heath_cells_tail', 'exec'), globals())
