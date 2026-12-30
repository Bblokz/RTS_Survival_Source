"""model + motion -> C.npz and C.json in Saved/PurpleFaction/base/chimney, with checks on the file itself.  python bake.py C"""
import json, os, sys
sys.dont_write_bytecode = True
import motion as Mo
from motion import *
import vatdata
HERE = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/chimney"


def go(L):
    loop, T, rel, TR, slp, TS = Mo.IDEAS[L]; M = Model(L); HI = 60; clips = []
    for fn, dur, end in ((loop, T, 0), (rel, TR, 1), (slp, TS, 1)):
        X = [fn(k / HI) for k in range(int(round(dur * HI)) + end)]; Y = [M.pose(s) for s, _ in X]; clips.append((np.array([y[0] for y in Y], np.float32), np.array([y[1] for y in Y], np.float32), np.array([l for _, l in X])))
    r0 = clips[0][0][0]                                                                                  # the pose at rest IS the mesh
    REST = M.rest + r0; clips = [(d - r0, v, l) for d, v, l in clips]
    big = np.max([np.linalg.norm(d, axis=2).max(0) for d, _, _ in clips], axis=0); ids = np.nonzero(big > .004)[0]
    err = {}
    for r in (3, 4, 5, 6, 10):
        k = HI // r; e = 0
        for c, (d, _, _) in enumerate(clips):
            n = len(d) if c == 0 else len(d) - 1
            for q in range(1, k, 2):
                i = np.arange(0, n, k); b = (i + k) % len(d) if c == 0 else i + k; f = q / k; e = max(e, np.linalg.norm(d[i][:, ids] * (1 - f) + d[b][:, ids] * f - d[i + q][:, ids], axis=2).max())
        err[r] = float(e)
    rate = next(r for r in (4, 5, 6, 10) if err[r] < .035 or r == 6); k = HI // rate
    rows = [(d[::k][:, ids], v[::k][:, ids], l[::k]) for d, v, l in clips]; n = [len(x[0]) for x in rows]; a = np.cumsum([0] + n)
    near = M.near; still_lamp = np.zeros(M.n, np.uint8); mask = np.zeros(M.n); deep = np.zeros(M.n); ft = M.foot
    still_lamp[ft] = near.argmin(1); dmin = near.min(1); occ = M.occ[ft]; up = np.clip(M.foot_n[:, 2] * .5 + .6, 0, 1)
    reach = dict(A=1.7, B=2.2, C=1.7)[L]; mask[ft] = np.exp(-(dmin / reach) ** 2 * 1.5) * up * dict(A=.27, B=.42, C=.24)[L]
    ctr = np.exp(-(np.hypot(REST[ft, 0], REST[ft, 1]) / 3.6) ** 4); deep[ft] = ss(.80, .45, 1 - (1 - occ)) * 0 + ss(.72, .42, occ) * ctr * dict(A=.35, B=1.0, C=.30)[L]
    val = np.concatenate([x[1] for x in rows]); st = np.setdiff1d(np.arange(M.n), ids); lam = np.concatenate([x[2] for x in rows])
    foot_moving = np.isin(ids, ft)                                                                        # moving foot skin gets the same lamps, baked into its own column
    j = ids[foot_moving]; val[:, foot_moving] = np.maximum(val[:, foot_moving] * .35, lam[:, still_lamp[j]] * mask[j] + lam[:, 7:8] * deep[j])
    if L == "B": k0 = M.P["kind"] == 0; M.mask[k0] *= 1 - .75 * ss(.78, .97, M.s[k0])                              # strut ends stay dark in the open crown: no glowing lines
    np.savez_compressed(os.path.join(HERE, L + ".npz"), rest=REST.astype(np.float32), faces=M.faces, face_mat=M.face_mat, mats=MATS, moving=ids.astype(np.int32), offset_cm=(np.concatenate([x[0] for x in rows]) * 100).astype(np.float16),
                        light=np.clip(np.round(val * 200), 0, 255).astype(np.uint8), lamp=np.clip(np.round(lam * 200), 0, 255).astype(np.uint8), still_lamp=still_lamp[st], still_mask=mask[st].astype(np.float32), still_deep=deep[st].astype(np.float32),
                        mask=M.mask.astype(np.float32), out=M.out.astype(np.float32), occ=M.occ.astype(np.float32), s=M.s.astype(np.float32), col=M.col.astype(np.int8), kind=M.P["kind"].astype(np.int8), tips=np.array([x[-1] for x in M.axis]),
                        rate=rate, clip_loop=[a[0], n[0]], clip_release=[a[1], n[1]], clip_sleep=[a[2], n[2]])
    V = vatdata.Vat(os.path.join(HERE, L + ".npz")); ok = {}; O = V.offset_cm.astype(float) / 100
    P = [V.at(c, x) for c in ("loop", "release", "sleep") for x in np.arange(0, V.seconds(c) + .01, .5 / rate)]
    ok["vertex count constant"] = all(len(p[0]) == M.n for p in P); ok["finite"] = all(np.isfinite(p[0]).all() and np.isfinite(p[1]).all() for p in P)
    J = lambda i, k: float(np.linalg.norm(O[i] - O[k], axis=1).max()); a0, a1, a2 = V.clip_loop[0], V.clip_release[0], V.clip_sleep[0]; nl = n[0]
    step = [J(i, (i + 1) % nl) for i in range(nl)]
    ok["loop closes: last->first %.3f m, biggest step %.3f m" % (step[-1], max(step))] = step[-1] <= max(step)
    j = [J(a0, a1), J(a0, a2), J(a0, a1 + n[1] - 1)]; ok["release start, sleep start, release end = loop row 0 (%.4f %.4f %.4f m)" % tuple(j)] = max(j) < .002
    lj = [int(np.abs(V.light[a0].astype(int) - V.light[x]).max()) for x in (a1, a2, a1 + n[1] - 1)]; ok["light joins too (steps of 255: %s)" % lj] = max(lj) <= 3
    ok["speed at the joins %.2f m/s" % (max(step[0], step[-1], J(a1, a1 + 1), J(a2, a2 + 1), J(a2 - 1, a2 - 2)) * rate)] = max(step[0], step[-1], J(a1, a1 + 1), J(a2, a2 + 1), J(a2 - 1, a2 - 2)) * rate < .35
    ok["sleep ends still and dark"] = J(-1, -2) < .02 and V.light[-1].max() == 0 and V.lamp[-1].max() == 0
    ok["still vertices never move"] = all(np.array_equal(p[0][V.still], V.rest[V.still].astype(float)) for p in P)
    low = REST[:, 2] < 1.0; ok["nothing below 1 m (foot, ground contact) moves"] = not low[ids].any()
    cv = M.col >= 0; z = min(p[0][(M.P["kind"] != 3), 2].min() for p in P); ok["columns stay above ground (lowest %.2f m)" % z] = z > .15
    # struts keep their thickness: distance over the section in every sampled frame
    I = np.nonzero(M.P["kind"] == 0)[0].reshape(-1, 5); w0 = np.linalg.norm(REST[I[:, 0]] - REST[I[:, 2]], axis=1); q = [np.linalg.norm(p[0][I[:, 0]] - p[0][I[:, 2]], axis=1) / w0 for p in P]
    ok["strut thickness stays %.3f..%.3f of rest" % (np.min(q), np.max(q))] = np.min(q) > .9 and np.max(q) < 1.1
    cols = len(ids) + 8; blocks = -(-cols // 4096); w = min(cols, 4096); w = -(-cols // blocks); h = sum(n) * blocks
    info = dict(vertices=M.n, triangles=len(M.faces), moving=len(ids), seconds=[T, TR, TS], rows=n, rate=rate, texture=[w, h], blocks=blocks, position_light_MB=round(w * h * 8 / 2**20, 1), normal_MB=round(w * h * 4 / 2**20, 1),
                largest_m=dict(zip(("loop", "release", "sleep"), [round(float(np.linalg.norm(d, axis=2).max()), 2) for d, _, _ in clips])),
                fastest_m_s=dict(zip(("loop", "release", "sleep"), [round(float(np.linalg.norm(np.diff(d, axis=0), axis=2).max() * HI), 2) for d, _, _ in clips])), row_error_mm={str(k): round(v * 1000) for k, v in err.items()}, checks={k: bool(v) for k, v in ok.items()})
    json.dump(info, open(os.path.join(HERE, L + ".json"), "w"), indent=1); print(L, json.dumps(info, indent=1))


for L in sys.argv[1:]: go(L)
