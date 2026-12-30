"""Numbers of the movement: does it stay in its bounds, does a body keep its size on the path, how fast does it go, does anything jump when the game changes a value?"""
import sys
import numpy as np
sys.dont_write_bytecode = True
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/clouds")
import cloud_sim as C
w = C.Warp(); print(w.name())
for unit in sys.argv[1:] or ("PurpleSwarm", "RustSwarm", "SporeFog"):
    p, _ = C.run(w, unit, 0); lod = C.LODS[unit][0]
    t, s = np.array(lod["t"]), np.array(lod["s"]); t = t[s == 0]; kind = np.array(lod["uv3"])[:, 0]
    use = np.unique(t); p0 = np.array(lod["p"]); edge = np.concatenate([t[:, [0, 1]], t[:, [1, 2]]]); rest = np.linalg.norm(p0[edge[:, 0]] - p0[edge[:, 1]], axis=1)
    side = np.einsum("ij,ij->i", np.cross(p0[t[:, 1]] - p0[t[:, 0]], p0[t[:, 2]] - p0[t[:, 0]]), np.array(lod["n"])[t].sum(1))
    reach, high, low, speed, turned, rows = 0, 0, 1e9, [], [], {0: [], 1: [], 2: []}
    for time in (0, 3.7, 11.3, 57.1, 600.2, 3000.0):
        p, n = C.run(w, unit, 0, time); q = p[use]; assert np.isfinite(p).all()
        reach, high, low = max(reach, np.linalg.norm(q[:, :2], axis=1).max()), max(high, q[:, 2].max()), min(low, q[:, 2].min())
        now = np.linalg.norm(p[edge[:, 0]] - p[edge[:, 1]], axis=1) / np.maximum(rest, 1e-3)
        for k in rows:
            m = (kind[edge[:, 0]] == k) & (rest > 1)
            if m.any(): rows[k].append(np.percentile(now[m], [.5, 50, 99.5]))
        speed.append(np.percentile(np.linalg.norm(C.run(w, unit, 0, time + .05)[0] - p, axis=1)[use] / .05, [5, 50, 99]))
        turned.append((np.einsum("ij,ij->i", np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), n[t].sum(1)) * side < 0).mean())
    print(unit, "reach %d high %d low %d" % (reach, high, low), "| length of edges, share of rest (0.5%, middle, 99.5%) by kind", {k: np.mean(v, 0).round(2).tolist() for k, v in rows.items() if v}, "| cm/s", np.mean(speed, 0).round().tolist(), "| faces turned %.4f" % np.mean(turned))
    d3 = dict(DiveTarget=(300, 0, 0))
    for name, a, b in (("health .60 -> .59", dict(Health=.6), dict(Health=.59)), ("velocity 300 -> 310", dict(Velocity=(300, 0, 0)), dict(Velocity=(310, 0, 0))), ("velocity 0 -> 10", {}, dict(Velocity=(10, 0, 0))),
                       ("dive .50 -> .52", dict(Dive=.5, **d3), dict(Dive=.52, **d3)), ("burn .50 -> .52", dict(Burn=.5), dict(Burn=.52)), ("ground known 0 -> 1 on flat", {}, dict(GroundKnown=1.0))):
        d = np.linalg.norm(C.run(w, unit, 0, 9.0, **a)[0] - C.run(w, unit, 0, 9.0, **b)[0], axis=1)[use]
        print("   %-28s moves corners by p50 %.1f p99 %.1f max %.1f cm" % (name, *np.percentile(d, [50, 99, 100])))
    for name, ground, a in (("fast", None, dict(Velocity=(500, 0, 0))), ("dive", None, dict(Dive=1.0, DiveTarget=(600, 0, 0))), ("wall", "wall", {})):
        q = C.run(w, unit, 0, 9.0, ground, **a)[0][use]; print("   %-5s box" % name, q.min(0).round().tolist(), q.max(0).round().tolist())
        if name == "wall":
            m = np.abs(q[:, 0] - C.WALL_X) < C.WALL_HALF; print("   corners inside the wall: %d of %d over it" % ((q[m, 2] < C.WALL_HIGH).sum(), m.sum()))
