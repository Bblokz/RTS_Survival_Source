"""Texture sheets of the rock kit (system python): strata A and B (10 x 10 m), scree (4 m tile).
    python -B gen_sheets.py [A B Scree]   -> V:/RR_Velbert/heath/tex/T_VEL_Heath_<name>_{BC,N,ORM}.png
BC sRGB albedo; N DirectX; ORM = occlusion, roughness, metallic (iron crusts of the clay ironstone are the only metal)."""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import strata as st  # noqa: E402

N = 2048
OUT = 'V:/RR_Velbert/heath/tex/'
REF = 'D:/Blender/BlenderProjects/BlenderTanks/GroundStones/ref/'
fy, fx = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.rfftfreq(N) * N, indexing='ij')


def noise(f0, seed, ax=1.0, ay=1.0, beta=1.8):
    """Periodic noise, energy near f0 cycles per tile; ax, ay > 1 stretch along that axis."""
    r = np.random.default_rng(seed)
    k = np.sqrt((fx * ax) ** 2 + (fy * ay) ** 2) + 1e-6
    n = np.fft.irfft2(np.fft.rfft2(r.standard_normal((N, N)).astype(np.float32)) * ((k / f0) ** 2 / (1 + (k / f0) ** (2 + beta))), s=(N, N))
    return ((n - n.mean()) / (n.std() + 1e-9)).astype(np.float32)


def sm(x, lo, hi):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def blur(a, s):
    return ndimage.gaussian_filter(a, s, mode='wrap')


def cells(n, seed, stretch=1.0, tile=1.0):
    """Periodic Voronoi: id, distance to the border (0 there), offset from the seed point; points stretched along u."""
    r = np.random.default_rng(seed)
    p = r.random((n, 2))
    s = np.array([1.0 / stretch, 1.0])
    y, x = np.mgrid[0:N, 0:N].astype(np.float32)
    q = np.stack([(x.ravel() + 0.5) / N, (y.ravel() + 0.5) / N], 1) * s
    d, i = cKDTree(p * s, boxsize=s).query(q, k=2, workers=8)
    off = q - (p * s)[i[:, 0]]
    off -= np.round(off / s) * s
    b = (d[:, 1] - d[:, 0]).reshape(N, N)
    return i[:, 0].reshape(N, N), b.astype(np.float32), (off[:, 0] * stretch).reshape(N, N).astype(np.float32), off[:, 1].reshape(N, N).astype(np.float32)


def facets(n, seed, stretch, tilt):
    """Chips: flat faces, each a little tilted and set back; relief in -1..1."""
    i, b, ox, oy = cells(n, seed, stretch)
    r = np.random.default_rng(seed + 1)
    h, tx, ty = r.uniform(-1, 1, n), r.normal(0, tilt, n), r.normal(0, tilt, n)
    return h[i] + (tx[i] * ox / stretch + ty[i] * oy) * np.sqrt(n), i, b


def scan(name, shift=(0, 0)):
    """Fine light and dark of a scanned rock, mean 0."""
    a = np.asarray(Image.open(name).convert('RGB').resize((N, N)), np.float32) / 255
    a = np.roll(a, shift, (0, 1))
    l = a @ np.array([0.3, 0.59, 0.11], np.float32)
    return l - blur(l, 60), a


def lin(*c):
    c = np.array(c, np.float32) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def srgb(a):
    a = np.clip(a, 0, 1)
    return np.where(a <= 0.0031308, a * 12.92, 1.055 * a ** (1 / 2.4) - 0.055)


def mix(a, b, t):
    t = np.asarray(t, np.float32)
    return a + (b - a) * (t[..., None] if t.ndim == 2 else t)


def normal(h, px_per_m, strength=1.0):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * px_per_m * strength
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * px_per_m * strength      # rows run down
    n = np.stack([-gx, -gy, np.ones_like(h)], -1)                                 # DirectX: green looks down the picture
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n


def save(name, bc, n, orm):
    os.makedirs(OUT, exist_ok=True)
    for suf, a in (('BC', srgb(bc)), ('N', n * 0.5 + 0.5), ('ORM', orm)):
        Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT + 'T_VEL_Heath_%s_%s.png' % (name, suf))
    print(name, 'mean', (srgb(bc).mean((0, 1)) * 255).round(), 'metal %.3f' % (orm[..., 2] > 0.7).mean(), flush=True)


def occlusion(h, px):
    o = np.ones_like(h)
    for s, k in ((3, 5.0), (10, 2.6), (32, 1.1)):
        o -= np.clip((blur(h, s) - h) * k, 0, 0.45)
    return np.clip(o, 0.12, 1)


# albedo of the beds, sRGB: fresh to weathered. Ruhr sandstone is grey-brown to ochre, darkened by a century of soot
SAND = [lin(170, 150, 117), lin(188, 165, 126), lin(152, 141, 121), lin(174, 138, 97)]
SOOTY = lin(82, 76, 69)
SHALE = [lin(42, 41, 41), lin(57, 55, 53), lin(76, 69, 60)]
SILT = [lin(104, 97, 84), lin(128, 116, 95)]
COAL = lin(15, 15, 15)
SOIL = [lin(66, 50, 36), lin(94, 75, 54)]
RUST, RUST2, CRUST = lin(118, 58, 26), lin(160, 88, 36), lin(96, 62, 48)
LICHEN = lin(158, 156, 132)
MOSS = lin(66, 72, 38)


def strata(name):
    table, sd = st.SHEETS[name], st.SEED[name] * 10
    px = N / st.TILE
    u = (np.arange(N) + 0.5) / px
    z = (N - 0.5 - np.arange(N))[:, None] / px * np.ones((1, N))
    wob = (noise(5, sd + 1, 1, 1) * 0.022 + noise(22, sd + 2) * 0.008)
    zz = np.clip(z + wob, 0.0, 9.999)
    lo = np.stack([st.edge(name, k, u) for k in range(len(table))] + [np.full(N, 10.0)])         # beds x N
    bed = (zz[None] >= lo[:, None, :]).sum(0) - 1
    kind = np.array([t[2] for t in table])[bed]
    stand = np.array([t[3] for t in table], np.float32)[bed]
    zl, zh = np.take_along_axis(lo, bed.reshape(-1, N), 0), np.take_along_axis(lo, bed.reshape(-1, N) + 1, 0)
    rel = (zz - zl) / np.maximum(zh - zl, 0.05)
    edge_d = np.minimum(zz - zl, zh - zz)                                                     # m to the next bedding plane
    # joints
    uw = np.repeat(u[None], N, 0) + noise(6, sd + 3, 1, 1) * 0.03 + noise(30, sd + 4) * 0.010
    uw = uw % st.TILE
    jd, blk = np.full((N, N), 9.0, np.float32), np.zeros((N, N, 5), np.float32)
    for k in range(len(table)):
        m = bed == k
        j = st.joints(name, k)
        lean = np.random.default_rng(sd + k).uniform(-0.22, 0.22, len(j))
        uk = uw[m] - lean[np.searchsorted(j, uw[m], 'right') - 1] * (rel[m] - 0.5) * (zh - zl)[m] * 0.6
        i = np.searchsorted(j, uk % st.TILE, 'right') - 1
        jj = np.append(j, st.TILE)
        d = np.minimum(np.abs(uk % st.TILE - jj[i]), np.abs(jj[i + 1] - uk % st.TILE))
        b = st.blocks(name, k)[i]
        c = (jj[i] + jj[i + 1]) / 2
        jd[m] = d
        b = b.astype(np.float32).copy()
        b[:, 0] = b[:, 0] + b[:, 1] * (uk % st.TILE - c) + b[:, 2] * (rel[m] - 0.5)
        blk[m] = b
    S, H, I, C, W, E = [(kind == q) for q in 'SHICWE']
    soft = lambda m, s=1.2: blur(m.astype(np.float32), s)
    fS, fH, fI, fC, fW, fE = [soft(m) for m in (S, H, I, C, W, E)]
    s1, _ = scan(REF + 'T_Ground_Rock_Near_01_BC.png')
    s2, _ = scan(REF + 'T_Ground_Rock_Desert_Near_01_BC.png', (300, 700))
    n3, n8, n20, n60, n200 = noise(3, sd + 5), noise(8, sd + 6), noise(20, sd + 7), noise(60, sd + 8), noise(200, sd + 9, beta=1.0)
    # height in metres, relative to the bed's own plane (the mesh carries stand and push, so only a share of them goes in here)
    lam = np.sin((zz * 34 + 1.6 * noise(3, sd + 11, 3, 1) + 0.6 * n20) * 2 * np.pi * 0.35) * 0.5 + noise(70, sd + 12, 9, 1) * 0.5      # bedding laminae
    cross = np.sin((zz * 5.5 + uw * 2.1 + 0.35 * n8) * 2 * np.pi)                                                                          # cross bedding
    pit = sm(noise(34, sd + 13) + 0.5 * n60, 1.0, 1.9)
    chips, ci, cb = facets(2600, sd + 14, 5.0, 0.25)
    chip2, _, cb2 = facets(9000, sd + 15, 6.0, 0.25)
    big, bi, bb = facets(150, sd + 16, 1.5, 0.35)                                                                                            # broken faces of the sandstone
    round_s = 1 - sm(edge_d, 0.0, 0.13)
    round_j = 1 - sm(jd, 0.0, 0.11)
    crack = 1 - sm(jd, 0.004, 0.030)
    bedgap = 1 - sm(edge_d, 0.004, 0.026)
    hs = blk[..., 0] * 0.45 + big * 0.028 + 0.010 * lam + 0.007 * cross + 0.020 * n8 * 0.5 + s1 * 0.10 - 0.030 * pit - 0.055 * round_s ** 2 - 0.05 * round_j ** 2 - 0.09 * crack - 0.10 * bedgap
    hi = blk[..., 0] * 0.4 + 0.020 * sm(noise(40, sd + 17, 10, 1), -0.2, 0.2) + 0.020 * chips * 0.8 + 0.010 * lam + s1 * 0.06 - 0.05 * crack - 0.06 * bedgap
    hh = chips * 0.030 + chip2 * 0.014 + s2 * 0.05 - 0.012 * (1 - sm(cb, 0, 0.006)) - 0.05 * bedgap + 0.012 * n20
    hc = facets(5000, sd + 18, 1.3, 0.5)[0] * 0.016 - 0.03 * bedgap
    hw = blk[..., 0] * 0.6 + chips * 0.03 + s1 * 0.10 - 0.07 * round_j ** 2 - 0.12 * crack - 0.10 * bedgap + 0.02 * n20
    root = np.zeros((N, N), np.float32)
    for q in range(3):
        nn = noise(9 + 5 * q, sd + 30 + q, 1.0 - 0.0, 2.6) + 0.35 * n20
        root = np.maximum(root, (1 - sm(np.abs(nn), 0.0, 0.10 - 0.02 * q)) * (1 - 0.15 * q))
    root *= sm(zz, 8.9, 9.6)
    stones, si, sb = facets(700, sd + 19, 1.2, 0.3)
    stone = sm(sb, 0.004, 0.012) * (np.random.default_rng(sd).random(700)[si] > 0.72)
    he = 0.03 * n20 + 0.012 * n60 + 0.05 * stone + 0.045 * root * (1 - stone) + s2 * 0.08
    hgt = hs * fS + hi * fI + hh * fH + hc * fC + hw * fW + he * fE
    # clay ironstone: flat nodules in the shale, dark violet-brown metal crust with a rust rim
    ni, nb, nx, ny = cells(170, sd + 20, 2.6)
    pick = np.random.default_rng(sd + 21).random(170)[ni] > (0.74 if name == 'A' else 0.68)
    nod = (sm(nb, 0.018, 0.034) * pick * sm(np.hypot(nx / 2.2, ny * 1.4) + 0.004 * n20, 0.027, 0.018)) * sm(fH, 0.6, 0.95)
    hgt = hgt + nod * 0.06
    # iron seeps: they leave the foot of a shale or coal bed and run down over the stone below
    src = np.zeros((N, N), np.float32)
    at = noise(5, sd + 22, 1, 1)[1024]
    at = sm(ndimage.gaussian_filter1d(at, 8, mode='wrap') + 0.25 * noise(60, sd + 23)[7], 0.35, 1.15)
    for k in range(1, len(table)):
        if table[k][2] in 'HC' and table[k - 1][2] not in 'HC':
            shift = np.roll(at, (k * 397) % N)
            down = lo[k][None] - zz
            src = np.maximum(src, shift[None] * (down > -0.06) * np.exp(-np.maximum(down, 0) / (0.55 + 0.5 * shift[None])))
    streak = noise(46, sd + 24, 1.0, 14.0) * 0.6 + noise(120, sd + 25, 1.0, 12.0) * 0.4
    seep = np.clip(src * (0.85 + 0.45 * streak), 0, 1) * (1 - fE)
    joint_rust = (1 - sm(jd + 0.03 * n20, 0.0, 0.16)) * sm(n3 + 0.4 * n8, 0.3, 1.1) * (fS + fI + fW)
    # colour, linear
    tone, warm = blk[..., 3], blk[..., 4]
    r3 = lambda a: np.repeat(np.asarray(a, np.float32)[..., None], 3, -1)
    sand = mix(r3(np.ones((N, N))) * SAND[0], SAND[1], sm(warm + 0.4 * n8, -0.2, 0.9))
    sand = mix(sand, SAND[2], sm(-warm + 0.5 * n3, 0.1, 1.0))
    sand = mix(sand, SAND[3], sm(big * 0.6 + 0.6 * n20 * 0.4, 0.35, 0.9) * 0.6)
    sand *= r3(np.clip(1 + 0.20 * tone + 0.07 * cross + 0.05 * lam + 0.07 * n60 + 0.05 * n200 + s1 * 1.9, 0.35, 1.9))
    crust = sm(n3 * 0.7 + 0.5 * n20 + 0.5 * tone + 0.7 * sm(rel, 0.5, 1.0) - 0.4, 0.15, 1.1)                                    # soot and black weathering, first on the upper part of a bed
    sand = mix(sand, SOOTY, crust * 0.52)
    lich = sm(noise(26, sd + 26) + 0.6 * n60, 1.25, 1.75) * sm(n3, -0.5, 0.6)
    sand = mix(sand, LICHEN, lich * 0.55)
    cid = np.random.default_rng(sd + 27).random(2600)[ci]
    shale = mix(r3(np.ones((N, N))) * SHALE[0], SHALE[1], sm(cid + 0.15 * n8, 0.35, 0.75))
    shale = mix(shale, SHALE[2], sm(cid * 0.7 + 0.35 * n3, 0.72, 1.0) * 0.8)
    shale *= r3(np.clip(1 + 0.16 * chip2 + 0.10 * n60 + s2 * 1.6 + 0.10 * lam, 0.3, 2.0))
    silt = mix(r3(np.ones((N, N))) * SILT[0], SILT[1], sm(tone + 0.5 * n8, -0.3, 0.8)) * r3(np.clip(1 + 0.17 * chips + 0.12 * lam + s1 * 1.7 + 0.06 * n60, 0.35, 1.9))
    silt = mix(silt, SOOTY, crust * 0.45)
    coal = r3(np.clip(1 + 0.6 * noise(40, sd + 28, 4, 1) + 0.4 * n60, 0.4, 3)) * COAL
    wea = mix(sand, SILT[1] * 0.9, 0.35) * r3(np.clip(1 + 0.18 * chips, 0.5, 1.5))
    soil = mix(r3(np.ones((N, N))) * SOIL[0], SOIL[1], sm(n20 * 0.6 + 0.5 * n60, -0.4, 1.0)) * r3(np.clip(1 + s2 * 1.5 + 0.10 * n200, 0.4, 1.8))
    soil = mix(soil, sand, stone * 0.8)
    soil = mix(soil, lin(118, 98, 74), root * 0.75)
    bc = sand * r3(fS) + silt * r3(fI) + shale * r3(fH) + coal * r3(fC) + wea * r3(fW) + soil * r3(fE)
    bc = mix(bc, CRUST, nod * 0.85)
    bc = mix(bc, RUST, np.clip(sm(nb, 0.010, 0.020) * pick * sm(fH, .6, .95) * sm(np.hypot(nx / 2.2, ny * 1.4), 0.033, 0.026) - nod, 0, 1) * 0.45)
    bc = mix(bc, RUST, np.clip(joint_rust * 0.55, 0, 1))
    bc = mix(bc, mix(r3(np.ones((N, N))) * RUST, RUST2, sm(streak, 0.0, 1.4)), np.clip(seep * 1.05, 0, 0.9))
    moss = sm(n8 + 0.7 * n20 + 1.4 * sm(rel, 0.72, 1.0) - 0.9, 0.55, 1.25) * (fS + fI + fW) * 0.8
    bc = mix(bc, MOSS * r3(np.clip(1 + 0.35 * n60, 0.4, 1.8)), moss * 0.72)
    hgt = hgt + moss * (0.012 + 0.006 * n60)
    ao = occlusion(hgt, px)
    bc *= r3(0.55 + 0.45 * ao)
    glint = nod * sm(n20 + 0.4 * n60, -1.2, 0.2)
    vein = sm(seep, 0.55, 0.8) * sm(streak, 0.2, 0.9)
    metal = np.clip(glint * 0.9 + vein * 0.78, 0, 0.92)
    rough = 0.86 * fS + 0.78 * fI + (0.60 + 0.10 * cid) * fH + 0.36 * fC + 0.86 * fW + 0.93 * fE
    rough = rough + 0.06 * n20 * 0.6 + 0.05 * n60 * 0.5 - 0.10 * crust * fS
    rough = rough * (1 - 0.45 * seep) * (1 - 0.35 * glint)
    rough = rough + (0.95 - rough) * np.clip(moss + lich * 0.6, 0, 1)
    save('Strata' + name, bc, normal(hgt, px, 0.9), np.stack([ao, np.clip(rough, 0.2, 1), metal], -1).astype(np.float32))
    np.save(OUT + 'height_%s.npy' % name, hgt[::4, ::4].astype(np.float32))


def scree():
    """Talus: slate splinters and sandstone chips in dark crumbs, 4 m tile."""
    px = N / 4.0
    h, col, met, rgh = np.zeros((N, N), np.float32), None, np.zeros((N, N), np.float32), np.full((N, N), 0.9, np.float32)
    n8, n30, n120 = noise(6, 501), noise(30, 502), noise(160, 503, beta=1.0)
    s2, _ = scan(REF + 'T_Ground_Rock_Desert_Near_01_BC.png', (100, 200))
    r3 = lambda a: np.repeat(np.asarray(a, np.float32)[..., None], 3, -1)
    col = mix(r3(np.ones((N, N))) * lin(58, 50, 42), lin(88, 74, 56), sm(n8 + 0.5 * n30, -0.5, 1.2)) * r3(np.clip(1 + s2 * 1.8 + 0.12 * n120, 0.4, 1.8))
    h = h + 0.010 * n8 + 0.006 * n30 + s2 * 0.03
    for lay, (n, stretch, keep, size, thick) in enumerate(((9000, 1.8, 0.55, 0.0025, 0.012), (3500, 2.2, 0.5, 0.004, 0.022), (1100, 2.4, 0.45, 0.007, 0.035), (260, 1.6, 0.35, 0.012, 0.07))):
        # cells in a turned lattice: the splinters of a layer do not all lie one way
        i, b, ox, oy = cells(n, 520 + lay, stretch if lay % 2 else 1 / stretch)
        r = np.random.default_rng(540 + lay)
        on = (r.random(n) < keep)[i]
        ring = sm(b, size * 0.5, size * 1.3) * on
        tilt = (r.normal(0, 1.0, n)[i] * ox + r.normal(0, 1.0, n)[i] * oy) * 4.0 * np.sqrt(n) / 40 * thick * 3
        hh = ring * (thick * (0.6 + 0.6 * r.random(n)[i]) + tilt)
        k = r.random(n)
        t = r3(np.ones((N, N))) * SHALE[1] * 1.15
        t = np.where(r3(k[i] > 0.42), SHALE[0] * 1.1, t)
        t = np.where(r3(k[i] > 0.60), SAND[0], t)
        t = np.where(r3(k[i] > 0.80), SAND[1], t)
        rust = k[i] > 0.93
        t = np.where(r3(rust), RUST2 * 0.8, t)
        t = t * r3(np.clip(0.75 + 0.5 * r.random(n)[i] + s2 * 1.6 + 0.10 * n120, 0.3, 2))
        col = mix(col * r3(1 - 0.45 * (1 - ring) * sm(b, size * 1.4, 0) * on), t, ring)
        h = np.maximum(h, h * 0.6 + hh)
        met = np.where((ring > 0.6) & rust & (n120 > -0.6), 0.82, met * (1 - ring))
        rgh = np.where(ring > 0.5, np.where(k[i] < 0.6, 0.58, 0.84) + 0.05 * n30, rgh)
        rgh = np.where((ring > .6) & rust, 0.5, rgh)
    ao = occlusion(h * 1.6, px)
    col *= r3(0.45 + 0.55 * ao)
    save('Scree', col, normal(h, px, 0.75), np.stack([ao, np.clip(rgh, 0.25, 1), met], -1).astype(np.float32))


def radcrust():
    """Baked ground round a Radixite field, 4 m tile: ochre and grey crust plates, warm cracks, sinter rims, vitrified and metallic skins. BC alpha = glow."""
    px = N / 4.0
    n5, n12, n40, n120 = noise(5, 601), noise(12, 602), noise(40, 603), noise(140, 604, beta=1.0)
    s2, _ = scan(REF + 'T_Ground_Rock_Desert_Near_01_BC.png', (40, 900))
    i, b, ox, oy = cells(46, 605, 1.1)
    i2, b2, _, _ = cells(420, 606, 1.0)
    r = np.random.default_rng(607)
    v, tx, ty = r.random(46)[i], r.normal(0, 0.5, 46)[i], r.normal(0, 0.5, 46)[i]
    b = b + 0.0035 * n12 + 0.0018 * n40
    crack, fine = 1 - sm(b, 0.002, 0.012), (1 - sm(b2 + 0.001 * n40, 0.0008, 0.004)) * 0.6
    curl = np.exp(-((b - 0.017) / 0.010) ** 2)
    h = 0.018 * v + (tx * ox + ty * oy) * 0.10 + 0.020 * curl - 0.060 * crack - 0.010 * fine + 0.004 * n40 + s2 * 0.03
    r3 = lambda a: np.repeat(np.asarray(a, np.float32)[..., None], 3, -1)
    c = mix(r3(np.ones((N, N))) * lin(112, 92, 68), lin(140, 121, 92), sm(v + 0.2 * n12, 0.3, 0.9))
    c = mix(c, lin(86, 84, 82), sm(v * 0.6 + 0.35 * n5, 0.55, 0.95))
    c = mix(c, lin(168, 160, 138), curl * sm(n12, -0.5, 1.0) * 0.75)                       # pale sinter on the curled rims
    red = sm(n5 * 0.6 + 0.5 * n12, 0.6, 1.4)
    c = mix(c, lin(122, 66, 38), red * 0.75)
    glass = sm(noise(9, 608) + 0.4 * n40, 1.15, 1.6)
    c = mix(c, lin(44, 42, 44), glass * 0.85)
    c = mix(c, lin(34, 27, 24), np.clip(crack + fine * 0.6, 0, 1) * 0.92)
    c = c * r3(np.clip(1 + s2 * 1.7 + 0.08 * n120, 0.4, 1.8))
    ao = occlusion(h, px)
    c = c * r3(0.5 + 0.5 * ao)
    glow = (1 - sm(b, 0.0, 0.0055)) * sm(n5 + 0.3 * n12, -0.2, 0.9)
    metal = glass * sm(n40 + 0.5 * n12, -0.6, 0.6) * 0.85
    rough = 0.86 + 0.05 * n40 * 0.6 - 0.10 * v - 0.45 * glass - 0.12 * red + 0.1 * crack
    save('RadCrust', c, normal(h, px, 0.9), np.stack([ao, np.clip(rough, 0.22, 1), metal], -1).astype(np.float32))
    p = OUT + 'T_VEL_Heath_RadCrust_BC.png'
    rgb = Image.open(p).convert('RGB').resize((1024, 1024), Image.LANCZOS)             # apart from the mask: PIL blackens colour under alpha 0
    a = np.asarray(Image.fromarray((np.clip(glow, 0, 1) * 255).astype(np.uint8)).resize((1024, 1024), Image.LANCZOS), np.float32)
    a = Image.fromarray((12 + a * 243 / 255).astype(np.uint8))         # never 0: Unreal's PNG import may repaint pixels without alpha; the shader takes the 12 off
    rgb.putalpha(a)
    rgb.save(p)
    for q in ('N', 'ORM'):
        f = OUT + 'T_VEL_Heath_RadCrust_%s.png' % q
        Image.open(f).resize((1024, 1024), Image.LANCZOS).save(f)


if __name__ == '__main__':
    want = sys.argv[1:] or ['A', 'B', 'Scree']
    for w in want:
        scree() if w == 'Scree' else radcrust() if w == 'RadCrust' else strata(w)
