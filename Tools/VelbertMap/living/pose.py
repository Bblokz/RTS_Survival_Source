"""Checks the motion of every mesh of generate.py and measures the room it needs: V:/RR_Velbert/living/test/motion_report.json (read by build.py).
    python pose.py [Name,Name]
Per mesh: travel, step over the loop seam against a usual step, growth of the bounds, size of a recycled part (spark, leaf) while it jumps back."""
import glob
import json
import math
import os
import sys

import numpy as np

import motion as M

ROOT = os.environ.get("VEL_LIV_OUT", "V:/RR_Velbert/living/") + "test/"
RECYCLED = (M.DRIFT, M.FALL, M.SPARK, M.CONVEY)
TRAIN_ROUND = 2 * math.pi


def report(path):
    z = np.load(path)
    L, D, T = z["co"], z["data"], z["tris"]
    ty = np.round(D[:, 0]).astype(int)
    dt = 1 / 60
    lo, hi, travel = L.min(0), L.max(0), np.zeros(len(L))
    wheel = float(D[ty == M.WHEEL, 5].max()) if (ty == M.WHEEL).any() else 0.0
    for t in np.arange(0, M.LOOP, 0.1):
        p = M.offsets(L, D, t, t / M.LOOP * TRAIN_ROUND * wheel)
        q = L + p
        lo, hi, travel = np.minimum(lo, q.min(0)), np.maximum(hi, q.max(0)), np.maximum(travel, np.linalg.norm(p, axis=1))
    slow = ~np.isin(ty, RECYCLED + (M.WHEEL,))
    seam = np.linalg.norm(M.offsets(L, D, 0.0) - M.offsets(L, D, M.LOOP - dt), axis=1)
    step = max(float(np.linalg.norm(M.offsets(L, D, t + dt) - M.offsets(L, D, t), axis=1)[slow].max()) if slow.any() else 0.0 for t in np.arange(0, M.LOOP - dt, 0.21))
    jump = 0.0
    again = np.isin(ty[T[:, 0]], RECYCLED)
    if again.any():
        R = T[again]
        for t in np.arange(0, M.LOOP, dt * 2):
            a, b = L + M.offsets(L, D, t), L + M.offsets(L, D, t + dt)
            far = np.linalg.norm(b[R] - a[R], axis=2).max(1) > 60
            for q in (a, b):
                if far.any():
                    v = q[R[far]]
                    jump = max(jump, float(np.linalg.norm(v[:, 1] - v[:, 0], axis=1).max()), float(np.linalg.norm(v[:, 2] - v[:, 0], axis=1).max()))
    whole = D[~np.isin(ty, (M.STATIC, M.WHEEL, M.HEAD)), 6]
    return dict(motions=[M.NAMES[k] for k in np.unique(ty)], bad_values=int((~np.isfinite(D)).sum()), cycles_whole=bool(np.allclose(whole, np.round(whole), atol=1e-3)),
                moving_share=round(float((travel > 1).mean()), 2), travel_cm=round(float(travel.max()), 1), seam_step_cm=round(float(seam[slow].max()) if slow.any() else 0.0, 2),
                largest_step_cm=round(step, 2), size_while_jumping_cm=round(jump, 1),
                grow_neg=[math.ceil(v) + 5 for v in np.maximum(L.min(0) - lo, 0)], grow_pos=[math.ceil(v) + 5 for v in np.maximum(hi - L.max(0), 0)])


if __name__ == "__main__":
    only = sys.argv[1].split(",") if len(sys.argv) > 1 else None
    out = ROOT + "motion_report.json"
    rows = json.load(open(out)) if only and os.path.exists(out) else {}
    for path in sorted(glob.glob(ROOT + "*.npz")):
        name = os.path.basename(path)[:-4]
        if only and name not in only:
            continue
        r = rows[name] = report(path)
        fault = r["bad_values"] or not r["cycles_whole"] or r["seam_step_cm"] > r["largest_step_cm"] * 1.2 + 0.3 or r["size_while_jumping_cm"] > 8
        print("%-18s %s travel %6.1f seam %5.2f step %5.2f jump %4.1f grow -%s +%s %s" % (name, "FAULT" if fault else "ok   ", r["travel_cm"], r["seam_step_cm"], r["largest_step_cm"], r["size_while_jumping_cm"],
                                                                                      r["grow_neg"], r["grow_pos"], ",".join(r["motions"])))
    json.dump(rows, open(out, "w"), indent=1)
