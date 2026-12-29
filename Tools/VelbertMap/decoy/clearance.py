"""Track clearance of the finished meshes: nothing within 1.2 m of the centre line below 3.4 m over the rail, the derail place free (5 m outside, 20 m along)."""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import decoy_layout as DL
import lie_kit as LK
import decoy_kit as D
bad = 0
for lie in (1, 2, 3):
    s = DL.S[lie]
    rn, re = DL.RING_N * s / 100, DL.RING_E * s / 100
    t = np.linspace(0, 2 * math.pi, 7200, endpoint=False)
    ring = np.c_[re * np.cos(t), -rn * np.sin(t)]                              # east, north
    tan35 = math.radians(35)
    items = dict(LK.parts(lie))
    for n in range(1, 5):
        p = DL.plot(lie, n)["local"]
        for st in ("Plot", "Stand", "Burnt"):
            items["Dummy_%d%d_%s" % (lie, n, st)] = (D.dummy(lie, n).build(st), (p[1] / 100, p[0] / 100))
    i0 = int(np.argmin(np.hypot(*(ring - np.array([re * math.cos(tan35), -rn * math.sin(tan35)])).T)))
    for name, (k, at) in items.items():
        if name.startswith(("Track", "Ground", "Trestle")):
            continue
        v = np.array(k.v, float)
        if not len(v):
            continue
        q = v[:, :2] + np.array(at)[None, :]
        z = v[:, 2]
        m = (z > .25) & (z < 3.64)
        q, zz = q[m], z[m]
        if not len(q):
            continue
        best, where = 9e9, None
        for c in range(0, len(q), 4000):
            d = np.hypot(q[c:c + 4000, None, 0] - ring[None, ::6, 0], q[c:c + 4000, None, 1] - ring[None, ::6, 1])
            j = d.min(1).argmin()
            if d[j].min() < best:
                best, where = d[j].min(), (q[c + j].round(1).tolist(), round(float(zz[c + j]), 2))
        r = (q[:, 0] / re) ** 2 + (q[:, 1] / rn) ** 2
        near = np.hypot(q[:, 0] - ring[i0, 0], q[:, 1] - ring[i0, 1])
        out = (r > 1) & (near < 10)
        dist = np.array([np.hypot(*(ring[::6] - p).T).min() for p in q[out]]) if out.any() else np.array([9.])
        flag = best < 1.2 or dist.min() < 5
        bad += flag
        if best < 2.0 or flag:
            print(lie, name, "nearest %.2f m at" % best, where, "| derail place: nearest %.1f m" % dist.min(), "  <-- BAD" if flag else "")
print("CLEARANCE bad:", bad)
