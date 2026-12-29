"""Heath plants, step 1 (Blender 4.0, background): 16 plants as real geometry, one atlas cell each. Uses the plant builder of the Kursk steppe set
(read only), adds the heath's own plants and an ORM picture.
    blender -b --factory-startup -P gen_plant_cells.py [-- --only 0,3 --samples 48]   -> V:/RR_Velbert/heath/cells/cell_XX_{D,N,O}.png, cells.json"""
import json
import math
import os
import sys

import numpy as np

KURSK = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/Vegetation/build_veg_cells.py'
OUT = 'V:/RR_Velbert/heath/'
src = open(KURSK, encoding='utf-8').read()
src = src[:src.index('os.makedirs(CELLS_DIR, exist_ok=True)')].replace('HERE = os.path.dirname(os.path.abspath(__file__))', 'HERE = %r' % OUT.rstrip('/'))
exec(compile(src, 'kursk_cells', 'exec'), globals())
sys.dont_write_bytecode = True

WOOD = pal((40, 33, 29), (66, 54, 46), (92, 79, 70))
HEATH = pal((58, 50, 38), (92, 78, 56), (120, 98, 78))
HEATH_GREEN = pal((52, 54, 36), (78, 80, 50), (104, 100, 66))
BELL = pal((96, 62, 66), (132, 90, 96), (158, 122, 122))
BELL_DRY = pal((104, 78, 62), (142, 112, 90), (168, 142, 118))
ASH = pal((74, 70, 66), (112, 106, 99), (146, 139, 130))
BRACK = pal((82, 50, 30), (126, 80, 46), (158, 112, 68))
BRACK_PALE = pal((104, 78, 50), (148, 116, 76), (176, 148, 106))
BROOM = pal((44, 52, 30), (70, 82, 44), (98, 108, 60))
POD = pal((26, 23, 21), (44, 38, 34), (66, 56, 48))
BILB = pal((48, 58, 30), (76, 88, 42), (112, 104, 56))
BILB_RED = pal((76, 48, 32), (104, 68, 42), (132, 96, 58))
MOSS = pal((44, 50, 22), (78, 84, 34), (118, 118, 54))
MOSS_DRY = pal((74, 70, 38), (112, 104, 60), (146, 134, 84))
BRAMBLE = pal((56, 62, 36), (86, 88, 50), (126, 96, 62))
CANE = pal((70, 44, 42), (104, 66, 58), (128, 92, 74))
ROOTS = pal((58, 44, 34), (92, 72, 54), (122, 100, 78))
CHAR = pal((18, 17, 17), (34, 31, 30), (58, 53, 50))
# late, dry grass: greyer and a little redder than the steppe's
FESCUE[:] = pal((96, 84, 58), (142, 124, 86), (176, 158, 116))
MEADOW[:] = pal((72, 72, 46), (108, 106, 68), (148, 138, 94))


def sprig(b, p, d, length, palette, bells=None, hair=0.012, n=16):
    """Heather shoot: a thin twig with needles close along it, bells on the upper half."""
    r = b.r
    d = d.normalized()
    pts = [p + d * length * i / 5 + Vector((r.uniform(-1, 1), r.uniform(-1, 1), 0)) * 0.006 * i / 5 for i in range(6)]
    b.tube(pts, [0.0035 - 0.0004 * i for i in range(6)], WOOD, 1.0, 4)
    side = d.cross(Vector((0, 1, 0))).normalized()
    for k in range(n):
        f = (k + r.random()) / n
        q = pts[0].lerp(pts[-1], f)
        s = side * (1 if k % 2 else -1) + Vector((0, r.uniform(-0.8, 0.8), 0))
        if bells and f > 0.42 and r.random() < 0.85:
            b.ball(q + s * 0.007, r.uniform(0.006, 0.0095), bells, r.uniform(0.2, 0.9), r.uniform(0.85, 1.1), 1.1, n=4)
        else:
            e = q + (d * 0.8 + s * 0.8).normalized() * hair * r.uniform(0.8, 1.5)
            b.ribbon([q, q.lerp(e, 0.5), e], [0.004, 0.006, 0.001], palette, shade=r.uniform(0.8, 1.15), t0=0.3)


def heather(b, bells=0.6, n=30, high=0.44, green=0.5):
    r = b.r
    for yaw, elev, q in fan(r, n, 66):
        stem = b.arc((r.gauss(0, 0.035), r.gauss(0, 0.03), 0), yaw, high * r.uniform(0.6, 0.85), elev, -8 * q, 7, 0.10)
        b.tube(stem, [0.0065 - 0.0006 * i for i in range(7)], WOOD, 1.0, 4)
        for i in range(2, 7):
            for _ in range(3):
                d = (stem[i] - stem[i - 1]).normalized() + Vector((r.uniform(-0.7, 0.7), r.uniform(-0.7, 0.7), r.uniform(0.1, 0.8)))
                sprig(b, stem[i], d, r.uniform(0.07, 0.15), HEATH_GREEN if r.random() < green else HEATH, (BELL if r.random() < 0.55 else BELL_DRY) if r.random() < bells else None)


def heather_old(b):
    r = b.r
    for yaw, elev, q in fan(r, 13, 72):
        stem = b.arc((r.gauss(0, 0.02), 0, 0), yaw, r.uniform(0.36, 0.52), elev, -16 * q, 8, 0.2)
        b.tube(stem, [0.010 - 0.0009 * i for i in range(8)], ASH, 0.8, 5)
        for i in range(3, 8):
            for _ in range(4):
                d = (stem[i] - stem[i - 1]).normalized() + Vector((r.uniform(-0.9, 0.9), r.uniform(-0.6, 0.6), r.uniform(0, 0.7)))
                e = stem[i] + d.normalized() * r.uniform(0.05, 0.12)
                b.tube([stem[i], stem[i].lerp(e, 0.5) + Vector((0, 0, 0.008)), e], [0.004, 0.003, 0.0015], ASH, r.uniform(0.75, 1.05), 3)
                if r.random() < 0.30:
                    sprig(b, e, d, 0.07, HEATH, BELL_DRY if r.random() < 0.5 else None, n=9)


def heather_top(b):
    r = b.r
    for _ in range(210):
        x, y = r.gauss(0, 0.17), r.gauss(0, 0.17)
        q = math.hypot(x, y)
        if q > 0.40:
            continue
        z = 0.30 * (1 - (q / 0.46) ** 2)
        d = Vector((x * 2.4, y * 2.4, 0.55)) + Vector((r.uniform(-0.35, 0.35), r.uniform(-0.35, 0.35), 0))
        sprig(b, Vector((x, y, z)), d, r.uniform(0.07, 0.13), HEATH_GREEN if r.random() < 0.5 else HEATH, (BELL if r.random() < 0.5 else BELL_DRY) if r.random() < 0.55 else None, hair=0.016, n=13)
    for _ in range(40):
        a = r.uniform(0, 6.28)
        q = r.uniform(0.1, 0.4)
        b.tube([Vector((0, 0, 0.02)), Vector((math.cos(a) * q * 0.5, math.sin(a) * q * 0.5, 0.09)), Vector((math.cos(a) * q, math.sin(a) * q, 0.05))], [0.007, 0.005, 0.002], ASH, 0.8, 4)


def frond(b, root, direction, up, length, palette, gaps=0.05, shade=1.0, curl=0.0):
    """Bracken: a triangular frond, pinnae in pairs, each with its own little leaves."""
    r = b.r
    d, n = Vector(direction).normalized(), Vector(up).normalized()
    s = d.cross(n).normalized()
    at = lambda f: Vector(root) + d * length * f - n * curl * length * f * f + s * 0.02 * length * math.sin(3 * f)      # noqa: E731
    b.tube([at(i / 9) for i in range(10)], [0.008 - 0.0007 * i for i in range(10)], BRACK, 0.75 * shade, 5)
    for i in range(16):
        f = 0.24 + 0.74 * i / 15
        ln = length * 0.44 * (1 - (i / 15)) ** 0.85 * r.uniform(0.88, 1.06) + 0.012
        for sg in (-1, 1):
            if r.random() < gaps:
                continue
            q, e = at(f), (s * sg + d * r.uniform(0.28, 0.45) - n * r.uniform(-0.05, 0.18)).normalized()
            pts = [q + e * ln * t - n * 0.12 * ln * t * t for t in (0, 0.33, 0.66, 1.0)]
            b.ribbon(pts, [0.006, 0.005, 0.004, 0.002], palette, shade=0.85 * shade)
            m = max(3, int(ln / 0.022))
            for j in range(m):
                t = (j + 0.6) / m
                w = 0.042 * (1 - t) ** 0.7 + 0.010
                p = pts[0].lerp(pts[3], t) - n * 0.12 * ln * t * t
                for sg2 in (-1, 1):
                    k = (d * sg2 + e * 0.45).normalized()
                    b.ribbon([p, p + k * w * 0.55 - n * 0.003, p + k * w - n * 0.010], [0.015, 0.014, 0.003], palette, e, r.uniform(0.72, 1.15) * shade, 0.2, t0=0.25)


def bracken(b):
    frond(b, (0, 0, 0), (0.03, 0, 1), (0, -1, 0), 1.10, BRACK, 0.05)


def bracken_dead(b):
    r = b.r
    for yaw, elev, q in fan(r, 7, 60):
        d = Vector((math.cos(yaw) * math.cos(math.radians(elev)), 0.25 * r.uniform(-1, 1), math.sin(math.radians(elev))))
        frond(b, (r.uniform(-0.05, 0.05), r.uniform(-0.15, 0.15), 0), d, Vector((-d.z * (1 if d.x > 0 else -1), -1.2, abs(d.x))), r.uniform(0.55, 0.88), BRACK_PALE if r.random() < 0.45 else BRACK, 0.25, r.uniform(0.8, 1.05), 0.35)


def broom(b):
    r = b.r
    for yaw, elev, q in fan(r, 15, 42):
        stem = b.arc((r.gauss(0, 0.05), r.gauss(0, 0.05), 0), yaw, r.uniform(0.85, 1.15), elev, -5 + 10 * q, 9, 0.06)
        b.tube(stem, [0.015 - 0.0013 * i for i in range(9)], WOOD if r.random() < 0.4 else BROOM, 0.9, 5)
        for i in range(2, 9):
            for _ in range(8):
                d = (stem[i] - stem[i - 1]).normalized() + Vector((r.uniform(-0.42, 0.42), r.uniform(-0.4, 0.4), r.uniform(0.2, 0.7)))
                ln = r.uniform(0.22, 0.46)
                p = stem[i]
                e = p + d.normalized() * ln
                b.tube([p, p.lerp(e, 0.5) + Vector((r.uniform(-1, 1) * 0.02, 0, 0)), e], [0.0065, 0.0055, 0.003], BROOM if r.random() < 0.8 else BRACK_PALE, r.uniform(0.75, 1.2), 4)
                if r.random() < 0.40:
                    q_ = p.lerp(e, r.uniform(0.4, 0.95))
                    b.ribbon([q_, q_ + Vector((r.uniform(-1, 1) * 0.02, -0.01, -0.02)), q_ + Vector((r.uniform(-1, 1) * 0.03, -0.01, -0.045))], [0.007, 0.013, 0.003], POD, Vector((1, 0, 0)), 1.0, 0.3)


def bilberry(b):
    r = b.r
    for yaw, elev, q in fan(r, 20, 58):
        stem = b.arc((r.gauss(0, 0.05), r.gauss(0, 0.03), 0), yaw, r.uniform(0.18, 0.30), elev, -6, 6, 0.25)
        b.tube(stem, [0.0045 - 0.0005 * i for i in range(6)], BROOM, 0.9, 4)
        for i in range(1, 6):
            for _ in range(9):
                d = Vector((r.uniform(-1, 1), r.uniform(-1, 0.4), r.uniform(-0.1, 0.9)))
                b.leaf(stem[i] + Vector((r.uniform(-1, 1), 0, r.uniform(-1, 1))) * 0.015, d, r.uniform(0.018, 0.031), 0.014, BILB if r.random() < 0.66 else BILB_RED, 0.1, n=5, curl=0.25)


def bilberry_top(b):
    r = b.r
    for _ in range(1100):
        x, y = r.gauss(0, 0.16), r.gauss(0, 0.16)
        q = math.hypot(x, y)
        if q > 0.35:
            continue
        a = r.uniform(0, 6.28)
        b.leaf(Vector((x, y, 0.20 * (1 - (q / 0.42) ** 2) * r.uniform(0.5, 1.1))), (math.cos(a), math.sin(a), r.uniform(-0.2, 0.5)), r.uniform(0.022, 0.036), 0.017, BILB if r.random() < 0.68 else BILB_RED, 0.15, n=5, curl=0.25,
               side=Vector((-math.sin(a), math.cos(a), 0)))
    for _ in range(26):
        x, y, a = r.gauss(0, 0.12), r.gauss(0, 0.12), r.uniform(0, 6.28)
        b.tube([Vector((x, y, 0.08)), Vector((x + 0.06 * math.cos(a), y + 0.06 * math.sin(a), 0.16)), Vector((x + 0.12 * math.cos(a), y + 0.12 * math.sin(a), 0.15))], [0.004, 0.003, 0.0015], BROOM, 0.9, 4)


def moss(b):
    r = b.r
    for _ in range(17):
        a, q = r.uniform(0, 6.28), 0.25 * math.sqrt(r.random())
        c, R = Vector((math.cos(a) * q, math.sin(a) * q, 0)), r.uniform(0.045, 0.115)
        dry = r.random() < 0.35
        b.ball(c, R * 0.95, MOSS_DRY if dry else MOSS, 0.3, 0.85, 0.6, 0.08, 10)
        for _k in range(int(1300 * R)):
            f, g = r.uniform(0, 6.28), math.sqrt(r.random())
            n = Vector((math.cos(f) * g, math.sin(f) * g, math.sqrt(max(0, 1 - g * g)) * 0.7)).normalized()
            p = c + Vector((n.x, n.y, n.z * 0.7)) * R
            b.ribbon([p, p + n * 0.012, p + n * 0.022 + Vector((r.uniform(-1, 1), r.uniform(-1, 1), 0)) * 0.007], [0.008, 0.007, 0.001], MOSS_DRY if dry or r.random() < 0.15 else MOSS, shade=r.uniform(0.75, 1.2), t0=0.25)


def bramble(b):
    r = b.r
    for yaw, elev, q in fan(r, 9, 44):
        cane = b.arc((r.gauss(0, 0.05), r.gauss(0, 0.05), 0), yaw, r.uniform(0.9, 1.25), elev, 70 + 50 * q, 13, 0.05)
        b.tube(cane, [0.0085 - 0.0005 * i for i in range(13)], CANE, 0.95, 5)
        for i in range(2, 13):
            for _ in range(2):
                d = Vector((r.uniform(-1, 1), r.uniform(-1, 0.3), r.uniform(-0.2, 0.8))).normalized()
                p = cane[i] + d * 0.05
                b.tube([cane[i], p], [0.003, 0.002], CANE, 0.9, 3)
                for a in (-0.9, 0, 0.9):
                    c, s = math.cos(a), math.sin(a)
                    b.leaf(p, (d.x * c - d.z * s, d.y, d.x * s + d.z * c), r.uniform(0.055, 0.085), 0.046, BRAMBLE if r.random() < 0.75 else BILB_RED, 0.25, n=6, lobes=0.12)


def roots(b):
    """Hanging roots, modelled standing on their heads: the card is hung upside down."""
    r = b.r

    def go(p, d, ln, w, depth):
        pts, q = [p], p
        for _ in range(8):
            d = (d + Vector((r.uniform(-0.5, 0.5), r.uniform(-0.3, 0.3), r.uniform(-0.05, 0.25)))).normalized()
            q = q + d * ln / 8
            pts.append(q)
        b.tube(pts, [w * (1 - i / 9.5) for i in range(9)], ROOTS if r.random() < 0.7 else WOOD, r.uniform(0.8, 1.1), 5)
        if depth:
            for _ in range(4):
                i = r.randint(2, 7)
                go(pts[i], d + Vector((r.uniform(-1, 1), 0, 0)), ln * r.uniform(0.35, 0.6), w * 0.42, depth - 1)
    for k in range(13):
        go(Vector((-0.42 + 0.84 * (k + r.random()) / 13, r.uniform(-0.05, 0.05), 0)), Vector((r.uniform(-0.2, 0.2), 0, 1)), r.uniform(0.35, 0.95), r.uniform(0.006, 0.017), 2)
    for _ in range(90):
        x = r.uniform(-0.44, 0.44)
        ln = r.uniform(0.10, 0.34)
        b.ribbon([Vector((x, 0, 0)), Vector((x + r.uniform(-0.03, 0.03), 0, ln * 0.6)), Vector((x + r.uniform(-0.05, 0.05), 0, ln))], [0.005, 0.004, 0.001], ROOTS, Vector((1, 0, 0)), r.uniform(0.7, 1.1))


def litter(b):
    r = b.r
    for _ in range(1500):
        x, y = r.gauss(0, 0.17), r.gauss(0, 0.17)
        if math.hypot(x, y) > 0.40:
            continue
        a, ln = r.uniform(0, 6.28), r.uniform(0.02, 0.05)
        z = r.uniform(0.002, 0.02)
        b.ribbon([Vector((x, y, z)), Vector((x + math.cos(a) * ln, y + math.sin(a) * ln, z))], [0.0045, 0.003], BRACK if r.random() < 0.6 else BRACK_PALE, Vector((-math.sin(a), math.cos(a), 0)), r.uniform(0.6, 1.1))
    for _ in range(46):
        x, y, a = r.gauss(0, 0.16), r.gauss(0, 0.16), r.uniform(0, 6.28)
        ln = r.uniform(0.06, 0.2)
        w = r.uniform(0.004, 0.011)
        p = [Vector((x + math.cos(a) * ln * f + 0.012 * math.sin(5 * f), y + math.sin(a) * ln * f, 0.02)) for f in (-0.5, 0, 0.5)]
        b.tube(p, [w, w * 0.9, w * 0.5], CHAR if r.random() < 0.55 else ASH, r.uniform(0.7, 1.1), 5)
    for _ in range(26):
        b.ball(Vector((r.gauss(0, 0.17), r.gauss(0, 0.17), 0.012)), r.uniform(0.008, 0.02), CHAR if r.random() < 0.7 else ASH, 0.5, 1, 0.6, 0.35, 6)


def fringe(b):
    """Turf edge: a dense, wide row of long dry blades; hangs over the lip."""
    r = b.r
    for _ in range(400):
        x = r.uniform(-0.52, 0.52)
        dens = 0.5 + 0.5 * math.sin(9 * x + 1) * math.sin(4.3 * x)
        ln = r.uniform(0.18, 0.40) + 0.22 * dens * r.random()
        yaw = 0 if r.random() < 0.5 else math.pi
        b.blade((x, r.gauss(0, 0.03), 0), yaw, ln, 0.012, r.uniform(64, 90), r.uniform(5, 60), FESCUE if r.random() < 0.68 else MEADOW)
    for _ in range(14):
        x = r.uniform(-0.45, 0.45)
        sprig(b, Vector((x, 0, 0)), Vector((r.uniform(-0.4, 0.4), 0, 1)), r.uniform(0.16, 0.30), HEATH_GREEN, BELL_DRY, n=22)


# name, view, metres of the cell, builder, roughness of the plant
CELLS = [
    ('Heather', 'side', 0.66, heather, 0.80), ('HeatherOld', 'side', 0.72, heather_old, 0.88), ('HeatherTop', 'top', 0.98, heather_top, 0.80), ('Bracken', 'side', 1.16, bracken, 0.70),
    ('BrackenDead', 'side', 1.10, bracken_dead, 0.74), ('Tussock', 'side', 0.80, fescue, 0.72), ('TussockTop', 'top', 0.95, tussock_top, 0.74), ('Broom', 'side', 1.62, broom, 0.62),
    ('Thorn', 'side', 1.90, blackthorn, 0.78), ('Bilberry', 'side', 0.36, bilberry, 0.52), ('BilberryTop', 'top', 0.80, bilberry_top, 0.52), ('Moss', 'top', 0.80, moss, 0.94),
    ('Bramble', 'side', 1.24, bramble, 0.56), ('Roots', 'side', 1.10, roots, 0.86), ('Litter', 'top', 0.96, litter, 0.90), ('Fringe', 'side', 1.16, fringe, 0.74),
]


def render_cell(i):
    name, view, size, fn, rgh = CELLS[i]
    sc = bpy.context.scene
    for ob in [o for o in sc.objects if o.type == 'MESH']:
        bpy.data.objects.remove(ob)
    b = Plant(900 + i, size * 0.465)
    fn(b)
    ob = b.to_object()
    co = np.array([tuple(v.co) for v in ob.data.vertices])
    cam = sc.camera
    cam.data.ortho_scale = size
    if view == 'top':
        cam.location, cam.rotation_euler = (0, 0, 5), (0, 0, 0)
        fit = np.abs(co[:, :2]).max() * 2 / size
    else:
        cx = (co[:, 0].min() + co[:, 0].max()) / 2
        cam.location, cam.rotation_euler = (cx, -6, size / 2), (math.pi / 2, 0, 0)
        fit = max(np.ptp(co[:, 0]), co[:, 2].max()) / size
    for f in os.listdir(TMP):
        os.remove(os.path.join(TMP, f))
    sc.frame_set(1)
    bpy.ops.render.render(write_still=False)
    col, ao, nrm, alpha = read('col', 3), read('ao', 1)[..., 0], read('nrm', 3), np.clip(read('alpha', 1)[..., 0], 0, 1)
    safe = np.maximum(alpha, 1e-3)[..., None]
    col, ao = col / safe, np.clip(ao / safe[..., 0], 0, 1)
    k = 0.42 + 0.58 * ao                                          # the ORM carries the rest
    if view == 'side':
        k = k * (ROOT_DARK + (1 - ROOT_DARK) * np.clip((1 - np.arange(PX) / PX) / 0.35, 0, 1)[:, None])
    alb = np.clip(col * k[..., None], 0, 1)
    srgb = np.where(alb <= 0.0031308, alb * 12.92, 1.055 * np.power(alb, 1 / 2.4) - 0.055)
    write(os.path.join(CELLS_DIR, 'cell_%02d_D.png' % i), np.concatenate([srgb, alpha[..., None]], -1))
    n = nrm if view == 'top' else np.stack([nrm[..., 0], nrm[..., 2], -nrm[..., 1]], -1)
    n = np.where(n[..., 2:3] < 0, -n, n)
    n = n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-5)
    n[alpha < 0.02] = (0, 0, 1)
    write(os.path.join(CELLS_DIR, 'cell_%02d_N.png' % i), n * 0.5 + 0.5)
    lum = srgb.mean(-1)
    m = lum[alpha > 0.5].mean()
    rough = np.clip(rgh + (m - lum) * 0.9 + 0.10 * (1 - ao), 0.3, 1)          # dry tips shine a little, dirt and depth do not
    write(os.path.join(CELLS_DIR, 'cell_%02d_O.png' % i), np.stack([0.25 + 0.75 * ao, rough, rough * 0], -1))
    print('[cell] %2d %-13s fills %.2f of the cell, coverage %.3f, faces %d' % (i, name, fit, float((alpha > 0.5).mean()), len(ob.data.polygons)), flush=True)


os.makedirs(CELLS_DIR, exist_ok=True)
os.makedirs(TMP, exist_ok=True)
setup()
only = [int(x) for x in arg('--only', ','.join(str(i) for i in range(16))).split(',')]
for i in only:
    render_cell(i)
json.dump([dict(index=i, name=c[0], view=c[1], size=c[2]) for i, c in enumerate(CELLS)], open(OUT + 'cells.json', 'w'), indent=1)
