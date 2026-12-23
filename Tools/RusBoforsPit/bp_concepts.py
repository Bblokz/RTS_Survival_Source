"""Soviet Bofors pit concepts v01 (2026-12-23): four improved versions of the old WeaponPosition ring (10 m octagon with a sloped
top, 1.5 m high, one slot). Reuses the primitives of ../GerPakRaised/pr_concepts.py. Unreal cm, +X = front.
Run: Blender5.0.exe -b --factory-startup -P bp_concepts.py -- [A,B,C,D]   writes Saved/RusBoforsPit/scenes/<id>.fbx + .json"""
import json, math, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "GerPakRaised"))
import pr_concepts as pc  # noqa: E402
import bmesh  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

pc.OUT = "D:/UE5Projects/RTS_Survival/Saved/RusBoforsPit/scenes"
os.makedirs(pc.OUT, exist_ok=True)
pc.MAT_NAMES = ["BP_Conc", "BP_ConcDark", "BP_Steel", "BP_Red", "BP_Brass", "BP_Tip", "BP_Wood", "BP_White", "BP_Bag", "BP_Net"]
R = lambda s, m, rect=None: (s, rect, m)
pc.REGIONS = {"conc": R(0, 4.0), "cap": R(1, 4.0), "steel": R(2, 1.0), "dark": R(2, 1.0), "red": R(3, 2.0), "brass": R(4, .5), "tip": R(5, 1.0),
              "plank": R(6, 4.5, (0.8255, 0.02, 0.874, 0.23)), "white": R(7, 2.0), "bag": R(8, 1.2), "net": R(9, 4.0, (0.02, 0.02, 0.53, 0.98))}
BXP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
TUR = "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Bofors/"
AN = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/Crew/"
RU = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/SK_RussianSoldier"
DECK, TOP, RIN = 70.0, 132.0, 292.0
box, beam, cyl, poly, island = pc.box, pc.beam, pc.cyl, pc.poly, pc.island


def rt(a, x, y):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
    return (x * c - y * s, x * s + y * c)


def pol(a, r):
    return rt(a, r, 0)


def mesh(verts, faces, reg):
    t = bmesh.new()
    vs = [t.verts.new(pc.P(v)) for v in verts]
    for f in faces:
        t.faces.new([vs[i] for i in f])
    pc.commit(t, reg)


def star(c, n, up, r, t=7.0, outline=True, flat=False, reg="red", rim="white"):
    """Five-pointed star on a surface: centre c, outward normal n, one point along up. Ridged cast relief, or flat paint."""
    n = Vector(n).normalized(); u = (Vector(up) - n * Vector(up).dot(n)).normalized(); s = u.cross(n); c = Vector(c)
    def ring(rad, h):
        return [tuple(c + n * h + (u * math.cos(math.pi * i / 5) + s * math.sin(math.pi * i / 5)) * (rad if i % 2 == 0 else rad * .40)) for i in range(10)]
    if outline:
        b, f = ring(r * 1.2, -4), ring(r * 1.2, 1.0 if flat else t * .45)
        mesh(b + f + [tuple(c + n * (1.0 if flat else t * .45))], [(10 + i, 10 + (i + 1) % 10, 20) for i in range(10)] + [(i, (i + 1) % 10, 10 + (i + 1) % 10, 10 + i) for i in range(10)], rim)
    b, f = ring(r, -3), ring(r, 1.8 if flat else t * .8)
    apex = [tuple(c + n * (1.8 if flat else t * 2.4))]
    mesh(b + f + apex, [(i, (i + 1) % 10, 10 + (i + 1) % 10, 10 + i) for i in range(10)] + [(10 + i, 10 + (i + 1) % 10, 20) for i in range(10)], reg)


def sweep(profile, a0, a1, reg="conc", steps=3, plan=None):
    """Cast ring block: (r, z) profile turned from a0 to a1 degrees, closed ends. plan(angle) scales the radius."""
    n, v, f = len(profile), [], []
    for k in range(steps + 1):
        a = a0 + (a1 - a0) * k / steps
        q = plan(a) if plan else 1.0
        v += [(*pol(a, r * q), z) for r, z in profile]
    for k in range(steps):
        f += [(k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i) for i in range(n)]
    f += [tuple(range(n)), tuple(range(steps * n, steps * n + n))]
    mesh(v, f, reg)


def shell(x, y, z, k=1.25):
    """A standing 40 mm round: brass case, steel projectile with a red band."""
    cyl((x, y, z), (x, y, z + 31 * k), 3.3 * k, "brass", 8, 3.1 * k)
    cyl((x, y, z + 31 * k), (x, y, z + 35 * k), 2.2 * k, "red", 8)
    cyl((x, y, z + 35 * k), (x, y, z + 45 * k), 2.1 * k, "tip", 8, .5 * k)


def shells(a, r, z, rows, cols, dr=11.0, dt=11.0):
    """rows x cols standing rounds centred on polar (a, r)."""
    with island():
        for i in range(rows):
            for j in range(cols):
                shell(*rt(a, r + (i - (rows - 1) / 2) * dr, (j - (cols - 1) / 2) * dt), z)


def clip(x, y, z, yaw, k=1.25):
    """Four rounds lying side by side in a charger."""
    for j in range(4):
        oy = (j - 1.5) * 7.2 * k
        p = lambda d: (x + rt(yaw, d, oy)[0], y + rt(yaw, d, oy)[1], z)
        cyl(p(-20 * k), p(9 * k), 3.2 * k, "brass", 8); cyl(p(9 * k), p(23 * k), 2.1 * k, "tip", 8, .5 * k)
    a, b = rt(yaw, -14 * k, -16 * k), rt(yaw, -14 * k, 16 * k)
    beam((x + a[0], y + a[1], z + 4 * k), (x + b[0], y + b[1], z + 4 * k), 3, "dark")


def rbox(a, x0, x1, y0, y1, z0, z1, reg):
    poly([rt(a, x, y) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], z0, z1, reg)


def tray(a, r, z, rows, cols, h=26.0, reg="dark"):
    """Open steel tray full of standing rounds."""
    w, d = cols * 11 / 2 + 5, rows * 11 / 2 + 5
    with island():
        rbox(a, r - d, r + d, -w, w, z, z + 3, reg)
        for x0, x1, y0, y1 in ((r - d, r - d + 3, -w, w), (r + d - 3, r + d, -w, w), (r - d, r + d, -w, -w + 3), (r - d, r + d, w - 3, w)):
            rbox(a, x0, x1, y0, y1, z, z + h, reg)
    shells(a, r, z + 3, rows, cols)


def crate(x, y, z, yaw, n=2, lid=True):
    """Open wooden crate with 4-round clips and red star stencil on the long sides."""
    L, W, H = 48.0, 32.0, 34.0
    q = lambda lx, ly: (x + rt(yaw, lx, ly)[0], y + rt(yaw, lx, ly)[1])
    def pb(x0, x1, y0, y1, z0, z1, reg="plank"):
        poly([q(x0, y0), q(x1, y0), q(x1, y1), q(x0, y1)], z0, z1, reg)
    pb(-L, L, -W, W, z, z + 4)
    for x0, x1, y0, y1 in ((-L, L, -W, -W + 4), (-L, L, W - 4, W), (-L, -L + 4, -W, W), (L - 4, L, -W, W)):
        pb(x0, x1, y0, y1, z, z + H)
    for lx in (-30, 30):
        for ly in (-W - 2.5, W):
            pb(lx - 5, lx + 5, ly, ly + 2.5, z, z + H)
    for i in range(n):
        c = q(-22 + 44 * i, 0); clip(c[0], c[1], z + H - 5, yaw + 90)
    if lid:
        c = [q(-L, W + 3), q(L, W + 3), q(L, W + 20), q(-L, W + 20)]
        mesh([(*c[0], z + H), (*c[1], z + H), (*c[2], z + H + 46), (*c[3], z + H + 46), (*q(-L, W + 6), z + H - 1), (*q(L, W + 6), z + H - 1), (*q(L, W + 23), z + H + 45), (*q(-L, W + 23), z + H + 45)],
             [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], "plank")


def bag(x, y, z, yaw, L=56.0, W=30.0, H=17.0):
    t = bmesh.new()
    j = pc.RNG.uniform
    m = Matrix.Translation(pc.P((x, y, z + H / 2))) @ Matrix.Rotation(-math.radians(yaw + j(-5, 5)), 4, "Z") @ Matrix.Rotation(math.radians(j(-3, 3)), 4, "X")
    bmesh.ops.create_uvsphere(t, u_segments=10, v_segments=6, radius=1.0)
    sg = lambda v, p: math.copysign(abs(v) ** p, v)
    for v in t.verts:
        v.co = m @ Vector((sg(v.co.x, .55) * L / 200 * j(.97, 1.03), sg(v.co.y, .6) * W / 200, sg(v.co.z, .7) * H / 200))
    pc.commit(t, "bag")


def bags(r, z, courses, skip=lambda a: False, step=14.0):
    n = max(8, int(2 * math.pi * r / 53))
    for c in range(courses):
        for i in range(n):
            a = 360 * (i + .5 * (c % 2)) / n
            if not skip((a + 180) % 360 - 180):
                bag(*pol(a, r - 2 * c), z + c * step, a + 90)


def facet(a, kind="full", crest=TOP, toe=52.0, rc=350.0, joint=.5):
    """One side of the octagon (flat side towards angle a, 5 m from the centre like the old pit) with a sloped glacis.
    kind full | shelf (open to the inside, rounds on a shelf) | thin (inner wall only). Returns the glacis frame for a star."""
    k = 1 / math.cos(math.radians(22.5))
    a0, a1 = a - 22.5 + joint, a + 22.5 - joint
    pr = lambda p: [(r * k, z) for r, z in p]
    out = [(rc, crest), (478, toe), (490, toe - 10), (500, -30)]
    if kind == "thin":
        sweep(pr([(RIN, -10), (RIN, crest - 6), (RIN + 6, crest), (340, crest), (346, crest - 6), (346, -30)]), a0, a1, steps=1)
    elif kind == "shelf":
        sweep(pr([(RIN + 34, -10), (RIN + 34, crest - 5), (RIN + 39, crest)] + out), a0, a1, steps=1)
        sweep(pr([(RIN - 2, -10), (RIN - 2, 76), (RIN + 36, 76), (RIN + 36, -10)]), a0, a1, "cap", steps=1)
        for d in (-22.0, 21.6):
            sweep(pr([(RIN - 2, 70), (RIN - 2, crest), (RIN + 40, crest), (RIN + 40, 70)]), a + d - .4 + (1 if d < 0 else 0), a + d + 1.6 - (1 if d > 0 else 0), steps=1)
        shells(a, RIN + 15, 76, 2, 17, 12, 12.5)
    else:
        sweep(pr([(RIN, -10), (RIN, crest - 7), (RIN + 7, crest)] + out), a0, a1, steps=1)
    s = Vector((rc - 478, 0, crest - toe))
    w = lambda d: Vector(rt(a, d.x, d.y) + (d.z,))
    return tuple(w(Vector(((rc + 478) / 2, 0, (crest + toe) / 2)))), tuple(w(Vector((crest - toe, 0, 478 - rc)).normalized())), tuple(w(s)), s.length


def frame_on(a, info, half, bar=9.0):
    """Raised concrete border of the star's panel on a glacis."""
    c, n, u, ln = Vector(info[0]), Vector(info[1]), Vector(info[2]).normalized(), info[3]
    s = u.cross(n)
    hh = ln / 2 - 8
    with island():
        for p, q in (((-half, -hh), (half, -hh)), ((-half, hh), (half, hh)), ((-half, -hh), (-half, hh)), ((half, -hh), (half, hh))):
            beam(tuple(c + s * p[0] + u * p[1] + n * 2), tuple(c + s * q[0] + u * q[1] + n * 2), bar, "cap", 7)


def turntable():
    """Shared: concrete drum with a steel turntable; gun, crew and ready racks all ride on it."""
    pc.prism((0, 0), 340, 340, -30, 8, 32, "cap")
    pc.prism((0, 0), 262, 256, 8, DECK - 9, 32, "conc")
    pc.prism((0, 0), 270, 270, DECK - 9, DECK, 32, "steel")
    with island():
        for i in range(12):
            p, q = pol(30 * i + 15, 88), pol(30 * i + 15, 266)
            beam((*p, DECK), (*q, DECK), 3, "dark", 2)
        for i in range(32):
            p, q = pol(360 * i / 32, 262), pol(360 * (i + 1) / 32, 262)
            beam((*p, DECK + 2), (*q, DECK + 2), 7, "dark", 5)
        pc.prism((0, 0), 92, 86, DECK, DECK + 4, 24, "dark")


def crew(rack=True):
    s = pc.SCENE
    s["bps"].append({"bp": TUR + "RTS_BP_EmbTurret_Bofors", "loc": [0, 0, DECK + 4], "rot": [0, 0, 0]})
    man = lambda x, y, z, yaw, an, t: s["skeletal"].append({"mesh": RU, "loc": [x, y, DECK + z], "rot": [0, yaw - 90, 0], "anim": AN + an, "time": t})
    man(-77, 45, 7, -38, "Bofors/AN_TW_Bofors_Loader", 0.9)                 # pressing a clip into the feed
    man(-172, 118, -15, 8, "Bofors/AN_TW_Bofors_Loader_Idle", 1.0)          # second loader, next clip ready
    man(-120, -128, 0, -12, "Spotters/AN_TW_Spotter_CrouchedFlak_RU", 2.0)  # spotter with binoculars
    if rack:
        tray(118, 212, DECK, 3, 9)
        crate(*pol(-112, 205), DECK, -112 + 90, lid=False)
        tray(62, 218, DECK, 2, 8)


def cams():
    pc.SCENE["cameras"] = [{"name": "rts", "cam": [820, 900, 1250], "target": [0, 0, 55]},
                           {"name": "low", "cam": [1120, 640, 400], "target": [0, 0, 75]},
                           {"name": "crew", "cam": [-520, 640, 560], "target": [-30, 40, 95]}]


GAP = lambda a, w=22: abs((a + 180) % 360 - 180) > 180 - w      # the entrance at the rear (180 deg)


def entrance(z=DECK):
    """Rear arm: two cheek walls and concrete steps up to the turntable."""
    for s in (-1, 1):
        pts = [(-500, s * 92), (-296, s * 92), (-296, s * 121), (-500, s * 205)]
        poly(pts, -30, 96, "conc", pts_top=[(-484, s * 94), (-296, s * 94), (-296, s * 121), (-484, s * 196)])
        with island():
            for x in (-470, -345):
                beam((x, s * 104, 96), (x, s * 104, 176), 6, "steel")
            for zz in (136, 176):
                beam((-470, s * 104, zz), (-345, s * 104, zz), 5, "steel")
    with island():
        for i in range(4):
            box((-470 + 45 * i, -92, -30), (-285, 92, 15 + 15 * i), "cap")


def design_A():
    """Zvezda: closest to today's pit. The same octagon with its sloped top, recast as heavy jointed blocks. A big cast red star in a raised frame on the front and both sides; the four diagonal blocks are open shell shelves on the inside."""
    turntable(); entrance()
    for a in (0, 90, -90):
        inf = facet(a); frame_on(a, inf, 150); star(inf[0], inf[1], inf[2], 56)
    for a in (45, -45, 135, -135):
        inf = facet(a, "shelf")
        c, n, u = Vector(inf[0]), Vector(inf[1]), Vector(inf[2]).normalized(); e = u.cross(n)
        with island():
            for q in (-95, 95):     # lifting lugs
                beam(tuple(c + e * q - u * 20 + n * 8), tuple(c + e * q + u * 20 + n * 8), 7, "dark")
                for v in (-20, 20):
                    beam(tuple(c + e * q + u * v - n * 4), tuple(c + e * q + u * v + n * 9), 7, "dark")
    crew()


def design_B():
    """Blindazh: the same octagon, cut lower and crowned with Soviet sandbags. Painted (flat) stars on five sides, a camouflage net over the rear steps and open crates of clips on the ledge. Looks lived in and field built."""
    turntable(); entrance()
    for a in (0, 45, -45, 90, -90, 135, -135):
        inf = facet(a, crest=100, toe=30, rc=405)
        if abs(a) <= 90:
            star(inf[0], inf[1], inf[2], 44 if abs(a) == 45 else 48, flat=True)
        else:
            for s in (-1, 1):
                crate(*rt(a, 386, s * 62), 100, a + 90, lid=s > 0)
    bags(312, 97, 3, lambda a: GAP(a, 19))
    bags(344, 97, 2, lambda a: GAP(a, 21) or abs(abs(a) - 135) < 20)
    for s in (-1, 1):
        for c in range(3):
            for i in range(3):
                bag(-360 - i * 50 - 20 * (c % 2), s * 138, 94 + c * 14, 0)
    for x, y, z in ((-310, -215, 300), (-310, 215, 300), (-530, -225, 245), (-530, 225, 245)):
        beam((x, y, 0), (x, y, z), 10, "plank")
    nx, ny, v = 9, 11, []
    for i in range(nx):
        for j in range(ny):
            u, w = i / (nx - 1), j / (ny - 1)
            v.append((-296 - 252 * u, -242 + 484 * w, 303 - 56 * u - 26 * math.sin(math.pi * w) * math.sin(math.pi * (.15 + .7 * u)) + pc.RNG.uniform(-4, 4)))
    mesh(v, [(i * ny + j, i * ny + j + 1, (i + 1) * ny + j + 1, (i + 1) * ny + j) for i in range(nx - 1) for j in range(ny - 1)], "net")
    crew()


def design_C():
    """Arsenal: the two side blocks of the octagon become open shell magazines with steel lids folded back, so the stowed rounds show from the game camera. Beside the rear steps stands a small ammunition bunker with a steel door; cast stars on the three front sides and on its roof."""
    turntable()
    for a in (0, 45, -45, 135, -135):
        inf = facet(a)
        if abs(a) < 90:
            star(inf[0], inf[1], inf[2], 58 if a == 0 else 46)
    for a in (90, -90):
        facet(a, "thin")
        with island():
            for x0, x1, y0, y1 in ((345, 362, -178, 178), (478, 500, -195, 195), (345, 500, -195, -172), (345, 500, 172, 195), (345, 500, -9, 9)):
                rbox(a, x0, x1, y0, y1, -30, 104, "conc")
            rbox(a, 345, 500, -190, 190, -30, 48, "cap")
        for c in (-90, 90):
            with island():
                for i in range(6):
                    for j in range(13):
                        shell(*rt(a, 380 + i * 16, c - 72 + j * 12), 50, 1.3)
            m = lambda x, y, z: (*rt(a, x, y), z)      # folded back lid
            mesh([m(492, c - 78, 104), m(492, c + 78, 104), m(540, c + 78, 196), m(540, c - 78, 196), m(498, c - 78, 102), m(498, c + 78, 102), m(546, c + 78, 194), m(546, c - 78, 194)],
                 [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], "steel")
            nn = rt(a, 92, 0) + (-48,)
            star(m(521, c, 147), nn, (0, 0, 1), 30, t=3)
    # rear bunker, offset so the crew still has a way in beside it
    v = lambda x, y, z: (x, y, z)
    mesh([v(-500, -205, -30), v(-296, -121, -30), v(-296, 55, -30), v(-500, 55, -30), v(-492, -198, 118), v(-296, -119, 172), v(-296, 48, 172), v(-492, 48, 118)],
         [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], "conc")
    star((-405, -52, 143), (-54, 0, 196), (1, 0, .27), 58)
    with island():
        box((-460, 52, 0), (-370, 64, 112), "steel"); box((-468, 50, 112), (-362, 70, 122), "cap")
        for z in (28, 84):
            box((-458, 62, z), (-372, 68, z + 8), "dark")
        for i in range(4):
            box((-480 + 45 * i, 68, -30), (-285, 160 if i < 2 else 121, 15 + 15 * i), "cap")
        poly([(-500, 172), (-400, 163), (-500, 205)], -30, 92, "conc")
    crew()


def design_D():
    """Pyatikonechnaya: the parapet itself is a five-pointed star, one point to the front, with a red rim, so the whole pit reads as a Soviet star from the game camera. Every point is a stowage bay full of rounds; the crew enters between the two rear points."""
    turntable()
    rin, rout = 318.0, 560.0
    o = [pol(36 * i, rout if i % 2 == 0 else rin + 50) for i in range(10)]
    ot = [pol(36 * i, rout - 42 if i % 2 == 0 else rin + 34) for i in range(10)]
    ins = [pol(36 * i, rout - 122 if i % 2 == 0 else rin - 6) for i in range(10)]
    lerp = lambda p, q, t: (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
    for i in range(10):
        j = (i + 1) % 10
        t0, t1 = (.0, 1.0)
        if i == 4: t1 = .62        # opening at the rear valley (180 deg)
        if i == 5: t0 = .38
        q = lambda s, t: lerp(s[i], s[j], t)
        b, tt, n = [q(o, t0), q(o, t1)], [q(ot, t0), q(ot, t1)], [q(ins, t0), q(ins, t1)]
        mesh([(*b[0], -30), (*b[1], -30), (*n[1], -30), (*n[0], -30), (*tt[0], TOP), (*tt[1], TOP), (*n[1], TOP), (*n[0], TOP)],
             [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], "conc")
        e0, e1 = lerp(tt[0], n[0], .12), lerp(tt[1], n[1], .12)
        w0, w1 = lerp(tt[0], n[0], .52), lerp(tt[1], n[1], .52)
        mesh([(*e0, TOP - 2), (*e1, TOP - 2), (*w1, TOP - 2), (*w0, TOP - 2), (*e0, TOP + 4), (*e1, TOP + 4), (*w1, TOP + 4), (*w0, TOP + 4)],
             [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], "red")
    for i in range(0, 10, 2):
        a = 36 * i
        poly([pol(a - 24, rin - 8), pol(a, rin + 128), pol(a + 24, rin - 8)], -20, 58, "cap")
        with island():
            for k, c in enumerate((13, 9, 5)):
                for j in range(c):
                    shell(*rt(a, 318 + k * 26, (j - (c - 1) / 2) * 12.5), 58, 1.3)
    for i in (0, 9, 2, 7):      # cast stars on the outer faces beside the front and side points
        j = (i + 1) % 10
        m, mt = lerp(o[i], o[j], .5), lerp(ot[i], ot[j], .5)
        d = Vector((o[j][1] - o[i][1], -(o[j][0] - o[i][0]), 0)).normalized()
        if d.dot(Vector((*m, 0))) < 0: d = -d
        c = lerp(m, mt, .56)
        star((*c, 62), tuple(d + Vector((0, 0, .18))), (0, 0, 1), 44)
    with island():
        for i in range(4):
            box((-440 + 40 * i, -78, -30), (-280, 78, 15 + 15 * i), "cap")
    crew()


DESIGNS = {"A": ("Zvezda", design_A), "B": ("Blindazh", design_B), "C": ("Arsenal", design_C), "D": ("Five-pointed star", design_D)}
if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for did, (title, fn) in DESIGNS.items():
        if args and args[0] and did not in args[0].split(","):
            continue
        pc.reset(); pc.BM = bmesh.new(); pc.GROUPS.clear(); pc._ISL[0] = 0; pc.RNG.seed(ord(did)); pc.SCENE.clear()
        pc.SCENE.update({"id": did, "title": title, "doc": " ".join(fn.__doc__.split()), "bps": [], "statics": [], "skeletal": []})
        fn(); cams(); pc.export(did)
        json.dump(pc.SCENE, open(os.path.join(pc.OUT, did + ".json"), "w"), indent=1)
    pc.SCENE.clear(); cams()
    pc.SCENE.update({"id": "OLD", "title": "Current", "skeletal": [], "bps": [{"bp": TUR + "RTS_BP_EmbTurret_Bofors", "loc": [19.2, 36.3, 57.7]}],
                     "statics": [{"mesh": BXP + "RusBunkers/WeaponPosition/WeaponPosition", "loc": [0, 0, 0]}, {"mesh": TUR + "Meshes/SM_Bofors_Base", "loc": [0, -36.3, -.5]}]})
    json.dump(pc.SCENE, open(os.path.join(pc.OUT, "OLD.json"), "w"), indent=1)
