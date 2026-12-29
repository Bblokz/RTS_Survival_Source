"""What the generated ground files already tell before a build, with the critic's measures.   VELBERT_GEN_OUT=<folder> python precheck.py
1 repeat of the ravine beds (goal below 0.12), 2 straight lines at the north border (none longer than 10 m), 3 road against ground, 4 a worn track from every ramp top to the yard of its lie, 5 plants."""
import json, math, os, sys
import cv2
import numpy as np
from scipy import ndimage as nd
import ground_preview as gp
import vel_terrain_gen as tg
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "bridges"))
import brg_plan as BRG
OUT = tg.OUT + "/"
lum = lambda a: a @ np.array([.2126, .7152, .0722])
N = ("VelBurnt", "VelGrass", "VelHeath", "VelField", "VelSlag", "VelGravel", "VelRoad", "VelSlate")
W = {n: np.fromfile(OUT + "Ger_Velbert_layer_%s.raw" % n, np.uint8).reshape(1009, 1009).T[::-1] / 255.0 for n in N}          # rows north to south, columns west to east
Z = np.load(OUT + "height.npy")
row, col = (lambda x: (50400.0 - x) / 100.0), (lambda y: (y + 50400.0) / 100.0)
picture = lambda x, y, wide: 255.0 * np.asarray(gp.view(x, y, wide), float)


def repeat(L):
    d = L - nd.gaussian_filter(L, 40)
    w = np.outer(np.hanning(d.shape[0]), np.hanning(d.shape[1])); d = (d - d.mean()) * w
    size = [2 * s for s in d.shape]
    A, C = np.real(np.fft.ifft2(np.abs(np.fft.fft2(d, s=size)) ** 2)), np.real(np.fft.ifft2(np.abs(np.fft.fft2(w, s=size)) ** 2))
    A = np.fft.fftshift(A / np.maximum(C, C[0, 0] * .05)); A /= A.max()
    cy, cx = np.array(A.shape) // 2; R = min(cy, cx) // 2
    win = A[cy - R:cy + R + 1, cx - R:cx + R + 1]; yy, xx = np.mgrid[-R:R + 1, -R:R + 1]; r = np.hypot(yy, xx)
    peak = np.where((r > 12) & (win == nd.maximum_filter(win, 9)), win, -1); i = np.unravel_index(peak.argmax(), peak.shape)
    return peak[i], r[i]


def straight(points, off=0.35):
    """Longest piece (m) of a line that leaves its chord by less than off metres."""
    best, i, P = (0.0, None), 0, np.asarray(points, float)
    j = 2
    while j < len(P):
        a, b = P[i], P[j]
        n = np.hypot(*(b - a))
        q = P[i:j + 1] - a
        far = np.abs(q[:, 0] * (b - a)[1] - q[:, 1] * (b - a)[0]).max() / max(n, 1e-9)
        if far <= off:
            best = max(best, (n, (a, b)), key=lambda t: t[0]); j += 1
        else:
            i += 1; j = max(j, i + 2)
    return best


def edges(field, level, box):
    """Contour lines of field at level inside box (x0, x1, y0, y1 in cm), in metres, eight points per metre."""
    r0, r1, c0, c1 = int(row(box[1])), int(row(box[0])), int(col(box[2])), int(col(box[3]))
    k = 8
    big = cv2.resize(field[r0:r1, c0:c1].astype(np.float32), None, fx=k, fy=k, interpolation=cv2.INTER_LINEAR)
    found, _ = cv2.findContours((big > level).astype(np.uint8), cv2.RETR_LIST, cv2.CHAIN_APPROX_NONE)
    for c in found:
        p = c[:, 0, :].astype(float)
        inside = (p[:, 0] > 2) & (p[:, 1] > 2) & (p[:, 0] < big.shape[1] - 3) & (p[:, 1] < big.shape[0] - 3)
        for piece in np.split(np.arange(len(p)), np.nonzero(~inside)[0]):
            piece = piece[inside[piece]]
            if len(piece) > 40:
                yield p[piece][::4] / k, (r0, c0)


print("1 ravine beds, camera straight above, 24 m wide")
layout = json.load(open(OUT + "Ger_Velbert_layout.json"))
for rid in ("ravine1", "ravine2"):
    line = next(r for r in layout["regions"] if r["id"] == rid)["raw"]["line"]
    for k in (12, 20, 28, 36):
        x, y = line[k]
        a = picture(x, y, 24.0); v, r = repeat(lum(a)[150:750, 350:1250])
        print("  %s (%6d,%6d)  best repeat %.2f at %3.0f px%s   brightness %.0f" % (rid, x, y, v, r, "" if v < 0.12 else "  OVER", lum(a).mean()))
print("2 longest straight piece of an edge, x 27000 .. 36000")
for name, y0, y1 in (("(30000,0)", -6000, 6000), ("(30000,20000)", 14000, 26000), ("rest of the north border", -37000, -6000), ("rest, east", 26000, 37000)):
    for what, field, level in [("height -300", Z, -300.0), ("height +300", Z, 300.0)] + [(n, W[n], 0.4) for n in ("VelGravel", "VelSlate", "VelGrass", "VelHeath", "VelBurnt", "VelRoad", "VelSlag")]:
        got = [(straight(p), at) for p, at in edges(field, level, (27000, 36000, y0, y1))]
        if got:
            (n, ends), (r0, c0) = max(got, key=lambda g: g[0][0])
            if n > 7.0:
                a, b = [(50400 - 100 * (r0 + q[1]), 100 * (c0 + q[0]) - 50400) for q in ends]
                print("  %-26s %-12s %4.1f m%s  (%.0f,%.0f) - (%.0f,%.0f)" % (name, what, n, "" if n <= 10 else "  OVER", *a, *b))
print("3 road against the ground beside it (12 m), straight above, 52 m wide")
for pid in ("high_road", "north_road"):
    p = np.array(layout["roads"][pid]["points"]); ok = (np.abs(p[:, 0]) < 28000) & (np.abs(p[:, 1]) < 35500); p = p[ok]
    for k in np.linspace(4, len(p) - 5, 7).astype(int):
        L = nd.gaussian_filter(lum(picture(p[k][0], p[k][1], 52.0)), 3); s = 1600 / 5200.0
        u = p[min(k + 2, len(p) - 1)] - p[k - 2]; u = u / np.hypot(*u)
        X, Y = np.meshgrid((450 - np.arange(900)) / s, (np.arange(1600) - 800) / s, indexing="ij")
        d, t = np.abs(X * -u[1] + Y * u[0]), np.abs(X * u[0] + Y * u[1])
        near = t < 700
        crown, lane, side = L[near & (d < 60)].mean(), L[near & (d > 120) & (d < 200)].mean(), L[near & (d > 900) & (d < 1400)].mean()
        road = L[near & (d < 330)].mean()
        print("  %-10s (%6.0f,%6.0f) road %3.0f  ground %3.0f  step %+4.0f   crown over lane %+4.0f" % (pid, *p[k], road, side, road - side, crown - lane))
print("4 worn tracks from the ramp tops: share of hard ground (road, gravel, slag) on the line, and 8 m beside it")
hard = W["VelRoad"] + W["VelGravel"] + W["VelSlag"]
for name in BRG.RAMPS:
    p = np.array([BRG.at(name, BRG.frame(name)[2] / 2.0)] + [list(q) for q in tg.RAMP_WAYS[name]], float)
    q = np.concatenate([a + (b - a) * np.linspace(0, 1, 40)[:, None] for a, b in zip(p[:-1], p[1:])])
    u = np.gradient(q, axis=0); u /= np.maximum(np.hypot(*u.T), 1)[:, None]
    get = lambda o: nd.map_coordinates(hard, [row(q[:, 0] - u[:, 1] * o), col(q[:, 1] + u[:, 0] * o)], order=1)
    print("  %s  %3.0f m  on it %.2f  beside %.2f / %.2f" % (name, np.hypot(*np.diff(q, axis=0).T).sum() / 100, get(0).mean(), get(800).mean(), get(-800).mean()))
D = json.load(open(OUT + "dress.json")) if os.path.exists(OUT + "dress.json") else None
if D:
    P = np.array([[e[1], e[2]] for e in D["plants"]], float)
    c = json.load(open("V:/RR_Velbert/heath/round3.json"))["growth"]
    print("5 plants %d; within 15 m of heath's 34 places: %s" % (len(P), [int((np.hypot(P[:, 0] - x, P[:, 1] - y) < 1500).sum()) for x, y in c]))
