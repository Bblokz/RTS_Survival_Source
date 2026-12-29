"""The ground material on the CPU, seen from straight above under the moon: a look at paint and textures without Unreal.
    python ground_preview.py <out.jpg> x,y[,width m] ...      (same arithmetic as CODE in vel_ground_material.py, noise replaced by a similar one)"""
import json, math, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage
import vel_terrain_gen as tg
HERE = os.path.dirname(os.path.abspath(__file__))
LAY = [("VelBurnt", 6.0), ("VelGrass", 5.0), ("VelHeath", 6.0), ("VelField", 8.8), ("VelSlag", 6.0), ("VelGravel", 5.0), ("VelRoad", 8.0), ("VelSlate", 6.0)]
T = json.load(open("V:/RR_Velbert/terrain/ground_tuning_r2.json"))
LAY = [(n, k) for (n, _), k in zip(LAY, T["vectors"]["Ground_TILE_A"] + T["vectors"]["Ground_TILE_B"])]
lin = lambda c: np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
tex = {}
for n, _ in LAY:
    d = np.asarray(Image.open("V:/RR_Velbert/terrain/texsrc/T_VEL_%s_D.png" % n[3:]).convert("RGB").resize((1024, 1024), Image.BOX), np.float32) / 255
    m = np.asarray(Image.open("V:/RR_Velbert/terrain/texsrc/T_VEL_%s_M.png" % n[3:]).resize((1024, 1024), Image.BOX), np.float32) / 255
    tex[n] = (lin(d), m)
rng = np.random.default_rng(5)
NZ = np.stack([sum(ndimage.zoom(np.pad(rng.standard_normal((k, k)), 2, mode="wrap"), 256 // k, order=1)[2 * 256 // k:2 * 256 // k + 256, 2 * 256 // k:2 * 256 // k + 256] / (k / 4) ** 0.7 for k in (4, 8, 16, 32, 64)) for _ in range(4)], -1)
NZ = np.clip(0.5 + (NZ - NZ.mean((0, 1))) / NZ.std((0, 1)) * 0.13, 0, 1)
raw = {n: np.fromfile(tg.OUT + ("/Ger_Velbert_layer_%s.raw" % n), np.uint8).reshape(tg.VY, tg.VX) / 255.0 for n, _ in LAY}
Z = np.load(tg.OUT + "/height.npy")
sm = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
def samp(t, u, v):
    n = t.shape[0]
    return t[(np.floor(v * n).astype(int)) % n, (np.floor(u * n).astype(int)) % n]
def view(x0, y0, wide, W=1600, H=900):
    px, py = np.meshgrid(x0 / 100 - (np.arange(H) - H / 2) * wide / W, y0 / 100 + (np.arange(W) - W / 2) * wide / W, indexing="ij")
    c = [(px * 100 + tg.SIZE_X / 2) / 100, (py * 100 + tg.SIZE_Y / 2) / 100]
    n1, n2, n3 = samp(NZ, px / 83, py / 83), samp(NZ, py / 27 + .31, -px / 27 + .31), samp(NZ, px / 6.3 + .7, py / 6.3 + .7)
    jit = (n3[..., 0] - .5) * .30 + (n2[..., 1] - .5) * .35
    P, D, M, w = [], [], [], []
    for n, t in LAY:
        q = ndimage.map_coordinates(raw[n], [c[1], c[0]], order=1); w.append(q)
        d, m = samp(tex[n][0], px / t, py / t), samp(tex[n][1], px / t, py / t)
        u, v = px / t, py / t
        if n != "VelField":
            U, V = (.6 * u + .8 * v) * .87 + .37, (-.8 * u + .6 * v) * .87 + .37
            d2, m2 = samp(tex[n][0], U, V), samp(tex[n][1], U, V).copy()
            q0, q1 = m2[..., 0] * 2 - 1, m2[..., 1] * 2 - 1
            m2[..., 0], m2[..., 1] = (.6 * q0 - .8 * q1) * .5 + .5, (.8 * q0 + .6 * q1) * .5 + .5
            other = sm(.42, .58, n2[..., 3] * .55 + n3[..., 2] * .45)
            k2 = (np.clip((other - .5) * 3 + .5 + (m2[..., 2] - m[..., 2]) * .9, 0, 1) * (other > .02))[..., None]
            d, m = d * (1 - k2) + d2 * k2, m * (1 - k2) + m2 * k2
        d = d * np.array(T["vectors"].get(n + "_Tint", [1, 1, 1, 1])[:3])
        D.append(d); M.append(m); P.append(np.where(q > .012, q * (.3 + m[..., 2]) + jit * q * (1 - q) * 4.5, 0))
    top = np.max(P, 0)
    B = [np.maximum(p - top + T["scalars"]["Ground_Blend"], 0) * (q > .012) for p, q in zip(P, w)]
    s = np.maximum(sum(B), 1e-4)
    col, m = sum(b[..., None] * d for b, d in zip(B, D)) / s[..., None], sum(b[..., None] * k for b, k in zip(B, M)) / s[..., None]
    tone = (n1[..., 0] - .5) * 1.1 + (n2[..., 0] - .5) * .8 + (n3[..., 1] - .5) * .45
    col = col * np.clip(1 + T["scalars"]["Ground_Drift"] * tone, .45, 1.7)[..., None]
    warm = np.clip(.5 + (n1[..., 1] - .5) * 1.8 + (n2[..., 2] - .5), 0, 1)[..., None]
    col = col * (np.array([.9, .98, 1.1]) * (1 - warm) + np.array([1.12, 1, .84]) * warm) * (.62 + .5 * sm(.05, .65, m[..., 2]))[..., None] * T["scalars"]["Ground_Bright"]
    z = ndimage.map_coordinates(Z, [tg.VX - 1 - c[0], c[1]], order=1)
    gx, gy = -np.gradient(z, axis=0) * W / wide / 100, np.gradient(z, axis=1) * W / wide / 100
    nx, ny = (m[..., 0] * 2 - 1) - gx, (m[..., 1] * 2 - 1) - gy
    l = np.sqrt(nx ** 2 + ny ** 2 + 1)
    a, p = math.radians(41), math.radians(58)                       # the moon shines towards yaw 58, 41 degrees down
    L = np.array([-math.cos(a) * math.cos(p), -math.cos(a) * math.sin(p), math.sin(a)])
    sun = np.clip((nx * L[0] + ny * L[1] + L[2]) / l, 0, 1) / L[2]
    light = sun[..., None] * np.array([.70, .855, 1.13]) + (.55 + .45 / l)[..., None] * np.array([.185, .225, .297])      # from the grey cards
    y = np.maximum(col @ np.array([.2126, .7152, .0722]), 1e-5)[..., None]
    out = y * (np.maximum(col, 1e-5) / y) ** .71 * light * 1.0          # the picture's grading takes colour out; fitted on a grey box and on the grass of round 2
    out = np.clip(ndimage.gaussian_filter(out, (1.15, 1.15, 0)), 0, 1)          # stands for mip levels and TAA; light and blur set so that round 2 gives the numbers of its real pictures
    return np.where(out <= .0031308, out * 12.92, 1.055 * out ** (1 / 2.4) - .055)
if __name__ == "__main__":
    ims = []
    for a in sys.argv[2:]:
        v = [float(q) for q in a.split(",")]
        im = view(v[0], v[1], v[2] if len(v) > 2 else 60.0)
        import ground_measure as gm
        print(a, gm.numbers((im * 255).astype(np.uint8).astype(float))); ims.append(Image.fromarray((im * 255).astype(np.uint8)))
    S = Image.new("RGB", (1920, 540 * ((len(ims) + 1) // 2)))
    for i, im in enumerate(ims): S.paste(im.resize((960, 540), 1), (i % 2 * 960, i // 2 * 540))
    S.save(sys.argv[1], quality=90)
