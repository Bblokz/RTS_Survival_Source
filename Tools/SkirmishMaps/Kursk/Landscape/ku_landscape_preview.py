"""Offline preview of the SK_Kursk landscape material: the maths of ku_landscape_build.py in numpy, on a synthetic
200 x 200 m patch (the west hill's real contours: 15 m high, foot 106 m, level top 38 m; a burnt stubble field, an old
ploughed field, a small river with a ford, two craters). No Unreal process is needed.

    python ku_landscape_preview.py textures     # writes T_KU_Stubble_D/N.png (generated; the builder imports them)
    python ku_landscape_preview.py render [tag] # all views -> Saved/SkirmishMaps/Kursk/agents/landscape/<tag>_*.png
    python ku_landscape_preview.py sweep        # edge-jitter strip -> sweep_edges.png

All numbers come from ku_landscape_build.P (one table, nothing typed twice). Layer pixels are REAL: the source image is
decoded straight from the project's .uasset files (texture source payload, Oodle through the engine's own DLL); only the
stubble is generated. Not modelled: tank trails, wet ruts, radixite blight, landscape grass, Lumen, fog, virtual
shadow maps. Colours are tone-mapped with a plain exposure curve, not the engine's.
"""
import ctypes
import io
import math
import os
import struct
import sys
import zlib
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ku_landscape_build as KU  # noqa: E402  (without Unreal it only defines the tables)

P = {name: row[0] for name, row in KU.P.items()}
PATCH_YAW = 12.0            # the patch's fields; every stubble field of the map is given this yaw here
for _name in [n for n in P if n.startswith("KU_StubbleField")]:
    P[_name] = P[_name][:2] + (PATCH_YAW,)
F32 = np.float32
CONTENT = "D:/UE5Projects/RTS_Survival/Content/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/agents/landscape"
OODLE = ("D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/DotNET/AutomationTool/AutomationScripts/"
         "BuildGraph/oo2core_9_win64.dll")
Image.MAX_IMAGE_PIXELS = None


# ------------------------------------------------------------------------------------------- texture source from .uasset

_oodle = None


def oodle(data, size):
    global _oodle
    if _oodle is None:
        _oodle = ctypes.WinDLL(OODLE).OodleLZ_Decompress
        _oodle.restype = ctypes.c_int64
        _oodle.argtypes = ([ctypes.c_char_p, ctypes.c_int64, ctypes.c_void_p, ctypes.c_int64] + [ctypes.c_int] * 3
                           + [ctypes.c_void_p, ctypes.c_int64, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
                              ctypes.c_int64, ctypes.c_int])
    out = ctypes.create_string_buffer(size)
    if _oodle(data, len(data), out, size, 1, 0, 0, None, 0, None, None, None, 0, 3) != size:
        raise RuntimeError("Oodle block did not decode")
    return out.raw


def payloads(b):
    """Decompressed FCompressedBuffer blobs (UE 5) and FCompressedChunkInfo blobs (UE 4) in a package."""
    out, i = [], b.find(b"\xb7\x75\x63\x62")
    while i >= 0:
        _, _, method, _, _, bexp, count, raw, comp = struct.unpack(">IIBBBBIQQ", b[i:i + 32])
        if comp <= len(b) - i and raw < 1 << 31:
            if method == 0:
                out.append(b[i + 64:i + 64 + raw])
            else:
                sizes, p, left, parts = struct.unpack(">%dI" % count, b[i + 64:i + 64 + 4 * count]), i + 64 + 4 * count, raw, []
                for s in sizes:
                    n = min(1 << bexp, left)
                    parts.append(b[p:p + s] if s == n else oodle(b[p:p + s], n))
                    p, left = p + s, left - n
                out.append(b"".join(parts))
            i += comp
        else:
            i += 4
        i = b.find(b"\xb7\x75\x63\x62", i)
    tag, i = struct.pack("<q", 0x9E2A83C1), 0
    while True:
        i = b.find(tag, i)
        if i < 0:
            return out
        _, block, comp, raw = struct.unpack("<4q", b[i:i + 32])
        if not (0 < block <= 1 << 24 and 0 < comp <= raw < 1 << 31):
            i += 8
            continue
        n = (raw + block - 1) // block
        sizes, p, parts = [struct.unpack("<2q", b[i + 32 + 16 * k:i + 48 + 16 * k]) for k in range(n)], i + 32 + 16 * n, []
        for c, r in sizes:
            chunk = b[p:p + c]
            parts.append(chunk if c == r else zlib.decompress(chunk) if chunk[:1] == b"\x78" else oodle(chunk, r))
            p += c
        out.append(b"".join(parts))
        i = p


def undelta(a):
    """FImageCoreDelta reversed: a running sum down each of the format's fixed tiles (BGRA8)."""
    h, w, ch = a.shape
    pieces = [(0, w)]
    if w * ch > 4096:
        parts = (w * ch + 4095) // 4096
        step = ((((w * ch + parts // 2) // parts) + 63) & ~63) // ch
        pieces = [(x, min(step, w - x)) for x in range(0, w, step)]
    out = np.empty_like(a)
    for x, width in pieces:
        cuts = max(1, width * h // 32768)
        while cuts > 512:
            cuts >>= 1
        rows = (h + cuts - 1) // cuts
        for y in range(0, h, rows):
            out[y:y + rows, x:x + width] = np.cumsum(a[y:y + rows, x:x + width], 0, dtype=np.uint8)
    return out


def srgb_to_linear(v):
    return np.where(v <= 0.04045, v / 12.92, ((np.maximum(v, 0) + 0.055) / 1.055) ** 2.4).astype(F32)


def linear_to_srgb(v):
    v = np.clip(v, 0, 1)
    return np.where(v <= 0.0031308, v * 12.92, 1.055 * np.maximum(v, 1e-7) ** (1 / 2.4) - 0.055)


def load_texture(path, srgb):
    """/Game/... texture (or a generated T_KU png) as linear float RGBA, at most 2048 px."""
    name = path.split("/")[-1]
    generated = os.path.join(KU.TEX_SOURCE, name + ".png")
    cache = os.path.join(KU.TEX_SOURCE, "cache", name + ".npy")
    if os.path.exists(cache):
        return np.load(cache).astype(F32)
    if name.startswith("T_KU_"):
        a = np.asarray(Image.open(generated).convert("RGBA")).astype(F32) / 255
        half = False
    else:
        b = open(CONTENT + path[len("/Game/"):] + ".uasset", "rb").read()
        data = max(payloads(b), key=len)
        half = b"TSF_RGBA16F" in b
        if half:
            n = 2 ** int(math.log2((len(data) // 8) ** 0.5))
            a = np.nan_to_num(np.frombuffer(data[:n * n * 8], np.float16).reshape(n, n, 4).astype(F32))
        elif data[:4] == b"\x89PNG":
            a = np.asarray(Image.open(io.BytesIO(data)).convert("RGBA")).astype(F32)[..., [2, 1, 0, 3]] / 255
        else:
            n = 2 ** int(math.log2((len(data) // 4) ** 0.5))
            a = np.frombuffer(data[:n * n * 4], np.uint8).reshape(n, n, 4)
            a = (undelta(a) if b"TSCF_UEDELTA" in b else a)[..., [2, 1, 0, 3]].astype(F32) / 255
    if srgb and not half:
        a = np.concatenate([srgb_to_linear(a[..., :3]), a[..., 3:]], -1)
    if name.startswith("T_Burnt_Forest_Floor") and name.endswith("_N"):
        a = np.concatenate([a[..., :1], 1 - a[..., 1:2], a[..., 2:]], -1)     # the asset has Flip Green Channel on
    while a.shape[0] > 2048:
        a = a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2, 4).mean((1, 3))
    if not name.startswith("T_KU_"):
        os.makedirs(os.path.dirname(cache), exist_ok=True)
        np.save(cache, a.astype(np.float16))
    return a.astype(F32)


class Tex:
    """A mip chain with trilinear wrap sampling, like the shared wrap sampler."""

    def __init__(self, a):
        self.mips = [a]
        while self.mips[-1].shape[0] > 1:
            m = self.mips[-1]
            self.mips.append(m.reshape(m.shape[0] // 2, 2, m.shape[1] // 2, 2, m.shape[2]).mean((1, 3)))

    def _bilinear(self, m, u, v):
        n = m.shape[0]
        x, y = (u - np.floor(u)) * n - 0.5, (v - np.floor(v)) * n - 0.5
        x0, y0 = np.floor(x).astype(np.int32), np.floor(y).astype(np.int32)
        fx, fy = (x - x0)[..., None].astype(F32), (y - y0)[..., None].astype(F32)
        x0, y0, x1, y1 = x0 % n, y0 % n, (x0 + 1) % n, (y0 + 1) % n
        return ((m[y0, x0] * (1 - fx) + m[y0, x1] * fx) * (1 - fy) + (m[y1, x0] * (1 - fx) + m[y1, x1] * fx) * fy)

    def __call__(self, u, v, uv_per_px):
        """uv_per_px: how much uv one screen pixel covers (array or number)."""
        lod = np.clip(np.log2(np.maximum(uv_per_px * self.mips[0].shape[0], 1.0)), 0, len(self.mips) - 1.001)
        lod = np.broadcast_to(lod, u.shape)
        out = np.zeros(u.shape + (self.mips[0].shape[2],), F32)
        base = np.floor(lod).astype(int)
        for k in np.unique(base):
            m = base == k
            f = (lod[m] - k)[:, None].astype(F32)
            out[m] = (self._bilinear(self.mips[k], u[m], v[m]) * (1 - f)
                      + self._bilinear(self.mips[k + 1], u[m], v[m]) * f)
        return out


_textures = {}


def tex(key):
    if key not in _textures:
        path, srgb = KU.TEXTURES[key]
        _textures[key] = Tex(load_texture(path, srgb))
    return _textures[key]


# ---------------------------------------------------------------------------------------------------- generated stubble

def make_stubble(n=2048, seed=4343):
    """Harvested rows running along U: KU.STUBBLE_ROWS drill rows across V. Straw stubs stand in broken clumps on the
    row, loose straw lies between, dark soil shows through. Albedo + roughness in alpha; DirectX normal."""
    rng = np.random.default_rng(seed)
    fy, fx = np.fft.fftfreq(n)[:, None] * n, np.fft.rfftfreq(n)[None] * n

    def noise(f_along, f_across, alpha=1.0):
        f = np.sqrt((fx / f_along) ** 2 + (fy / f_across) ** 2)
        amp = np.exp(-f ** 2) * np.maximum(np.sqrt(fx ** 2 + fy ** 2), 1.0) ** (-alpha + 1)
        amp[0, 0] = 0
        a = np.fft.irfft2(np.fft.rfft2(rng.standard_normal((n, n))) * amp, s=(n, n))
        return ((a - a.mean()) / a.std()).astype(F32)

    v = (np.arange(n)[:, None] + 0.5) / n
    wobble = 0.018 * noise(5, 9, 1.0)
    phase = v * KU.STUBBLE_ROWS + wobble
    row = 0.5 + 0.5 * np.cos(2 * np.pi * phase)          # 1 on the row, 0 between
    clump = noise(45, 90, 1.0)
    stub = np.clip((row - 0.46 + 0.17 * clump) * 2.6, 0, 1)
    fibre = noise(70, 420, 0.4)
    straw = np.clip(0.5 * noise(110, 330, 0.3) + 0.35 * noise(14, 18) - 0.25, 0, 1.2) / 1.2   # loose straw between
    crumb = noise(300, 300, 0.5)
    height = 0.55 * stub * (1 + 0.25 * fibre) + 0.22 * straw + 0.045 * crumb + 0.10 * row
    soil = np.array([0.150, 0.128, 0.108], F32)
    pale, dark = np.array([0.66, 0.59, 0.44], F32), np.array([0.40, 0.335, 0.235], F32)
    cover = np.clip(stub * (0.86 + 0.14 * fibre) + 0.75 * straw, 0, 1)[..., None]
    tone = np.clip(0.52 + 0.24 * fibre + 0.10 * clump, 0, 1)[..., None]
    albedo = (soil * (1 + 0.16 * crumb[..., None])) * (1 - cover) + (dark * (1 - tone) + pale * tone) * cover
    rough = np.clip(0.93 - 0.20 * cover[..., 0], 0, 1)
    hpx = height * 34.0                                    # metres * px: a 7 cm stub over a 2.9 mm texel, softened
    gx, gy = (np.roll(hpx, -1, 1) - np.roll(hpx, 1, 1)) / 2, (np.roll(hpx, -1, 0) - np.roll(hpx, 1, 0)) / 2
    nrm = np.stack([-gx * 0.35, -gy * 0.35, np.ones_like(gx)], -1)
    nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)
    os.makedirs(KU.TEX_SOURCE, exist_ok=True)
    rgba = np.concatenate([np.clip(albedo, 0, 1), rough[..., None]], -1)
    Image.fromarray((rgba * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(KU.TEX_SOURCE, "T_KU_Stubble_D.png"))
    Image.fromarray(((nrm * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(os.path.join(KU.TEX_SOURCE, "T_KU_Stubble_N.png"))
    luma = srgb_to_linear(np.clip(albedo, 0, 1)) @ np.array(KU.LUMA, F32)
    print("stubble: linear luma median %.3f std %.3f; seam check %.3f vs %.3f" % (
        np.median(luma), luma.std(), np.abs(albedo[0] - albedo[-1]).mean(), np.abs(albedo[1] - albedo[0]).mean()))


def make_brush(n=1024, seed=77):
    """T_KU_BrushNoise: four tiling brush grains, each spread evenly over 0..1 (by rank, then eased to the middle), so an edge
    moves equally far both ways. R torn (ridged, warped), G bristle threads along U, B clods, A crust plates with seams."""
    from scipy.ndimage import map_coordinates
    from scipy.spatial import cKDTree
    rng = np.random.default_rng(seed)
    fy, fx = np.fft.fftfreq(n)[:, None] * n, np.fft.rfftfreq(n)[None] * n

    def noise(fu, fv, alpha=1.0):
        amp = np.exp(-(fx / fu) ** 2 - (fy / fv) ** 2) * np.maximum(np.hypot(fx, fy), 1.0) ** (1 - alpha)
        amp[0, 0] = 0
        a = np.fft.irfft2(np.fft.rfft2(rng.standard_normal((n, n))) * amp, s=(n, n))
        return a / a.std()

    def even(a):
        r = np.argsort(np.argsort(a.ravel())).reshape(n, n) / (n * n - 1.0)
        return 0.5 + (r - 0.5) * (0.62 + 0.38 * np.abs(r * 2 - 1))
    yy, xx = np.mgrid[0:n, 0:n].astype(float)
    warp = [noise(9, 9) * 11, noise(9, 9) * 11]
    ridge = sum(-np.abs(noise(f, f)) / k for f, k in ((10, 1.0), (24, 1.6), (60, 2.8))) + 0.5 * noise(7, 7)
    torn = map_coordinates(ridge, [(yy + warp[0]) % n, (xx + warp[1]) % n], order=1, mode="grid-wrap")
    bristle = noise(6, 75, 0.7) + 0.7 * noise(16, 190, 0.5) + 0.35 * noise(5, 20)

    def cells(count):
        pts = rng.random((count, 2)) * n
        d, i = cKDTree(np.concatenate([pts + [a, b] for a in (-n, 0, n) for b in (-n, 0, n)])).query(
            np.stack([(yy + warp[1] * 0.5).ravel(), (xx + warp[0] * 0.5).ravel()], 1), k=2)
        return d[:, 0].reshape(n, n), (d[:, 1] - d[:, 0]).reshape(n, n), rng.random(count)[i[:, 0] % count].reshape(n, n)
    near, _gap, size = cells(900)
    clods = -near / (6 + 26 * size ** 2) + 0.25 * noise(60, 60)
    _near, gap, level = cells(420)
    plates = np.clip(gap / 9.0, 0, 1) * (0.55 + 0.9 * level) + 0.10 * noise(40, 40)
    rgba = np.stack([even(torn), even(bristle), even(clods), even(plates)], -1)
    os.makedirs(KU.TEX_SOURCE, exist_ok=True)
    Image.fromarray((rgba * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(KU.TEX_SOURCE, "T_KU_BrushNoise.png"))
    Image.fromarray(np.concatenate([(rgba[..., k] * 255).astype(np.uint8) for k in range(4)], 1)).save(OUT + "/brush_noise.png")


# ------------------------------------------------------------------------------------------------------ synthetic patch

SIZE = 200.0
HILL = np.array([148.0, 142.0])
RIVER = np.array([(-10, 88), (18, 74), (40, 52), (56, 30), (62, 6), (60, -14)], float)
STUBBLE_RECT = (np.array([34.0, 150.0]), 34.0, 40.0)     # centre, half length along the row, half width
PLOUGH_RECT = (np.array([150.0, 18.0]), 40.0, 17.0)
CRATERS = [((88.0, 62.0), 7.0), ((74.0, 100.0), 4.5)]


def sstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def seg_distance(p, pts):
    best = np.full(p.shape[:-1], 1e9)
    for a, b in zip(pts[:-1], pts[1:]):
        t = np.clip(((p - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1)
        best = np.minimum(best, np.linalg.norm(p - (a + t[..., None] * (b - a)), axis=-1))
    return best


def smooth_noise(n, cell, seed):
    from scipy.ndimage import zoom
    r = np.random.default_rng(seed).standard_normal((int(n / cell) + 3,) * 2)
    z = zoom(r, cell, order=3)[:n, :n]
    return z / z.std()


class Patch:
    """Heights and paint on a 1 m grid, bilinear between vertices like the landscape."""

    def __init__(self):
        n = int(SIZE) + 1
        yy, xx = np.mgrid[0:n, 0:n].astype(float)
        p = np.stack([xx, yy], -1)
        rel = p - HILL
        bearing = np.arctan2(rel[..., 1], rel[..., 0])
        r = np.linalg.norm(rel, axis=-1) - 7 * np.cos(2 * bearing + 0.6) - 4 * np.cos(3 * bearing)
        z = np.interp(r, [0, 34, 44, 66, 84, 106, 125], [15, 15, 13.9, 8.5, 3.9, 0.5, 0.0])
        from scipy.ndimage import gaussian_filter
        z = gaussian_filter(z, 4.0) + 0.10 * smooth_noise(n, 12, 5) + 0.30 * smooth_noise(n, 45, 6)
        d = seg_distance(p, RIVER)
        z -= 2.2 * (1 - sstep(3.5, 13, d)) + 0.6 * (1 - sstep(8, 34, d))
        for c, rad in CRATERS:
            q = np.linalg.norm(p - c, axis=-1) / rad
            z += -0.16 * rad * np.exp(-(q * 1.6) ** 2) + 0.05 * rad * np.exp(-((q - 1) * 4) ** 2)
        gy, gx = np.gradient(z)
        self.z, self.river = z, d
        self.normal = np.stack([-gx, -gy, np.ones_like(z)], -1)
        self.normal /= np.linalg.norm(self.normal, axis=-1, keepdims=True)
        slope = np.hypot(gx, gy)
        wander = smooth_noise(n, 9, 7) * 0.5 + smooth_noise(n, 3, 8) * 0.25
        # paint, following the guide in Docs/Landscape/KurskLandscape.md
        chalk = 0.85 * sstep(0.17, 0.27, slope + 0.035 * wander) * sstep(-0.9, 0.9, smooth_noise(n, 26, 9) + 0.2)
        crown = np.abs(r - 45 + 2 * wander)
        chalk = np.maximum(chalk, 0.6 * (1 - sstep(1.5, 5, crown)) * sstep(0.0, 1.0, smooth_noise(n, 18, 10)))
        trench = np.abs(r - 37) + 60 * np.maximum(0, np.cos(bearing - 2.2) < 0.45)
        chern = 0.95 * (1 - sstep(2.5, 6.5, trench + 1.2 * wander))
        track = seg_distance(p, np.array([(62, 196), (84, 150), (96, 112), (100, 70), (86, 34), (120, 40)], float))
        chern = np.maximum(chern, 0.75 * (1 - sstep(2.0, 7.0, track + 1.6 * wander)))
        rect, half_l, half_w = STUBBLE_RECT
        u, v = self.row_frame(p - rect)
        stubble = 1 - sstep(-1.5, 1.5, np.maximum(np.abs(u) - half_l, np.abs(v) - half_w) + 0.8 * wander)
        mud = 1 - sstep(5.5, 11.0, d + 1.3 * wander)
        ash = np.zeros_like(z)
        for c, rad in CRATERS:
            ash = np.maximum(ash, 1 - sstep(0.75, 1.55, np.linalg.norm(p - c, axis=-1) / rad + 0.12 * wander))
        w = np.zeros((n, n, len(KU.LAYERS)))
        w[..., 0] = 1
        for name, a in (("KU_Stubble", stubble), ("KU_Chalk", chalk), ("KU_Chernozem", chern), ("KU_WetMud", mud),
                        ("KU_Ash", ash)):
            k = KU.LAYERS.index(name)
            w *= (1 - a)[..., None]
            w[..., k] += a
        self.w = w
        # sun shadow: march over the grid towards the sun
        lit = np.ones_like(z)
        step = SUN[:2] / np.hypot(*SUN[:2])
        rise = SUN[2] / np.hypot(*SUN[:2])
        from scipy.ndimage import map_coordinates
        for t in np.arange(2, 90, 1.5):
            h = map_coordinates(z, [yy + step[1] * t, xx + step[0] * t], order=1, mode="nearest")
            lit = np.minimum(lit, 1 - np.clip((h - z - rise * t) / (0.03 * t + 0.1), 0, 1))
        self.lit = lit

    @staticmethod
    def row_frame(q):
        a = math.radians(PATCH_YAW)
        return q[..., 0] * math.cos(a) + q[..., 1] * math.sin(a), -q[..., 0] * math.sin(a) + q[..., 1] * math.cos(a)

    def at(self, field, x, y):
        n = self.z.shape[0]
        x, y = np.clip(x, 0, n - 1.001), np.clip(y, 0, n - 1.001)
        x0, y0 = x.astype(int), y.astype(int)
        fx, fy = x - x0, y - y0
        if field.ndim == 3:
            fx, fy = fx[..., None], fy[..., None]
        return ((field[y0, x0] * (1 - fx) + field[y0, x0 + 1] * fx) * (1 - fy)
                + (field[y0 + 1, x0] * (1 - fx) + field[y0 + 1, x0 + 1] * fx) * fy)


# ------------------------------------------------------------------------------------------------ the material in numpy

def luma(c):
    return c[..., :3] @ np.array(KU.LUMA, F32)


def lerp(a, b, t):
    return a + (b - a) * (t[..., None] if isinstance(t, np.ndarray) and t.ndim < np.ndim(a) else t)


def desat(c, k):
    return c + (luma(c)[..., None] - c) * k


def rgb(name):
    return np.array(P[name], F32)


def stubble_yaw(x, y):
    """Row yaw of the nearest stubble field; a field at c has a twin at -c."""
    best, yaw = np.full(x.shape, 1e9, F32), np.zeros(x.shape, F32)
    for name in ("KU_StubbleField0", "KU_StubbleField1", "KU_StubbleField2"):
        cx, cy, field_yaw = P[name]
        d = np.minimum((x - cx) ** 2 + (y - cy) ** 2, (x + cx) ** 2 + (y + cy) ** 2)
        yaw = np.where(d < best, np.float32(field_yaw), yaw)
        best = np.minimum(best, d)
    return yaw


def material(x, y, z, nv, w, foot):
    """The graph of ku_landscape_build.py: x, y, z in metres, nv the vertex normal, w the painted weights, foot the
    metres one pixel covers. Returns base colour, roughness, tangent normal."""
    noise = tex("noise")

    def wrap(tile, ox=0.0, oy=0.0):
        return noise(x / tile + ox, y / tile + oy, foot / tile)

    n_large, n_mid, n_fine = wrap(P["KU_NoiseLarge"]), wrap(P["KU_NoiseMid"], 0.37, 0.61), None
    f = math.radians(P["KU_NoiseFineYaw"])
    n_fine = noise((x * math.cos(f) - y * math.sin(f)) / P["KU_NoiseFine"], (x * math.sin(f) + y * math.cos(f)) / P["KU_NoiseFine"],
                   foot / P["KU_NoiseFine"])
    a = math.radians(P["KU_WindYaw"])
    along, across = x * math.cos(a) + y * math.sin(a), -x * math.sin(a) + y * math.cos(a)
    warp = (n_mid[..., 1] - 0.5) * P["KU_CombWarp"]
    comb = noise(along / P["KU_CombLength"], across / P["KU_CombWidth"] + warp,
                 foot / math.sqrt(P["KU_CombLength"] * P["KU_CombWidth"]))
    combed = np.clip(0.5 + (n_mid[..., 1] - 0.5) * P["KU_CombPatch"], 0, 1)
    comb_v = (comb[..., 1] - 0.5) * 2 * combed
    # relief
    slope = np.hypot(nv[..., 0], nv[..., 1]) / np.maximum(nv[..., 2], 0.05)
    steep = sstep(P["KU_SlopeMin"], P["KU_SlopeMax"], slope)
    high = sstep(P["KU_HighStart"], P["KU_HighEnd"], z)
    low = 1 - sstep(P["KU_LowEnd"], P["KU_LowStart"], z)
    windward = np.clip(-(nv[..., 0] * math.cos(a) + nv[..., 1] * math.sin(a)) * P["KU_AspectGain"], -1, 1)

    def two_scale(key, tile, k):
        """The tile sample and a turned, larger sample of the same texture, mixed by the mid noise."""
        t1 = tex(key)(x / tile, y / tile, foot / tile)
        big = tile / P["KU_MacroScale"]
        t2 = tex(key)((x * 0.8 - y * 0.6) / big + 0.37 * k, (x * 0.6 + y * 0.8) / big, foot / big)
        mix = P["KU_MacroBlendMin"] + (P["KU_MacroBlendMax"] - P["KU_MacroBlendMin"]) * n_mid[..., 2]
        return t1, lerp(t1, t2, mix)

    def normal(key, tile, strength, u=x, v=y):
        t = tex(key)(u / tile, v / tile, foot / tile)[..., :3] * 2 - 1
        return t * np.array([strength, strength, 1.0], F32)

    def height(name, t1, jitter):
        return np.clip((luma(t1) - P[name + "_LumaMid"]) * P[name + "_HeightContrast"] + 0.5 + P[name + "_HeightOffset"]
                       + jitter, 0, 1)

    # the steppe adds this, every other layer subtracts it: where one stands high the other lies low, so an edge breaks
    # into crisp scabs instead of a haze
    jitter = (n_mid[..., 0] - 0.5) * P["KU_EdgeNoiseMid"] + (n_fine[..., 0] - 0.5) * P["KU_EdgeNoiseFine"]

    bt = P["KU_BrushTile"]
    brush = tex("brush")(x / bt, y / bt, foot / bt)
    wind_thread = tex("brush")(along / bt, across / bt, foot / bt)[..., 1]

    def push(channel, amount=1.0):
        return (channel - 0.5) * P["KU_BrushEdge"] * amount
    stain = np.ones(x.shape + (3,), F32)
    for name in KU.STAINS:
        k = np.clip(w[..., KU.LAYERS.index(name)] * P["KU_StainGain"] * (brush[..., 0] * 0.9 + 0.55), 0, 1)
        stain = stain * lerp(np.ones_like(stain), rgb("KU_Stain_" + name[3:]), k.astype(F32))
    colours, roughs, normals, heights = [], [], [], []

    def out(c, r, n, h):
        colours.append(np.maximum(c, 0)), roughs.append(np.clip(r, 0, 1)), normals.append(n), heights.append(np.clip(h, 0, 1))

    soil1, soil = two_scale("mud_d", P["KU_Chernozem_Tile"], 2)
    soil_c = desat(soil[..., :3], P["KU_Chernozem_Desat"]) * rgb("KU_Chernozem_Tint")
    # --- KU_DeadSteppe
    g1, g = two_scale("thatch_d", P["KU_DeadSteppe_Tile"], 1)
    gain = 1 + (np.minimum(luma(g), P["KU_DeadSteppe_Clamp"]) / P["KU_DeadSteppe_LumaMid"] - 1) * P["KU_DeadSteppe_Contrast"] + (n_fine[..., 1] - 0.5) * 2 * P["KU_TuftColor"]
    mat = tex("mat_d")(x / P["KU_SteppeMat_Tile"], y / P["KU_SteppeMat_Tile"], foot / P["KU_SteppeMat_Tile"])[..., :3]
    thatch = desat(np.minimum(g[..., :3], P["KU_DeadSteppe_Clamp"]), P["KU_DeadSteppe_Desat"]) * rgb("KU_DeadSteppe_Tint")
    laid = sstep(0.42, 0.66, comb[..., 0]) * combed               # 1 where the wind has laid the grass flat: a paler, smoother mat
    c = lerp(thatch, desat(mat, P["KU_DeadSteppe_Desat"]) * rgb("KU_SteppeMat_Tint"), laid * P["KU_SteppeMat_Amount"])
    c = c * np.maximum(gain + comb_v * P["KU_CombColor"], 0.2)[..., None]
    c = c * lerp(np.ones(3, F32)[None, None], rgb("KU_HighTint"), np.clip(high + 0.35 * np.maximum(windward, 0), 0, 1))
    c = c * lerp(np.ones(3, F32)[None, None], rgb("KU_LowTint"), low)
    thin = (steep * P["KU_ThinSlope"] + ((n_mid[..., 0] + comb[..., 0]) * 0.5 - 0.5) * P["KU_ThinNoise"] - (luma(g1) - P["KU_DeadSteppe_LumaMid"])
            * P["KU_ThinTexture"] - windward * 0.08 + P["KU_ThinBias"])
    open_soil = sstep(0.3, 1.15, thin) * P["KU_ThinMax"]
    c = lerp(c, soil_c * P["KU_ThinSoilGain"], open_soil)
    r = lerp(P["KU_DeadSteppe_Rough"], P["KU_SteppeLaid_Rough"], laid)
    r = lerp(r, P["KU_Chernozem_Rough"], open_soil)
    nn = normal("thatch_n", P["KU_DeadSteppe_Tile"], P["KU_DeadSteppe_Normal"])
    lean = comb_v * P["KU_CombNormal"] * 0.5
    nn[..., 0] += -math.sin(a) * lean
    nn[..., 1] += math.cos(a) * lean
    out(c * stain, r, nn, height("KU_DeadSteppe", g1, jitter + push(wind_thread, 0.25) - push(brush[..., 0], 0.45)))
    # --- KU_Chernozem
    dry = np.clip((luma(soil) - P["KU_Chernozem_LumaMid"]) * P["KU_Chernozem_DryGain"], 0, 1)
    out(lerp(soil_c, soil_c * rgb("KU_Chernozem_DryTint"), dry), np.full(x.shape, P["KU_Chernozem_Rough"], F32),
        normal("mud_n", P["KU_Chernozem_Tile"], P["KU_Chernozem_Normal"]), height("KU_Chernozem", soil1, push(brush[..., 0]) - jitter))
    # --- KU_Stubble: the row frame
    b = np.radians(stubble_yaw(x, y))
    cb, sb = np.cos(b), np.sin(b)
    ru, rv = x * cb + y * sb, -x * sb + y * cb
    t = P["KU_Stubble_Tile"]
    s1 = tex("stubble_d")(ru / t, rv / t, foot / t)
    tongue = noise(ru / P["KU_BurnLength"], rv / P["KU_BurnWidth"], foot / math.sqrt(P["KU_BurnLength"] * P["KU_BurnWidth"]))
    burnt = sstep(P["KU_BurnMin"], P["KU_BurnMax"], tongue[..., 0] * 0.6 + n_mid[..., 1] * 0.4 + (0.5 - luma(s1) * 2) * 0.12 + (n_fine[..., 1] - 0.5) * 0.18)
    ash1, ash = two_scale("burnt_d", P["KU_Ash_Tile"], 5)
    char = desat(ash[..., :3], P["KU_Ash_Desat"]) * rgb("KU_Char_Tint")
    straw = desat(s1[..., :3], P["KU_Stubble_Desat"]) * rgb("KU_Stubble_Tint")
    straw = straw * (1 + (n_large[..., 1] - 0.5) * 0.3)[..., None]
    c = lerp(straw, char + straw * P["KU_BurnRowShow"], burnt * P["KU_BurnAmount"])
    ns = normal("stubble_n", t, P["KU_Stubble_Normal"], ru, rv)
    nn = np.stack([ns[..., 0] * cb - ns[..., 1] * sb, ns[..., 0] * sb + ns[..., 1] * cb, ns[..., 2]], -1)
    row_thread = tex("brush")(ru / bt, rv / bt, foot / bt)[..., 1]
    out(c * stain, lerp(s1[..., 3] * P["KU_Stubble_Rough"], P["KU_Ash_Rough"], burnt), nn, height("KU_Stubble", s1, push(row_thread, 1.3) - jitter * 0.6))
    # --- KU_Chalk
    k1, k = two_scale("chalk_d", P["KU_Chalk_Tile"], 4)
    kc = desat(k[..., :3], P["KU_Chalk_Desat"])
    kc = np.clip((kc - P["KU_Chalk_BlackPoint"]) * P["KU_Chalk_Contrast"], 0.02, 1) * rgb("KU_Chalk_Tint")
    seam = sstep(P["KU_Chalk_SoilMin"], P["KU_Chalk_SoilMax"], n_fine[..., 1] * 0.55 + n_mid[..., 1] * 0.45
                 - (luma(k1) - P["KU_Chalk_LumaMid"]) * 0.5) * P["KU_Chalk_SoilShow"]
    kc = lerp(kc, soil_c * P["KU_ThinSoilGain"], seam)
    out(kc, np.full(x.shape, P["KU_Chalk_Rough"], F32), normal("chalk_n", P["KU_Chalk_Tile"], P["KU_Chalk_Normal"]),
        height("KU_Chalk", k1, push(brush[..., 3]) - jitter * P["KU_Chalk_EdgeNoise"]) + (steep - 0.5) * P["KU_Chalk_SlopeBleed"])
    # --- KU_WetMud: the soil textures at their own size; hollows of the texture lie wet
    m1, m = two_scale("mud_d", P["KU_WetMud_Tile"], 3)
    wet = 1 - sstep(P["KU_WetMud_PoolMin"], P["KU_WetMud_PoolMax"], luma(m1) + (n_fine[..., 0] - 0.5) * 0.10)
    mc = desat(m[..., :3], P["KU_WetMud_Desat"]) * rgb("KU_WetMud_Tint") * lerp(np.ones_like(wet), P["KU_WetMud_Darken"], wet)[..., None]
    nm = normal("mud_n", P["KU_WetMud_Tile"], P["KU_WetMud_Normal"])
    nm[..., :2] *= (1 - 0.7 * wet)[..., None]
    out(mc, lerp(P["KU_WetMud_Rough"], P["KU_WetMud_PoolRough"], wet), nm, height("KU_WetMud", m1, push(brush[..., 0]) - jitter))
    # --- KU_Ash
    ac = desat(ash[..., :3], P["KU_Ash_Desat"]) * rgb("KU_Ash_Tint")
    pale = sstep(0.5, 0.8, n_fine[..., 1]) * P["KU_Ash_PaleAmount"]
    ac = lerp(ac, rgb("KU_Ash_PaleColor") * np.ones_like(ac), pale)
    ac = lerp(ac, luma(ac)[..., None] * rgb("KU_Ash_RadixiteTint"), sstep(0.45, 0.7, n_mid[..., 0]) * P["KU_Ash_Radixite"])
    out(ac, np.full(x.shape, P["KU_Ash_Rough"], F32), normal("burnt_n", P["KU_Ash_Tile"], P["KU_Ash_Normal"]),
        height("KU_Ash", ash1, push(brush[..., 2]) - jitter))
    # LB_HeightBlend, as MaterialExpressionLandscapeLayerBlend.cpp compiles it (layers not painted here are left out)
    present = w > 0.002
    m = np.clip(-1 + 2 * w + np.stack(heights, -1), 0.0001, 1.0) * present
    m = (m / m.sum(-1, keepdims=True)).astype(F32)
    c = sum(colours[i] * m[..., i:i + 1] for i in range(6))
    r = sum(roughs[i] * m[..., i] for i in range(6))
    nn = sum(normals[i] * m[..., i:i + 1] for i in range(6))
    # macro variation over everything
    tone = 1 + (n_large[..., 0] - 0.5) * 2 * P["KU_MacroValue"] + high * 0.04 + windward * P["KU_AspectValue"]
    hue = np.clip(0.5 + (n_large[..., 1] - 0.5) * 2.2 + windward * 0.25, 0, 1)
    c = c * tone[..., None] * lerp(rgb("KU_MacroCool")[None, None], rgb("KU_MacroWarm"), hue)
    return np.clip(c, 0, 1), np.clip(r, 0.05, 1), nn, m


def furrows(x, y, c, nn):
    """MF_RTS_LS_FieldFurrows for one field (its default maths, the instance's values)."""
    centre, half_l, half_w = PLOUGH_RECT
    a = math.radians(PATCH_YAW)
    u, v = (x - centre[0]) * math.cos(a) + (y - centre[1]) * math.sin(a), -(x - centre[0]) * math.sin(a) + (y - centre[1]) * math.cos(a)
    jitter = (tex("noise")(x / 3.7, y / 3.7, 0.02)[..., 0] - 0.5) * 0.8
    field = np.clip((np.minimum(half_l - np.abs(u), half_w - np.abs(v)) + jitter) / 0.4, 0, 1)
    ph = v * 2 * math.pi / KU.FURROW_SPACING_M
    ridge = np.cos(ph)
    soil = rgb("KU_FurrowSoil")
    bottom, top = sstep(0.2, 0.85, -ridge) * field, sstep(0.55, 1.0, ridge) * field
    c = lerp(c, soil * KU.MI_SCALARS["Furrow_SoilBrightness"] * np.ones_like(c), field * KU.MI_SCALARS["Furrow_SoilAmount"])
    c = lerp(c, desat(c, 0.3) * 0.75, bottom) * (1 + top * 0.08)[..., None]
    slope = -np.sin(ph) * 2 * math.pi / (KU.FURROW_SPACING_M * 100) * field * KU.MI_SCALARS["Furrow_Depth"] * -0.5
    nn = nn.copy()
    nn[..., 0] += slope * -math.sin(a)
    nn[..., 1] += slope * math.cos(a)
    return c, nn


# -------------------------------------------------------------------------------------------------------------- lighting

def direction(elevation, azimuth):
    e, a = math.radians(elevation), math.radians(azimuth)
    return np.array([math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)])


SUN = direction(17.0, 200.0)
SUN_COLOR = np.array([1.0, 0.72, 0.46], F32) * 7.0
SKY_COLOR = np.array([0.62, 0.72, 0.90], F32) * 1.05
EXPOSURE = 1.05


def light(c, r, nn, nv, lit, view):
    """Sun (Lambert + GGX) and a cool sky dome; tangent normals sit on the vertex normal (X/Y aligned, as landscape)."""
    n = nv + np.concatenate([nn[..., :2], np.zeros_like(nn[..., :1])], -1) / np.maximum(nn[..., 2:], 0.3)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    h = view + SUN
    h /= np.linalg.norm(h, axis=-1, keepdims=True)
    nl, nh, nv_ = (n @ SUN).clip(0, 1), (n * h).sum(-1).clip(0, 1), (n * view).sum(-1).clip(0.05, 1)
    vh = (view * h).sum(-1).clip(0, 1)
    a2 = np.maximum(r, 0.12) ** 4
    d = a2 / (np.pi * (nh ** 2 * (a2 - 1) + 1) ** 2)
    k = (r + 1) ** 2 / 8
    spec = d * (0.03 + 0.97 * (1 - vh) ** 5) / (4 * (nl * (1 - k) + k) * (nv_ * (1 - k) + k))
    sky = 0.55 + 0.45 * n[..., 2]
    fres = (0.03 + 0.97 * (1 - nv_) ** 5) * (1 - r) ** 2
    out = (c / np.pi + spec[..., None]) * (nl * lit)[..., None] * SUN_COLOR + (c / np.pi * sky[..., None] + 0.4 * fres[..., None]) * SKY_COLOR
    return out


def develop(v):
    v = v * EXPOSURE
    v = v * (1 + v / 9.0) / (1 + v)
    return Image.fromarray((linear_to_srgb(v * 1.25) * 255 + 0.5).astype(np.uint8))


def shade(patch, x, y, foot, view, flat=False):
    """In bands on a thread pool: numpy leaves the interpreter lock for most of this."""
    for key in KU.TEXTURES:
        tex(key)
    bands = np.array_split(np.arange(x.shape[0]), max(1, x.shape[0] // 60))
    with ThreadPoolExecutor(12) as pool:
        parts = list(pool.map(lambda b: shade_band(patch, x[b], y[b], foot[b], view[b], flat), bands))
    return tuple(np.concatenate(p) for p in zip(*parts)) if flat else np.concatenate(parts)


def shade_band(patch, x, y, foot, view, flat):
    z, nv = patch.at(patch.z, x, y), patch.at(patch.normal, x, y)
    nv = nv / np.linalg.norm(nv, axis=-1, keepdims=True)
    c, r, nn, m = material(x.astype(F32), y.astype(F32), z, nv, patch.at(patch.w, x, y), foot)
    c, nn = furrows(x, y, c, nn)
    if flat:
        return c, r, m
    out = light(c, r, nn, nv, patch.at(patch.lit, x, y), view)
    d = patch.at(patch.river, x, y)
    water = sstep(-0.05, 0.05, 3.6 - d + 0.5 * (tex("noise")(x / 14, y / 14, 0.02)[..., 0] - 0.5) * 2)
    return lerp(out, np.array([0.035, 0.042, 0.045]) * np.ones_like(out), water * 0.92)


def ortho(patch, x0, y0, size, px, flat=False):
    n = int(size / px)
    yy, xx = np.mgrid[0:n, 0:n].astype(float)
    view = np.broadcast_to(direction(55, 270), (n, n, 3))
    return shade(patch, x0 + (xx + 0.5) * px, y0 + (yy + 0.5) * px, np.full((n, n), px), view, flat)


def perspective(patch, eye, yaw, pitch, fov=50.0, size=(1600, 900)):
    """Ray-marches the 1 m heightfield; eye z is above the ground. Rays that leave the patch show the sky."""
    w, h = size
    eye = np.array([eye[0], eye[1], float(patch.at(patch.z, np.array([eye[0]], float), np.array([eye[1]], float))[0]) + eye[2]])
    f = direction(pitch, yaw)
    right = np.cross(f, [0, 0, 1.0])
    right /= np.linalg.norm(right)
    # the synthetic patch has Unreal's handedness (y grows to the right of x), so "right" is flipped
    right = -right
    up = np.cross(right, f) if np.cross(right, f)[2] > 0 else np.cross(f, right)
    t = math.tan(math.radians(fov / 2))
    sx, sy = np.meshgrid((np.arange(w) + 0.5) / w * 2 - 1, 1 - (np.arange(h) + 0.5) / h * 2)
    ray = f + (sx * t)[..., None] * right + (sy * t * h / w)[..., None] * up
    ray /= np.linalg.norm(ray, axis=-1, keepdims=True)
    dist, hit = np.full((h, w), 1.0), np.zeros((h, w), bool)
    for _ in range(160):
        p = eye + ray * dist[..., None]
        gap = p[..., 2] - patch.at(patch.z, p[..., 0], p[..., 1])
        hit |= gap < 0.02
        gone = ~hit & ((np.abs(p[..., :2] - SIZE / 2) > SIZE).any(-1) | ((ray[..., 2] > 0) & (p[..., 2] > 18)))
        dist = np.where(hit | gone, dist, dist + np.maximum(gap * 0.7, 0.02 + 0.003 * dist))
        if (hit | gone).all():
            break
    p = eye + ray * dist[..., None]
    inside = hit & (p[..., 0] > 0) & (p[..., 0] < SIZE) & (p[..., 1] > 0) & (p[..., 1] < SIZE)
    nv = patch.at(patch.normal, p[..., 0], p[..., 1])
    graze = np.maximum(-(ray * nv).sum(-1), 0.06)
    foot = dist * 2 * t / w / np.sqrt(graze)
    img = shade(patch, p[..., 0], p[..., 1], foot, -ray)
    haze = 1 - np.exp(-dist / 900)
    img = lerp(img, np.array([0.34, 0.30, 0.27]) * np.ones_like(img), haze)
    img[~inside] = np.array([0.30, 0.27, 0.25])
    return img


def halve(img):
    return np.asarray(img).reshape(img.size[1] // 2, 2, img.size[0] // 2, 2, 3).mean((1, 3)).astype(np.uint8)


def render(tag="r1"):
    patch = Patch()
    whole = develop(ortho(patch, 0, 0, SIZE, 0.1))
    Image.fromarray(halve(whole)).save("%s/%s_patch_200m.png" % (OUT, tag))
    develop(ortho(patch, 62, 40, 60, 0.05)).save("%s/%s_crop_60m.png" % (OUT, tag))
    c, r, m = ortho(patch, 0, 0, SIZE, 0.2, flat=True)
    Image.fromarray((linear_to_srgb(c) * 255).astype(np.uint8)).save("%s/%s_basecolor.png" % (OUT, tag))
    print("mean linear base colour", c.mean((0, 1)).round(3), "layers' own mean luma:",
          {n: round(float((luma(c) * (m[..., i] > 0.9)).sum() / max((m[..., i] > 0.9).sum(), 1)), 3) for i, n in enumerate(KU.LAYERS)})
    develop(perspective(patch, (92, 6, 70), 78, -50, 60)).save("%s/%s_rts_70m.png" % (OUT, tag))
    develop(perspective(patch, (60, 96, 45), 40, -48, 60)).save("%s/%s_rts_45m.png" % (OUT, tag))
    develop(perspective(patch, (30, 118, 34), 95, -52, 60)).save("%s/%s_rts_field.png" % (OUT, tag))
    develop(perspective(patch, (64, 26, 7), 52, -4, 60)).save("%s/%s_low.png" % (OUT, tag))


def sweep():
    """The same 40 m of chernozem track, chalk and thatch with the edge jitter scaled 0.25 / 0.6 / 1 / 1.6."""
    patch, base = Patch(), (P["KU_EdgeNoiseMid"], P["KU_EdgeNoiseFine"])
    strip = []
    for k in (0.25, 0.6, 1.0, 1.6):
        P["KU_EdgeNoiseMid"], P["KU_EdgeNoiseFine"] = base[0] * k, base[1] * k
        strip.append(np.asarray(develop(ortho(patch, 78, 80, 40, 0.05))))
    P["KU_EdgeNoiseMid"], P["KU_EdgeNoiseFine"] = base
    Image.fromarray(np.concatenate([np.concatenate(strip[:2], 1), np.concatenate(strip[2:], 1)], 0)).save(OUT + "/sweep_edges.png")


if __name__ == "__main__":
    job = sys.argv[1] if len(sys.argv) > 1 else "render"
    if job == "textures":
        make_stubble()
        make_brush()
    elif job == "sweep":
        sweep()
    else:
        render(sys.argv[2] if len(sys.argv) > 2 else "r1")
