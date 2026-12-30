"""python bake.py [A B C] : clips -> <letter>.npz (what the game would have: offset + light rows, direction shapes, a few numbers per vertex), then checks it."""
import sys
sys.dont_write_bytecode = True
import json, os
import numpy as np
import motion as M, vatdata
RATE = 6; report = {}
for w in [a for a in sys.argv[1:] if a in "ABC"] or list("ABC"):
    rows, names, start, count, secs = [], [], [], [], []
    for c, T in (("idle", M.IDLE[w]), ("research", M.RES[w]), ("sleep", M.SLEEP)):
        n = int(T * RATE) + 1; start.append(len(rows)); names.append(c); count.append(n); secs.append(T)
        for i in range(n):
            t = i / (n - 1) * T; st, L = M.CLIP[w](c, 0.0 if i == n - 1 else t) if c != "sleep" else M.clip_sleep(w, t); rows.append(np.c_[M.pose(st), np.clip(L, 0, 4)])
    R = np.array(rows); modes, err, size = M.alarm_modes(w); moving = np.nonzero((np.abs(R[..., :3]).max((0, 2)) > .002) | (R[..., 3].max(0) > .01) | (np.abs(modes).max((0, 2)) > .002))[0]
    zone = np.where(M.iscord, 0, np.where(M.isfeel, 2, np.where(M.TAG == -3, 3, 1))); n = [M.starts(c) for c in ("idle", "research")]; ok = (M.line >= 0) & (M.iscord | M.isnet | (M.kind == "tie"))
    amask = np.where(M.isfeel, M.ss(.1, .5, M.fs) if w == "C" else .5 * M.ss(.5, .0, M.fs), 1.0) * np.where(M.kind == "glass", 0, 1)
    np.savez_compressed(w + ".npz", rest=M.V.astype(np.float32), faces=M.F.astype(np.int32), face_mat=M.MAT.astype(np.int8), offset=R[:, moving].astype(np.float16), moving=moving.astype(np.int32), modes=modes[:, moving].astype(np.float16), clip_names=names, clip_start=start, clip_rows=count, clip_seconds=secs, rate=RATE,
        path=M.path.astype(np.float32), line=np.where(ok, M.line, -1).astype(np.int8), line_gain=np.where(M.kind == "helix", 1 - .55 * M.ss(.40, .95, M.frac), 1.0).astype(np.float32), side=M.side.astype(np.float32), delay=M.DELAY.astype(np.float32), zone=zone.astype(np.int8), alarm_mask=amask.astype(np.float32), wedge=np.array([.62, .93]) if w != 'C' else np.array([.50, .85]), radial=(M.radial * (np.where(M.V[:, 2] < .02, 0, 1)[:, None])).astype(np.float32), still=M.STILL,
        pulse_n=np.array([x[0] for x in n]) if w == "A" else np.zeros(2, int), pulse_T=[x[1] for x in n], pulse_t0=np.array([x[2] for x in n]), pulse_v=[M.SPEED["idle"], M.SPEED["research"]],
        calm=dict(A=.3, B=.5, C=1.0)[w], occ=M.OCC.astype(np.float32), outer=M.outer.astype(np.float32), theta=M.theta.astype(np.float32), single=M.single.astype(np.float32), fs=M.fs.astype(np.float32), inner=(M.inner * M.nearK).astype(np.float32), thread_u=M.THR_U.astype(np.float32), zone_name=M.kind)
    D = vatdata.Vat(w + ".npz"); o = D.offset; ok_ = lambda x: "OK" if x else "FAIL"; info = D.info; first = lambda c: o[info[c][0]].astype(float); last = lambda c: o[info[c][0] + info[c][1] - 1].astype(float)
    P0 = D.frame([("idle", 0, 1)])[0]; blocks = -(-len(moving) // 4096); total = (len(R) + 8) * blocks; ed = np.unique(np.sort(np.vstack([D.faces[:, [0, 1]], D.faces[:, [1, 2]], D.faces[:, [2, 0]]]), 1), axis=0); el = lambda P: np.linalg.norm(P[ed[:, 0]] - P[ed[:, 1]], axis=1); e0 = el(D.rest); worst = 0; low = 1e9
    tests = [([("idle", t, 1)], ()) for t in np.linspace(0, info["idle"][2], 9)] + [([("research", t, 1)], ()) for t in np.linspace(0, 8, 9)] + [([("sleep", t, 1)], ()) for t in (1, 2, 4)] + [([("idle", 3, 1)], ((a, 2.0),)) for a in np.arange(8) * M.TAU / 8]
    still = 0; finite = True
    for c, a in tests: P, L, q = D.frame(c, a); finite &= np.isfinite(P).all() and np.isfinite(L).all(); still = max(still, np.abs(P - D.rest)[D.still].max()); x = el(P) / np.maximum(e0, .04); worst = max(worst, np.quantile(x, .999)); low = min(low, P[:, 2].min())
    dt = 1 / 30; v = lambda c, t: np.linalg.norm(D.frame([(c, t + dt, 1)])[0] - D.frame([(c, t, 1)])[0], axis=1).max() / dt; join = lambda a, ta, b, tb: np.linalg.norm(D.frame([(a, ta, 1)])[0] - D.frame([(b, tb, 1)])[0], axis=1).max()
    report[w] = dict(vertices=D.n, triangles=len(D.faces), moving=len(moving), rows=len(R) + 8, texture="%d x %d" % (min(len(moving), 4096), total), MB_offset_light=round(4096 * total * 8 / 1e6, 1), MB_normal=round(4096 * total * 4 / 1e6, 1), largest_move_m={c: round(float(np.linalg.norm(o[a:a + n, :, :3].astype(float), axis=-1).max()), 2) for c, (a, n, s) in info.items()} | {"alarm": round(float(size), 2)}, alarm_shape_error_m=round(float(err), 3),
        constant_vertices=ok_(o.shape[1] == len(moving) and D.rest.shape[0] == M.NV), finite=ok_(finite), loops_close=ok_(all(np.abs(first(c) - last(c)).max() < 1e-3 for c in ("idle", "research"))), sleep_starts_at_idle_0=ok_(np.abs(first("sleep") - first("idle"))[:, :3].max() < 2e-3 and np.abs(first("sleep") - first("idle"))[:, 3].max() < .02), alarm_ends_at_zero=ok_(np.abs(D.frame([("idle", 1, 1)], ((.7, 6.6),))[0] - D.frame([("idle", 1, 1)])[0]).max() < 1e-6), fixed_still=ok_(still == 0), fixed_count=int(D.still.sum()), sleep_dark=ok_(last("sleep")[:, 3].max() < .02), stretch_999=round(float(worst), 2), lowest=round(float(low), 2), seam_speed=[round(float(v("idle", info["idle"][2] - dt * .5)), 2), round(float(v("idle", 0)), 2)], idle_to_research_gap_m=round(float(join("idle", 0, "research", 0)), 2))
    print(w, json.dumps(report[w], indent=0).replace("\n", " "))
old = json.load(open("report.json")) if os.path.exists("report.json") else {}; json.dump(old | report, open("report.json", "w"), indent=1)
