"""Junction pieces and level crossings for the Berlin roads (system python; used by rd_plan.py, which sets P = itself).

Junction (owner request 2026-12-21): where a later road B meets or leaves an earlier road A, the shared stretch is
carried by A alone (rd_plan drops B where its centreline lies inside A) and one modelled piece covers the zone round
B's joined end: the union of both footprints with filleted corners, one carriageway surface through the throat, kerbs
only on the outer edges and the gore nose, a flush granite row where B's setts meet A's surface, and for two tram
roads B's tracks curving into A's. The zone is a capsule round B's centreline over the stretch where the footprints
overlap; road chunks drop their triangles 1 m inside it and the piece overlaps them 1 cm higher with the same UVs.

Level crossing: where a road crosses a rail spline (RY_Rail_Main) the road is raised flat to the deck (rd_plan
Road.crossings), and a piece adds oak plank decking between and beside the rails with flangeways, plus St Andrew's
crosses and two barriers (one boom raised, one snapped)."""
import math

import numpy as np
import shapely
from scipy.spatial import cKDTree
from shapely.geometry import LineString, Polygon
from shapely.ops import unary_union

import rd_common as C

P = None                         # rd_plan module
GRID = 25.0                      # cm junction mesh grid
UV_WOOD, UV_STRIPE, UV_BOARD, UV_PAINT, UV_IRON = ((0.0, 0.0, 0.5, 0.5), (0.5, 0.0, 1.0, 0.25),
                                                   (0.5, 0.25, 1.0, 0.5), (0.0, 0.5, 0.5, 1.0), (0.5, 0.5, 1.0, 1.0))
RAIL_HEAD = 112.5                # cm over the RY_Rail_Main spline: rail head top (SM_RustedRefinery_RailRoad sec 1)
RAIL_Y = 75.0                    # cm rail head centre either side of the track axis
DECK_TOP = RAIL_HEAD - 1.0       # plank tops: heads stand 1 cm proud
ROAD_UNDER_DECK = DECK_TOP - 4.0  # road surface in the crossing: planks 4 cm proud of it


# ------------------------------------------------------------------ helpers
def tree(r):
    if not hasattr(r, "_tree"):
        r._tree = cKDTree(r.p)
    return r._tree


def proj(r, xy):
    """xy (n,2) cm -> kf fractional sample, d m (left +), past-the-ends bool"""
    xy = np.atleast_2d(xy)
    _, k = tree(r).query(xy)
    rel = xy - r.p[k]
    d = (rel * r.nrm[k]).sum(1) / 100.0
    al = (rel * r.tan[k]).sum(1) / 100.0
    past = ((k == 0) & (al < -0.3)) | ((k == len(r.p) - 1) & (al > 0.3))
    kf = np.clip(k + al / P.STEP, 0, len(r.p) - 1)
    return kf, d, past


def carr_level(r, kf, d):
    """carriageway-level surface (camber, no pavement raise) at |d| clipped to the kerb line"""
    t = r.t
    ad = np.clip(np.abs(d), 0, t["ck"])
    return r.zc_at(kf) - t["camber"] * np.interp(kf, np.arange(len(r.cam)), r.cam) * (ad / t["ck"]) ** 2


def width_at(r, ks, side, kind):
    e = r.edge[ks, side]
    return np.minimum(e, r.t["ck"]) if kind == "carr" else e


def band_poly(r, k0, k1, kind, rag0=False, rag1=False):
    """footprint ('foot') or carriageway ('carr') polygon of road r over samples k0..k1; ragged free ends"""
    ks = np.arange(k0, k1 + 1)
    L = r.p[ks] + r.nrm[ks] * (width_at(r, ks, 0, kind) * 100.0)[:, None]
    R = r.p[ks] - r.nrm[ks] * (width_at(r, ks, 1, kind) * 100.0)[:, None]
    cap1, cap0 = [], []
    if rag1:
        ds = np.linspace(width_at(r, ks[-1:], 0, kind)[0], -width_at(r, ks[-1:], 1, kind)[0], 14)
        cap1 = [r.world(np.array(k1 - r.end_rag(np.array(d), 4.0) / P.STEP), np.array(d)) for d in ds]
    if rag0:
        ds = np.linspace(-width_at(r, ks[:1], 1, kind)[0], width_at(r, ks[:1], 0, kind)[0], 14)
        cap0 = [r.world(np.array(k0 + r.end_rag(np.array(d), 1.0) / P.STEP), np.array(d)) for d in ds]
    pts = [L] + ([np.array(cap1)] if len(cap1) else []) + [R[::-1]] + ([np.array(cap0)] if len(cap0) else [])
    return Polygon(np.vstack(pts)).buffer(0)


class Zone:
    def __init__(self, name, A, B, end, ks):
        self.name, self.A, self.B, self.end = name, A, B, end
        self.RZ = B.t["half"] + 7.0
        seg = B.p[ks]
        self.seg = C.resample(seg, 25.0) if len(seg) > 1 else seg
        self._t = cKDTree(self.seg)
        self.poly = LineString(self.seg).buffer(self.RZ * 100.0, quad_segs=24)

    def dist(self, xy):
        """m from the zone spine"""
        xy = np.asarray(xy, float)
        sh = xy.shape[:-1]
        return (self._t.query(xy.reshape(-1, 2))[0] / 100.0).reshape(sh)

    def inside(self, xy, inset):
        return self.dist(xy) <= self.RZ - inset


def fold(x, lo, hi):
    """reflect x into [lo, hi] (triangle wave): continuous, unchanged inside the interval"""
    L = hi - lo
    y = np.mod(x - lo, 2 * L)
    return lo + np.where(y <= L, y, 2 * L - y)


# ------------------------------------------------------------------ detection
def find_junctions(roads):
    """A later road's joined end (run cut where it entered an earlier road) -> Zone round the overlap"""
    zones = []
    for bi, B in enumerate(roads):
        for end in ("start", "end"):
            if B.ends[0 if end == "start" else 1] != "merge":
                continue
            kend = 0 if end == "start" else len(B.p) - 1
            cand = [(float(A.margin(*B.p[kend])), A) for A in roads[:bi]]
            if not cand:
                continue
            m, A = min(cand, key=lambda c: c[0])
            if m > 2.0:
                continue
            step = 1 if end == "start" else -1
            k = kend
            n = 0
            while 0 <= k < len(B.p) and n < 240:
                if A.margin(*B.p[k]) > max(B.edge[k]) + 0.5:
                    break
                k += step
                n += 1
            k = int(np.clip(k + step * 8, 0, len(B.p) - 1))
            ks = np.arange(min(k, kend), max(k, kend) + 1)
            z = Zone("%s_%s" % (B.lid, end), A, B, end, ks)
            zones.append(z)
            print("junction", z.name, "into", A.lid, "spine m", round(len(ks) * P.STEP, 1), "RZ", z.RZ)
    return zones


def find_crossings(lid, dense, rails, min_angle=15.0):
    """road centreline (n,2 cm) x rail polylines (m,3 cm) -> [dict(xy, s_index, angle, rail_i, rail_s)]"""
    out = []
    for name, R in rails.items():
        rp = R[:, :2]
        for i in range(len(dense) - 1):
            a, b = dense[i], dense[i + 1]
            # quick reject
            lo, hi = np.minimum(a, b) - 1, np.maximum(a, b) + 1
            cand = np.nonzero((rp[:-1, 0] <= hi[0] + 200) & (rp[:-1, 0] >= lo[0] - 200)
                              & (rp[:-1, 1] <= hi[1] + 200) & (rp[:-1, 1] >= lo[1] - 200))[0]
            for j in cand:
                c, d = rp[j], rp[j + 1]
                r_, s_ = b - a, d - c
                den = r_[0] * s_[1] - r_[1] * s_[0]
                if abs(den) < 1e-9:
                    continue
                t = ((c - a)[0] * s_[1] - (c - a)[1] * s_[0]) / den
                u = ((c - a)[0] * r_[1] - (c - a)[1] * r_[0]) / den
                if 0 <= t <= 1 and 0 <= u <= 1:
                    ang = math.degrees(math.acos(abs(r_ @ s_) / (np.linalg.norm(r_) * np.linalg.norm(s_))))
                    if ang >= min_angle:
                        out.append(dict(lid=lid, xy=(a + r_ * t).tolist(), i=i + t, angle=ang, rail=name, rj=j + u))
    return out


# ------------------------------------------------------------------ junction surface
class JGeom:
    """shapely geometry + the surface function of one junction"""

    def __init__(self, Z):
        self.Z = Z
        A, B = Z.A, Z.B
        lo = Z.seg.min(0) - (Z.RZ * 100 + 2500)
        hi = Z.seg.max(0) + (Z.RZ * 100 + 2500)

        def krange(r):
            m = np.all((r.p >= lo) & (r.p <= hi), 1)
            idx = np.nonzero(m)[0]
            return (int(idx.min()), int(idx.max())) if len(idx) else None

        self.ka, self.kb = krange(A), krange(B)
        ka0, ka1 = self.ka
        kb0, kb1 = self.kb
        ragA0 = ka0 == 0 and A.ends[0] == "free"
        ragA1 = ka1 == len(A.p) - 1 and A.ends[1] == "free"
        ragB0 = kb0 == 0 and B.ends[0] == "free"
        ragB1 = kb1 == len(B.p) - 1 and B.ends[1] == "free"
        self.footA = band_poly(A, ka0, ka1, "foot", ragA0, ragA1)
        self.footB = band_poly(B, kb0, kb1, "foot", ragB0, ragB1)
        self.carrA = band_poly(A, ka0, ka1, "carr", ragA0, ragA1)
        self.carrB = band_poly(B, kb0, kb1, "carr", ragB0, ragB1)
        F = unary_union([self.footA, self.footB]).buffer(300.0).buffer(-300.0)
        self.F = F.intersection(Z.poly)
        kerbed = A.t["kerb"] or B.t["kerb"]
        Cc = unary_union([self.carrA, self.carrB]).buffer(500.0).buffer(-500.0)
        self.Cc = Cc.intersection(self.F) if kerbed else self.F
        self.Pp = self.F.difference(self.Cc)
        self.kerbed = kerbed
        self.raise_ = max(A.t["raise_"], B.t["raise_"])
        # outer edge (where the piece meets landscape, not the zone circle where road chunks continue)
        self.outer = self.F.boundary.difference(Z.poly.exterior.buffer(60.0))
        shapely.prepare(self.F)
        shapely.prepare(self.Cc)
        shapely.prepare(self.carrA)
        shapely.prepare(self.carrB)
        shapely.prepare(self.footA)
        shapely.prepare(self.footB)

    def owner_profile(self, xy):
        """per point: owner index 0 (A) / 1 (B) by footprint, and that road's full profile (chunk-identical)"""
        A, B = self.Z.A, self.Z.B
        ka, da, pa = proj(A, xy)
        kb, db, pb = proj(B, xy)
        ma = np.where(pa, np.inf, np.abs(da) - np.where(da >= 0, A.edge[ka.astype(int), 0], A.edge[ka.astype(int), 1]))
        mb = np.where(pb, np.inf, np.abs(db) - np.where(db >= 0, B.edge[kb.astype(int), 0], B.edge[kb.astype(int), 1]))
        own = (mb < ma).astype(int)
        ea = np.where(da >= 0, A.edge[ka.astype(int), 0], A.edge[ka.astype(int), 1])
        eb = np.where(db >= 0, B.edge[kb.astype(int), 0], B.edge[kb.astype(int), 1])
        za = A.profile(ka, np.clip(da, -ea, ea))
        zb = B.profile(kb, np.clip(db, -eb, eb))
        return own, np.where(own == 0, za, zb), (ka, da, pa), (kb, db, pb)

    def z(self, xy, with_raise=True):
        xy = np.atleast_2d(np.asarray(xy, float))
        A, B = self.Z.A, self.Z.B
        own, zown, (ka, da, pa), (kb, db, pb) = self.owner_profile(xy)
        za = carr_level(A, ka, da)
        zb = carr_level(B, kb, db)
        wa = 20.0 * np.exp(-(np.maximum(0, np.abs(da) - A.t["ck"]) / 2.5) ** 2) * (~pa) + 1e-4
        wb = np.exp(-(np.maximum(0, np.abs(db) - B.t["ck"]) / 2.0) ** 2) * (~pb) + 1e-4
        zbl = (wa * za + wb * zb) / (wa + wb)
        inA = (np.abs(da) <= A.t["ck"]) & ~pa
        zbl = np.where(inA, za, zbl)
        if with_raise and self.kerbed:
            dc = shapely.distance(self.Cc, shapely.points(xy[:, 0], xy[:, 1])) / 100.0
            zbl = zbl + self.raise_ * np.clip(dc / 0.35, 0, 1)
        if not self.outer.is_empty:
            de = shapely.distance(self.outer, shapely.points(xy[:, 0], xy[:, 1])) / 100.0
            zbl = zbl - 9.0 * np.clip(1 - de / 0.6, 0, 1)
        alpha = np.clip((self.Z.RZ - self.Z.dist(xy)) / 2.0, 0, 1)
        return alpha * zbl + (1 - alpha) * zown + 1.0


def junction_mesh(Z, G=None):
    """-> MeshBuf (slots: 0 A atlas, 1 Parts, 2 kerb, 3 B atlas when B's tier differs)"""
    J = JGeom(Z)
    A, B = Z.A, Z.B
    mb = P.MeshBuf()
    minx, miny, maxx, maxy = J.F.bounds
    xs = np.arange(math.floor(minx / GRID) * GRID, maxx + GRID, GRID)
    ys = np.arange(math.floor(miny / GRID) * GRID, maxy + GRID, GRID)
    nx, ny = len(xs), len(ys)
    X, Y = np.meshgrid(xs, ys)
    V = np.stack([X.ravel(), Y.ravel()], 1)
    cx, cy = (X[:-1, :-1] + GRID / 2).ravel(), (Y[:-1, :-1] + GRID / 2).ravel()
    inF = shapely.contains_xy(J.F, cx, cy)
    cells = np.nonzero(inF)[0]
    cc = np.stack([cx[cells], cy[cells]], 1)
    inC = shapely.contains_xy(J.Cc, cc[:, 0], cc[:, 1])
    inCA = shapely.contains_xy(J.carrA, cc[:, 0], cc[:, 1])
    inCB = shapely.contains_xy(J.carrB, cc[:, 0], cc[:, 1])
    inFA = shapely.contains_xy(J.footA, cc[:, 0], cc[:, 1])
    pts = shapely.points(cc[:, 0], cc[:, 1])
    dCA = shapely.distance(J.carrA, pts)
    dCB = shapely.distance(J.carrB, pts)
    dFA = shapely.distance(J.footA, pts)
    dFB = shapely.distance(J.footB, pts)
    own = np.where(inC, np.where(inCA, 0, np.where(inCB, 1, (dCB < dCA).astype(int))),
                   np.where(inFA, 0, (dFB < dFA).astype(int)))
    # vertices: shared position + z, UV per (owner, class)
    used = np.zeros(nx * ny, bool)
    ci, cj = cells % (nx - 1), cells // (nx - 1)
    for di, dj in ((0, 0), (1, 0), (0, 1), (1, 1)):
        used[(cj + dj) * nx + ci + di] = True
    vid = np.nonzero(used)[0]
    zv = np.zeros(nx * ny)
    zv[vid] = J.z(V[vid])
    roads = (A, B)
    key_slot = {A.key: 0}
    if B.key != A.key:
        key_slot[B.key] = 3
    verts, uvs, faces, mats = [], [], [], []
    vb = {}
    for oi, r in enumerate(roads):
        kf, _, _ = proj(r, Z.seg[len(Z.seg) // 2:len(Z.seg) // 2 + 1])
        vb[oi] = math.floor((r.s[0] + kf[0] * P.STEP) / P.PER)
    proj_cache = {}

    def uv_of(oi, cls, ids):
        r = roads[oi]
        t = r.t
        if oi not in proj_cache:
            proj_cache[oi] = proj(r, V[vid])
        kf, d, _ = proj_cache[oi]
        pos = np.searchsorted(vid, ids)
        kf, d = kf[pos], d[pos]
        # cells beyond the owner's band (the paved throat between two carriageways, the gore island) mirror the
        # band's texture back instead of clamping it (a clamp stretches one texel column into stripes)
        if cls == 0:
            dd = fold(d, -(t["ck"] - 0.15), t["ck"] - 0.15)
        else:
            dd = np.sign(d + 1e-6) * fold(np.abs(d), t["ck"] + 0.45, t["D"] - 0.5)
        s = r.s[0] + kf * P.STEP
        return np.stack([(t["D"] - dd) / (2 * t["D"]), s / P.PER - vb[oi]], 1)

    groups = {}
    for n, c in enumerate(cells):
        groups.setdefault((int(own[n]), 0 if inC[n] else 1), []).append(c)
    for (oi, cls), cl in groups.items():
        cl = np.array(cl)
        ci, cj = cl % (nx - 1), cl // (nx - 1)
        quad = np.stack([cj * nx + ci, cj * nx + ci + 1, (cj + 1) * nx + ci + 1, (cj + 1) * nx + ci], 1)
        ids = np.unique(quad)
        uv = uv_of(oi, cls, ids)
        base = len(verts)
        loc = {int(g): base + q for q, g in enumerate(ids)}
        for q, g in enumerate(ids):
            verts.append((V[g, 0], V[g, 1], zv[g]))
        uvs.extend(uv.tolist())
        m = key_slot[roads[oi].key]
        for a, b, c_, d in quad:
            faces.append((loc[a], loc[d], loc[c_]))
            faces.append((loc[a], loc[c_], loc[b]))
            mats += [m, m]
    verts = np.array(verts)
    faces = np.array(faces)
    # winding: up-facing (counter-clockwise seen from +z in UE's left-handed xy -> check sign once)
    e1 = verts[faces[:, 1]] - verts[faces[:, 0]]
    e2 = verts[faces[:, 2]] - verts[faces[:, 0]]
    if np.cross(e1, e2)[:, 2].mean() < 0:
        faces = faces[:, [0, 2, 1]]
    # MeshBuf.add takes one material per call: split into per-material vertex sets
    mats = np.array(mats)
    for m in sorted(set(mats.tolist())):
        f = faces[mats == m]
        ids = np.unique(f)
        remap = -np.ones(len(verts), int)
        remap[ids] = np.arange(len(ids))
        mb.add(verts[ids], np.array(uvs)[ids], remap[f], m)
    nk = 0
    if J.kerbed:
        nk += kerbs_along(mb, J, J.Cc.boundary.intersection(J.F.buffer(-40.0)), kind="kerb")
        nk += kerbs_along(mb, J, J.carrA.boundary.intersection(J.Cc.buffer(-30.0)), kind="flush")
    nr = 0
    if A.t["rails"] and B.t["rails"]:
        nr = tram_links(mb, J)
    print("  piece", Z.name, "cells", len(cells), "kerb/flush stones", nk, "rail links", nr)
    return mb, J


def kerbs_along(mb, J, lines, kind):
    """granite stones along lines (inside the zone): kerb = raised kerb facing the carriageway, flush = sett row"""
    Z = J.Z
    if lines.is_empty:
        return 0
    geoms = getattr(lines, "geoms", [lines])
    n = 0
    for g in geoms:
        if g.geom_type != "LineString" or g.length < 60.0:
            continue
        L = g.length
        cnt = max(1, int(round(L / 100.0)))
        step = L / cnt
        for q in range(cnt):
            a = g.interpolate(q * step + step * 0.5)
            p0 = np.array(g.interpolate(max(0.0, q * step + step * 0.5 - 20)).coords[0])
            p1 = np.array(g.interpolate(min(L, q * step + step * 0.5 + 20)).coords[0])
            c = np.array(a.coords[0])
            if not Z.inside(c[None, :], 0.5)[0]:
                continue
            tu = p1 - p0
            if np.linalg.norm(tu) < 1e-3:
                continue
            tu = tu / np.linalg.norm(tu)
            nv = np.array([-tu[1], tu[0]])
            h = P.hsh(c[0] * 0.01, c[1] * 0.01, 3.0)
            if kind == "kerb":
                side = 1.0 if shapely.contains_xy(J.Pp, *(c + nv * 30.0)) else -1.0
                ax_a = np.array([nv[0] * side, nv[1] * side, 0.0])
                ctr = c + ax_a[:2] * 15.0
                top = float(J.z(ctr + ax_a[:2] * 15.0)[0]) + P.KERB_PROUD + 2.0 * (h - 0.5)
                hgt = J.raise_ + P.KERB_PROUD + 16.0
                mb.kerb((ctr[0], ctr[1], top - hgt / 2), (tu[0], tu[1], 0.0), ax_a, (0, 0, 1.0), step * 0.95, 15.0,
                        hgt / 2, -hgt / 2, 4.0, 1.5, (0.26 * h, 0.12 * P.hsh(c[0], c[1], 8.0)))
            else:
                ax_a = np.array([nv[0], nv[1], 0.0])
                top = float(J.z(c)[0]) + 0.6
                hgt = 8.0
                mb.kerb((c[0], c[1], top - hgt / 2), (tu[0], tu[1], 0.0), ax_a, (0, 0, 1.0), step * 0.95, 12.0,
                        hgt / 2, -hgt / 2, 1.5, 1.5, (0.26 * h, 0.12 * P.hsh(c[0], c[1], 9.0)))
            n += 1
    return n


def hermite(p0, t0, p1, t1, n):
    s = np.linspace(0, 1, n)[:, None]
    h00, h10, h01, h11 = 2 * s ** 3 - 3 * s ** 2 + 1, s ** 3 - 2 * s ** 2 + s, -2 * s ** 3 + 3 * s ** 2, s ** 3 - s ** 2
    return h00 * p0 + h10 * t0 + h01 * p1 + h11 * t1


def tram_links(mb, J):
    """B's two tracks follow B, then curve into A's matching tracks (near track to near track)"""
    Z = J.Z
    A, B = Z.A, Z.B
    tracks = [(-1.55, (-2.2675, -0.8325)), (1.55, (0.8325, 2.2675))]
    # B samples inside the zone, ordered toward the joined end
    kin = np.nonzero(Z.inside(B.p, 0.5))[0]
    if len(kin) < 10:
        return 0
    if Z.end == "end":
        kin = kin[kin >= kin.min()]
    else:
        kin = kin[::-1]
    free_lo = 2.6 / P.STEP if B.ends[0] == "free" else 0
    free_hi = len(B.p) - 1 - (2.6 / P.STEP if B.ends[1] == "free" else 0)
    kin = kin[(kin >= free_lo) & (kin <= free_hi)]
    kend = kin[-1]
    dirB = B.tan[kend] * (1 if Z.end == "end" else -1)
    # where B's centre reaches A: link start 30 m before the joined end
    nlink = int(30.0 / P.STEP)
    kstart = kin[max(0, len(kin) - nlink)]
    cA = A.p[int(np.argmin(np.linalg.norm(A.p - B.p[kend], axis=1)))]
    sideB = 1.0 if ((cA - B.p[kend]) @ B.nrm[kend]) > 0 else -1.0
    kfA, _, _ = proj(A, B.p[kend][None, :])
    kA = int(kfA[0])
    sgn = 1 if (A.tan[kA] @ dirB) > 0 else -1
    kA_end = int(np.clip(kA + sgn * 14.0 / P.STEP, 0, len(A.p) - 1))
    dA_side = 1.0 if ((B.p[kend] - A.p[kA]) @ A.nrm[kA]) > 0 else -1.0
    n = 0
    for tb, rails_b in tracks:
        near = (tb * sideB) > 0                      # this B track is the one nearer A
        ta = 1.55 * dA_side * (1 if near else -1)
        # straight part along B
        ks = kin[:max(2, len(kin) - nlink)]
        for half in (-0.7175, 0.7175):
            pts = []
            for k in ks:
                pxy = B.world(np.array(float(k)), np.array(tb + half))
                pts.append(pxy)
            p0 = B.world(np.array(float(kstart)), np.array(tb + half))
            t0 = B.tan[kstart] * (1 if Z.end == "end" else -1)
            p1 = A.world(np.array(float(kA_end)), np.array(ta + half * sgn))
            t1 = A.tan[kA_end] * sgn
            L = np.linalg.norm(p1 - p0)
            curve = hermite(p0, t0 * L, p1, t1 * L, max(8, int(L / 50.0)))
            path = np.vstack([np.array(pts[:-1]) if len(pts) > 1 else np.zeros((0, 2)), curve])
            z = J.z(path, with_raise=False) + 1.5 - 1.0
            P.rail_strip(mb, np.column_stack([path, z]))
            n += 1
    return n


# ------------------------------------------------------------------ level crossing
def rail_frame(R, rj):
    """rail polyline (m,3) at fractional index rj -> point xy, z, unit tangent, left normal"""
    j = int(np.clip(math.floor(rj), 0, len(R) - 2))
    a = rj - j
    p = R[j] * (1 - a) + R[j + 1] * a
    t = R[j + 1, :2] - R[j, :2]
    t /= np.linalg.norm(t)
    return p[:2], p[2], t, np.array([-t[1], t[0]])


def rail_at(R, s_cm):
    """point on rail polyline at arc length s (cm): xy, z, tangent, normal"""
    seg = np.linalg.norm(np.diff(R[:, :2], axis=0), axis=1)
    cs = np.concatenate([[0.0], np.cumsum(seg)])
    j = int(np.clip(np.searchsorted(cs, s_cm) - 1, 0, len(R) - 2))
    a = (s_cm - cs[j]) / max(seg[j], 1e-6)
    return rail_frame(R, j + a)


def crossing_meshes(road, cr, R):
    """-> (deck MeshBuf, furniture MeshBuf) for one crossing of road over rail polyline R"""
    deck, furn = P.MeshBuf(), P.MeshBuf()
    seg = np.linalg.norm(np.diff(R[:, :2], axis=0), axis=1)
    cs = np.concatenate([[0.0], np.cumsum(seg)])
    j = int(math.floor(cr["rj"]))
    s0 = cs[j] + (cr["rj"] - j) * seg[j]
    lanes = [(-132.0, 30.0), (-100.0, 30.0), (-48.0, 30.0), (-16.0, 30.0), (16.0, 30.0), (48.0, 30.0),
             (100.0, 30.0), (132.0, 30.0)]
    nplank = 0
    for w, width in lanes:
        us = np.arange(-3000.0, 3000.0, 10.0)
        pts = []
        for u in us:
            p, z, t, n = rail_at(R, s0 + u)
            pts.append((p + n * w, z, t, n))
        inside = np.array([road.margin(*q[0]) <= -0.15 for q in pts])
        # contiguous runs
        q = 0
        while q < len(us):
            if not inside[q]:
                q += 1
                continue
            e = q
            while e + 1 < len(us) and inside[e + 1]:
                e += 1
            # split the run into timbers of 2.5-4 m with 3 cm joints
            ua, ub = us[q], us[e]
            cur = ua
            while cur < ub - 30:
                ln = min(ub - cur, 250.0 + 150.0 * P.hsh(w, cur, 1.0))
                h = P.hsh(w * 0.1, cur * 0.01, 2.0)
                if h < 0.07:                          # shot away / burnt timber
                    cur += ln + 3.0
                    continue
                um = cur + ln / 2
                p, z, t, n = rail_at(R, s0 + um)
                c = p + n * w
                yaw = 0.05 * (P.hsh(w, cur, 3.0) - 0.5) if h < 0.14 else 0.0
                tt = t * math.cos(yaw) + n * math.sin(yaw)
                nn = np.array([-tt[1], tt[0]])
                top = z + DECK_TOP + (1.5 if h < 0.14 else 0.0) + 0.6 * (P.hsh(w, cur, 4.0) - 0.5)
                u0 = 0.4 * P.hsh(w, cur, 5.0)
                row = int(P.hsh(w, cur, 6.0) * 8)
                v0 = row * 0.0625 + 0.004
                deck.box((c[0], c[1], top - 4.0), (tt[0], tt[1], 0), (nn[0], nn[1], 0), (0, 0, 1),
                         (ln, width - 1.0, 8.0), (u0, v0, min(0.5, u0 + ln / 800.0), v0 + 0.054), mat=0)
                nplank += 1
                cur += ln + 3.0
            q = e + 1
    # dark flangeways just inside each running rail
    for w in (-(RAIL_Y - 9.0), RAIL_Y - 9.0):
        us = np.arange(-3000.0, 3000.0, 50.0)
        segp = []
        for u in us:
            p, z, t, n = rail_at(R, s0 + u)
            c = p + n * w
            if road.margin(*c) <= -0.15:
                segp.append((c, z, t, n))
            elif segp:
                flange(deck, segp)
                segp = []
        if segp:
            flange(deck, segp)
    furniture(furn, road, cr, R, s0)
    return deck, furn, nplank


def flange(mb, segp):
    for (c, z, t, n), (c2, z2, _, _) in zip(segp[:-1], segp[1:]):
        m = (c + c2) / 2
        ln = np.linalg.norm(c2 - c)
        mb.box((m[0], m[1], (z + z2) / 2 + DECK_TOP - 3.0), (t[0], t[1], 0), (n[0], n[1], 0), (0, 0, 1),
               (ln, 6.0, 2.0), UV_IRON, mat=0)


def ground(road, xy):
    kf, d, _ = proj(road, np.asarray(xy, float)[None, :])
    e = road.edge[int(kf[0]), 0 if d[0] >= 0 else 1]
    return float(road.profile(kf, np.clip(d, -e, e))[0])


def furniture(mb, road, cr, R, s0):
    """St Andrew's crosses and barriers on the right-hand side of both approaches"""
    t = road.t
    p_x, z_x, tr, nr = rail_at(R, s0)
    kf, _, _ = proj(road, np.array(p_x)[None, :])
    kx = float(kf[0])
    for approach in (-1, 1):                          # -1: traffic coming from lower s, driving +s
        right = -1.0 if approach == -1 else 1.0       # left normal = +d
        drive = road.tan[int(kx)] * (-approach)
        for kind, wdist, dside in (("cross", 7.0, t["ck"] + 1.1), ("barrier", 4.2, t["ck"] + 0.45)):
            # walk along the road from the crossing toward the approach until |w| reaches wdist at that d
            best = None
            for step in range(0, int(40.0 / P.STEP)):
                k = kx + approach * step
                if not 0 <= k < len(road.p):
                    break
                q = road.world(np.array(k), np.array(right * dside))
                w = float((q - p_x) @ nr)
                if abs(w) >= wdist * 100.0:
                    best = (k, q)
                    break
            if best is None:
                continue
            k, q = best
            gz = ground(road, q)
            across = road.nrm[int(k)] * (-right)       # from the right kerb toward the left of the road
            if kind == "cross":
                andreas(mb, q, gz, drive, across)
            else:
                barrier(mb, q, gz, drive, across, broken=(approach == 1), span=2 * t["ck"] + 0.3)


def v3(a, z=0.0):
    return np.array([a[0], a[1], z])


def andreas(mb, q, gz, drive, across):
    up = np.array([0, 0, 1.0])
    mb.box((q[0], q[1], gz + 120.0), v3(drive), v3(across), up, (9.0, 9.0, 260.0), UV_PAINT, mat=0)
    face = -v3(drive)                                 # boards face the oncoming traffic
    hc = np.array([q[0], q[1], gz + 215.0]) + face * 6.0
    for sg in (1, -1):
        ax = (v3(across) * math.cos(math.radians(45)) + up * sg * math.sin(math.radians(45)))
        ax_v = np.cross(face, ax)
        mb.box(hc + face * (1.6 if sg > 0 else 0.0), ax, ax_v, face, (112.0, 13.0, 2.5), UV_BOARD, mat=0)


def barrier(mb, q, gz, drive, across, broken, span):
    up = np.array([0, 0, 1.0])
    post_h = 105.0
    mb.box((q[0], q[1], gz + post_h / 2 - 8.0), v3(drive), v3(across), up, (26.0, 26.0, post_h), UV_PAINT, mat=0)
    pivot = np.array([q[0], q[1], gz + post_h - 4.0])
    # counterweight behind the pivot
    cw = pivot - v3(across) * 45.0 + up * 4.0
    mb.box(cw, v3(across), v3(drive), up, (55.0, 24.0, 34.0), UV_IRON, mat=0)
    length = span * 100.0
    if not broken:
        ang = math.radians(78.0)                       # boom left up, slightly askew
        ax = v3(across) * math.cos(ang) + up * math.sin(ang) + v3(drive) * 0.06
        ax /= np.linalg.norm(ax)
        c = pivot + ax * (length / 2)
        mb.box(c, ax, v3(drive), np.cross(ax, v3(drive)), (length, 11.0, 9.0), UV_STRIPE, mat=0)
    else:
        # snapped: a 2.8 m stub sagging from the pivot, the rest lying on the road by the kerb
        ang = math.radians(-9.0)
        ax = v3(across) * math.cos(ang) + up * math.sin(ang)
        stub = 280.0
        c = pivot + ax * (stub / 2)
        mb.box(c, ax, v3(drive), np.cross(ax, v3(drive)), (stub, 11.0, 9.0), UV_STRIPE, mat=0)
        rest = length - stub - 20.0
        yaw = math.radians(-16.0)
        dirl = v3(across) * math.cos(yaw) + v3(drive) * math.sin(yaw)
        c2 = np.array([q[0], q[1], gz]) + v3(across) * (stub + 40.0 + rest / 2) + v3(drive) * (-60.0) + up * 5.0
        tilt = np.cross(dirl, up)
        mb.box(c2, dirl, tilt, np.cross(dirl, tilt) * -1, (rest, 11.0, 9.0),
               (0.5 + 0.18, 0.0, 1.0, 0.25), mat=0)
