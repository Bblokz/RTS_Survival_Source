"""Bakes the Berlin band (team colour design B, owner's pick 2026-12-23) of every Soviet field gun into one mask per
colour texture. Channels: R = team paint (chips, rubbed spots and bare steel taken out), G = dark line along the band,
B = sand on the paint. Output: Saved/SovietGunTeamColor/masks/T_GunBand_<Set>.png (linear) + coverage.json.

The band is defined on the part, not on the gun: the shield from 42 to 74 % of its height, the recoil cover a ring round
60 % of its length, the trails (or the single deck) a cross stripe behind the middle. roles.py says which piece is which.
Usage: bake_masks.py [Set ...]"""
import json, os, sys
import numpy as np
from PIL import Image, ImageFilter
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import roles
from parts import mesh_file
P = "D:/UE5Projects/RTS_Survival/Saved/"
OUT = P + "SovietGunTeamColor/masks/"
TW, B4 = P + "T34RankCamo/tw/textures/", P + "T34RankCamo/b4/textures/"
# The B-4's Body and Trailer textures have no band, so they need no mask.
# set -> mesh, material slot, mask size, metal map, its metal channel
SETS = {
    "Zis3": ("SK_TW_Zis3", 0, 1024, TW + "ZIS_RAOM.png", 2),
    "K53": ("SK_TW_53K", 0, 1024, TW + "T_53K_ORM.png", 2),
    "BS3": ("SK_TW_BS3", 0, 1024, TW + "T_BS3_ORM.png", 2),
    "ML20": ("SK_TW_ML20", 0, 2048, TW + "T_ML20_Gun_ORM.png", 2),
    "ML20Pit": ("SK_ML20Pit_Gun", 0, 2048, P + "SovietGunTeamColor/textures/T_ML20_Atlas_ORM.png", 2),
    "M1938_Body": ("SK_TW_SovietHowitzer", 0, 1024, None, 0),
    "Bofors": ("SK_Bofors_WeaponSystem", 0, 1024, TW + "bofors40mm_RAOM.png", 2),
    "Mortar120": ("SK_TW_mortar120", 0, 1024, None, 0),
    "Maxim": ("sk_TW_Maxim", 0, 1024, None, 0),
    "B4_Gun": ("SK_TW_B4_Howitzer", 0, 1024, "B4_Gun", 2),
    "B4_Wheels": ("SK_TW_B4_Howitzer", 2, 1024, "B4_Wheels", 2),
    "B4_Trails": ("SK_TW_B4_Howitzer", 3, 1024, "B4_Trails", 2),
}
ss = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
G = np.array([[1, 1, 0], [-1, 1, 0], [1, -1, 0], [-1, -1, 0], [1, 0, 1], [-1, 0, 1], [1, 0, -1], [-1, 0, -1], [0, 1, 1],
              [0, -1, 1], [0, 1, -1], [0, -1, -1], [1, 1, 0], [-1, 1, 0], [0, -1, 1], [0, -1, -1]], float)
PERM = np.random.default_rng(7).permutation(256)


def perlin(p):
    i = np.floor(p).astype(int); f = p - i; u = f * f * f * (f * (f * 6 - 15) + 10); r = 0
    for c in range(8):
        o = np.array([c & 1, c >> 1 & 1, c >> 2 & 1]); q = (i + o) & 255
        h = PERM[(PERM[(PERM[q[:, 0]] + q[:, 1]) & 255] + q[:, 2]) & 255] & 15
        r = r + np.where(o, u, 1 - u).prod(1) * (G[h] * (f - o)).sum(1)
    return r


def noise(p, s, octaves):
    a, t, w, q = 1.0, 0, 0, p * s
    for _ in range(octaves):
        t = t + a * perlin(q); w += a; a *= 0.55; q = q * 2.03 + np.array([7.1, 3.3, 1.7])
    return t / w


def band(role, b, lb):
    """(paint, dark line, cm to the band's edge) of points on parts, as in the approved pictures"""
    m, l, ed = np.zeros(len(b)), np.zeros(len(b)), np.full(len(b), 30.0)
    line = 2.0
    for roles_, centre, half in (((1,), 0.58, lambda s: 0.16 * s), ((4,), 0.60, lambda s: np.clip(0.13 * s, 7, 24)),
                                 ((2, 3), 0.62, lambda s: np.clip(0.085 * s, 7, 26))):
        k = np.isin(role, roles_); s = lb[k]; d = half(s) - np.abs(b[k] - centre) * s
        ed[k] = d; m[k] = ss(-0.25, 0.25, d); l[k] = ss(-line - 0.25, -line + 0.25, d) * (1 - m[k])
    return m, l, ed


def read_uv(n):
    t, ft = [], []
    for line in open(mesh_file(n, ".obj")):
        if line.startswith("vt "):
            t.append([float(x) for x in line.split()[1:3]])
        elif line.startswith("f "):
            ft.append([int(q.split("/")[1]) - 1 for q in line.split()[1:4]])
    return np.array(t), np.array(ft), np.loadtxt(mesh_file(n, ".mat"), dtype=int)


def metal_of(ref, channel, size):
    if ref is None:
        return np.zeros((size, size))
    if ref.startswith("B4_"):
        ref = (TW if os.path.exists(TW + "T_%s_ORM.png" % ref) else B4) + "T_%s_ORM.png" % ref
    return np.asarray(Image.open(ref).convert("RGB").resize((size, size), Image.LANCZOS), float)[..., channel] / 255


def bake(name):
    mesh, slot, size, metal, channel = SETS[name]
    v, f, _ = roles.read(mesh); t, ft, mat = read_uv(mesh); role, _, _, B, _, LB, _ = roles.attributes(mesh)
    q = v[f]; cr = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]); area = np.linalg.norm(cr, axis=1)
    # the dumped normals point inwards or outwards depending on the gun; |z| is enough for "sand lies on flat faces"
    flat = np.abs(cr[:, 2]) / np.maximum(area, 1e-9)
    S = size * 2
    ID = np.full((S, S), -1, int); W = np.zeros((S, S, 3))
    for k in sorted(np.flatnonzero(mat == slot), key=lambda i: area[i]):
        u = t[ft[k]].copy(); u -= np.floor(u.min(0) + 1e-6); u = u * S - 0.5
        x0, y0 = np.floor(u.min(0)).astype(int); x1, y1 = np.ceil(u.max(0)).astype(int) + 1
        d = (u[1, 0] - u[0, 0]) * (u[2, 1] - u[0, 1]) - (u[2, 0] - u[0, 0]) * (u[1, 1] - u[0, 1])
        if abs(d) < 1e-9:
            continue
        X, Y = np.meshgrid(np.arange(x0, x1), np.arange(y0, y1))
        w1 = ((X - u[0, 0]) * (u[2, 1] - u[0, 1]) - (u[2, 0] - u[0, 0]) * (Y - u[0, 1])) / d
        w2 = ((u[1, 0] - u[0, 0]) * (Y - u[0, 1]) - (X - u[0, 0]) * (u[1, 1] - u[0, 1])) / d
        i = (w1 >= -1e-3) & (w2 >= -1e-3) & (w1 + w2 <= 1.001)
        ID[Y[i] % S, X[i] % S] = k; W[Y[i] % S, X[i] % S] = np.c_[1 - w1[i] - w2[i], w1[i], w2[i]]
    on = ID >= 0; k = ID[on]; w = W[on]
    p = (q[k] * w[:, :, None]).sum(1); b = (B[k] * w).sum(1)
    m, l, ed = band(role[k], b, LB[k])
    Q = p * [1, 1, 1]; n = noise(Q, 0.045, 3)
    chip = ss(0.0, 0.05, noise(Q + [5, 9, 2], 0.42, 4) + 0.14 * n - 0.27 + 0.17 * np.exp(-np.maximum(ed, 0) / 5))
    rub = ss(0.10, 0.42, noise(Q + [50, 9, 2], 0.085, 4) + 0.12 * noise(Q, 0.35, 3)) * 0.5
    dust = (0.05 + 0.24 * ss(-0.05, 0.55, noise(Q + [13, 41, 8], 0.028, 4))) * ss(0.1, 0.9, flat[k])
    bare = 1 - 0.85 * ss(0.55, 0.8, metal_of(metal, channel, S)[on])
    img = np.zeros((S, S, 3)); img[on] = np.c_[m * (1 - 0.92 * chip) * (1 - rub) * bare, l * (1 - 0.8 * chip) * bare, dust]
    # gutter: grow the islands so mip levels do not bleed black into the band
    im = Image.fromarray((np.clip(img, 0, 1) * 255).astype("uint8")); have = on.copy(); a = np.asarray(im).copy()
    for _ in range(12):
        for ax, sh in ((0, 1), (0, -1), (1, 1), (1, -1)):
            r, h = np.roll(a, sh, ax), np.roll(have, sh, ax); new = h & ~have; a[new] = r[new]; have |= new
    Image.fromarray(a).resize((size, size), Image.BOX).save(OUT + "T_GunBand_%s.png" % name)
    # mirrored halves share texels, so only faces that own texels are counted
    hits = np.bincount(k, minlength=len(f)); painted = np.bincount(k, m, minlength=len(f)) / np.maximum(hits, 1)
    sel = (mat == slot) & (hits > 0); tot = area[sel].sum()
    return {"band_percent_of_surface": round(float((painted[sel] * area[sel]).sum() / tot * 100), 2),
            "texels_painted": int((m > 0.5).sum())}


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    rep = {}
    for n in sys.argv[1:] or SETS:
        rep[n] = bake(n); print(n, rep[n], flush=True)
    json.dump(rep, open(OUT + "coverage_%s.json" % ("all" if len(sys.argv) == 1 else sys.argv[1]), "w"), indent=1)
