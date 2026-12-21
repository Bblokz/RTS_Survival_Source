"""Berlin road pass planner (system python, numpy). Owner pick 2026-12-21: concept A of each tier
(M_A Asphaltallee mit Strassenbahn, D_A Grosspflaster-Strasse, S_A Kopfsteingasse), craters as geometry with a
random water-crater decal each and an eroded landscape bowl under them.

    python rd_plan.py <TAG> [pilot|all]

Reads the live landscape export (land_<TAG>/height.r16 + layers, obstacles.json, decals.json from rd_export.py)
and writes to Saved/Berlin/roads/plan_<TAG>/:
    new_height.r16, new_<layer>.r8      whole landscape, base export + road grading + crater bowls + mud paint
    meshes/<name>.npz                    road chunks and crater rims (verts world-relative to pivot, uv, faces, mat)
    plan.json                            chunks (name, pivot), craters (pos, R, depth, decal MI, decal box), old crater
                                         decals to hide, the land delta grid bbox
    preview.png                          top view of footprints and craters
Road meshes sit on a graded profile; the landscape under them is set 5 cm below it so nav and units follow the road.
"""
import json
import math
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import rd_common as C
import rd_junc as J

TAG = sys.argv[1] if len(sys.argv) > 1 else "Ger"
MODE = sys.argv[2] if len(sys.argv) > 2 else "pilot"
OUT = C.SAVED / ("plan_%s" % TAG)
STEP = 0.5                       # m along
PER = 40.0                       # atlas period (rd_atlas.PER)
CHUNK = 40.0                     # m of road per mesh
KERB_PROUD = 4.0                 # cm a kerb stone's top stands over the pavement (was 1: read as paint)

TIERS = {
    # half: painted half width (atlas D = half + 1); ck: kerb line (carriageway half); raise: pavement height (cm)
    "M_A": dict(half=13.0, D=14.0, ck=8.0, kerb=True, raise_=12.0, min_edge=8.8, camber=4.0,
                rails=[-2.2675, -0.8325, 0.8325, 2.2675], crater_every=45.0, R=(2.2, 4.3), depth_k=0.30,
                track_half=7.0),
    "D_A": dict(half=7.4, D=8.4, ck=3.65, kerb=True, raise_=12.0, min_edge=4.3, camber=3.0, rails=[],
                crater_every=60.0, R=(1.7, 2.6), depth_k=0.30, track_half=3.0),
    "S_A": dict(half=3.5, D=4.5, ck=3.5, kerb=False, raise_=0.0, min_edge=2.6, camber=2.0, rails=[],
                crater_every=75.0, R=(1.4, 1.8), depth_k=0.32, track_half=2.4),
}
# (lane id, s0 m, s1 m, tier)
ROADS = {
    "pilot": [("road_east", 0.0, 200.0, "M_A"), ("north_lane", 250.0, 370.0, "D_A"), ("flank_spur", 0.0, 127.0, "S_A")],
    # order = junction priority: a later road is cut where an earlier one already lies. Lanes start 46 m out of the
    # start base; central stops 20 m before the Gate (the Behelfspiste airstrip runs south of it); the spur starts past
    # the Moltke-bridge rubble causeway.
    # road_east carries on as central_lane past Alexanderplatz (one road, rd_plan.composite_line); central_lane keeps
    # only its stub out of the start base, joined to road_east by a junction piece
    "all": [("road_east", 0.0, 9999.0, "M_A"), ("central_lane", 46.0, 548.0, "M_A"),
            ("north_lane", 46.0, 999.0, "D_A"), ("south_lane", 46.0, 968.0, "D_A"),
            ("flank_lane", 46.0, 1190.0, "D_A"), ("flank_spur", 62.0, 127.0, "S_A")],
}
# 23 water-crater decal instances; one is picked per crater from its position
# (the 8 Concrete_*_Water instances were tried on the pilot 12-21: a pale concrete halo round the hole, a stamp)
WATER_MIS = (["/Game/Crater_Decals/Decals/Concrete_Bricks/MI_Decal_Crater_Bricks_%02d_Water" % k for k in range(1, 7)]
             + ["/Game/Crater_Decals/Decals/Scorched/MI_Decal_Crater_Scorched_Dirt_%02d_Water" % k for k in (1, 4, 5)]
             + ["/Game/RTS_Survival/Materials/Decals/CraterDirt/MI_Decal_Crater_Dirt_%02d_Water" % k for k in range(1, 7)])
# keep craters away from these layout features (gaps, gates, spawns, captures): radius cm
KEEP_KINDS = {"pass": 1500.0, "gate": 1500.0, "enemy_spawn": 2500.0, "player_start": 3000.0, "capture": 1800.0,
              "bridge": 2500.0}


def hsh(*v):
    x = math.sin(sum(a * b for a, b in zip(v, (127.1, 311.7, 74.7, 53.3)))) * 43758.5453
    return x - math.floor(x)


def smooth1d(a, sigma):
    return ndimage.gaussian_filter1d(a, sigma, mode="nearest")


class Road:
    def __init__(self, lid, s0, s1, key, line_full, H, G, ends=("free", "free"), crossings=()):
        self.lid, self.key, self.t = lid, key, TIERS[key]
        self.ends = ends                # per end: "free" (breaks off ragged) or "merge" (joins an earlier road)
        dense = C.resample(line_full, STEP * 100.0)
        n0, n1 = int(round(s0 / STEP)), min(len(dense) - 1, int(round(s1 / STEP)))
        self.s = np.arange(n0, n1 + 1) * STEP                       # m along the lane
        self.p = dense[n0:n1 + 1]                                    # cm world
        self.tan, self.nrm = C.frames(self.p)
        self.cam = np.ones(len(self.p))   # camber / pavement-raise factor: 0 on a level-crossing deck
        self.crossings = []
        t = self.t
        # free distance to obstacles each side (left = +d)
        free = np.full((len(self.p), 2), t["half"] * 100.0)
        for side, sg in ((0, 1.0), (1, -1.0)):
            for d in np.arange(0, t["half"] * 100.0 + 1, 25.0):
                q = self.p + self.nrm * sg * d
                i = np.clip(np.round((q[:, 0] - C.ORIGIN) / 100).astype(int), 0, C.N - 1)
                j = np.clip(np.round((q[:, 1] - C.ORIGIN) / 100).astype(int), 0, C.N - 1)
                hit = G[j, i] & (free[:, side] > d)
                free[hit, side] = d
        # carriageway level first (needed for the height limit below)
        ds = np.linspace(-t["ck"] * 0.9, t["ck"] * 0.9, 9) * 100.0
        zz = np.stack([C.bilinear(H, self.p[:, 0] + self.nrm[:, 0] * d, self.p[:, 1] + self.nrm[:, 1] * d) for d in ds], 1)
        self.zc = smooth1d(np.median(zz, 1), 6.0 / STEP)
        # level crossings: flat deck at the rail heads, 10 m ramps either side
        for cr in crossings:
            sx = cr["s"]
            if not (self.s[0] - 5 <= sx <= self.s[-1] + 5):
                continue
            sa = math.sin(math.radians(cr["angle"]))
            L = 1.6 / max(0.2, sa) + t["half"] * math.cos(math.radians(cr["angle"])) / max(0.2, sa) + 1.5
            ramp = np.clip(1 - (np.abs(self.s - sx) - L) / 10.0, 0, 1)
            ramp = ramp * ramp * (3 - 2 * ramp)
            self.zc = self.zc + (cr["z"] + J.ROAD_UNDER_DECK - self.zc) * ramp
            self.cam = np.minimum(self.cam, 1 - ramp)
            self.crossings.append(dict(cr, L=L))
        # the road stops where the ground falls away (causeways, cuttings) or rises onto a high berm
        hfree = np.full((len(self.p), 2), t["half"] * 100.0)
        kk = np.arange(len(self.p)).astype(float)
        for side, sg in ((0, 1.0), (1, -1.0)):
            for d in np.arange(0, t["half"] * 100.0 + 1, 25.0):
                q = self.p + self.nrm * sg * d
                gz = C.bilinear(H, q[:, 0], q[:, 1])
                pz = self.profile(kk, np.full(len(kk), d / 100.0))
                bad = ((gz - pz > 45.0) | (pz - gz > 25.0)) & (hfree[:, side] > d)
                for cr in self.crossings:            # the crossing ramps are built up: never cut there
                    bad &= np.abs(self.s - cr["s"]) > cr["L"] + 12.0
                hfree[bad, side] = d
        lo = np.minimum(t["min_edge"], np.maximum(1.2, hfree / 100.0 - 0.2))
        edge = np.clip(np.minimum(free / 100.0 - 0.4, hfree / 100.0 - 0.2), lo, t["half"])
        k = int(3.0 / STEP)
        edge = ndimage.minimum_filter1d(edge, k * 2 + 1, axis=0, mode="nearest")
        edge = ndimage.gaussian_filter1d(edge, 2.0 / STEP, axis=0, mode="nearest")
        rag = np.stack([[0.35 * (math.sin(si * 0.9 + 1.3 * sd) + 0.6 * math.sin(si * 2.3 + 4 * sd)) / 1.6
                         for si in self.s] for sd in (0, 1)], 1)
        self.edge = np.clip(edge + rag * (edge < t["half"] - 0.05), np.minimum(lo, edge) - 0.3, t["half"])
        self.craters = []
        # ragged ends: the surface breaks off along a wavy line 0-2.5 m inside each end and sinks before it
        self.end_rag = lambda d, sd: 1.25 + 1.25 * np.sin(d * 0.9 + sd) * np.sin(d * 2.1 + 2 * sd)

    # local frame helpers -------------------------------------------------------------------------
    def world(self, k, d):
        """sample index (float ok) + d (m) -> world xy cm"""
        k = np.clip(k, 0, len(self.p) - 1)
        k0 = np.clip(np.floor(k).astype(int), 0, len(self.p) - 2)
        a = (k - k0)[..., None]
        p = self.p[k0] * (1 - a) + self.p[k0 + 1] * a
        n = self.nrm[k0] * (1 - a) + self.nrm[k0 + 1] * a
        return p + n * (np.asarray(d)[..., None] * 100.0)

    def zc_at(self, k):
        return np.interp(k, np.arange(len(self.zc)), self.zc)

    def profile(self, k, d):
        """surface height (cm) of the graded road, no craters"""
        t = self.t
        ad = np.abs(d)
        cam = np.interp(k, np.arange(len(self.cam)), self.cam)
        z = self.zc_at(k) - t["camber"] * cam * np.clip(ad / t["ck"], 0, 1) ** 2
        if t["raise_"] > 0:
            z = z + cam * (t["raise_"] * np.clip((ad - (t["ck"] - 0.05)) / 0.35, 0, 1) - t["camber"] * (ad > t["ck"]))
        return z

    def margin(self, x, y):
        """|d| - edge (m) at world xy: negative inside the footprint; +inf past the road's ends"""
        from scipy.spatial import cKDTree
        if not hasattr(self, "_tree"):
            self._tree = cKDTree(self.p)
        x, y = np.asarray(x, float), np.asarray(y, float)
        _dist, k = self._tree.query(np.stack([x.ravel(), y.ravel()], 1))
        rx, ry = x.ravel() - self.p[k, 0], y.ravel() - self.p[k, 1]
        d = (rx * self.nrm[k, 0] + ry * self.nrm[k, 1]) / 100.0
        al = (rx * self.tan[k, 0] + ry * self.tan[k, 1]) / 100.0
        e = np.where(d >= 0, self.edge[k, 0], self.edge[k, 1])
        m = np.abs(d) - e
        past = ((k == 0) & (al < -0.3)) | ((k == len(self.p) - 1) & (al > 0.3))
        return np.where(past, np.inf, m).reshape(x.shape)

    def crater_effect(self, x, y):
        """(sag cm <= 0, hole bool) at world xy from this road's craters"""
        sag = np.zeros(np.shape(x))
        hole = np.zeros(np.shape(x), bool)
        for c in self.craters:
            r = np.hypot(x - c["x"], y - c["y"]) / (c["R"] * 100.0)
            ang = np.arctan2(y - c["y"], x - c["x"])
            wob = 1.0 + 0.10 * np.sin(3 * ang + c["seed"] * 6) + 0.06 * np.sin(7 * ang + c["seed"] * 11)
            hole |= r < 0.95 * wob
            sag += -c["depth"] * 100.0 * 0.18 * np.clip((1.6 - r) / 0.65, 0, 1) ** 2
        return sag, hole


def pick_craters(road, decals, feats, G, taken, others=(), prev=()):
    """Crater sites: first the existing crater decals on the carriageway (they become real craters), then random
    sites until about one crater per crater_every m. A site needs: no layout keep-out (gaps, gates, spawns, captures,
    bridge), no other crater close, nothing standing within R + 1 m, no other road within R + 1.5 m, and a full ring
    of road round it (the edge is never closer than R + 0.5 m)."""
    t = road.t
    L = road.s[-1] - road.s[0]
    want = max(1, int(round(L / t["crater_every"])))
    out = []

    def accept(k, d, R, from_decal):
        if k < 8 or k > len(road.p) - 9:
            return False
        if d + R + 0.5 > road.edge[k, 0] or -d + R + 0.5 > road.edge[k, 1]:
            return False
        xy = road.world(np.array(float(k)), np.array(d))
        x, y = float(xy[0]), float(xy[1])
        if any(math.hypot(x - fx, y - fy) < rad for fx, fy, rad in feats):
            return False
        if any(math.hypot(x - c["x"], y - c["y"]) < 100.0 * (2.4 * (R + c["R"]) + 6.0) for c in taken + out):
            return False
        if any(o.margin(x, y) < R + 1.5 for o in others):
            return False
        i0, i1 = int((x - C.ORIGIN) / 100 - R - 2), int((x - C.ORIGIN) / 100 + R + 2)
        j0, j1 = int((y - C.ORIGIN) / 100 - R - 2), int((y - C.ORIGIN) / 100 + R + 2)
        ii, jj = np.meshgrid(np.arange(i0, i1 + 1), np.arange(j0, j1 + 1))
        near = np.hypot(C.ORIGIN + ii * 100 - x, C.ORIGIN + jj * 100 - y) < 100.0 * (R + 1.0)
        if (G[jj, ii] & near).any():
            return False
        depth = min(1.1, t["depth_k"] * R)
        seed = hsh(x * 0.01, y * 0.01, 2.0)
        mi = WATER_MIS[int(hsh(x * 0.013, y * 0.017, 5.0) * len(WATER_MIS)) % len(WATER_MIS)]
        out.append(dict(x=x, y=y, k=k, d=d, R=R, depth=depth, seed=seed, mi=mi, road=road.lid, key=road.key,
                        from_decal=from_decal, fresh=hsh(x, y, 8.0) < 0.5, throw=hsh(x, y, 9.0) * 2 * math.pi))
        return True

    # last plan's craters first, unchanged (trimming a road must not reshuffle the craters already on the map)
    for pc in prev:
        q = np.array([pc["x"], pc["y"]])
        dd = np.linalg.norm(road.p - q, axis=1)
        k = int(np.argmin(dd))
        if dd[k] > 100.0 * (t["ck"] + 1.5):
            continue
        d = float((q - road.p[k]) @ road.nrm[k]) / 100.0
        accept(k, d, float(pc["R"]), pc.get("from_decal"))
    for e in decals:
        if "Crater" not in e["m"]:
            continue
        if any(c.get("from_decal") == e["l"] for c in out):
            continue
        q = np.array([e["x"], e["y"]])
        dd = np.linalg.norm(road.p - q, axis=1)
        k = int(np.argmin(dd))
        if dd[k] > 100.0 * (t["ck"] + 1.5):
            continue
        d = float((q - road.p[k]) @ road.nrm[k]) / 100.0
        R = float(np.clip(0.42 * max(e["sy"], e["sz"]) / 100.0, *t["R"]))
        accept(k, d, R, e["l"])
    tries = 0
    while len(out) < want and tries < 600:
        tries += 1
        k = int(8 + hsh(len(road.s), tries, 3.3, road.s[0]) * (len(road.p) - 17))
        R = t["R"][0] + (t["R"][1] - t["R"][0]) * hsh(k, 2.0, tries, 9.0) ** 1.5
        dmax = max(0.0, t["ck"] - 0.4 * R)
        d = (hsh(k, tries, 7.1, 1.0) * 2 - 1) * dmax * hsh(k, 5.0, tries, 1.0)
        accept(k, d, R, None)
    return out


# ------------------------------------------------------------------ mesh building
class MeshBuf:
    def __init__(self):
        self.v, self.uv, self.f, self.m = [], [], [], []
        self.nv = 0

    def add(self, verts, uvs, faces, mat):
        verts = np.asarray(verts, float)
        self.v.append(verts)
        self.uv.append(np.asarray(uvs, float))
        self.f.append(np.asarray(faces, int).reshape(-1, 3) + self.nv)
        self.m.append(np.full(len(faces), mat, int))
        self.nv += len(verts)

    def box(self, centre, ax_u, ax_v, ax_w, size, uvrect, mat=1):
        """oriented box: centre (3,), unit axes u/v/w (3,), size (lu, lv, lw); top face (+w) gets uvrect"""
        c = np.asarray(centre, float)
        hu, hv, hw = np.asarray(ax_u) * size[0] / 2, np.asarray(ax_v) * size[1] / 2, np.asarray(ax_w) * size[2] / 2
        corners = [c + a * hu + b * hv + g * hw for g in (-1, 1) for b in (-1, 1) for a in (-1, 1)]
        u0, v0, u1, v1 = uvrect
        quads = [(4, 5, 7, 6), (0, 2, 3, 1), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
        verts, uvs, faces = [], [], []
        for qi, q in enumerate(quads):
            base = len(verts)
            for ci, idx in enumerate(q):
                verts.append(corners[idx])
                uu = (u0, u1, u1, u0)[ci]
                vv = (v0, v0, v1, v1)[ci]
                if qi > 0:                                   # sides darker band of the same rect
                    vv = v0 + (vv - v0) * 0.25
                uvs.append((uu, vv))
            faces += [(base, base + 1, base + 2), (base, base + 2, base + 3)]
        self.add(verts, uvs, faces, mat)

    def kerb(self, centre, ax_u, ax_a, ax_w, length, half_w, top, bottom, ch_road, ch_back, uv0, mat=2):
        """Granite kerb stone: a chamfered 6-sided section extruded along ax_u. Local section (a, w): a runs
        from the carriageway side (-half_w) to the pavement side (+half_w), w is up; top/bottom are w values
        relative to centre. Corners are emitted per face at identical positions: mat 2 tells rd_fbx_blender.py
        to weld them into one closed stone (outward normals, hard chamfer edges) and put it in the Parts slot.
        UVs: Parts atlas kerb quarter, 1 UV = 400 cm, wrapped round the section so the chamfers continue."""
        c = np.asarray(centre, float)
        au, aa, aw = (np.asarray(x, float) for x in (ax_u, ax_a, ax_w))
        h = half_w
        sec = [(-h, bottom), (h, bottom), (h, top - ch_back), (h - ch_back, top), (-h + ch_road, top),
               (-h, top - ch_road)]
        L2 = length / 2.0

        def P(i, e):
            a_, w_ = sec[i % 6]
            return c + au * (e * L2) + aa * a_ + aw * w_

        u0, v0 = uv0
        per = [0.0]
        for i in range(6):
            a0, w0 = sec[i]
            a1, w1 = sec[(i + 1) % 6]
            per.append(per[-1] + math.hypot(a1 - a0, w1 - w0))
        # start the wrap at the top face so it gets the clean middle of the strip
        off = per[4]
        verts, uvs, faces = [], [], []
        for i in range(6):
            base = len(verts)
            pa, pb = (per[i] - off) % per[6], (per[i] - off) % per[6] + (per[i + 1] - per[i])
            for (e, pv) in ((-1, pa), (1, pa), (1, pb), (-1, pb)):
                verts.append(P(i if pv == pa else i + 1, e))
                uvs.append((u0 + (e + 1) * L2 / 400.0, v0 + pv / 400.0))
            faces += [(base, base + 1, base + 2), (base, base + 2, base + 3)]
        for e in (-1, 1):
            base = len(verts)
            for i in range(6):
                verts.append(P(i, e))
                uvs.append((u0 + (sec[i][0] + h) / 400.0, v0 + 0.3 + (sec[i][1] - bottom) / 400.0))
            faces += [(base, base + j, base + j + 1) for j in range(1, 5)]
        self.add(verts, uvs, faces, mat)

    def save(self, path, pivot, slots):
        """slots: material slot names after rd_fbx_blender folds mat 2 (kerb stones) into 1: npz mat 0 -> slots[0],
        1 and 2 -> slots[1], 3 -> slots[2], 4 -> slots[3]"""
        v = np.concatenate(self.v) - np.asarray(pivot, float)[None, :]
        np.savez_compressed(path, v=v.astype(np.float32), uv=np.concatenate(self.uv).astype(np.float32),
                            f=np.concatenate(self.f).astype(np.int32), m=np.concatenate(self.m).astype(np.int32),
                            slots=np.array(slots))
        return len(v), int(sum(len(f) for f in self.f))


# parts atlas (rd_parts_tex.py): granite kerb [0,.5]x[0,.5], rail steel [.5,1]x[0,.5], rubble/earth [0,1]x[.5,1]
UV_KERB, UV_RAIL, UV_RUBBLE = (0.0, 0.0, 0.5, 0.5), (0.5, 0.0, 1.0, 0.5), (0.0, 0.5, 1.0, 1.0)


def road_chunks(road, H, earlier, zones=()):
    """Road surface + kerbs + rails, CHUNK m per mesh. Returns [(name, pivot, MeshBuf)]."""
    t = road.t
    D = t["D"]
    mine = [z for z in zones if road is z.A or road is z.B]
    def in_zone(xy, inset):
        r = np.zeros(np.shape(xy)[:-1], bool)
        for z in mine:
            r |= z.inside(xy, inset)
        return r
    # across columns: dense on the carriageway, band edges exact
    cols = sorted(set(np.round(np.concatenate([np.arange(-t["half"], t["half"] + 1e-6, 0.5),
                                                [-t["ck"], t["ck"], -t["ck"] - 0.05, t["ck"] + 0.05,
                                                 -t["ck"] - 0.3, t["ck"] + 0.3]]), 3)))
    cols = np.array([c for c in cols if -t["half"] <= c <= t["half"]])
    nk = len(road.s)
    per_chunk = int(round(CHUNK / STEP))
    out = []
    for c0 in range(0, nk - 1, per_chunk):
        c1 = min(nk - 1, c0 + per_chunk)
        ks = np.arange(c0, c1 + 1)
        mb = MeshBuf()
        # clamp columns to this row's edges (left = +d = edge[:,0])
        dl = road.edge[ks, 0][:, None]
        dr = road.edge[ks, 1][:, None]
        Dg = np.clip(cols[None, :], -dr, dl)
        xy = road.world(np.repeat(ks[:, None], len(cols), 1).astype(float), Dg)
        z = road.profile(np.repeat(ks[:, None], len(cols), 1).astype(float), Dg)
        sag, hole = road.crater_effect(xy[..., 0], xy[..., 1])
        z = z + sag
        claim = np.full(Dg.shape, np.inf)
        for o in earlier:
            claim = np.minimum(claim, o.margin(xy[..., 0], xy[..., 1]))
        # under an earlier road: dropped; close to its edge: sunk so the earlier surface overlaps it
        z = z - 9.0 * np.clip(1 - (claim + 0.3) / 0.6, 0, 1)
        hole = hole | (claim < -0.3)
        # distance (m) from the ragged end lines at both ends of the whole road
        sgrid = np.repeat(road.s[ks][:, None], len(cols), 1)
        dend = np.minimum(sgrid - road.s[0] - road.end_rag(Dg, 1.0), road.s[-1] - sgrid - road.end_rag(Dg, 4.0))
        if road.lid == "road_east":          # enters from the map edge: only its inner end breaks off
            dend = road.s[-1] - sgrid - road.end_rag(Dg, 4.0)
        z = z - 9.0 * np.clip(1 - dend / 1.2, 0, 1)
        hole = hole | (dend < 0)
        if mine:                              # junction pieces carry the surface 1 m inside their zones
            hole = hole | in_zone(xy, 1.0)
        # outer 0.6 m sinks under the landscape
        into = np.minimum(dl - Dg, Dg + dr)
        z = z - 9.0 * np.clip(1 - into / 0.6, 0, 1)
        verts = np.concatenate([xy, z[..., None]], -1).reshape(-1, 3)
        vbase = math.floor(road.s[c0] / PER)
        uv = np.stack([(D - Dg) / (2 * D), (road.s[ks][:, None] / PER - vbase) + 0 * Dg], -1).reshape(-1, 2)
        nc = len(cols)
        faces = []
        holev = hole.reshape(-1)
        for a in range(len(ks) - 1):
            for b in range(nc - 1):
                i00, i01, i10, i11 = a * nc + b, a * nc + b + 1, (a + 1) * nc + b, (a + 1) * nc + b + 1
                for tri in ((i00, i10, i11), (i00, i11, i01)):
                    if holev[list(tri)].sum() >= 2:
                        continue
                    pa, pb, pc = verts[tri[0]], verts[tri[1]], verts[tri[2]]
                    if np.linalg.norm(np.cross(pb - pa, pc - pa)) < 1.0:
                        continue
                    faces.append(tri)
        mb.add(verts, uv, faces, 0)
        # kerbs: 1 m granite stones, top 1 cm over the pavement
        if t["kerb"]:
            for side in (1, -1):
                for sk in np.arange(road.s[c0] + 0.5, road.s[c1] - 0.49, 1.0):
                    k = (sk - road.s[0]) / STEP
                    dk = side * (t["ck"] + 0.15)
                    if dk > road.edge[int(k), 0] or -dk > road.edge[int(k), 1]:
                        continue
                    p = road.world(np.array(k), np.array(dk))
                    worst, tilt = 9.0, 0.0
                    for cr in road.craters:
                        r = math.hypot(p[0] - cr["x"], p[1] - cr["y"]) / (cr["R"] * 100)
                        worst = min(worst, r)
                    if worst < 1.1 or any(o.margin(p[0], p[1]) < 0.2 for o in earlier):
                        continue
                    if mine and in_zone(np.array(p)[None, :], 0.5)[0]:
                        continue
                    if np.interp(k, np.arange(len(road.cam)), road.cam) < 0.5:
                        continue                     # no kerb on a level-crossing deck
                    lo_end = 0.0 if road.lid == "road_east" else 2.8
                    if sk - road.s[0] < lo_end or road.s[-1] - sk < 2.8:
                        continue
                    jit = hsh(sk, side, 4.0)
                    tilt = (0.04 + 0.5 * max(0.0, (1.8 - worst) / 0.7)) * (jit - 0.5)
                    ki = int(min(k, len(road.p) - 1))
                    tu = np.array([road.tan[ki, 0], road.tan[ki, 1], 0.0])
                    nv = np.array([road.nrm[ki, 0], road.nrm[ki, 1], 0.0])
                    yaw = 0.03 * (hsh(sk, side, 5.0) - 0.5)
                    tu2 = tu * math.cos(yaw) + nv * math.sin(yaw)
                    nv2 = -tu * math.sin(yaw) + nv * math.cos(yaw)
                    w = np.array([0.0, 0.0, 1.0])
                    w2 = w * math.cos(tilt) + nv2 * math.sin(tilt)
                    nv3 = nv2 * math.cos(tilt) - w * math.sin(tilt)
                    # stones stand KERB_PROUD cm over the pavement (+-1 cm per stone) so both faces catch light
                    # and shadow from the game camera; 95 cm stones on the 1 m pitch leave 5 cm dark joints
                    top = float(road.profile(np.array(k), np.array(side * (t["ck"] + 0.3)))) + KERB_PROUD
                    top += 2.0 * (hsh(sk, side, 7.0) - 0.5)
                    top += float(road.crater_effect(np.array(p[0]), np.array(p[1]))[0])
                    hgt = t["raise_"] + KERB_PROUD + 16.0
                    cz = top - hgt / 2
                    uv0 = (0.26 * hsh(sk, side, 6.0), 0.12 * hsh(sk, side, 8.0))
                    mb.kerb((p[0], p[1], cz), tu2, side * nv3, w2, 95.0, 15.0, hgt / 2, -hgt / 2, 4.0, 1.5, uv0)
        # rails: 7 cm steel heads, 1.5 cm proud, cut and torn up at craters
        for rd in t["rails"]:
            seg = []
            for k in ks:
                p = road.world(np.array(float(k)), np.array(rd))
                z = float(road.profile(np.array(float(k)), np.array(rd))) + 1.5
                lift, cut = 0.0, False
                for cr in road.craters:
                    r = math.hypot(p[0] - cr["x"], p[1] - cr["y"]) / (cr["R"] * 100)
                    if r < 0.72:
                        cut = True
                    elif r < 1.5:
                        lift = max(lift, cr["depth"] * 100 * 0.9 * ((1.5 - r) / 0.78) ** 2.2
                                   * (0.4 + 0.6 * hsh(cr["x"], rd, 3.0)))
                z += float(road.crater_effect(np.array(p[0]), np.array(p[1]))[0]) * (lift == 0) + lift
                if any(o.margin(p[0], p[1]) < 0.1 for o in earlier):
                    cut = True
                if any(road is z.B and z.inside(np.array(p)[None, :], 0.5)[0] for z in mine):
                    cut = True                       # the junction piece curves this track into the other road's
                se = float(road.s[k])
                if (road.lid != "road_east" and se - road.s[0] < 2.6) or road.s[-1] - se < 2.6:
                    cut = True
                if cut:
                    if len(seg) > 1:
                        rail_strip(mb, seg)
                    seg = []
                else:
                    seg.append((p[0], p[1], z))
            if len(seg) > 1:
                rail_strip(mb, seg)
        k_mid = (c0 + c1) // 2
        pv = road.world(np.array(float(c0)), np.array(0.0))
        pivot = (float(pv[0]), float(pv[1]), float(road.zc[c0]))
        name = "SM_BerlinRoad_%s_%s_%03d" % (road.key, road.lid, c0 // per_chunk)
        out.append((name, pivot, mb))
    return out


def rail_strip(mb, seg):
    seg = np.asarray(seg, float)
    t = np.gradient(seg[:, :2], axis=0)
    t /= np.maximum(np.linalg.norm(t, axis=1)[:, None], 1e-6)
    n = np.stack([-t[:, 1], t[:, 0]], 1)
    w, h = 3.5, 4.0
    prof = [(-w, 0.0), (-w, -h), (w, -h), (w, 0.0)]          # top lies at seg z
    verts, uvs = [], []
    for i, p in enumerate(seg):
        for j, (a, b) in enumerate(prof):
            verts.append((p[0] + n[i, 0] * a, p[1] + n[i, 1] * a, p[2] + b))
            uvs.append((0.5 + 0.5 * j / 3, 0.5 * ((i * STEP) % 1.0)))
    faces = []
    for i in range(len(seg) - 1):
        for j in range(3):
            a, b = i * 4 + j, i * 4 + j + 1
            c, d = (i + 1) * 4 + j, (i + 1) * 4 + j + 1
            faces += [(a, d, c), (a, b, d)] if j != 1 else [(a, c, d), (a, d, b)]
    # top face is the strip between the two top corners (0 and 3): add it
    for i in range(len(seg) - 1):
        a, b, c, d = i * 4 + 3, i * 4 + 0, (i + 1) * 4 + 3, (i + 1) * 4 + 0
        faces += [(a, c, d), (a, d, b)]
    mb.add(verts, uvs, faces, 1)


def rock(mb, centre, size, seed, uvrect, flat=0.55):
    """irregular low-poly lump: subdivided octahedron, jittered, squashed; planar top-down UVs in uvrect"""
    base = np.array([[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]], float)
    tris = [(0, 2, 4), (2, 1, 4), (1, 3, 4), (3, 0, 4), (2, 0, 5), (1, 2, 5), (3, 1, 5), (0, 3, 5)]
    verts = list(base)
    mid = {}

    def m(a, b):
        key = (min(a, b), max(a, b))
        if key not in mid:
            v = verts[a] + verts[b]
            verts.append(v / np.linalg.norm(v))
            mid[key] = len(verts) - 1
        return mid[key]
    faces = []
    for a, b, c in tris:
        ab, bc, ca = m(a, b), m(b, c), m(c, a)
        faces += [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]
    V = np.array(verts)
    jit = np.array([0.72 + 0.5 * hsh(seed, q, 31.0) for q in range(len(V))])
    V = V * jit[:, None]
    yaw = hsh(seed, 1.0, 32.0) * 6.283
    cy, sy = math.cos(yaw), math.sin(yaw)
    V = V * np.array([size * (0.8 + 0.5 * hsh(seed, 2.0, 33.0)), size * 0.75, size * flat])
    V = np.stack([V[:, 0] * cy - V[:, 1] * sy, V[:, 0] * sy + V[:, 1] * cy, V[:, 2]], 1)
    V[:, 2] = np.maximum(V[:, 2], -size * 0.15)
    u0, v0, u1, v1 = uvrect
    uv = np.stack([u0 + (u1 - u0) * (0.5 + V[:, 0] / (4 * size)), v0 + (v1 - v0) * (0.5 + V[:, 1] / (4 * size))], 1)
    mb.add(V + np.asarray(centre, float), uv, faces, 1)


def crater_mesh(cr, road, Hn):
    """Broken pavement slabs round the hole (irregular: gaps, slumped pieces inside the bowl, more on the throw side)
    and rocks of rubble / earth. Inside pieces sit on the dug landscape."""
    t = road.t
    mb = MeshBuf()
    R = cr["R"] * 100.0
    zc = float(road.profile(np.array(float(cr["k"])), np.array(cr["d"])))
    sd = cr["seed"] * 100.0

    def where(x, y):
        dd = np.linalg.norm(road.p - np.array([x, y]), axis=1)
        k = int(np.argmin(dd))
        d = float((np.array([x, y]) - road.p[k]) @ road.nrm[k]) / 100.0
        return k, d

    n_try = int(2.0 * math.pi * cr["R"] * 2.4)
    for i in range(n_try):
        a = 2 * math.pi * (i + 0.8 * hsh(sd, i, 1.0)) / n_try
        throw = 0.5 + 0.5 * math.cos(a - cr["throw"])
        gap = 0.5 + 0.5 * math.sin(3 * a + sd) * math.sin(5 * a + 2 * sd)
        if hsh(sd, i, 9.0) < 0.15 + 0.45 * gap * (1 - throw):
            continue
        rr = 0.62 + 0.85 * hsh(sd, i, 2.0) ** 1.3 * (0.6 + 0.6 * throw)
        r = R * rr
        x, y = cr["x"] + r * math.cos(a), cr["y"] + r * math.sin(a)
        k, d = where(x, y)
        if abs(d) > road.edge[k, 0 if d > 0 else 1]:
            continue
        big = hsh(sd, i, 3.0)
        lu = 30.0 + 85.0 * big ** 1.5
        lv = 25.0 + 55.0 * hsh(sd, i, 4.0)
        thick = 8.0 + 8.0 * hsh(sd, i, 5.0)
        radial = np.array([math.cos(a), math.sin(a), 0.0])
        tang = np.array([-math.sin(a), math.cos(a), 0.0])
        inside = rr < 0.95
        if inside:      # slumped into the bowl, steep
            ang = (0.35 + 0.8 * hsh(sd, i, 6.0)) * (1 if hsh(sd, i, 8.0) < 0.75 else -1)
            z = float(C.bilinear(Hn, x, y)) + thick * 0.4
        elif rr < 1.15:  # the torn edge: pushed up and outward-tilted
            ang = 0.15 + 0.55 * hsh(sd, i, 6.0)
            z = float(road.profile(np.array(float(k)), np.array(d))) + cr["depth"] * 100 * 0.12 * (1.2 - rr) / 0.25
        else:           # thrown slabs lying nearly flat on the road
            ang = 0.12 * (hsh(sd, i, 6.0) - 0.5)
            z = float(road.profile(np.array(float(k)), np.array(d))) + thick * 0.45
        w = np.array([0.0, 0.0, 1.0])
        w2 = w * math.cos(ang) + radial * math.sin(ang)
        rad2 = radial * math.cos(ang) - w * math.sin(ang)
        spin = (hsh(sd, i, 7.0) - 0.5) * 1.6
        tang2 = tang * math.cos(spin) + np.cross(w2, tang) * math.sin(spin)
        rad3 = np.cross(tang2, w2)
        u = (t["D"] - d) / (2 * t["D"])
        v = (road.s[k] / PER) % 1.0
        du, dv = lu / 100.0 / (2 * t["D"]), lv / 100.0 / PER
        mb.box((x, y, z), rad3, tang2, w2, (lu, lv, thick), (u - du / 2, v - dv / 2, u + du / 2, v + dv / 2), 0)
    # rubble rocks: thrown out on one side, a few fallen into the bowl
    n_rocks = int(6 + 6 * cr["R"])
    for i in range(n_rocks):
        inb = i % 4 == 0
        if inb:
            a = hsh(sd, i, 10.0) * 6.283
            r = R * (0.2 + 0.6 * hsh(sd, i, 12.0))
        else:
            a = cr["throw"] + (hsh(sd, i, 11.0) - 0.5) * (2.4 if i % 3 else 5.5)
            r = R * (0.95 + 1.1 * hsh(sd, i, 12.0) ** 1.6)
        x, y = cr["x"] + r * math.cos(a), cr["y"] + r * math.sin(a)
        k, d = where(x, y)
        if abs(d) > road.edge[k, 0 if d > 0 else 1] + 0.5:
            continue
        s = (10.0 + 30.0 * hsh(sd, i, 13.0) ** 1.4) * (1.3 - 0.35 * min(1.0, max(0.0, r / R - 1.0)))
        z = float(C.bilinear(Hn, x, y)) if inb else float(road.profile(np.array(float(k)), np.array(d)))
        u0 = 0.75 * hsh(sd, i, 16.0)
        rock(mb, (x, y, z + s * 0.1), s, sd * 7 + i, (u0, 0.52, u0 + 0.25, 0.98))
    name = "SM_BerlinRoadCrater_%s_%s_%02d" % (cr["key"], cr["road"], cr["index"])
    return name, (cr["x"], cr["y"], zc), mb


# ------------------------------------------------------------------ landscape
def grade_landscape(roads, H, layers, jgeoms=()):
    """Landscape 5 cm under the road profile inside the footprint, blended back over 2.5 m; crater bowls dug after."""
    Hn = H.copy()
    wsum = np.zeros_like(H)
    target = np.zeros_like(H)
    inside = np.zeros(H.shape, bool)
    for road in roads:
        t = road.t
        x0, x1 = road.p[:, 0].min() - 1800, road.p[:, 0].max() + 1800
        y0, y1 = road.p[:, 1].min() - 1800, road.p[:, 1].max() + 1800
        i0, i1 = int((x0 - C.ORIGIN) / 100), int((x1 - C.ORIGIN) / 100) + 1
        j0, j1 = int((y0 - C.ORIGIN) / 100), int((y1 - C.ORIGIN) / 100) + 1
        ii, jj = np.meshgrid(np.arange(i0, i1 + 1), np.arange(j0, j1 + 1))
        X, Y = C.ORIGIN + ii * 100.0, C.ORIGIN + jj * 100.0
        # project grid onto the centreline (nearest sample)
        from scipy.spatial import cKDTree
        tree = cKDTree(road.p)
        dist, k = tree.query(np.stack([X.ravel(), Y.ravel()], 1))
        k = k.reshape(X.shape)
        rel = np.stack([X - road.p[k, 0], Y - road.p[k, 1]], -1)
        d = (rel[..., 0] * road.nrm[k, 0] + rel[..., 1] * road.nrm[k, 1]) / 100.0
        along = (rel[..., 0] * road.tan[k, 0] + rel[..., 1] * road.tan[k, 1]) / 100.0
        endcut = ((k == 0) & (along < -0.01)) | ((k == len(road.p) - 1) & (along > 0.01))
        e = np.where(d >= 0, road.edge[k, 0], road.edge[k, 1])
        out = np.abs(d) - e
        w = np.clip(1.0 - out / 2.5, 0, 1)
        w = w * w * (3 - 2 * w)
        if endcut.any():
            w = np.where(endcut, w * np.clip(1 - np.abs(along) / 4.0, 0, 1), w)
        prof = road.profile(k.astype(float), np.clip(d, -e, e)) - 5.0
        sl = (slice(j0, j1 + 1), slice(i0, i1 + 1))
        take = w > wsum[sl]
        target[sl] = np.where(take, prof, target[sl])
        inside[sl] |= (out <= 0) & ~endcut
        wsum[sl] = np.maximum(wsum[sl], w)
    # junction pieces: the ground follows the piece's own surface (same z function)
    import shapely
    for jg in jgeoms:
        x0, y0, x1, y1 = jg.F.bounds
        i0, i1 = int((x0 - C.ORIGIN) / 100), int((x1 - C.ORIGIN) / 100) + 1
        j0, j1 = int((y0 - C.ORIGIN) / 100), int((y1 - C.ORIGIN) / 100) + 1
        ii, jj = np.meshgrid(np.arange(i0, i1 + 1), np.arange(j0, j1 + 1))
        X, Y = C.ORIGIN + ii * 100.0, C.ORIGIN + jj * 100.0
        inF = shapely.contains_xy(jg.F, X.ravel(), Y.ravel()).reshape(X.shape)
        if not inF.any():
            continue
        zz = jg.z(np.stack([X[inF], Y[inF]], 1)) - 1.0 - 5.0
        sl = (slice(j0, j1 + 1), slice(i0, i1 + 1))
        tg, ws, ins = target[sl], wsum[sl], inside[sl]
        tg[inF] = zz
        ws[inF] = 1.0
        ins[inF] = True
    dz = (target - H) * wsum
    # outside the footprint the blend only trims: never fills a drop-off or cuts deep into a heap
    dz = np.where(inside, dz, np.clip(dz, -40.0, 15.0))
    Hn = H + dz
    np.save(OUT / "inside.npy", inside)
    return Hn, wsum


def dig_craters(craters, Hn, layers):
    mud = layers["BerlinMud"].astype(float)
    rub = layers["BerlinRubble"].astype(float)
    paint_mud = np.zeros_like(Hn)
    paint_rub = np.zeros_like(Hn)
    for c in craters:
        R = c["R"] * 100.0
        reach = R * 1.6 + 200
        i0, i1 = int((c["x"] - reach - C.ORIGIN) / 100), int((c["x"] + reach - C.ORIGIN) / 100) + 1
        j0, j1 = int((c["y"] - reach - C.ORIGIN) / 100), int((c["y"] + reach - C.ORIGIN) / 100) + 1
        ii, jj = np.meshgrid(np.arange(i0, i1 + 1), np.arange(j0, j1 + 1))
        X, Y = C.ORIGIN + ii * 100.0, C.ORIGIN + jj * 100.0
        ang = np.arctan2(Y - c["y"], X - c["x"])
        wob = 1.0 + 0.10 * np.sin(3 * ang + c["seed"] * 6) + 0.06 * np.sin(7 * ang + c["seed"] * 11)
        r = np.hypot(X - c["x"], Y - c["y"]) / (R * 1.12 * wob)
        bowl = np.clip(1 - r * r, 0, 1) ** 1.25
        # off-centre: the deepest point leans away from the throw side
        sl = (slice(j0, j1 + 1), slice(i0, i1 + 1))
        Hn[sl] -= c["depth"] * 100.0 * bowl
        lip = 0.18 * c["depth"] * 100 * np.exp(-((r - 1.08) / 0.16) ** 2) * (0.6 + 0.4 * np.cos(ang - c["throw"]))
        Hn[sl] += lip * (r > 0.9)
        c["z_floor"] = float(C.bilinear(Hn, c["x"], c["y"]))
        paint_mud[sl] = np.maximum(paint_mud[sl], np.clip((1.05 - r) / 0.35, 0, 1))
        paint_rub[sl] = np.maximum(paint_rub[sl], np.clip(1 - np.abs(r - 1.1) / 0.45, 0, 1) * (r > 0.8))
    return paint_mud, paint_rub


def repaint(layers, adds):
    """adds: {layer: weight 0..1}; others scaled down so the sum stays 255"""
    names = list(layers)
    W = np.stack([layers[n].astype(float) for n in names])
    for name, a in adds.items():
        k = names.index(name)
        a = np.clip(a, 0, 1)
        others = [q for q in range(len(names)) if q != k]
        rest = W[others].sum(0)
        newk = np.maximum(W[k], a * 255.0)
        scale = np.where(rest > 0, (255.0 - newk) / np.maximum(rest, 1e-6), 0.0)
        for q in others:
            W[q] = W[q] * scale
        W[k] = newk
    return {n: np.clip(np.round(W[q]), 0, 255).astype(np.uint8) for q, n in enumerate(names)}


def slots_for(key):
    return ["MI_BerlinRoad_" + key, "MI_BerlinRoad_Parts"]


def composite_line(lines, lid):
    """lane polyline, filleted; road_east carries on as central_lane past its end (Alexanderplatz)"""
    if lid == "road_east" and MODE == "all":
        re = C.resample(C.fillet(lines["road_east"], 3000.0), 100.0)[:239]
        ce = C.resample(C.fillet(lines["central_lane"], 3000.0), 100.0)
        jn = int(np.argmin(np.linalg.norm(ce - re[-1], axis=1)))
        comp = np.vstack([re[:-8], ce[jn + 8:549]])
        return C.fillet(comp[::5], 3000.0)
    return C.fillet(lines[lid], 3000.0)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "meshes").mkdir(exist_ok=True)
    land = C.land_dir(TAG)
    H = C.load_height(TAG)
    G, _lab = C.obstacle_grid(TAG, H)
    G_OBST = G.copy()
    names = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud"]
    layers = {n: np.fromfile(land / ("%s.r8" % n), dtype=np.uint8).reshape(C.N, C.N) for n in names}
    decals = json.load(open(land / "decals.json"))
    lay = json.load(open(C.LAYOUT))
    feats = [(f["points"][0][0], f["points"][0][1], KEEP_KINDS[f["kind"]]) for f in lay["features"]
             if f["kind"] in KEEP_KINDS and f.get("points")]
    lines = C.lane_points()
    roads, craters = [], []
    prev = []
    if (OUT / "plan.json").exists():
        prev = json.load(open(OUT / "plan.json")).get("craters", [])
    rails = {k: np.array(v["pts"], float) for k, v in json.load(open(C.SAVED / "rail_splines.json")).items()}
    masks = np.load(C.ROOT / "Saved/Berlin/terrain/Ger_Berlin_masks.npz")
    rail_block = ndimage.binary_dilation(masks["rail"], iterations=1)  # tracks + ballast: the road stops at them
    # ...except at a level crossing (a lane crossing a rail spline at more than 15 degrees)
    cross_by_lane = {}
    for lid, s0, s1, key in ROADS[MODE]:
        dense = C.resample(composite_line(lines, lid), 100.0)
        cr_list = J.find_crossings(lid, dense, rails)
        for cr in cr_list:
            R = rails[cr["rail"]]
            jj_ = int(cr["rj"])
            u_ = cr["rj"] - jj_
            cr["z"] = float(R[jj_, 2] * (1 - u_) + R[jj_ + 1, 2] * u_)
            cr["s"] = float(cr["i"])                  # dense is 1 m: index = s in m
            x, y = cr["xy"]
            ii_, jj2 = np.meshgrid(np.arange(C.N), np.arange(C.N), sparse=True)
            near = np.hypot(C.ORIGIN + ii_ * 100.0 - x, C.ORIGIN + jj2 * 100.0 - y) < 2500.0
            rail_block &= ~near
            feats.append((x, y, 2600.0))
            print("level crossing", lid, "at", [int(v) for v in cr["xy"]], "s", round(cr["s"]), "angle",
                  round(cr["angle"], 1), "rail z", round(cr["z"], 1))
        cross_by_lane[lid] = [c for c in cr_list if s0 <= c["s"] <= s1]
    G = G | rail_block
    KEEP = np.zeros(G.shape, bool)
    if TAG != "Ger":
        # this map's own terrain work (Coop_Berlin: the co-op AI Radixite field, bays): no road, no grading there
        KEEP = ndimage.binary_dilation(np.abs(H - C.load_height("Ger")) > 5.0, iterations=2)
        G = G | KEEP
        print("own terrain edits kept:", int(KEEP.sum()), "cells")
    # no road over the blast crater, the sinkholes, the river or the bridge causeway (8 m clear of them)
    bad = ndimage.binary_dilation(masks["crater"] | masks["sinkhole"] | masks["river"] | masks["bridge"], iterations=8)
    for lid, s0, s1, key in ROADS[MODE]:
        line = composite_line(lines, lid)
        dense = C.resample(line, 100.0)
        ss = np.arange(int(s0), int(min(s1, len(dense) - 1)) + 1)
        i = np.clip(((dense[ss, 0] - C.ORIGIN) / 100).astype(int), 0, C.N - 1)
        j = np.clip(((dense[ss, 1] - C.ORIGIN) / 100).astype(int), 0, C.N - 1)
        ok = ~bad[j, i]
        # the centreline inside an earlier road: that road carries the stretch (one road, junction pieces at the ends)
        mg = np.zeros(len(ss), bool)
        for o in roads:
            mg |= o.margin(dense[ss, 0], dense[ss, 1]) < -1.0
        good_ = ok & ~mg
        runs, start = [], None
        for q, good in enumerate(list(good_) + [False]):
            if good and start is None:
                start = q
            elif not good and start is not None:
                e0 = "merge" if start > 0 and mg[start - 1] else "free"
                e1 = "merge" if q < len(mg) and mg[q] else "free"
                # a blip out of an earlier road and straight back in is not a road of its own
                if (e0, e1) == ("merge", "merge") and q - start < 40:
                    pass
                elif q - start >= 25 or (q - start >= 6 and "merge" in (e0, e1)):
                    runs.append((float(ss[start]), float(ss[q - 1]), e0, e1))
                start = None
        for n, (a, b, e0, e1) in enumerate(runs):
            name = lid if len(runs) == 1 else "%s%d" % (lid, n + 1)
            road = Road(name, a, b, key, line, H, G, ends=(e0, e1), crossings=cross_by_lane.get(lid, []))
            roads.append(road)
        print(lid, "runs", [(r[0], r[1], r[2], r[3]) for r in runs])
    zones = J.find_junctions(roads)
    for z in zones:
        for q in z.seg[::20]:
            feats.append((float(q[0]), float(q[1]), (z.RZ + 3.0) * 100.0))
    for road in roads:
        road.craters = pick_craters(road, decals, feats, G, craters, [o for o in roads if o is not road], prev)
        for q, cr in enumerate(sorted(road.craters, key=lambda c: c["k"])):
            cr["index"] = q
        craters += road.craters
    jpieces = []
    for z in zones:
        mbj, jg = J.junction_mesh(z)
        jpieces.append((z, mbj, jg))
    Hn, wroad = grade_landscape(roads, H, layers, [jg for _z, _m, jg in jpieces])
    soft = ndimage.gaussian_filter(KEEP.astype(float), 1.5)
    Hn = H + (Hn - H) * (1 - np.clip(soft * 2, 0, 1))
    # standing things (ruin walls, heaps, units, bunkers, Forge targets) are not re-seated: freeze the ground under
    # them outside the road footprint, so no gap opens under a wall or a unit sinks
    # (also inside the footprint: base buildings, the Zoo flak tower, Forge targets and bunkers stand on some lanes)
    frz = ndimage.gaussian_filter(ndimage.binary_dilation(G_OBST, iterations=1).astype(float), 0.8)
    Hn = H + (Hn - H) * (1 - np.clip(frz * 2.5, 0, 1))
    pm, pr = dig_craters(craters, Hn, layers)
    newl = repaint(layers, {"BerlinRubble": pr * 0.8, "BerlinMud": pm * 0.9})
    C.save_height(OUT / "new_height.r16", Hn)
    for n in names:
        newl[n].tofile(OUT / ("new_%s.r8" % n))
    plan = dict(tag=TAG, mode=MODE, chunks=[], craters=[], hide_decals=[], roads=[])
    for ri, road in enumerate(roads):
        for name, pivot, mb in road_chunks(road, H, roads[:ri], zones):
            if sum(len(f) for f in mb.f) == 0:
                continue                      # wholly inside a junction piece
            nv, nf = mb.save(OUT / "meshes" / (name + ".npz"), pivot, slots_for(road.key))
            plan["chunks"].append(dict(name=name, pivot=pivot, key=road.key, verts=nv, faces=nf, folder=road.lid))
        plan["roads"].append(dict(lid=road.lid, key=road.key, s0=float(road.s[0]), s1=float(road.s[-1]),
                                  line=road.p[::10].tolist(), edge_mean=road.edge.mean(0).tolist()))
        for cr in road.craters:
            name, pivot, mb = crater_mesh(cr, road, Hn)
            nv, nf = mb.save(OUT / "meshes" / (name + ".npz"), pivot, slots_for(road.key))
            R = cr["R"] * 100.0
            plan["craters"].append(dict(name=name, pivot=pivot, x=cr["x"], y=cr["y"], R=cr["R"], depth=cr["depth"],
                                        key=cr["key"], road=cr["road"], mi=cr["mi"], z_floor=cr["z_floor"],
                                        decal_size=[cr["depth"] * 200 + 160.0, 2.0 * R, 2.0 * R],
                                        decal_spin=hsh(cr["x"], cr["y"], 21.0) * 360.0, verts=nv, faces=nf,
                                        from_decal=cr["from_decal"]))
    # junction pieces and level crossings
    for z, mbj, jg in jpieces:
        name = "SM_BerlinRoadJunc_%s_%s" % (z.B.key, z.name)
        cx, cy = jg.F.centroid.x, jg.F.centroid.y
        pivot = (cx, cy, float(jg.z(np.array([[cx, cy]]))[0]))
        slots = slots_for(z.A.key) + (["MI_BerlinRoad_" + z.B.key] if z.B.key != z.A.key else [])
        nv, nf = mbj.save(OUT / "meshes" / (name + ".npz"), pivot, slots)
        plan["chunks"].append(dict(name=name, pivot=pivot, key=z.A.key, verts=nv, faces=nf, folder="Junctions"))
    for road in roads:
        for q, cr in enumerate(road.crossings):
            deck, furn, nplank = J.crossing_meshes(road, cr, rails[cr["rail"]])
            x, y = cr["xy"]
            pivot = (x, y, cr["z"] + J.DECK_TOP)
            for part, mbx, shadow in (("deck", deck, False), ("furn", furn, True)):
                name = "SM_BerlinRoadXing_%s_%02d_%s" % (road.lid, q, part)
                nv, nf = mbx.save(OUT / "meshes" / (name + ".npz"), pivot, ["MI_BerlinRoad_Furn", "MI_BerlinRoad_Parts"])
                plan["chunks"].append(dict(name=name, pivot=pivot, key="Furn", verts=nv, faces=nf,
                                           folder="LevelCrossing", shadow=shadow))
            print("crossing piece", road.lid, "planks", nplank)
    # existing crater / puddle decals now on the road (the road mesh takes their bowls) or on a new crater
    for e in decals:
        if "Crater" not in e["m"]:
            continue
        for road in roads:
            dd = np.linalg.norm(road.p - np.array([e["x"], e["y"]]), axis=1)
            k = int(np.argmin(dd))
            d = float((np.array([e["x"], e["y"]]) - road.p[k]) @ road.nrm[k]) / 100.0
            inside = 0 < k < len(road.p) - 1 and abs(d) < road.edge[k, 0 if d >= 0 else 1] - 0.5
            if inside:
                plan["hide_decals"].append(e["l"])
                break
        else:
            import shapely
            if any(shapely.contains_xy(jg.F, e["x"], e["y"]) for _z, _m, jg in jpieces):
                plan["hide_decals"].append(e["l"])
    delta = Hn - H
    js, is_ = np.nonzero(np.abs(delta) > 0.5)
    plan["delta_bbox"] = [int(is_.min()), int(js.min()), int(is_.max()), int(js.max())] if len(is_) else None
    np.save(OUT / "delta.npy", delta.astype(np.float32))
    json.dump(plan, open(OUT / "plan.json", "w"), indent=1)
    print("roads", [(r.lid, r.key, len(r.s)) for r in roads])
    print("chunks", len(plan["chunks"]), "verts", sum(c["verts"] for c in plan["chunks"]),
          "faces", sum(c["faces"] for c in plan["chunks"]))
    print("craters", len(craters), [(c["road"], round(c["R"], 1), round(c["depth"], 2), c["from_decal"] is not None)
                                    for c in craters])
    print("hide decals", len(plan["hide_decals"]), "delta cm min %.0f max %.0f, bbox %s" %
          (delta.min(), delta.max(), plan["delta_bbox"]))
    preview(roads, craters, delta)


def preview(roads, craters, delta):
    b = None
    for r in roads:
        lo, hi = r.p.min(0) - 2500, r.p.max(0) + 2500
        b = (lo, hi) if b is None else (np.minimum(b[0], lo), np.maximum(b[1], hi))
    for k, r in enumerate(roads):
        lo, hi = r.p.min(0) - 2500, r.p.max(0) + 2500
        i0, i1 = int((lo[0] - C.ORIGIN) / 100), int((hi[0] - C.ORIGIN) / 100)
        j0, j1 = int((lo[1] - C.ORIGIN) / 100), int((hi[1] - C.ORIGIN) / 100)
        sub = delta[j0:j1, i0:i1][::-1]
        img = np.zeros(sub.shape + (3,), np.uint8)
        img[..., 0] = np.clip(sub * 4, 0, 255)
        img[..., 2] = np.clip(-sub * 4, 0, 255)
        img[..., 1] = (np.abs(sub) > 0.5) * 40
        Image.fromarray(img).resize((sub.shape[1] * 4, sub.shape[0] * 4), Image.Resampling.NEAREST).save(
            OUT / ("preview_%s.png" % r.lid))


if __name__ == "__main__":
    J.P = sys.modules[__name__]
    main()
