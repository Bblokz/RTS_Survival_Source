"""Building blocks of the Velbert village (Blender 5). Metres, Z up, front = +X, pivot = middle of the plot on the ground.

M collects faces with a texture band (vel_atlas.py), UVs in metres and vertex colours R soot, G moss, B dust and mud. finish() writes one object
plus UCX hulls in centimetres. Every wall and roof is a `panel`: a grid of cells with thickness, cut by a top line and by holes, so openings,
broken edges and missing cladding are real relief and never paint.
"""
import math
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

sys.dont_write_bytecode = True
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village')
import vel_atlas as AT  # noqa: E402

UP, X, Y = Vector((0, 0, 1)), Vector((1, 0, 0)), Vector((0, 1, 0))
TEX = 'V:/RR_Velbert/village/tex/T_VEL_%s_%s.png'
SLOTS = ('M_VEL_House', 'M_VEL_Props', 'M_VEL_Rubble', 'M_VEL_Camp', 'M_VEL_Wood')
ROWS = {'timber': 4, 'plank': 4, 'woodpale': 4, 'woodolive': 4, 'oak': 2, 'bare': 3}


def clamp(v, a=0.0, b=1.0):
    return a if v < a else b if v > b else v


def smooth(a, b, v):
    t = clamp((v - a) / (b - a))
    return t * t * (3 - 2 * t)


def nz(p, f, off=(0, 0, 0)):
    return noise.noise(Vector((p[0] * f + off[0], p[1] * f + off[1], p[2] * f + off[2])))


def V3(a):
    return a if isinstance(a, Vector) else Vector(a)


# walls, boards and felt stay bare: from the game camera a mossy shed is one green mass
DRY = {'woodpale': .25, 'woodolive': .30, 'oak': .40, 'bare': .35, 'hay': .25, 'dry': .52, 'stone': .62, 'boards': .42, 'plank': .40, 'log': .62, 'timber': .45, 'felt': .30, 'concrete': .42, 'sheet': .15, 'steel': .15, 'red': .2, 'pale': .3, 'signs': .3, 'green': .6, 'roof': .88, 'canvas': .30, 'fieldgrey': .30, 'splinter': .25, 'sack': .30, 'net': .3, 'blanket': .15, 'can': .2, 'sod': 1.0}


class M:
    def __init__(self, name, seed=1, north=(1, 0), soot=0.0, moss=0.0):
        self.name, self.rng = name, random.Random(seed)
        self.off = (seed * 1.37 % 40, seed * 2.31 % 40, seed * .77 % 40)
        self.north = Vector((north[0], north[1], 0)).normalized()
        self.soot, self.moss, self.fires = soot, moss, []                         # fires: (point, radius): soot round a burnt place
        self.V, self.F, self.hulls = [], [], []                                  # F: (indices, slot, uvs, colours)
        self.post = []                                                          # deformations of the whole piece: p -> p
        self.info = {}

    # -------------------------------------------------------------- weather
    def weather(self, p, n, band):
        a = nz(p, .22, self.off)
        b = nz(p, .8, (self.off[1], self.off[2], self.off[0]))
        soot = .10 + self.soot + .30 * a + .15 * b
        for q, r in self.fires:
            soot += .95 * (1 - smooth(.25, 1.0, (p - q).length / r + .35 * b))
        up, nor = max(n.z, 0), max(n.dot(self.north), 0)
        moss = .16 + self.moss + .34 * up + .30 * nor + .35 * a + .22 * b + .30 * (1 - smooth(0, 1.2, p.z))
        mud = .75 * (1 - smooth(.05, .9 + .5 * a, p.z)) + (.20 if n.z > .8 else 0) + .12 * a
        if band == 'rubble':
            c, e = nz(p, .34, (self.off[2], self.off[0], self.off[1])), nz(p, .5, (self.off[1], self.off[0], self.off[2]))      # earth, lime and burnt patches of 2 to 4 m, or a heap is one grey carpet
            soot, moss, mud = soot + .55 * smooth(.05, .40, e), moss * .45, mud * .30 + .60 * smooth(.02, .38, c)
        moss *= DRY.get(band, 1)
        if n.z < -.5:
            soot, moss, mud = soot + .2, 0, 0
        return clamp(soot), clamp(moss), clamp(mud)

    # -------------------------------------------------------------- faces
    def face(self, pts, band, st, add=(0, 0, 0), cell=None):
        """pts counter-clockwise seen from outside; st = metres along and across the band (or 0..1 inside a sign cell)."""
        pts = [V3(p) for p in pts]
        n = Vector()
        for i in range(len(pts)):
            n += pts[i].cross(pts[(i + 1) % len(pts)])
        if n.length < 1e-7:
            return
        n.normalize()
        if band == 'rubble':
            slot, uv = 2, [(s / 4, t / 4) for s, t in st]
        else:
            tab, tile = AT.table(band)
            slot = 0 if tab is AT.HOUSE else 3 if tab is AT.CAMP else 4 if tab is AT.WOOD else 1
            v0 = tab[band][0]
            if cell:
                a, b, c, d = AT.SIGNS[cell]
                g = .012
                uv = [((a + g + s * (c - a - 2 * g)) / tile, (v0 + b + g + t * (d - b - 2 * g)) / tile) for s, t in st]
            else:
                sp = AT.span(band)
                ts = [t for _, t in st]
                lo, hi = min(ts), max(ts)
                if hi - lo > sp:
                    ts = [(t - lo) / (hi - lo) * sp for t in ts]
                else:
                    k = math.floor((lo + 1e-3) / sp) * sp
                    k += max(0, hi - k - sp)
                    ts = [clamp(t - k, 0, sp) for t in ts]
                uv = [(s / tile, (v0 + AT.pad(band) + t) / tile) for (s, _), t in zip(st, ts)]
        i0 = len(self.V)
        self.V += pts
        cols = []
        for p in pts:
            w = self.weather(p, n, band)
            cols.append(tuple(clamp(w[k] + add[k]) for k in range(3)))
        self.F.append((tuple(range(i0, i0 + len(pts))), slot, uv, cols))

    def across(self, band, width):
        """Start inside the band for a narrow piece: its own board, or any place."""
        sp = AT.span(band)
        if band in ROWS:
            row = sp / ROWS[band]
            if width <= row * 1.4:
                return self.rng.randrange(ROWS[band]) * row + .004, min(1.0, (row - .008) / width)
        return self.rng.uniform(0, max(0, sp - width)), min(1.0, sp / width)

    def box(self, c, ax, h, band, omit='', bevel=0.0, add=(0, 0, 0), end=None):
        """Box with axes ax (right-handed) and half sizes h; the grain runs along the longest side. bevel cuts the four long edges."""
        c, ax, h = V3(c), [V3(a) for a in ax], list(h)
        k = max(range(3), key=lambda i: h[i])
        l, a, b = ax[k], ax[(k + 1) % 3], ax[(k + 2) % 3]
        hl, ha, hb = h[k], h[(k + 1) % 3], h[(k + 2) % 3]
        names = 'xyz'
        nl, na, nb = names[k], names[(k + 1) % 3], names[(k + 2) % 3]
        s0 = self.rng.uniform(0, 8)
        k1 = .42 if band == 'stone' and max(h) < .40 else 1.0                    # one stone, not a piece of wall
        e = min(bevel, ha * .6, hb * .6)
        ring = [(ha, -hb + e, '+' + na), (ha, hb - e, '+' + na), (ha - e, hb, '+' + nb), (-ha + e, hb, '+' + nb), (-ha, hb - e, '-' + na), (-ha, -hb + e, '-' + na),
                (-ha + e, -hb, '-' + nb), (ha - e, -hb, '-' + nb)]
        t = 0.0
        for i in range(8):
            (a0, b0, n0), (a1, b1, n1) = ring[i], ring[(i + 1) % 8]
            w = math.hypot(a1 - a0, b1 - b0)
            if w < 1e-5:
                continue
            if n0 in omit or n1 in omit:                                          # a hidden side needs no bevel either
                continue
            o, q = self.across(band, w)
            P = [c - l * hl + a * a0 + b * b0, c - l * hl + a * a1 + b * b1, c + l * hl + a * a1 + b * b1, c + l * hl + a * a0 + b * b0]
            self.face(P, band, [(s0, o), (s0, o + w * q * k1), (s0 + 2 * hl * k1, o + w * q * k1), (s0 + 2 * hl * k1, o)], add)
            t += w
        for sg in (-1, 1):
            if ('+' if sg > 0 else '-') + nl in omit:
                continue
            cap = []
            for i in range(4):                                                   # corners: cut only where the bevel is really built
                p, q = ring[2 * i + 1], ring[(2 * i + 2) % 8]
                if e < 1e-5 or p[2] in omit or q[2] in omit:
                    cap.append((ha if '+' + na in (p[2], q[2]) else -ha, hb if '+' + nb in (p[2], q[2]) else -hb))
                else:
                    cap += [p[:2], q[:2]]
            pts = [c + l * hl * sg + a * r[0] + b * r[1] for r in cap]
            uv = [(s0 + r[0] * k1, ha + r[1] * k1) for r in cap]
            if sg < 0:
                pts, uv = pts[::-1], uv[::-1]
            self.face(pts, end or band, uv, add)

    def beam(self, p0, p1, w, d, band='timber', up=None, bevel=.012, omit='', add=(0, 0, 0)):
        """Beam from p0 to p1, w across, d along `up` (default: as vertical as possible)."""
        p0, p1 = V3(p0), V3(p1)
        l = p1 - p0
        if l.length < .02:
            return
        x = l.normalized()
        u = V3(up) if up is not None else (UP if abs(x.z) < .95 else X)
        y = u.cross(x).normalized()
        self.box((p0 + p1) / 2, (x, y, x.cross(y)), (l.length / 2, w / 2, d / 2), band, omit, bevel, add)

    def tube(self, p0, p1, r0, r1=None, seg=8, band='log', caps=True, add=(0, 0, 0)):
        p0, p1, r1 = V3(p0), V3(p1), r0 if r1 is None else r1
        x = (p1 - p0)
        ln = x.length
        x.normalize()
        y = (UP if abs(x.z) < .95 else X).cross(x).normalized()
        z = x.cross(y)
        s0, arc = self.rng.uniform(0, 8), 2 * math.pi * max(r0, r1) / seg
        ring = lambda c, r: [c + (y * math.cos(2 * math.pi * i / seg) + z * math.sin(2 * math.pi * i / seg)) * r for i in range(seg)]  # noqa: E731
        A, B = ring(p0, r0), ring(p1, r1)
        for i in range(seg):
            j = (i + 1) % seg
            if r1 < 1e-4:
                self.face([A[i], A[j], p1], band, [(s0, i * arc), (s0, (i + 1) * arc), (s0 + ln, (i + .5) * arc)], add)
            else:
                self.face([A[i], A[j], B[j], B[i]], band, [(s0, i * arc), (s0, (i + 1) * arc), (s0 + ln, (i + 1) * arc), (s0 + ln, i * arc)], add)
        if caps:
            f = lambda i, r: (s0 + r * math.cos(2 * math.pi * i / seg), r + r * math.sin(2 * math.pi * i / seg))  # noqa: E731
            self.face(A[::-1], band, [f(i, r0) for i in range(seg)][::-1], add)
            if r1 >= 1e-4:
                self.face(B, band, [f(i, r1) for i in range(seg)], add)

    def wire(self, pts, r=.012, band='steel', seg=3, add=(0, 0, 0)):
        for a, b in zip(pts, pts[1:]):
            self.tube(a, b, r, r, seg, band, False, add)

    def plate(self, c, ax, w, h, band, cell=None, t=.012, back='back', bend=0.0, add=(0, 0, 0)):
        """Thin board seen from +ax[2]: w along ax[0], h along ax[1]."""
        c, (a, b, n) = V3(c), [V3(q) for q in ax]
        P = [c - a * w / 2 - b * h / 2, c + a * w / 2 - b * h / 2, c + a * w / 2 + b * h / 2 + n * bend, c - a * w / 2 + b * h / 2]
        st = [(0, 0), (1, 0), (1, 1), (0, 1)] if cell else [(0, 0), (w, 0), (w, h), (0, h)]
        self.face([p + n * t / 2 for p in P], band, st, add, cell)
        Q = [p - n * t / 2 for p in P]
        self.face(Q[::-1], band, st[::-1], add, back if cell else None)
        for i in range(4):
            j = (i + 1) % 4
            self.face([Q[i], Q[j], P[j] + n * t / 2, P[i] + n * t / 2], 'steel' if cell else band, [(0, 0), (w, 0), (w, t), (0, t)], add)

    # -------------------------------------------------------------- the panel
    def panel(self, O, U, V, su, sv, band, thick=.3, back=None, edge=None, top=None, hole=None, out=0.0, jit=.12, t0=0.0, s0=0.0, seed=0, front=True, add=(0, 0, 0),
              lines=True, warp=None):
        """Grid over (s along U, t along V); outside is U x V. top(s) cuts it, hole(s, t) -> 0 whole, 1 clean opening, 2 broken away."""
        O, U, V = V3(O), V3(U).normalized(), V3(V).normalized()
        N = U.cross(V).normalized()
        rng = random.Random(seed * 7919 + 13)
        sp = AT.span(band) if band != 'rubble' else 1e9
        if lines:
            k = math.floor((sv[0] - t0) / sp) + 1
            while t0 + k * sp < sv[-1] - 1e-3:
                sv = sv + [t0 + k * sp]
                k += 1
        su, sv = uniq(su), uniq(sv)
        nu, nv = len(su), len(sv)
        tp = [top(s) if top else 1e9 for s in su]
        T = [[min(t, tp[i]) for t in sv] for i in range(nu)]
        st = [[0] * (nv - 1) for _ in range(nu - 1)]
        for i in range(nu - 1):
            for j in range(nv - 1):
                if max(T[i][j + 1] - T[i][j], T[i + 1][j + 1] - T[i + 1][j]) < .015:
                    st[i][j] = 3
                elif hole:
                    st[i][j] = hole((su[i] + su[i + 1]) / 2, (T[i][j] + T[i][j + 1] + T[i + 1][j] + T[i + 1][j + 1]) / 4)
        P = {}
        for i in range(nu):
            for j in range(nv):
                s, t = su[i], T[i][j]
                near = [st[a][b] for a in (i - 1, i) for b in (j - 1, j) if 0 <= a < nu - 1 and 0 <= b < nv - 1]
                if jit and 2 in near and 0 in near and 1 not in near:
                    if len(near) == 4 and near.count(2) in (1, 3):               # corner of the cell pattern: pull it in or out, no stairs
                        a, b = next((a, b) for a in (0, 1) for b in (0, 1) if near.count(2) == (1 if near[a * 2 + b] == 2 else 3) and (near[a * 2 + b] == 2) == (near.count(2) == 1))
                        ds, dt = (su[i + 1] - s if a else s - su[i - 1]), (T[i][j + 1] - t if b else t - T[i][j - 1])
                        s += (1 if a else -1) * ds * .36
                        t += (1 if b else -1) * dt * .36
                    s += rng.uniform(-jit, jit) if 0 < i < nu - 1 else 0
                    if 0 < j < nv - 1 and T[i][j] < tp[i] - .01:
                        t += rng.uniform(-jit, jit)
                P[i, j] = (s, t)
        at = lambda k, d: O + U * P[k][0] + V * P[k][1] + N * (out + d + (warp(*P[k]) if warp else 0))  # noqa: E731
        uvf = lambda k: (P[k][0] + s0, P[k][1] - t0)  # noqa: E731
        edge, count = edge or back or band, 0
        for i in range(nu - 1):
            for j in range(nv - 1):
                if st[i][j]:
                    continue
                count += 1
                q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                if T[i][j + 1] - T[i][j] < .015:
                    q = [q[0], q[1], q[2]]
                elif T[i + 1][j + 1] - T[i + 1][j] < .015:
                    q = [q[0], q[1], q[3]]
                if front:
                    self.face([at(k, 0) for k in q], band, [uvf(k) for k in q], add)
                if back:
                    self.face([at(k, -thick) for k in q][::-1], back, [uvf(k) for k in q][::-1], add)
                for a, b, di, dj in (((i, j), (i + 1, j), 0, -1), ((i + 1, j), (i + 1, j + 1), 1, 0), ((i + 1, j + 1), (i, j + 1), 0, 1), ((i, j + 1), (i, j), -1, 0)):
                    m, n = i + di, j + dj
                    if 0 <= m < nu - 1 and 0 <= n < nv - 1 and not st[m][n]:
                        continue
                    A, B, C, D = at(a, 0), at(b, 0), at(b, -thick), at(a, -thick)
                    ln = (A - B).length
                    if ln > .01:
                        u0 = P[a][0] + P[a][1]
                        self.face([B, A, D, C], edge, [(u0 + ln, thick), (u0, thick), (u0, 0), (u0 + ln, 0)], (add[0] + .05, add[1], add[2]))
        return count

    # -------------------------------------------------------------- rubble
    def bed(self, x0, x1, y0, y1, height, seed, cell=1.0, skirt=-.15, hull=(2, 2)):
        rng = random.Random(seed)
        nx, ny = max(2, round((x1 - x0) / cell)), max(2, round((y1 - y0) / cell))
        H = {}
        for i in range(nx + 1):
            for j in range(ny + 1):
                x = x0 + (x1 - x0) * (i + (rng.uniform(-.3, .3) if 0 < i < nx else 0)) / nx
                y = y0 + (y1 - y0) * (j + (rng.uniform(-.3, .3) if 0 < j < ny else 0)) / ny
                h = height(x, y)
                H[i, j] = Vector((x, y, skirt if h <= 0 else max(skirt, h * (1 + .4 * nz((x, y, 0), .5, self.off)) + .12 * rng.uniform(-1, 1))))
        for i in range(nx):
            for j in range(ny):
                q = [H[i, j], H[i + 1, j], H[i + 1, j + 1], H[i, j + 1]]
                for tri in ((q[0], q[1], q[2]), (q[0], q[2], q[3])) if (i + j) % 2 else ((q[0], q[1], q[3]), (q[1], q[2], q[3])):
                    if max(p.z for p in tri) > skirt + 1e-4:
                        n = (tri[1] - tri[0]).cross(tri[2] - tri[0]).normalized()
                        st = [(p.x, p.y) for p in tri] if n.z > .78 else [(p.y, p.x - math.copysign(p.z, n.x)) for p in tri] if abs(n.x) > abs(n.y) else [(p.x, p.y - math.copysign(p.z, n.y)) for p in tri]     # down the slope, never streaks
                        self.face(tri, 'rubble', st)
        if hull:
            for a in range(hull[0]):
                for b in range(hull[1]):
                    pts = [H[i, j] for i in range(a * nx // hull[0], (a + 1) * nx // hull[0] + 1) for j in range(b * ny // hull[1], (b + 1) * ny // hull[1] + 1)]
                    if max(p.z for p in pts) > .35:
                        self.hulls.append([p.copy() for p in pts] + [Vector((p.x, p.y, -.2)) for p in pts])

        def at(x, y):
            i, j = clamp((x - x0) / (x1 - x0) * nx, 0, nx), clamp((y - y0) / (y1 - y0) * ny, 0, ny)
            return H[int(round(i)), int(round(j))].z
        return at

    def turn(self, q=.4):
        r = self.rng
        m = Matrix.Rotation(r.uniform(0, 6.283), 3, 'Z') @ Matrix.Rotation(r.uniform(-q, q), 3, 'X') @ Matrix.Rotation(r.uniform(-q, q), 3, 'Y')
        return m.col[0].copy(), m.col[1].copy(), m.col[2].copy()

    def litter(self, spots, kinds=('slate', 'timber', 'stone'), size=1.0, bands={}):
        """Loose pieces lying on the ground or on a heap: slates in small fans, splintered beams, stones, lumps of plaster on laths."""
        r, of = self.rng, lambda b: bands.get(b, b)                                      # bands: other surfaces for timber and stone
        for p in spots:
            p, k = V3(p), r.choice(kinds)
            if k == 'slate':
                for _ in range(r.randint(1, 3)):
                    ax, w = self.turn(.35), r.uniform(.11, .19) * size
                    self.box(p + Vector((r.uniform(-.3, .3), r.uniform(-.3, .3), .03)), ax, (w, w * r.uniform(.7, 1), .012), r.choice(('slate', 'roof')), omit='-z')
            elif k == 'timber':
                ax = self.turn(.22)
                self.box(p + UP * .10, ax, (r.uniform(.5, 1.5) * size, r.uniform(.05, .08), r.uniform(.05, .08)), of(r.choice(('timber', 'timber', 'plank'))), omit='-z', bevel=.012)
            elif k == 'stone':
                w = r.uniform(.10, .26) * size
                self.box(p + UP * w * .3, self.turn(.5), (w * r.uniform(1, 1.5), w * r.uniform(.8, 1.1), w * .7), of('stone'), omit='-z', bevel=w * .25)
            elif k == 'brick':
                self.box(p + UP * .05, self.turn(.5), (.13, .06, .04), 'brick', omit='-z')
            elif k == 'plaster':
                w = r.uniform(.25, .6) * size
                self.box(p + UP * .06, self.turn(.4), (w, w * r.uniform(.5, .9), .05), 'plaster', omit='-z', end='timber')
            elif k == 'zinc':
                ax = self.turn(.3)
                self.box(p + UP * .05, ax, (r.uniform(.4, 1.0), .11, .015), 'zinc', omit='-z')

    def hull_box(self, lo, hi):
        self.hulls.append([Vector((x, y, z)) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])


def uniq(a, eps=.03):
    out = []
    for v in sorted(a):
        if not out or v - out[-1] > eps:
            out.append(v)
        elif v == max(a):
            out[-1] = v
    return out


def fill(marks, step):
    """Marks plus even steps between them."""
    m, out = uniq(marks), []
    for a, b in zip(m, m[1:]):
        n = max(1, math.ceil((b - a) / step - 1e-6))
        out += [a + (b - a) * i / n for i in range(n)]
    return out + [m[-1]]


# ------------------------------------------------------------------------------------------------------------------ Blender side
def material(kind):
    """Preview twin of M_VEL_Village (vel_material_build.py): same maps, same weathering by vertex colour."""
    name = 'M_VEL_' + kind
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t, L = m.node_tree, m.node_tree.links
    N = lambda k, **kw: (lambda n: [setattr(n, a, b) for a, b in kw.items()] and n or n)(t.nodes.new(k))  # noqa: E731
    bsdf = t.nodes['Principled BSDF']

    def tex(key, colour):
        n = N('ShaderNodeTexImage')
        n.image = bpy.data.images.load(TEX % (kind, key), check_existing=True)
        n.image.colorspace_settings.name = 'sRGB' if colour else 'Non-Color'
        return n

    def mth(op, a, b=None, c=None, cl=False):
        n = N('ShaderNodeMath', operation=op, use_clamp=cl)
        for i, v in enumerate((a, b, c)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L.new(v, n.inputs[i])
        return n.outputs[0]

    def lerp(a, b, k):
        n = N('ShaderNodeMix', data_type='RGBA')
        L.new(k, n.inputs[0])
        for i, v in ((6, a), (7, b)):
            if isinstance(v, tuple):
                n.inputs[i].default_value = (*v, 1)
            else:
                L.new(v, n.inputs[i])
        return n.outputs[2]
    bc, nm, orm = tex('BC', 1), tex('N', 0), tex('ORM', 0)
    so, sn, sc = N('ShaderNodeSeparateColor'), N('ShaderNodeSeparateColor'), N('ShaderNodeSeparateColor')
    vc, geo, no = N('ShaderNodeVertexColor', layer_name='Col'), N('ShaderNodeTexCoord'), N('ShaderNodeTexNoise')
    L.new(orm.outputs[0], so.inputs[0]), L.new(vc.outputs[0], sc.inputs[0]), L.new(nm.outputs[0], sn.inputs[0])
    L.new(geo.outputs['Object'], no.inputs['Vector'])
    no.inputs['Scale'].default_value, no.inputs['Detail'].default_value = PREVIEW['noise'], 5
    n = no.outputs[0]
    ao, ro, me = so.outputs
    k = mth('MULTIPLY', mth('MULTIPLY', sc.outputs[0], 1.3), mth('ADD', .35, n), cl=True)
    g = mth('MULTIPLY', mth('SUBTRACT', mth('ADD', mth('MULTIPLY', sc.outputs[1], .95), n), 1.0), 3.0, cl=True)
    d = mth('MULTIPLY', mth('MULTIPLY', sc.outputs[2], .75), mth('ADD', .4, n), cl=True)
    c = N('ShaderNodeMix', data_type='RGBA', blend_type='MULTIPLY')
    c.inputs[0].default_value = 1
    L.new(bc.outputs[0], c.inputs[6])
    shade = N('ShaderNodeCombineColor')
    f = mth('MULTIPLY', mth('SUBTRACT', 1, mth('MULTIPLY', k, .70)), mth('ADD', .45, mth('MULTIPLY', ao, .55)))
    for i in range(3):
        L.new(f, shade.inputs[i])
    L.new(shade.outputs[0], c.inputs[7])
    sb = N('ShaderNodeSeparateColor')
    L.new(bc.outputs[0], sb.inputs[0])

    def over(col, gain, base):                                                  # moss and mud let the pattern below show, as in Unreal
        q, v = N('ShaderNodeCombineColor'), mth('ADD', mth('MULTIPLY', sb.outputs[1], gain), base)
        for i in range(3):
            L.new(mth('MULTIPLY', v, col[i]), q.inputs[i])
        return q.outputs[0]
    tint = N('ShaderNodeMix', data_type='RGBA', blend_type='MULTIPLY')
    tint.inputs[0].default_value, tint.inputs[7].default_value = 1, (.98, .83, .68, 1) if kind == 'Rubble' else (1, 1, 1, 1)
    L.new(c.outputs[2], tint.inputs[6])
    out = lerp(tint.outputs[2], over((.050, .062, .024), 3.0, .50), mth('MULTIPLY', g, .66))
    out = lerp(out, over((.150, .125, .092), 4.5, .45), mth('MULTIPLY', d, .85))
    L.new(out, bsdf.inputs['Base Color'])
    cover = mth('MAXIMUM', mth('MAXIMUM', g, d), mth('MULTIPLY', k, .6))
    L.new(mth('ADD', mth('MULTIPLY', ro, mth('SUBTRACT', 1, cover)), mth('MULTIPLY', cover, .92)), bsdf.inputs['Roughness'])
    L.new(mth('MULTIPLY', me, mth('SUBTRACT', 1, cover)), bsdf.inputs['Metallic'])
    cc, nn = N('ShaderNodeCombineColor'), N('ShaderNodeNormalMap')
    L.new(sn.outputs[0], cc.inputs[0]), L.new(mth('SUBTRACT', 1, sn.outputs[1]), cc.inputs[1]), L.new(sn.outputs[2], cc.inputs[2])     # DirectX -> OpenGL
    L.new(cc.outputs[0], nn.inputs['Color']), L.new(nn.outputs[0], bsdf.inputs['Normal'])
    m.use_backface_culling = False
    return m


PREVIEW = {'noise': 1.1}


def finish(m, cm=True):
    """Object + hulls. Slots only for what the piece uses, always in the order house, props, rubble."""
    pts = m.V
    for f in m.post:
        pts = [f(p) for p in pts]
        m.hulls = [[f(p) for p in h] for h in m.hulls]
    used = sorted({f[1] for f in m.F}, key=lambda s: (s == 2, s))                 # rubble last: its slot is never holed
    me = bpy.data.meshes.new(m.name)
    me.from_pydata([tuple(p) for p in pts], [], [f[0] for f in m.F])
    for s in used:
        me.materials.append(material(SLOTS[s][6:]))
    uv = me.uv_layers.new(name='UVMap')
    co = me.color_attributes.new('Col', 'BYTE_COLOR', 'CORNER')
    li = 0
    for p, f in zip(me.polygons, m.F):
        p.material_index = used.index(f[1])
        for k in range(p.loop_total):
            uv.data[li].uv = f[2][k]
            co.data[li].color = (*f[3][k], 1)
            li += 1
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=.0006)
    bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method='BEAUTY')
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.calc_area() < 1e-7], context='FACES')
    if cm:
        bmesh.ops.transform(bm, matrix=Matrix.Scale(100, 4), verts=bm.verts)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(m.name, me)
    bpy.context.scene.collection.objects.link(ob)
    hulls = []
    for i, h in enumerate(m.hulls):
        hb = bmesh.new()
        for p in h:
            hb.verts.new(p * (100 if cm else 1))
        bmesh.ops.remove_doubles(hb, verts=hb.verts[:], dist=.5 if cm else .005)
        r = bmesh.ops.convex_hull(hb, input=hb.verts[:])
        bmesh.ops.delete(hb, geom=list({*r['geom_interior'], *r['geom_unused']} & set(hb.verts)), context='VERTS')
        bmesh.ops.triangulate(hb, faces=hb.faces[:])
        bmesh.ops.recalc_face_normals(hb, faces=hb.faces[:])
        hm = bpy.data.meshes.new('UCX_%s_%02d' % (m.name, i))
        hb.to_mesh(hm)
        hb.free()
        ho = bpy.data.objects.new(hm.name, hm)
        ho.hide_render = True
        bpy.context.scene.collection.objects.link(ho)
        hulls.append(ho)
    lo = [min(v.co[i] for v in me.vertices) for i in range(3)]
    hi = [max(v.co[i] for v in me.vertices) for i in range(3)]
    info = dict(m.info, tris=len(me.polygons), hulls=len(hulls), slots=[SLOTS[s] for s in used], bounds=[round(v, 1) for v in lo + hi])
    return ob, hulls, info
