"""T_VEL_Decoy_Metal (2048, 2 mm/px, lanes that tile in u) and T_VEL_Decoy_Char (2048 x 2048, 2 mm/px: burnt timber, burnt felt rags, ash)."""
import sys
from texlib import *

W, MM = 2048, 2.0
METAL = {"tin": (0, 768), "barrel": (768, 440), "sheet": (1208, 328), "lids": (1536, 256), "rail": (1792, 128), "rope": (1920, 48), "wire": (1968, 32), "bulb": (2000, 48)}
CHAR = {"beam0": (0, 128), "beam1": (128, 128), "board0": (256, 84), "board1": (340, 84), "board2": (424, 88), "pole": (512, 256), "rag": (768, 512), "ash": (1280, 768)}


def rusty(s, seed, amount, base, rough=0.36, sx=1.0, sy=1.0, mask=1.0):
    """Bare sheet metal going to rust: bright, tarnished, orange, brown, scaled."""
    a = s.noise(seed, 2.0, sx=sx, sy=sy) + 0.35 * s.noise(seed + 1, 0.9)
    b = s.noise(seed + 2, 1.3)
    s.lay(np.ones(s.shape, np.float32) * mask, np.asarray(base) * (1 + 0.06 * b + 0.05 * s.noise(seed + 3, 2.5))[..., None], None, None)
    s.m = s.m * (1 - mask) + 0.96 * mask
    s.r = s.r * (1 - mask) + (rough + 0.06 * b) * mask
    t = 1.7 - 2.2 * amount
    first = ramp(a, t - 0.55, t + 0.1) * mask
    deep = ramp(a + 0.3 * b, t + 0.25, t + 1.0) * mask
    s.lay(first * 0.85, rgb(0.385, 0.215, 0.115) * (1 + 0.16 * b)[..., None], 0.80, 0.12, up=0.15)
    s.lay(deep * 0.9, rgb(0.215, 0.115, 0.075) * (1 + 0.20 * b)[..., None], 0.92, 0.0, up=0.45)
    s.h += deep * 0.35 * b
    return first


def paint_over(s, seed, colour, left, rough=0.55, mask=1.0):
    n = s.noise(seed, 1.7) + 0.3 * s.noise(seed + 1, 0.7)
    t = -1.6 + 3.2 * left
    cover = (1 - ramp(n, t - 0.05, t + 0.10)) * mask
    s.lay(cover, np.asarray(colour) * (1 + 0.06 * s.noise(seed + 2, 2.3) + 0.03 * s.noise(seed + 3, 0.8))[..., None], rough, 0.0, up=0.35)
    lip = np.clip(cover - blur(cover, 2.5), 0, 1)
    s.h += lip * 0.7
    halo = np.clip(blur(1 - cover, 5) * cover, 0, 1)
    s.c = mix(s.c, rgb(0.33, 0.175, 0.10), halo * 0.8 * mask)
    return cover


def tin(h):
    """Corrugated sheets, four of 1.02 m side by side: galvanised, rusty, red lead, tarred."""
    s = Sheet(h, W, MM)
    y, x = np.mgrid[0:h, 0:W].astype(np.float32)
    zones = [((x >= 512 * i) & (x < 512 * (i + 1))).astype(np.float32) for i in range(4)]
    for i, (amount, base) in enumerate(((0.35, rgb(0.55, 0.565, 0.575)), (1.05, rgb(0.44, 0.42, 0.40)), (0.6, rgb(0.46, 0.45, 0.43)), (0.55, rgb(0.45, 0.45, 0.45)))):
        rusty(s, 500 + 10 * i, amount, base, 0.34, sx=1.4, sy=0.45, mask=zones[i])
    paint_over(s, 545, rgb(0.43, 0.175, 0.115), 0.72, 0.62, zones[2])
    tar = zones[3] * (1 - ramp(s.noise(550, 2.0, sx=2, sy=0.35), 0.5, 1.2))
    s.lay(tar * 0.95, rgb(0.075, 0.068, 0.062), 0.38, 0.0, up=0.6)
    spangle = s.noise(552, 1.0, lo=60, hi=260)
    s.c *= (1 + 0.05 * spangle * zones[0])[..., None]
    corr = np.cos(x * 2 * np.pi / 32)
    s.h += 7.5 * corr
    drip = ramp(s.noise(553, 1.2, sx=3, sy=0.05), 1.0, 2.2) * ramp(-corr, -0.2, 0.8)
    s.lay(drip * 0.6, rgb(0.27, 0.15, 0.09), 0.88, 0.05)
    for i in range(4):                                                      # sheet edge laps over the next one
        d = x - 512 * i
        s.h += 2.5 * (1 - ramp(d, 24, 40)) * (d >= 0)
        s.c = mix(s.c, rgb(0.13, 0.085, 0.06), np.exp(-((d - 40) / 5) ** 2) * 0.6)
    for yy in (46, h // 2, h - 46):                                        # nails on the crests, washers, rust runs
        for k in range(0, 64, 4):
            cx, cy = k * 32, yy
            d = np.hypot((x - cx + W / 2) % W - W / 2, y - cy)
            w = 1 - ramp(d, 6, 7.5)
            s.lay(w, rgb(0.40, 0.39, 0.38), 0.45, 0.9, up=1.6)
            s.lay((1 - ramp(d, 2, 3)), None, None, None, up=1.8)
            run = np.exp(-(((x - cx + W / 2) % W - W / 2) / 6) ** 2) * np.exp(-np.maximum(y - cy, 0) / 70) * (y > cy + 5)
            s.lay(run * 0.75, rgb(0.29, 0.15, 0.08), 0.9, 0.0)
    bent = s.noise(556, 3, sx=0.7, sy=0.7)
    s.h += 9 * bent
    edge = ramp(np.minimum(y, h - 1 - y), 0, 9 + 5 * s.noise(557, 2))
    s.lay(1 - edge, rgb(0.185, 0.10, 0.065), 0.92, 0.0)
    return s


def barrel(h):
    """Three shells of 200 l drums (683 px round each): tarred, rust, field grey; hoops, seam, chime."""
    s = Sheet(h, W, MM)
    y, x = np.mgrid[0:h, 0:W].astype(np.float32)
    third = W / 3
    z = [((x >= third * i) & (x < third * (i + 1))).astype(np.float32) for i in range(3)]
    for i, a in enumerate((0.75, 1.15, 0.6)):
        rusty(s, 600 + 10 * i, a, rgb(0.43, 0.42, 0.41), 0.40, mask=z[i])
    tar = z[0] * (1 - ramp(s.noise(640, 1.9, sx=2.2, sy=0.4), 0.7, 1.3))
    s.lay(tar * 0.96, rgb(0.080, 0.072, 0.066), 0.36, 0.0, up=0.8)
    s.h += tar * 0.6 * s.noise(641, 1.4, sx=3, sy=0.15)
    paint_over(s, 645, rgb(0.27, 0.285, 0.235), 0.70, 0.55, z[2])
    paint_over(s, 649, rgb(0.42, 0.19, 0.10), 0.22, 0.7, z[1])
    for yy, a, w in ((h * 0.33, 11, 11), (h * 0.67, 11, 11), (6, 9, 8), (h - 7, 9, 8)):
        g = np.exp(-((y - yy) / w) ** 2)
        s.h += a * g
        rub = np.exp(-((y - yy) / 4.5) ** 2) * ramp(s.noise(int(650 + yy), 1.6), -0.3, 0.7)
        s.lay(rub * 0.85, rgb(0.46, 0.44, 0.42), 0.36, 0.95)
        dirt = np.exp(-((y - yy - w - 5) / 6) ** 2) * 0.55
        s.lay(dirt, rgb(0.17, 0.115, 0.08), 0.92, 0)
    for i in range(3):
        d = x - (third * i + 60)
        s.h += 2.2 * np.exp(-(d / 4) ** 2)
    s.h += 8 * np.minimum(s.noise(655, 2.8, sx=0.8), 0.4)                   # dents
    low = ramp(y, h * 0.72, h)
    s.lay(low * ramp(s.noise(656, 2), -0.6, 1.0) * 0.6, rgb(0.24, 0.185, 0.135), 0.95, 0)
    return s


def sheet(h):
    """Flat tin: old drums cut open and beaten flat, riveted; stove-pipe seams."""
    s = Sheet(h, W, MM)
    y, x = np.mgrid[0:h, 0:W].astype(np.float32)
    edges = [0, 380, 700, 1090, 1430, 1760, 2048]
    for i in range(6):
        m = ((x >= edges[i]) & (x < edges[i + 1])).astype(np.float32)
        rusty(s, 700 + 10 * i, (0.45, 1.05, 0.6, 0.9, 0.4, 0.75)[i], (rgb(0.53, 0.53, 0.525), rgb(0.42, 0.41, 0.40))[i % 2], 0.36, mask=m)
        if i in (2, 4):
            paint_over(s, 760 + i, (rgb(0.24, 0.27, 0.225), 0, rgb(0.50, 0.455, 0.34))[i - 2 if i == 2 else 2], 0.6, 0.6, m)
        d = x - edges[i]
        s.h += 2.5 * (1 - ramp(d, 14, 18)) * (d >= 0)
        s.lay(np.exp(-((d - 21) / 4) ** 2) * 0.7, rgb(0.13, 0.085, 0.06), 0.9, 0)
        for k in range(8):
            r = np.hypot(d - 8, y - (k + 0.5) * h / 8)
            s.lay(1 - ramp(r, 3.6, 4.6), rgb(0.45, 0.43, 0.41), 0.4, 0.9, up=2.2)
    s.h += 5 * s.noise(770, 2.4)
    for yy in (h * 0.31, h * 0.66):
        s.h += 5 * np.exp(-((y - yy) / 9) ** 2) * ramp(s.noise(771, 2.6), -0.8, 0.4)
    return s


def lids(h):
    s = Sheet(h, W, MM)
    for i in range(8):
        q = Sheet(h, h, MM)
        y, x = np.mgrid[0:h, 0:h].astype(np.float32) - h / 2 + 0.5
        rusty(q, 800 + 10 * i, (0.6, 1.1, 0.8, 0.5, 1.0, 0.7, 0.9, 1.2)[i], rgb(0.44, 0.43, 0.42), 0.4)
        d = np.hypot(x, y) / (h / 2)
        if i % 3 == 0:
            q.lay(1 - ramp(q.noise(880 + i, 2), 0.5, 1.2), rgb(0.08, 0.072, 0.066), 0.38, 0, up=0.6)
        if i % 3 == 2:
            paint_over(q, 885 + i, rgb(0.27, 0.285, 0.235), 0.6)
        q.h += 9 * ramp(d, 0.86, 0.93) - 2 * np.exp(-((d - 0.6) / 0.03) ** 2)
        for bx, by, r in ((0.45, 0.2, 17), (-0.4, -0.35, 9)):
            e = np.hypot(x - bx * h / 2, y - by * h / 2)
            q.lay(1 - ramp(e, r - 1, r + 1), rgb(0.40, 0.38, 0.36), 0.4, 0.9, up=5)
        puddle = ramp(q.noise(890 + i, 2.6) - 1.5 * (d > 0.86), 0.4, 0.9)
        q.lay(puddle * 0.7, rgb(0.17, 0.12, 0.085), 0.95, 0)
        s.put(q, 0, i * h)
    return s


def rail(h):
    """0-40 polished head, 40-88 web and foot in rust, 88-128 fish plates and spikes."""
    s = Sheet(h, W, MM)
    y, x = np.mgrid[0:h, 0:W].astype(np.float32)
    rusty(s, 900, 1.25, rgb(0.42, 0.40, 0.38), 0.5)
    head = 1 - ramp(np.abs(y - 20) + 2.5 * s.noise(910, 2, sx=0.1), 11, 17)
    s.lay(head, rgb(0.60, 0.59, 0.575) * (1 + 0.07 * s.noise(911, 1, sx=0.03, sy=3))[..., None], 0.24, 1.0, up=0.6)
    s.h += 4 * np.exp(-((y - 46) / 5) ** 2) - 5 * np.exp(-((y - 60) / 10) ** 2)
    for k in range(8):
        for dx in (-26, 0, 26):
            r = np.hypot(x - (128 + 256 * k + dx), y - 106)
            s.lay(1 - ramp(r, 5.5, 7), rgb(0.36, 0.29, 0.24), 0.55, 0.6, up=4)
    grease = ramp(s.noise(913, 1.8, sx=0.5), 1.0, 1.8) * (y > 36)
    s.lay(grease * 0.8, rgb(0.06, 0.052, 0.046), 0.35, 0)
    return s


def rope(h, metal):
    s = Sheet(h, W, MM)
    y, x = np.mgrid[0:h, 0:W].astype(np.float32)
    lay = (x / (34 if not metal else 16) + y / h * 1.0) * 3
    f = np.abs((lay % 1) - 0.5) * 2
    s.h = (1 - f ** 2) * (6 if not metal else 3)
    if metal:
        rusty(s, 930, 0.75, rgb(0.44, 0.43, 0.42), 0.45)
        s.h += (1 - f ** 2) * 3
    else:
        s.c = mix(rgb(0.50, 0.42, 0.295) * np.ones((h, W, 1)), rgb(0.17, 0.13, 0.09), ramp(f, 0.55, 1.0) * 0.85).astype(np.float32)
        s.c *= (1 + 0.12 * s.noise(931, 0.8, sx=0.3) + 0.12 * s.noise(932, 2.5))[..., None]
        s.lay(ramp(s.noise(933, 2.4), 0.8, 1.6) * 0.75, rgb(0.13, 0.105, 0.08), 0.7)
        s.r[:] = np.maximum(s.r, 0.7)
    return s


def bulb(h):
    """u 0-0.5: painted glass (glows), 0.5-1: porcelain and black tin shade."""
    s = Sheet(h, W, MM)
    y, x = np.mgrid[0:h, 0:W].astype(np.float32)
    glass = (x < W / 2)
    n = s.noise(940, 1.8)
    s.c[:] = np.where(glass[..., None], rgb(0.80, 0.56, 0.26), rgb(0.64, 0.62, 0.57)) * (1 + 0.10 * n)[..., None]
    s.r[:] = np.where(glass, 0.18, 0.30)
    s.lay(ramp(n, 0.9, 1.7) * 0.7, rgb(0.13, 0.095, 0.07), 0.8)
    tinz = (x > W * 0.75).astype(np.float32)
    rusty(s, 945, 0.8, rgb(0.42, 0.41, 0.40), 0.4, mask=tinz)
    s.g = np.where(glass, 0.85 + 0.12 * n, 0).astype(np.float32)
    return s


def metal():
    s = Sheet(W, W, MM)
    for name, f in (("tin", tin), ("barrel", barrel), ("sheet", sheet), ("lids", lids), ("rail", rail), ("rope", lambda h: rope(h, False)), ("wire", lambda h: rope(h, True)), ("bulb", bulb)):
        s.put(f(METAL[name][1]), METAL[name][0])
    s.g = np.clip(s.g, 0, 1)
    s.finish("T_VEL_Decoy_Metal", relief=1.0, ao_mm=4, size_orm=1024)


# ------------------------------------------------------------------ burnt
def cells(h, seed, kx, ky):
    """Alligator char: distance to the cracks between small cushions, long across the grain."""
    rng = np.random.default_rng(seed)
    nx, ny = int(W / kx), max(1, int(h / ky))
    px = (np.arange(nx)[None, :] + rng.uniform(0.12, 0.88, (ny, nx)) + 0.5 * (np.arange(ny)[:, None] % 2)) * W / nx
    py = (np.arange(ny)[:, None] + rng.uniform(0.15, 0.85, (ny, nx))) * h / ny
    y, x = np.mgrid[0:h, 0:W].astype(np.float32)
    x = x + 5 * noise((h, W), seed + 1, 2)
    y = y + 3 * noise((h, W), seed + 2, 2)
    d1, d2 = np.full((h, W), 1e9, np.float32), np.full((h, W), 1e9, np.float32)
    ci, cj = np.floor(x / W * nx).astype(int), np.floor(y / h * ny).astype(int)
    for dj in (-1, 0, 1):
        for di in (-2, -1, 0, 1, 2):
            j, i = (cj + dj) % ny, (ci + di) % nx
            dx = (x - px[j, i] + W / 2) % W - W / 2
            dy = (y - py[j, i] + h / 2) % h - h / 2
            d = np.hypot(dx / kx, dy / ky)
            d2 = np.where(d < d1, d1, np.minimum(d2, d))
            d1 = np.minimum(d1, d)
    return d2 - d1


def charred(h, seed, kx=34, ky=26, brown=0.35):
    s = Sheet(h, W, MM)
    e = cells(h, seed, kx, ky)
    crack = 1 - ramp(e, 0.03, 0.22)
    n, big = s.noise(seed + 3, 1.2), s.noise(seed + 4, 2.4, sx=0.4)
    s.c[:] = rgb(0.088, 0.082, 0.080)
    s.c *= (1 + 0.25 * n)[..., None]
    s.r[:] = 0.62 + 0.08 * n                                                     # char has a silky shine on its cushions
    s.h += 5.5 * ramp(e, 0.03, 0.5) + 0.3 * n
    s.lay(crack, rgb(0.030, 0.027, 0.026), 0.95)
    ashy = ramp(big + 0.45 * n, 0.35, 1.5) * ramp(e, 0.04, 0.25)
    s.lay(ashy * 0.82, rgb(0.42, 0.405, 0.385) * (1 + 0.12 * n)[..., None], 0.97)
    wood = ramp(s.noise(seed + 5, 2.4, sx=0.3), 1.75 - 2 * brown, 2.3 - 2 * brown)
    late, _k, _f = __import__("tex_timber").grain(h, seed + 6, 3)
    s.lay(wood * 0.9, mix(rgb(0.30, 0.205, 0.135) * np.ones((h, W, 1), np.float32), rgb(0.13, 0.08, 0.052), late), 0.85, up=-1.5)
    rust = ramp(s.noise(seed + 7, 1.5), 2.0, 2.5)                                 # nails and wire burnt into it
    s.lay(rust, rgb(0.33, 0.165, 0.085), 0.92, 0.0, up=0.6)
    s.g = (crack * ramp(s.noise(seed + 8, 2.2, sx=0.5), -0.3, 1.1)).astype(np.float32)
    y = np.arange(h, dtype=np.float32)[:, None]
    s.h -= 6 * (1 - ramp(np.minimum(y, h - 1 - y) + 3 * s.noise(seed + 9, 1.8, sx=0.5), 0, 9))
    return s


def rag(h):
    """What is left of felt and canvas: curled, holed, edges glowing. Alpha = shape."""
    s = Sheet(h, W, MM)
    y = np.arange(h, dtype=np.float32)[:, None] * np.ones((1, W), np.float32)
    a, n = s.noise(1000, 2.0), s.noise(1001, 0.9)
    body = a + 0.35 * n - 2.6 * ramp(y / h, 0.35, 1.05) - 3 * (1 - ramp(y, 0, 5)) * 0
    s.a = ramp(body, -1.32, -1.26)
    near = np.exp(-np.maximum(body + 1.26, 0) / 0.22)
    s.c[:] = rgb(0.165, 0.15, 0.138)
    s.c *= (1 + 0.14 * n + 0.18 * s.noise(1002, 2.4))[..., None]
    left = ramp(s.noise(1003, 2.4) - 1.2 * near, 0.5, 1.2)
    s.lay(left * 0.9, rgb(0.42, 0.355, 0.265) * (1 + 0.1 * n)[..., None], 0.94)
    s.lay(near * 0.92, rgb(0.045, 0.04, 0.038), 0.85, up=1.4)
    s.lay(np.exp(-np.abs(body + 0.85) / 0.10) * 0.6, rgb(0.44, 0.42, 0.40), 0.97)
    s.h += 9 * s.noise(1004, 2.6, sx=1.2, sy=0.5, hi=60) + 0.5 * n
    s.g = near * ramp(n + s.noise(1005, 2.2), 0.2, 1.4)
    return s


def ash(h):
    s = Sheet(h, W, MM)
    n, g, big = s.noise(1100, 0.7), s.noise(1101, 1.4), s.noise(1102, 2.5)
    s.c[:] = rgb(0.255, 0.24, 0.225)
    s.c *= (1 + 0.16 * n + 0.12 * big)[..., None]
    s.r[:] = 0.97
    s.h += 1.2 * n + 3 * g + 6 * big
    s.lay(ramp(big, 0.3, 1.4) * 0.8, rgb(0.52, 0.50, 0.475), 0.98, up=1)
    s.lay(ramp(-big + 0.4 * g, 0.7, 1.6) * 0.85, rgb(0.095, 0.085, 0.078), 0.95)
    s.lay(ramp(s.noise(1103, 2.2), 0.9, 1.9) * 0.6, rgb(0.34, 0.215, 0.14), 0.95)
    lump = ramp(s.noise(1104, 1.2, lo=14, hi=120), 1.3, 1.7)
    s.lay(lump, rgb(0.055, 0.050, 0.047), 0.6, up=8)
    s.lay(lump * ramp(g, 0.2, 1.4) * 0.6, rgb(0.43, 0.415, 0.40), 0.96)
    rng = np.random.default_rng(1105)
    y, x = np.mgrid[0:h, 0:W].astype(np.float32)
    for _ in range(90):                                                          # nails that fell out of the boards
        cx, cy, t, l = rng.uniform(20, W - 20), rng.uniform(20, h - 20), rng.uniform(0, np.pi), rng.uniform(16, 34)
        x0, x1, y0, y1 = int(max(cx - 24, 0)), int(cx + 24), int(max(cy - 24, 0)), int(cy + 24)
        dx, dy = x[y0:y1, x0:x1] - cx, y[y0:y1, x0:x1] - cy
        u, v = dx * np.cos(t) + dy * np.sin(t), -dx * np.sin(t) + dy * np.cos(t)
        m = (1 - ramp(np.abs(v), 1.3, 2.3)) * (1 - ramp(np.abs(u), l / 2 - 1, l / 2))
        sl = np.s_[y0:y1, x0:x1]
        s.c[sl] = mix(s.c[sl], rgb(0.34, 0.185, 0.10), m)
        s.h[sl] += 2.5 * m
    s.g = (ramp(s.noise(1106, 1.6), 1.7, 2.4) * lump).astype(np.float32)
    return s


def char():
    s = Sheet(W, W, MM)
    for i, (name, (y, h)) in enumerate(CHAR.items()):
        p = rag(h) if name == "rag" else ash(h) if name == "ash" else charred(h, 1200 + 20 * i, *((46, 38, 0.2) if name == "pole" else (30, 24, (0.1, 0.45, 0.25, 0.55, 0.1)[i % 5])))
        s.put(p, y)
    s.finish("T_VEL_Decoy_Char", relief=1.0, ao_mm=3, size_orm=1024, alpha=True)


if __name__ == "__main__":
    for f in (sys.argv[1:] or ("metal", "char")):
        globals()[f]()
        lit("T_VEL_Decoy_" + f.capitalize(), "V:/RR_Velbert/decoy/pics/tex_%s.jpg" % f, scale=0.5)
