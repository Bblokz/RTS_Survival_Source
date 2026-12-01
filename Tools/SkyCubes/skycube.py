"""Procedural HDR sky cube renderer (CPU, numpy). Everything is evaluated per world direction, so cube faces are seamless.

Units: km. UE-style axes (Z up). Camera sits cam_h above a spherical planet.
"""
import os, sys, math, time, json, pickle
import numpy as np
from scipy.ndimage import map_coordinates
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cubeio import face_dirs, write_dds_cube

F32 = np.float32
R = 6360.0
TOP = 80.0
RT = R + TOP
CACHE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cache')
PI = math.pi


# ----------------------------------------------------------------------------------------- noise
def _rank01(a):
    flat = a.ravel()
    order = np.argsort(flat, kind='stable')
    r = np.empty(flat.size, F32)
    r[order] = np.linspace(0, 1, flat.size, dtype=F32)
    return r.reshape(a.shape)


def fft2d(n, beta, seed, lo=0.0, aniso=1.0, ang=0.0, hi=0.0):
    rng = np.random.default_rng(seed)
    Fq = np.fft.rfft2(rng.standard_normal((n, n)))
    fy = np.fft.fftfreq(n)[:, None] * n
    fx = np.fft.rfftfreq(n)[None, :] * n
    c, s = math.cos(ang), math.sin(ang)
    u = fx * c + fy * s
    v = (-fx * s + fy * c) * aniso
    f = np.sqrt(u * u + v * v)
    f[0, 0] = 1
    amp = f ** (-beta / 2)
    if lo > 0:
        amp *= 1 - np.exp(-(f / lo) ** 2)
    if hi > 0:
        amp *= np.exp(-(f / hi) ** 2)
    amp[0, 0] = 0
    return _rank01(np.fft.irfft2(Fq * amp, s=(n, n)))


def fft1d(n, beta, seed, lo=0.0):
    rng = np.random.default_rng(seed)
    Fq = np.fft.rfft(rng.standard_normal(n))
    f = np.fft.rfftfreq(n) * n
    f[0] = 1
    amp = f ** (-beta / 2)
    if lo > 0:
        amp *= 1 - np.exp(-(f / lo) ** 2)
    amp[0] = 0
    a = np.fft.irfft(Fq * amp, n=n)
    return (a / (np.abs(a).max() + 1e-9)).astype(np.float64)


def fft3d(n, beta, seed, lo=0.0):
    rng = np.random.default_rng(seed)
    Fq = np.fft.rfftn(rng.standard_normal((n, n, n)))
    fz = np.fft.fftfreq(n)[:, None, None] * n
    fy = np.fft.fftfreq(n)[None, :, None] * n
    fx = np.fft.rfftfreq(n)[None, None, :] * n
    f = np.sqrt(fx * fx + fy * fy + fz * fz)
    f[0, 0, 0] = 1
    amp = f ** (-beta / 2)
    if lo > 0:
        amp *= 1 - np.exp(-(f / lo) ** 2)
    amp[0, 0, 0] = 0
    return _rank01(np.fft.irfftn(Fq * amp, s=(n, n, n), axes=(0, 1, 2)))


def worley3d(n, cells, seed):
    rng = np.random.default_rng(seed)
    g = np.arange(cells)
    pts = (np.stack(np.meshgrid(g, g, g, indexing='ij'), -1).reshape(-1, 3) + rng.random((cells ** 3, 3))) / cells
    pts = np.mod(pts, 1.0)
    tree = cKDTree(pts, boxsize=1.0)
    q = (np.arange(n) + 0.5) / n
    Q = np.stack(np.meshgrid(q, q, q, indexing='ij'), -1).reshape(-1, 3)
    d, _ = tree.query(Q, k=4, workers=-1)
    kk = 14.0 * cells                      # soft-min of the 4 nearest: round blobs without Voronoi creases
    d = -np.log(np.exp(-kk * d).sum(1)) / kk
    return (1 - np.clip(d * cells / 0.87, 0, 1)).reshape(n, n, n).astype(F32)


def build_noise3d():
    os.makedirs(CACHE, exist_ok=True)
    pb, pd = os.path.join(CACHE, 'base3d_v5.npy'), os.path.join(CACHE, 'detail3d_v4.npy')
    if os.path.exists(pb) and os.path.exists(pd):
        return
    n = 256
    per = fft3d(n, 3.6, 101, lo=1.5)
    w = _rank01(0.6 * worley3d(n, 3, 1) + 0.28 * worley3d(n, 6, 2) + 0.12 * worley3d(n, 12, 3))
    np.save(pb, _rank01(0.72 * per + 0.28 * w))
    n = 128
    det = _rank01(0.55 * worley3d(n, 6, 7) + 0.3 * worley3d(n, 12, 8) + 0.15 * worley3d(n, 24, 9))
    np.save(pd, _rank01(0.5 * fft3d(n, 3.6, 102, lo=4.0) + 0.5 * det))


def tex3(tex, x, y, z):
    n = tex.shape[0]
    return map_coordinates(tex, [x * n, y * n, z * n], output=F32, order=1, mode='grid-wrap', prefilter=False)


def tex2(tex, x, y):
    n = tex.shape[0]
    return map_coordinates(tex, [y * n, x * n], output=F32, order=3, mode='grid-wrap', prefilter=False)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a + 1e-9), 0, 1)
    return t * t * (3 - 2 * t)


def hg(c, g):
    return (1 - g * g) / (4 * PI * np.power(np.maximum(1 + g * g - 2 * g * c, 1e-5), 1.5))


# ------------------------------------------------------------------------------------ atmosphere
class Atmos:
    NH, NM = 48, 384
    NE, NA, NK = 192, 96, 64
    TMAX = 1200.0
    EPOW = 2.0

    def __init__(self, A, sun_el, cam_h, ground_alb, E):
        self.A = A
        self.cam = cam_h
        self.E = np.asarray(E, np.float64)
        self.sun_el = math.radians(sun_el)
        self.galb = np.asarray(ground_alb, np.float64)
        self.bR = np.array([5.802e-3, 13.558e-3, 33.1e-3]) * A.get('rayleigh', 1.0)
        self.bMs = 3.996e-3 * A.get('haze', 1.0) * np.asarray(A.get('haze_tint', (1, 1, 1)), np.float64)
        self.bMe = self.bMs / np.asarray(A.get('haze_albedo', (0.9, 0.9, 0.9)), np.float64)
        self.Hm = A.get('haze_h', 1.2)
        self.gM = A.get('haze_g', 0.78)
        self.bO = np.asarray(A.get('ozone_rgb', (0.650e-3, 1.881e-3, 0.085e-3)), np.float64) * A.get('ozone', 1.0)
        self.bDe = A.get('dust_ext', 0.0) * np.asarray(A.get('dust_ext_tint', (1, 1, 1)), np.float64)
        self.bDs = self.bDe * np.asarray(A.get('dust_albedo', (0.9, 0.9, 0.9)), np.float64)
        self.Hd = A.get('dust_h', 2.0)
        self.gD = A.get('dust_g', 0.6)
        self.build_tsun()
        self.build_ms()
        self.build_view()

    def coef(self, h):
        h = np.maximum(h, 0.0)
        dR = np.exp(-h / 8.0)[..., None]
        dM = np.exp(-h / self.Hm)[..., None]
        dO = np.clip(1 - np.abs(h - 25.0) / 15.0, 0, 1)[..., None]
        dD = np.exp(-h / self.Hd)[..., None]
        sR, sM, sD = self.bR * dR, self.bMs * dM, self.bDs * dD
        ext = sR + self.bMe * dM + self.bO * dO + self.bDe * dD
        return ext, sR, sM, sD

    def build_tsun(self):
        NH, NM = self.NH, self.NM
        th = TOP * np.linspace(0, 1, NH) ** 2
        tm = np.linspace(-0.35, 1, NM)
        H, M = np.meshgrid(th, tm, indexing='ij')
        r = R + H
        b = r * M
        ttop = -b + np.sqrt(np.maximum(b * b - (r * r - RT * RT), 0))
        hit = (M < 0) & ((b * b - (r * r - R * R)) > 0)
        NS = 64
        u = (np.arange(NS) + 0.5) / NS
        t = ttop[..., None] * u ** 2
        dt = ttop[..., None] * 2 * u / NS
        rr = np.sqrt(r[..., None] ** 2 + t * t + 2 * r[..., None] * M[..., None] * t)
        ext = self.coef(rr - R)[0]
        T = np.exp(-(ext * dt[..., None]).sum(2))
        T[hit] = 0
        self.Tsun = T.astype(F32)

    def tsun(self, h, mu):
        ih = np.sqrt(np.clip(h / TOP, 0, 1)) * (self.NH - 1)
        im = (np.clip(mu, -0.35, 1) + 0.35) / 1.35 * (self.NM - 1)
        return np.stack([map_coordinates(self.Tsun[..., c], [ih, im], output=F32, order=1, mode='nearest') for c in range(3)], -1)

    def build_ms(self):
        NH2, NM2, ND, NS = 24, 32, 64, 24
        self.NH2, self.NM2 = NH2, NM2
        hs = TOP * np.linspace(0, 1, NH2) ** 2
        ms = np.linspace(-0.35, 1, NM2)
        i = np.arange(ND) + 0.5
        phi = PI * (1 + 5 ** 0.5) * i
        cz = 1 - 2 * i / ND
        sz = np.sqrt(1 - cz * cz)
        dirs = np.stack([sz * np.cos(phi), sz * np.sin(phi), cz], -1)
        H, M = np.meshgrid(hs, ms, indexing='ij')
        r0 = (R + H)[..., None]
        mud = dirs[:, 2]
        b = r0 * mud
        dg = b * b - (r0 * r0 - R * R)
        hitg = (mud < 0) & (dg > 0)
        tg = -b - np.sqrt(np.maximum(dg, 0))
        tt = -b + np.sqrt(np.maximum(b * b - (r0 * r0 - RT * RT), 0))
        tend = np.where(hitg, tg, tt)
        u = (np.arange(NS) + 0.5) / NS
        t = tend[..., None] * u ** 2
        dt = tend[..., None] * 2 * u / NS
        x = dirs[:, 0][:, None] * t
        z = r0[..., None] + dirs[:, 2][:, None] * t
        y = dirs[:, 1][:, None] * t
        rr = np.sqrt(x * x + y * y + z * z)
        sx = np.sqrt(1 - M * M)[..., None, None]
        szn = M[..., None, None]
        mux = (x * sx + z * szn) / rr
        ext, sR, sM, sD = self.coef(rr - R)
        ss = sR + sM + sD
        seg = ext * dt[..., None]
        Tc = np.exp(-(np.cumsum(seg, axis=-2) - 0.5 * seg))
        Ts = self.tsun((rr - R).ravel(), mux.ravel()).reshape(rr.shape + (3,))
        L2 = (Tc * ss * Ts * dt[..., None]).sum(-2) / (4 * PI)
        fms = (Tc * ss * dt[..., None]).sum(-2)
        Tg = np.exp(-seg.sum(-2))
        xg = dirs[:, 0] * tend
        zg = r0 + dirs[:, 2] * tend
        mug = (xg * sx[..., 0] + zg * szn[..., 0]) / R
        Tsg = self.tsun(np.zeros(mug.size), mug.ravel()).reshape(mug.shape + (3,))
        L2 = L2 + np.where(hitg[..., None], Tg * self.galb / PI * Tsg * np.maximum(mug, 0)[..., None], 0)
        L2 = L2.mean(2)
        fms = np.minimum(fms.mean(2), 0.97)
        self.Psi = (L2 / (1 - fms)).astype(F32)

    def psi(self, h, mu):
        ih = np.sqrt(np.clip(h / TOP, 0, 1)) * (self.NH2 - 1)
        im = (np.clip(mu, -0.35, 1) + 0.35) / 1.35 * (self.NM2 - 1)
        return np.stack([map_coordinates(self.Psi[..., c], [ih, im], output=F32, order=1, mode='nearest') for c in range(3)], -1)

    def build_view(self):
        NE, NA, NK = self.NE, self.NA, self.NK
        u = np.linspace(-1, 1, NE)
        el = (PI / 2) * np.sign(u) * np.abs(u) ** self.EPOW
        az = np.linspace(0, PI, NA)
        EL, AZ = np.meshgrid(el, az, indexing='ij')
        d = np.stack([np.cos(EL) * np.cos(AZ), np.cos(EL) * np.sin(AZ), np.sin(EL)], -1)
        sv = np.array([math.cos(self.sun_el), 0.0, math.sin(self.sun_el)])
        cs = d @ sv
        r0 = R + self.cam
        b = r0 * d[..., 2]
        dg = b * b - (r0 * r0 - R * R)
        hitg = (d[..., 2] < 0) & (dg > 0)
        tend = np.where(hitg, -b - np.sqrt(np.maximum(dg, 0)), -b + np.sqrt(np.maximum(b * b - (r0 * r0 - RT * RT), 0)))
        tk = self.TMAX * (np.arange(NK + 1) / NK) ** 3
        pR = 3 / (16 * PI) * (1 + cs * cs)
        pM = hg(cs, self.gM)
        pD = hg(cs, self.gD)
        L = np.zeros((NE, NA, NK + 1, 3))
        T = np.ones((NE, NA, NK + 1, 3))
        Tc = np.ones((NE, NA, 3))
        Lc = np.zeros((NE, NA, 3))
        for k in range(NK):
            a = np.minimum(tk[k], tend)
            bb = np.minimum(tk[k + 1], tend)
            dt = bb - a
            for sub in (0.25, 0.75):
                t = a + dt * sub
                x, y, z = d[..., 0] * t, d[..., 1] * t, r0 + d[..., 2] * t
                rr = np.sqrt(x * x + y * y + z * z)
                h = rr - R
                mux = (x * sv[0] + z * sv[2]) / rr
                ext, sR, sM, sD = self.coef(h)
                Ts = self.tsun(h.ravel(), mux.ravel()).reshape(h.shape + (3,))
                Ps = self.psi(h.ravel(), mux.ravel()).reshape(h.shape + (3,))
                S = self.E * (Ts * (sR * pR[..., None] + sM * pM[..., None] + sD * pD[..., None]) + Ps * (sR + sM + sD))
                od = ext * (dt * 0.5)[..., None]
                tr = np.exp(-od)
                Lc = Lc + Tc * S * (1 - tr) / np.maximum(ext, 1e-12)
                Tc = Tc * tr
            L[:, :, k + 1] = Lc
            T[:, :, k + 1] = Tc
        self.L = L.astype(F32)
        self.T = T.astype(F32)
        # clear-sky irradiance on the ground from the sky dome
        up = el >= 0
        Linf = L[up, :, NK]                       # (ne, NA, 3)
        elu = el[up]
        w = np.gradient(elu)[:, None] * np.cos(elu)[:, None] * np.sin(elu)[:, None]
        self.E_sky = (Linf * w[..., None]).sum((0, 1)) * (2 * PI / NA)
        mu_s = math.sin(self.sun_el)
        self.E_dir = self.E * self.tsun(np.zeros(1), np.array([mu_s]))[0] * max(mu_s, 0)

    def lookup(self, el, daz, t=None):
        """Returns (L, T) arrays (n,3): inscatter + transmittance from camera to distance t (None = to infinity)."""
        u = np.sign(el) * np.power(np.abs(el) / (PI / 2), 1.0 / self.EPOW)
        ie = (u + 1) * 0.5 * (self.NE - 1)
        ia = np.clip(daz / PI, 0, 1) * (self.NA - 1)
        if t is None:
            ik = np.full_like(ie, self.NK)
        else:
            ik = self.NK * np.cbrt(np.clip(t / self.TMAX, 0, 1))
        co = [ie, ia, ik]
        Lo = np.stack([map_coordinates(self.L[..., c], co, output=F32, order=1, mode='nearest') for c in range(3)], -1)
        To = np.stack([map_coordinates(self.T[..., c], co, output=F32, order=1, mode='nearest') for c in range(3)], -1)
        return Lo, To


# --------------------------------------------------------------------------------------- scene
G = {}


def init_worker(state_path):
    try:
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x4000)
    except Exception:
        pass
    with open(state_path, 'rb') as f:
        st = pickle.load(f)
    G.update(st)
    G['base3d'] = np.load(os.path.join(CACHE, 'base3d_v5.npy'), mmap_mode='r')
    G['detail3d'] = np.load(os.path.join(CACHE, 'detail3d_v4.npy'), mmap_mode='r')
    G['cov'] = {k: np.load(p, mmap_mode='r') for k, p in st['cov_paths'].items()}


def layer_density(Lr, x, y, alt, cheap, fp=None):
    """Extinction (1/km) of a volumetric layer. 2D coverage decides where cloud may exist; 3D noise carves it."""
    hf = ((alt - Lr['h0']) / (Lr['h1'] - Lr['h0'])).astype(F32)
    out = np.zeros(x.shape, F32)
    ck = Lr['cov_km']
    tap, tpw = Lr.get('taper', 0.6), Lr.get('taper_pow', 1.2)
    soft = Lr.get('soft', 0.25)
    wp = Lr.get('warp_km', 0.0)
    cov0 = tex2(G['cov'][Lr['name']], x / ck + Lr['off'][0], y / ck + Lr['off'][1])
    hfc = np.clip(hf, 0, 1)
    c = Lr['coverage'] * (1 - tap * np.power(hfc, tpw))
    m = np.nonzero((hf > 0) & (hf < 1) & (cov0 > (1 - c) - (0.1 if wp else 0.0)))[0]
    if m.size == 0:
        return out, hf
    x, y, alt, hfm, c = x[m], y[m], alt[m], hf[m], c[m]
    fpm = fp[m] if fp is not None else None
    s3 = Lr.get('shape_km', 5.0)
    n = tex3(G['base3d'], x / s3, y / s3, alt / s3 + 0.37)
    s3b = s3 / 2.7
    nb = tex3(G['base3d'], y / s3b + 0.21, alt / s3b + 0.63, x / s3b + 0.87)
    if fpm is not None:                       # fade noise the texel can no longer resolve (no speckle far away)
        n = 0.5 + (n - 0.5) * np.clip((s3 / 10.0) / np.maximum(fpm, 1e-6), 0, 1)
        nb = 0.5 + (nb - 0.5) * np.clip((s3b / 10.0) / np.maximum(fpm, 1e-6), 0, 1)
    if wp:
        cov = tex2(G['cov'][Lr['name']], (x + (n - 0.5) * wp) / ck + Lr['off'][0], (y + (nb - 0.5) * wp) / ck + Lr['off'][1])
    else:
        cov = cov0[m]
    o2 = Lr.get('oct2', 0.35)
    n = (1 - o2) * n + o2 * nb
    wm = np.clip((cov - (1 - c)) / soft, 0, 1)
    vert = smoothstep(0.0, Lr.get('base_soft', 0.12), hfm) * (1 - smoothstep(Lr.get('top_soft', 0.7), 1.0, hfm))
    shape = np.power(wm, Lr.get('wm_pow', 0.6)) * vert
    thr = Lr.get('erode', 0.55) * (1 - n)
    dens = np.clip((shape - thr) / (1 - thr + 1e-6), 0, 1)
    dt = Lr.get('detail', 0.3)
    if cheap:
        thr2 = dt * 0.5
        dens = np.clip((dens - thr2) / (1 - thr2), 0, 1)
    else:
        k = np.nonzero(dens > 0)[0]
        if k.size:
            s4 = Lr.get('detail_km', 1.1)
            hi = tex3(G['detail3d'], x[k] / s4 + 0.11, y[k] / s4 + 0.53, alt[k] / s4)
            if fpm is not None:
                hi = 0.5 + (hi - 0.5) * np.clip((s4 / 16.0) / np.maximum(fpm[k], 1e-6), 0, 1)
            dk = dens[k]
            thr2 = dt * (1 - hi) * (1 - 0.6 * dk)
            dens[k] = np.clip((dk - thr2) / (1 - thr2 + 1e-6), 0, 1)
    grad = Lr.get('dens_grad', 0.0)
    if grad:
        dens = dens * (1 - grad + 2 * grad * np.clip(hfm, 0, 1))
    out[m] = dens * Lr['sigma']
    return out, hf


def alt_of(x, y, z):
    """Altitude above the planet for positions relative to the ground point below the camera (z up from sea level)."""
    q = x * x + y * y + z * z + 2 * R * z
    return q / (np.sqrt(np.maximum(q + R * R, 0)) + R)


def _march(Lr, d, cs, pix, mult):
    at = G['atmos']
    n = d.shape[0]
    cam = G['cam']
    r0 = R + cam
    mu = d[:, 2].astype(np.float64)
    b = r0 * mu

    def tsph(rad):
        return (-b + np.sqrt(np.maximum(b * b - (r0 * r0 - rad * rad), 0))).astype(F32)
    t0, t1 = tsph(R + Lr['h0']), tsph(R + Lr['h1'])
    N = Lr.get('steps', 64) * mult
    dt = (t1 - t0) / N
    sv = G['sunvec']
    T = np.ones(n, F32)
    L = np.zeros((n, 3), F32)
    tw = np.zeros(n, F32)
    ws = np.zeros(n, F32)
    alb = np.asarray(Lr.get('albedo', (1, 1, 1)), F32)
    gain = Lr.get('sun_gain', 1.3)
    g1, g2, gb = Lr.get('g1', 0.8), Lr.get('g2', -0.25), Lr.get('g_blend', 0.3)
    NO = Lr.get('ms_oct', 4)
    oa, ob, oc = Lr.get('ms_a', 0.55), Lr.get('ms_b', 0.45), Lr.get('ms_c', 0.5)
    PH = [(1 - gb) * hg(cs, g1 * oc ** o) + gb * hg(cs, g2 * oc ** o) for o in range(NO)]
    A_up = np.asarray(G['A_up'], F32) * Lr.get('amb_up', 1.0)
    A_dn = np.asarray(G['A_dn'], F32) * Lr.get('amb_dn', 1.0)
    l0 = Lr.get('light_step', (Lr['h1'] - Lr['h0']) * 0.07)
    lg = 1.7
    NLs = Lr.get('light_steps', 6)
    fires = G.get('fires', [])
    jit = Lr.get('jitter', 1.0)
    if jit:
        hsh = np.modf(np.sin(d[:, 0] * 12.9898 + d[:, 1] * 78.233 + d[:, 2] * 37.719) * 43758.5453)[0]
        off = (0.5 + jit * (np.abs(hsh) - 0.5)).astype(F32)
    else:
        off = F32(0.5)
    for i in range(N):
        idx = np.nonzero(T > 0.004)[0]
        if idx.size == 0:
            break
        t = t0[idx] + (i + (off[idx] if jit else off)) * dt[idx]
        x, y, z = d[idx, 0] * t, d[idx, 1] * t, cam + d[idx, 2] * t
        alt = alt_of(x, y, z)
        fp = t * pix
        sig, hf = layer_density(Lr, x, y, alt, False, fp)
        nz = sig > 1e-4
        if not nz.any():
            continue
        j = idx[nz]
        x, y, z, alt, sig, hf, t, fp = x[nz], y[nz], z[nz], alt[nz], sig[nz], hf[nz], t[nz], fp[nz]
        # optical depth towards the sun
        tau = np.zeros(j.size, F32)
        dist = 0.0
        step = l0
        for k in range(NLs):
            m = dist + 0.5 * step
            xs, ys, zs = x + sv[0] * m, y + sv[1] * m, z + sv[2] * m
            ds, _ = layer_density(Lr, xs, ys, alt_of(xs, ys, zs), True, fp)
            tau += ds * step
            dist += step
            step *= lg
        mul = (x * sv[0] + y * sv[1] + (z + R) * sv[2]) / (alt + R)
        Es = at.tsun(alt, mul) * np.asarray(G['E'], F32)
        sun = np.zeros(j.size, F32)
        for o in range(NO):
            sun += (oa ** o) * np.exp(-(ob ** o) * tau) * PH[o][j]
        hfc = np.clip(hf, 0, 1)
        occ = np.exp(-sig * Lr.get('amb_occ', 0.02))
        amb = (A_up[None, :] * (Lr.get('amb_lo', 0.25) + (1 - Lr.get('amb_lo', 0.25)) * np.power(hfc, 0.8))[:, None]
               + A_dn[None, :] * (1 - hfc)[:, None] * 0.6) * occ[:, None]
        rad = Es * (sun * gain)[:, None] + amb
        for f in fires:
            dx, dy = x - f['x'], y - f['y']
            q = (dx * dx + dy * dy + alt * alt) / (f['r'] * f['r'])
            rad += (np.asarray(f['col'], F32) * f['cloud'])[None, :] * ((1 - 0.7 * hfc) / np.power(1 + q, 1.6))[:, None]
        a = 1 - np.exp(-sig * dt[j])
        wgt = T[j] * a
        L[j] += rad * alb[None, :] * wgt[:, None]
        tw[j] += wgt * t
        ws[j] += wgt
        T[j] *= 1 - a
    tmean = np.where(ws > 1e-5, tw / np.maximum(ws, 1e-5), t0)
    return L, T, tmean, t0, t1


def march_layer(Lr, d, cs, pix):
    """Marches a volumetric layer; rays with long slant paths (near the horizon) get 2x / 4x the steps."""
    cam = G['cam']
    r0 = R + cam
    mu = d[:, 2].astype(np.float64)
    b = r0 * mu
    ts = [-b + np.sqrt(np.maximum(b * b - (r0 * r0 - (R + h) ** 2), 0)) for h in (Lr['h0'], Lr['h1'])]
    ratio = (ts[1] - ts[0]) / (Lr['h1'] - Lr['h0'])
    n = d.shape[0]
    L = np.zeros((n, 3), F32)
    T = np.ones(n, F32)
    tm = np.zeros(n, F32)
    for lo_, hi_, mult in ((0, 3.0, 1), (3.0, 8.0, 2), (8.0, 1e9, 4)):
        k = np.nonzero((ratio >= lo_) & (ratio < hi_))[0]
        if k.size:
            Lk, Tk, tk, _, _ = _march(Lr, d[k], cs[k], pix, mult)
            L[k], T[k], tm[k] = Lk, Tk, tk
    return L, T, tm


def sheet_layer(C, d, cs):
    at = G['atmos']
    cam = G['cam']
    r0 = R + cam
    mu = d[:, 2].astype(np.float64)
    b = r0 * mu
    rad = R + C['h']
    t = (-b + np.sqrt(np.maximum(b * b - (r0 * r0 - rad * rad), 0))).astype(F32)
    x, y = d[:, 0] * t, d[:, 1] * t
    ck = C['cov_km']
    a = tex2(G['cov'][C['name']], x / ck + C['off'][0], y / ck + C['off'][1])
    c = C['coverage']
    a = smoothstep(1 - c, 1 - c + C.get('soft', 0.5), a)
    if 'detail_km' in C:
        dk = C['detail_km']
        a2 = tex2(G['cov'][C['name']], x / dk + 0.31, y / dk + 0.77)
        a = a * (1 - C.get('detail', 0.5) + C.get('detail', 0.5) * 2 * a2)
    tau = a * C['tau']
    z = cam + d[:, 2] * t
    cosl = np.clip((x * d[:, 0] + y * d[:, 1] + (z + R) * d[:, 2]) / rad, 0.12, 1)
    aeff = 1 - np.exp(-tau / cosl)
    sv = G['sunvec']
    mul = (x * sv[0] + y * sv[1] + (z + R) * sv[2]) / rad
    Es = at.tsun(np.full(len(x), C['h'], F32), mul) * np.asarray(G['E'], F32)
    gb = C.get('g_blend', 0.35)
    ph = (1 - gb) * hg(cs, C.get('g1', 0.7)) + gb * hg(cs, C.get('g2', -0.2))
    ph = ph * np.exp(-tau * 0.5 / np.maximum(np.abs(mul), 0.08)) + C.get('diffuse', 0.03) * (1 - np.exp(-tau))  # self shadowing + ms floor
    amb = (np.asarray(G['A_up'], F32) + np.asarray(G['A_dn'], F32)) * 0.5 * C.get('amb', 1.0)
    radn = Es * (ph * C.get('sun_gain', 2.0))[:, None] + amb[None, :]
    alb = np.asarray(C.get('albedo', (1, 1, 1)), F32)
    return radn * alb[None, :] * aeff[:, None], (1 - aeff).astype(F32), t


def softclip(col, knee, peak):
    m = col.max(-1)
    over = m > knee
    if over.any():
        mm = m[over]
        nm = knee + (peak - knee) * np.tanh((mm - knee) / (peak - knee))
        col[over] *= (nm / mm)[:, None]
    return col


def shade(d, pix):
    """d: (n,3) float32 unit directions. pix: texel angular size (rad). Returns (n,3) radiance (uncalibrated)."""
    P = G['P']
    at = G['atmos']
    cam = G['cam']
    sv = G['sunvec']
    E = np.asarray(G['E'], F32)
    n = d.shape[0]
    el = np.arcsin(np.clip(d[:, 2], -1, 1))
    az = np.arctan2(d[:, 1], d[:, 0])
    daz = np.abs(np.mod(az - G['sun_az'] + PI, 2 * PI) - PI)
    cs = d @ sv.astype(F32)
    r0 = R + cam
    b = r0 * d[:, 2].astype(np.float64)
    dg = b * b - (r0 * r0 - R * R)
    ground = (d[:, 2] < 0) & (dg > 0)
    out = np.zeros((n, 3), F32)
    fires = G.get('fires', [])

    # ---------------- sky
    si = np.nonzero(~ground)[0]
    if si.size:
        ds, els, dazs, css, azs = d[si], el[si], daz[si], cs[si], az[si]
        Linf, Tinf = at.lookup(els, dazs)
        bg = Linf + np.asarray(P.get('sky_floor', (0, 0, 0)), F32)[None, :]
        for f in fires:
            da = np.mod(azs - f['az'] + PI, 2 * PI) - PI
            g = np.exp(-0.5 * (da / f['w']) ** 2) * np.exp(-np.maximum(els, 0) / f['hgt'])
            bg = bg + (np.asarray(f['col'], F32) * f['glow'])[None, :] * g[:, None]
        # sun / moon disc
        ang = np.arccos(np.clip(css, -1, 1))
        sr = math.radians(0.267) * P.get('disc_scale', 1.5)
        disc = np.clip((sr - ang) / pix + 0.5, 0, 1)
        if disc.any():
            limb = np.sqrt(np.clip(1 - (ang / sr) ** 2, 0, 1))
            dl = E[None, :] / (PI * sr * sr) * (0.4 + 0.6 * limb)[:, None] * disc[:, None] * P.get('disc_gain', 1.0)
            bg = bg + dl * Tinf
        accL = np.zeros((si.size, 3), F32)
        accT = np.ones(si.size, F32)
        for Lr in G['layers']:
            if Lr['type'] == 'vol':
                Lc, Tc, tm = march_layer(Lr, ds, css, pix)
            else:
                Lc, Tc, tm = sheet_layer(Lr, ds, css)
            cov = 1 - Tc
            m = np.nonzero(cov > 1e-4)[0]
            if m.size:
                La, Ta = at.lookup(els[m], dazs[m], tm[m])
                seen = Ta * Lc[m] + cov[m][:, None] * La
                accL[m] += accT[m][:, None] * seen
            accT *= Tc
        col = accL + accT[:, None] * bg
        # horizon silhouettes, far to near
        for Rg in G['ridges']:
            elr = np.interp(np.mod(azs, 2 * PI), Rg['az'], Rg['el'], period=2 * PI)
            cv = np.clip((elr - els) / pix + 0.5, 0, 1)
            m = np.nonzero(cv > 0)[0]
            if m.size == 0:
                continue
            La, Ta = at.lookup(np.full(m.size, 0.004, F32), dazs[m], np.full(m.size, Rg['dist'], F32))
            front = np.clip(-(np.cos(azs[m] - G['sun_az'])), 0, 1) * math.cos(G['sun_el'])
            irr = np.asarray(G['E_gsky'], F32)[None, :] * 0.6 + np.asarray(G['E_dir_h'], F32)[None, :] * (0.15 + 0.85 * front)[:, None]
            tex = np.interp(np.mod(azs[m] * 1.0, 2 * PI), Rg['az'], Rg['tex'], period=2 * PI)
            rel = np.clip(els[m] / np.maximum(elr[m], 1e-4), 0, 1)
            shade_v = (0.75 + 0.5 * tex) * (0.8 + 0.3 * rel)
            rc = np.asarray(Rg['albedo'], F32)[None, :] / PI * irr * shade_v[:, None]
            for f in fires:
                da = np.mod(azs[m] - f['az'] + PI, 2 * PI) - PI
                rc += np.asarray(Rg['albedo'], F32)[None, :] * (np.asarray(f['col'], F32) * f['ground'] * 0.3)[None, :] * np.exp(-0.5 * (da / (f['w'] * 1.5)) ** 2)[:, None]
            hz = Rg.get('base_haze', 0.5) * (1 - rel) ** 2
            rc = rc * Ta + La
            rc = rc * (1 - hz[:, None]) + Linf[m] * hz[:, None]
            col[m] = col[m] * (1 - cv[m][:, None]) + rc * cv[m][:, None]
        out[si] = col

    # ---------------- ground
    gi = np.nonzero(ground)[0]
    if gi.size:
        Gp = P['ground']
        t = (-b[gi] - np.sqrt(np.maximum(dg[gi], 0))).astype(F32)
        x, y = d[gi, 0] * t, d[gi, 1] * t
        cv0 = G['cov']['_ground']
        n1 = tex2(cv0, x / 37.0 + 0.2, y / 37.0 + 0.6)
        n2 = tex2(cv0, x / 5.3 + 0.7, y / 5.3 + 0.1)
        n3 = tex2(cv0, x / 0.61 + 0.4, y / 0.61 + 0.9)
        fine = np.exp(-t / 2.5)
        mid = np.exp(-t / 14.0)
        mixv = np.clip(0.5 + (n1 - 0.5) * 0.9 + (n2 - 0.5) * 0.5 * mid + (n3 - 0.5) * 0.35 * fine, 0, 1)
        alb = np.asarray(Gp['albA'], F32)[None, :] * (1 - mixv)[:, None] + np.asarray(Gp['albB'], F32)[None, :] * mixv[:, None]
        shadow = np.ones(gi.size, F32)
        sl = G.get('shadow_layer')
        if sl is not None and sv[2] > 0.06:
            hm = 0.5 * (sl['h0'] + sl['h1'])
            xs, ys = x + sv[0] / sv[2] * hm, y + sv[1] / sv[2] * hm
            cvs = tex2(G['cov'][sl['name']], xs / sl['cov_km'] + sl['off'][0], ys / sl['cov_km'] + sl['off'][1])
            shadow = 1 - Gp.get('shadow', 0.6) * smoothstep(1 - sl['coverage'], 1 - sl['coverage'] + 0.2, cvs)
        irr = np.asarray(G['E_gsky'], F32)[None, :] + np.asarray(G['E_dir'], F32)[None, :] * shadow[:, None]
        for f in fires:
            dx, dy = x - f['x'], y - f['y']
            irr = irr + (np.asarray(f['col'], F32) * f['ground'])[None, :] / (1 + (dx * dx + dy * dy) / (f['r'] * f['r']))[:, None]
        Lg = alb / PI * irr
        La, Ta = at.lookup(el[gi], daz[gi], t)
        out[gi] = Lg * Ta + La
    return out


def render_view_tile(job):
    w, h, yaw, pitch, fov, r0, r1, pix, spath, ver = job
    if G.get('_key') != (spath, ver):
        init_worker(spath)
        G['_key'] = (spath, ver)
    d = view_dirs(w, h, yaw, pitch, fov)[r0:r1].reshape(-1, 3).astype(F32)
    return r0, r1, shade(d, pix).reshape(r1 - r0, w, 3)


def render_tile(job):
    face, v0, v1, N, ss, spath, ver = job
    if G.get('_key') != (spath, ver):
        init_worker(spath)
        G['_key'] = (spath, ver)
    M = N * ss
    d = face_dirs(face, M, 0, M, v0 * ss, v1 * ss).reshape(-1, 3).astype(F32)
    col = shade(d, 2.0 / M)
    col = col.reshape((v1 - v0) * ss, M, 3)
    if ss > 1:
        col = col.reshape(v1 - v0, ss, N, ss, 3).mean((1, 3))
    return face, v0, v1, col.astype(F32)


# --------------------------------------------------------------------------------------- driver
def make_ridge(rg, rng_seed):
    n = 16384
    az = (np.arange(n) + 0.5) / n * 2 * PI
    h = fft1d(n, rg.get('beta', 2.2), rng_seed, lo=rg.get('lo', 3.0))
    h = rg.get('base', 0.0) + rg['amp'] * (0.5 + 0.5 * h) ** rg.get('pow', 1.5)
    if rg.get('ridged'):
        h2 = 1 - np.abs(fft1d(n, 2.0, rng_seed + 5, lo=12.0))
        h = h * (0.6 + 0.4 * h2 ** 2)
    if rg.get('city'):
        rng = np.random.default_rng(rng_seed + 77)
        c = rg['city']
        prof = np.zeros(n)
        i = 0
        dens = 0.5 + 0.5 * fft1d(n, 2.5, rng_seed + 9, lo=2.0)
        while i < n:
            w_m = rng.uniform(c['w'][0], c['w'][1])
            wpx = max(2, int(w_m / rg['dist_m'] / (2 * PI) * n))
            hh = rng.uniform(c['h'][0], c['h'][1]) * (0.35 + 0.65 * dens[min(i, n - 1)])
            if rng.random() < c.get('gap', 0.25):
                hh *= rng.uniform(0.0, 0.3)
            seg = np.full(wpx, hh)
            if rng.random() < c.get('ruin', 0.5):            # broken, stepped roof line
                k = rng.integers(2, 6)
                cuts = np.sort(rng.integers(0, wpx, k))
                for cu in cuts:
                    seg[cu:] *= rng.uniform(0.55, 1.0)
                if rng.random() < 0.5:
                    seg = seg[::-1]
            if rng.random() < c.get('spire', 0.03):
                sw = max(1, wpx // 8)
                p0 = rng.integers(0, max(1, wpx - sw))
                seg[p0:p0 + sw] = hh + rng.uniform(c['h'][1] * 0.5, c['h'][1] * 1.4)
            prof[i:i + wpx] = seg[:max(0, min(wpx, n - i))]
            i += wpx
        h = h + prof
    el = np.arctan2(h, rg['dist_m'])
    tex = 0.5 + 0.5 * fft1d(n, 1.6, rng_seed + 31, lo=20.0)
    return dict(az=az, el=el, tex=tex, dist=rg['dist_m'] / 1000.0, albedo=rg['albedo'], base_haze=rg.get('base_haze', 0.5))


def prepare(name, P, tag):
    """Builds tables / noise for a preset and writes the worker state pickle. Returns state path."""
    os.makedirs(CACHE, exist_ok=True)
    build_noise3d()
    seed = P.get('seed', 1)
    E = np.asarray(P.get('sun_color', (1, 1, 1)), np.float64) * P.get('sun_intensity', 1.0)
    gmean = 0.5 * (np.asarray(P['ground']['albA']) + np.asarray(P['ground']['albB']))
    t0 = time.time()
    at = Atmos(P['atmos'], P['sun_el'], P.get('cam_h', 0.03), gmean, E)
    sun_el, sun_az = math.radians(P['sun_el']), math.radians(P.get('sun_az', 0.0))
    sunvec = np.array([math.cos(sun_el) * math.cos(sun_az), math.cos(sun_el) * math.sin(sun_az), math.sin(sun_el)])
    cov_paths = {}

    def cov_tex(key, n, **kw):
        sig = json.dumps([n, kw], sort_keys=True)
        import hashlib
        p = os.path.join(CACHE, 'cov_%s.npy' % hashlib.md5(sig.encode()).hexdigest()[:12])
        if not os.path.exists(p):
            np.save(p, fft2d(n, **kw))
        cov_paths[key] = p
    cov_tex('_ground', 2048, beta=2.6, seed=seed + 900, lo=3.0)
    layers = []
    for i, Lr in enumerate(P.get('layers', [])):
        Lr = dict(Lr)
        Lr['name'] = 'L%d' % i
        Lr.setdefault('off', (0.13 + 0.31 * i, 0.57 + 0.17 * i))
        cov_tex(Lr['name'], Lr.get('cov_n', 4096), **Lr['cov'])
        layers.append(Lr)
    layers.sort(key=lambda l: l.get('h0', l.get('h', 0)))
    fires = []
    for f in P.get('fires', []):
        f = dict(f)
        f['az'] = math.radians(f['az_deg'])
        f['w'] = math.radians(f['w_deg'])
        f['hgt'] = math.radians(f['hgt_deg'])
        f['x'], f['y'] = f['dist'] * math.cos(f['az']), f['dist'] * math.sin(f['az'])
        fires.append(f)
    ridges = [make_ridge(rg, seed * 13 + 3 * i) for i, rg in enumerate(P.get('ridges', []))]
    ridges.sort(key=lambda r: -r['dist'])
    E_dir = at.E_dir
    A_up = at.E_sky / PI
    A_dn = gmean / PI * (at.E_sky + E_dir)
    st = dict(P=P, atmos=at, cam=P.get('cam_h', 0.03), sunvec=sunvec, sun_az=sun_az, sun_el=sun_el, E=E, layers=layers,
              fires=fires, ridges=ridges, cov_paths=cov_paths, A_up=A_up, A_dn=A_dn, E_gsky=at.E_sky, E_dir=E_dir,
              E_dir_h=E * at.tsun(np.zeros(1), np.array([math.sin(sun_el)]))[0],
              shadow_layer=next((l for l in layers if l['type'] == 'vol' and l.get('casts_shadow', True)), None))
    path = os.path.join(CACHE, 'state_%s_%s.pkl' % (name, tag))
    with open(path, 'wb') as f:
        pickle.dump(st, f)
    print('[%s] prepare %.1fs  E_sky %s  E_dir %s' % (name, time.time() - t0, np.round(at.E_sky, 4), np.round(E_dir, 4)), flush=True)
    return path, st


def texel_solid_angle(N):
    s = (2.0 * (np.arange(N) + 0.5) / N - 1.0)
    S, Tt = np.meshgrid(s, s)
    return (2.0 / N) ** 2 / np.power(1 + S * S + Tt * Tt, 1.5)


def hemi_stats(faces):
    """cos-weighted mean radiance of upper hemisphere, plus irradiance on 4 vertical planes and down hemisphere."""
    N = faces[0].shape[0]
    w = texel_solid_angle(N)
    up = np.zeros(3)
    dn = np.zeros(3)
    side = np.zeros((4, 3))
    for f in range(6):
        d = face_dirs(f, N)
        cz = d[..., 2]
        wu = w * np.clip(cz, 0, None)
        wd = w * np.clip(-cz, 0, None)
        up += (faces[f] * wu[..., None]).sum((0, 1))
        dn += (faces[f] * wd[..., None]).sum((0, 1))
        for k, a in enumerate((0, 90, 180, 270)):
            nv = np.array([math.cos(math.radians(a)), math.sin(math.radians(a)), 0])
            wk = w * np.clip(d @ nv, 0, None) * (cz > 0)
            side[k] += (faces[f] * wk[..., None]).sum((0, 1))
    return up / PI, dn / PI, side / (PI / 2)


def render(name, P, N, pool, ss=1, strip=None, tag='p'):
    t0 = time.time()
    state_path, st = prepare(name, P, tag)
    # pass 1: low-res sky to get the real (cloudy) ground irradiance
    n1 = 48
    res = pool.map(render_tile, [(f, v, v + 8, n1, 1, state_path, 1) for f in range(6) for v in range(0, n1, 8)], chunksize=1)
    lo = [np.zeros((n1, n1, 3), F32) for _ in range(6)]
    for f, v0, v1, col in res:
        lo[f][v0:v1] = col
    up, dn, side = hemi_stats(lo)
    E_gsky = up * PI
    st['E_gsky'] = E_gsky
    gmean = 0.5 * (np.asarray(P['ground']['albA']) + np.asarray(P['ground']['albB']))
    sl = st['shadow_layer']
    st['A_dn'] = gmean / PI * (E_gsky + st['E_dir'] * (1 - (sl['coverage'] * 0.6 if sl else 0)))
    with open(state_path, 'wb') as f:
        pickle.dump(st, f)
    G['_last_state'] = state_path
    strip = strip or max(8, min(128, N // 8))
    jobs = [(f, v, min(v + strip, N), N, ss, state_path, 2) for f in (4, 0, 1, 2, 3, 5) for v in range(0, N, strip)]
    faces = [np.zeros((N, N, 3), F32) for _ in range(6)]
    done = 0
    for f, v0, v1, col in pool.imap_unordered(render_tile, jobs, chunksize=1):
        faces[f][v0:v1] = col
        done += 1
        if done % max(1, len(jobs) // 8) == 0:
            print('[%s] %d/%d tiles %.0fs' % (name, done, len(jobs), time.time() - t0), flush=True)
    for f in range(6):
        assert np.isfinite(faces[f]).all(), 'non-finite texel in face %d' % f
        faces[f] = np.maximum(faces[f], 0)
    # calibrate
    up, dn, side = hemi_stats(faces)
    lum = lambda c: 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]
    scale = P.get('target', 0.1) / max(lum(up), 1e-9)
    peak = P.get('peak', 9.0)
    for f in range(6):
        a = (faces[f] * scale).reshape(-1, 3)
        a = softclip(a, peak * 0.45, peak)
        sat = P.get('sat', 1.0)
        if sat != 1.0 or 'tint' in P:
            l = (a @ np.array([0.2126, 0.7152, 0.0722], F32))[:, None]
            a = np.maximum(l + (a - l) * sat, 0) * np.asarray(P.get('tint', (1, 1, 1)), F32)[None, :]
        faces[f] = a.astype(F32).reshape(N, N, 3)
    up, dn, side = hemi_stats(faces)
    stats = dict(name=name, N=N, up=up.tolist(), down=dn.tolist(), side=side.tolist(), max=float(max(f.max() for f in faces)),
                 scale=float(scale), secs=time.time() - t0)
    print('[%s] N=%d done %.0fs | up %s | dn %s | max %.2f | sides lum %s' % (
        name, N, time.time() - t0, np.round(up, 4), np.round(dn, 4), stats['max'], np.round([lum(s) for s in side], 4)), flush=True)
    return faces, stats


# --------------------------------------------------------------------------------------- previews
def sample_cube(faces, d):
    """Nearest lookup of cube faces for directions d (...,3)."""
    N = faces[0].shape[0]
    x, y, z = d[..., 0], d[..., 1], d[..., 2]
    ax, ay, az = np.abs(x), np.abs(y), np.abs(z)
    out = np.zeros(d.shape[:-1] + (3,), F32)
    conds = [(ax >= ay) & (ax >= az) & (x > 0), (ax >= ay) & (ax >= az) & (x <= 0),
             (ay > ax) & (ay >= az) & (y > 0), (ay > ax) & (ay >= az) & (y <= 0),
             (az > ax) & (az > ay) & (z > 0), (az > ax) & (az > ay) & (z <= 0)]
    for f, m in enumerate(conds):
        if not m.any():
            continue
        xx, yy, zz = x[m], y[m], z[m]
        if f == 0:
            s, t = -zz / xx, -yy / xx
        elif f == 1:
            s, t = -zz / xx, yy / xx
        elif f == 2:
            s, t = xx / yy, zz / yy
        elif f == 3:
            s, t = -xx / yy, zz / yy
        elif f == 4:
            s, t = xx / zz, -yy / zz
        else:
            s, t = xx / zz, yy / zz
        u = np.clip(((s + 1) * 0.5 * N).astype(int), 0, N - 1)
        v = np.clip(((t + 1) * 0.5 * N).astype(int), 0, N - 1)
        out[m] = faces[f][v, u]
    return out


def tonemap(x, exposure):
    x = x * exposure
    a, b, c, dd, e = 2.51, 0.03, 2.43, 0.59, 0.14
    y = np.clip((x * (a * x + b)) / (x * (c * x + dd) + e), 0, 1)
    return (np.power(y, 1 / 2.2) * 255 + 0.5).astype(np.uint8)


def view_dirs(w, h, yaw, pitch, fov):
    """Pinhole camera directions; yaw/pitch degrees, fov horizontal degrees."""
    f = 0.5 * w / math.tan(math.radians(fov) / 2)
    xs, ys = np.meshgrid(np.arange(w) + 0.5 - w / 2, np.arange(h) + 0.5 - h / 2)
    yw, pt = math.radians(yaw), math.radians(pitch)
    fwd = np.array([math.cos(pt) * math.cos(yw), math.cos(pt) * math.sin(yw), math.sin(pt)])
    right = np.array([-math.sin(yw), math.cos(yw), 0.0])     # image x -> +azimuth (UE: +Y is right of +X)
    upv = np.array([-math.sin(pt) * math.cos(yw), -math.sin(pt) * math.sin(yw), math.cos(pt)])
    d = fwd[None, None, :] * f + right[None, None, :] * xs[..., None] - upv[None, None, :] * ys[..., None]
    return d / np.linalg.norm(d, axis=-1, keepdims=True)


def longlat_dirs(w, h):
    az = (np.arange(w) + 0.5) / w * 2 * PI - PI
    el = PI / 2 - (np.arange(h) + 0.5) / h * PI
    A, El = np.meshgrid(az, el)
    return np.stack([np.cos(El) * np.cos(A), np.cos(El) * np.sin(A), np.sin(El)], -1)


def save_previews(faces, stats, outdir, name, exposure=None, key=0.26):
    import cv2
    os.makedirs(outdir, exist_ok=True)
    lum_up = 0.2126 * stats['up'][0] + 0.7152 * stats['up'][1] + 0.0722 * stats['up'][2]
    ex = exposure or key / max(lum_up, 1e-6)
    ll = tonemap(sample_cube(faces, longlat_dirs(1600, 800)), ex)
    cv2.imwrite(os.path.join(outdir, name + '_longlat.png'), ll[:, :, ::-1])
    views = [tonemap(sample_cube(faces, view_dirs(800, 600, yw, pt, 80)), ex) for yw, pt in ((0, 12), (180, 12), (90, 12), (0, 89.9))]
    grid = np.vstack([np.hstack(views[:2]), np.hstack(views[2:])])
    cv2.imwrite(os.path.join(outdir, name + '_views.png'), grid[:, :, ::-1])
    return ex


def main():
    import argparse
    from multiprocessing import Pool
    import presets
    ap = argparse.ArgumentParser()
    ap.add_argument('names', nargs='+')
    ap.add_argument('--n', type=int, default=192)
    ap.add_argument('--ss', type=int, default=1)
    ap.add_argument('--procs', type=int, default=12)
    ap.add_argument('--out', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'out'))
    ap.add_argument('--dds', action='store_true')
    ap.add_argument('--crop', type=lambda v: tuple(float(q) for q in v.split(',')), action='append', help='yaw,pitch,fov(0=1:1 at cropn)')
    ap.add_argument('--cropn', type=int, default=2048)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    build_noise3d()
    with Pool(a.procs) as pool:
        for name in a.names:
            P = presets.PRESETS[name]
            faces, stats = render(name, P, a.n, pool, ss=a.ss, tag='n%d' % a.n)
            ex = save_previews(faces, stats, a.out, '%s_%d' % (name, a.n), key=P.get('preview_key', 0.26))
            stats['preview_exposure'] = ex
            with open(os.path.join(a.out, '%s_%d.json' % (name, a.n)), 'w') as f:
                json.dump(stats, f, indent=1)
            for vi, (yw, pt, fov) in enumerate(a.crop or []):
                import cv2
                w, h = 1000, 700
                pix = 2.0 / a.cropn
                fovx = math.degrees(2 * math.atan(w * pix / 2)) if fov <= 0 else fov
                jobs = [(w, h, yw, pt, fovx, r, min(r + 50, h), pix, G['_last_state'], 2) for r in range(0, h, 50)]
                img = np.zeros((h, w, 3), F32)
                for r0_, r1_, c in pool.imap_unordered(render_view_tile, jobs, chunksize=1):
                    img[r0_:r1_] = c
                cv2.imwrite(os.path.join(a.out, '%s_crop%d.png' % (name, vi)), tonemap(softclip((img * stats['scale']).reshape(-1, 3), 4, 9).reshape(h, w, 3), ex)[:, :, ::-1])
            if a.dds:
                np.save(os.path.join(a.out, '%s_%d_faces.npy' % (name, a.n)), np.stack(faces))
                write_dds_cube(os.path.join(a.out, 'RTS_%sCube_Tex.dds' % name), faces)


if __name__ == '__main__':
    main()
