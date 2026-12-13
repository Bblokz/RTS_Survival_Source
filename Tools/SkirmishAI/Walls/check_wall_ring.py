"""Independent geometric check of the skirmish AI wall ring.

Places the REAL wall meshes (exported FBX: LOD0 render mesh + UCX collision hulls)
at the world transforms recorded in a skirmish showcase run and measures every
joint between neighbouring spawned pieces. It reads no planner constant: ports
(connection end faces), shell/dressing split, foot band, deck heights and the
outer side are derived from the mesh geometry; neighbours are found by end-face
geometry, not by the order in the JSON.

Usage (plain Python 3 + numpy; Blender is called once to convert the FBX):
    python Source/Tools/SkirmishAI/Walls/check_wall_ring.py <run folder> [options]

    <run folder>     folder with NN_tXXXX.json checkpoints (e.g. .../showcase-SK_Domruine)
    --fbx DIR        FBX folder (default <repo>/Saved/SkirmishAI/Walls/fbx)
    --blender EXE    Blender for FBX -> npz (default D:/Blender/BlenderSoftware/4.0/blender.exe)
    --cache DIR      npz cache (default %TEMP%/check_wall_ring_cache)
    --checkpoint S   only checkpoints whose file name contains S
    --json FILE      also write every measurement as JSON
    --no-predicted   skip the predicted (plan pose) joints
    --verbose        print per-joint profiles and deck rows

Frames: Unreal cm, left-handed, X fwd, Y right, Z up. The FBX importer gives mesh
data in cm with Y mirrored (Unreal Y = -FBX Y); the checker re-asserts this per piece
against mesh_bounds_min/max in the JSON (which are the union of all LODs).

Mesh split: the largest welded connected component of LOD0 is the "shell" (the
solid wall body, its top = walkway slab). Everything else is "dressing" (barbed
wire, posts, walkway planks).

Joint frame: u = along the wall from piece A into piece B, v = across the wall,
positive OUTWARD (away from the ring centre), z = world up. All values in cm.
  gap        shell silhouette: B start - A end along u, per 1 cm height row
             (negative = overlap). foot = battered foot rows, body = rows above
             it up to the lower walkway slab.
  notch      worst gap on 5 lines along u at fixed v across the shared wall
             thickness (finds a re-entrant slot in one face that the silhouette hides)
  seethru    longest empty u-run of BOTH pieces' full render meshes (shell +
             dressing) looking straight across the wall, within 60 cm of the joint
  out/in     face step across the wall, B face - A face, at the contact (3 cm
             either side of the seam) and settled (30 cm inside each piece).
             positive = B more outward. in = ring-inner face, out = outer face.
             Table shows median contact / median settled / worst row.
  slab       walkway slab (shell top): z step B-A and u gap on rows across the
             shared walkway width; plank = same for the plank dressing
  ucx        same silhouette gap on the UCX collision hulls (walk-through proxy),
             and collision top step along the walkway centre line
"""
import os
import sys
import json
import glob
import math
import subprocess
import tempfile


# --------------------------------------------------------------------------
# Blender side: FBX -> npz (blender -b --factory-startup -P this -- --export FBXDIR OUTDIR)
# --------------------------------------------------------------------------
def _blender_export(fbx_dir, out_dir):
    import bpy
    import numpy as np
    os.makedirs(out_dir, exist_ok=True)
    for f in sorted(os.listdir(fbx_dir)):
        if not f.lower().endswith('.fbx'):
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=os.path.join(fbx_dir, f))
        out = {}
        for o in bpy.context.scene.objects:
            if o.type != 'MESH':
                continue
            me = o.data
            me.calc_loop_triangles()
            co = np.array([v.co[:] for v in me.vertices], dtype=np.float64)
            tri = np.array([t.vertices[:] for t in me.loop_triangles], dtype=np.int64)
            key = 'UCX' if o.name.startswith('UCX') else o.name.rsplit('_', 1)[-1]
            out[key + '_v'] = co          # raw mesh-data coordinates (cm)
            out[key + '_t'] = tri
            out[key + '_mw'] = np.array(o.matrix_world)
        np.savez(os.path.join(out_dir, f[:-4] + '.npz'), **out)
        print('exported', f, sorted(out.keys()))


if '--export' in sys.argv:
    _a = sys.argv[sys.argv.index('--export') + 1:]
    _blender_export(_a[0], _a[1])
    sys.exit(0)

import numpy as np  # noqa: E402

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', '..'))
DEFAULT_FBX = os.path.join(REPO, 'Saved', 'SkirmishAI', 'Walls', 'fbx')
DEFAULT_BLENDER = 'D:/Blender/BlenderSoftware/4.0/blender.exe'
CONTACT_IN = 3.0      # cm inside a piece's own end face for the contact profile
SETTLED_IN = 30.0     # cm inside for the settled profile
SEE_WINDOW = 60.0     # cm either side of the joint for the see-through test


# --------------------------------------------------------------------------
# geometry helpers
# --------------------------------------------------------------------------
def tri_normals(P):
    N = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    A = np.linalg.norm(N, axis=1)
    return N / np.maximum(A, 1e-12)[:, None], A / 2.0


def plane_slice(P, axis, val):
    """Intersect triangles P (n,3,3) with plane coord[axis]==val -> segments (k,2,3)."""
    if len(P) == 0:
        return np.zeros((0, 2, 3))
    d = P[:, :, axis] - val
    pts, valid = [], []
    for i, j in ((0, 1), (1, 2), (2, 0)):
        di, dj = d[:, i], d[:, j]
        cross = (di > 0) != (dj > 0)
        t = np.where(cross, di / np.where(cross, di - dj, 1.0), 0.0)
        pts.append(P[:, i] + t[:, None] * (P[:, j] - P[:, i]))
        valid.append(cross)
    pts = np.stack(pts, 1)
    valid = np.stack(valid, 1)
    two = valid.sum(1) == 2
    pts, valid = pts[two], valid[two]
    order = np.argsort(~valid, axis=1, kind='stable')[:, :2]
    return np.take_along_axis(pts, order[:, :, None], axis=1)


def line_crossings(seg, axis, val, out_axis):
    """segments (k,2,3) crossing coord[axis]==val -> out_axis coordinates at the crossing."""
    if len(seg) == 0:
        return np.zeros(0)
    a, b = seg[:, 0], seg[:, 1]
    ra, rb = a[:, axis], b[:, axis]
    m = (np.minimum(ra, rb) <= val) & (np.maximum(ra, rb) > val)
    if not m.any():
        return np.zeros(0)
    den = rb[m] - ra[m]
    t = (val - ra[m]) / np.where(np.abs(den) > 1e-9, den, 1.0)
    return a[m, out_axis] + t * (b[m, out_axis] - a[m, out_axis])


def merge_intervals(iv):
    if not iv:
        return []
    iv = sorted(iv)
    out = [list(iv[0])]
    for a, b in iv[1:]:
        if a <= out[-1][1] + 1e-6:
            out[-1][1] = max(out[-1][1], b)
        else:
            out.append([a, b])
    return out


def ue_rot_matrix(pitch, yaw, roll):
    """Rows = world directions of local X, Y, Z (UE FRotationMatrix)."""
    p, y, r = (math.radians(x) for x in (pitch, yaw, roll))
    SP, CP, SY, CY, SR, CR = math.sin(p), math.cos(p), math.sin(y), math.cos(y), math.sin(r), math.cos(r)
    return np.array([
        [CP * CY, CP * SY, SP],
        [SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP],
        [-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP],
    ])


def welded_components(V, T):
    key = np.round(V, 2)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    inv = np.asarray(inv).ravel()
    TT = inv[T]
    parent = list(range(inv.max() + 1))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x
    for a, b, c in TT:
        ra, rb, rc = find(a), find(b), find(c)
        parent[rb] = ra
        parent[find(rc)] = ra
    return np.array([find(t[0]) for t in TT])


def wrap180(a):
    return ((a + 180.0) % 360.0) - 180.0


# --------------------------------------------------------------------------
# meshes
# --------------------------------------------------------------------------
class MeshData:
    def __init__(self, name, npz):
        z = np.load(npz)
        self.name = name
        self.lods = {}
        for k in z.files:
            if k.endswith('_v'):
                key = k[:-2]
                v = z[k].copy()
                v[:, 1] *= -1.0                   # FBX mesh data -> Unreal local (Y mirrored)
                t = z[key + '_t'][:, [0, 2, 1]]    # mirroring flips winding: restore outward normals
                self.lods[key] = (v, t)
        # Meshes exported with one LOD carry their object name instead (gate C: Frame, Leaf).
        lod0 = 'LOD0' if 'LOD0' in self.lods else next(k for k in self.lods if k != 'UCX')
        self.lods.setdefault('LOD0', self.lods[lod0])
        self.V, self.T = self.lods['LOD0']
        self.P = self.V[self.T]
        self.N, self.A = tri_normals(self.P)
        self.all_v = np.concatenate([v for k, (v, t) in self.lods.items() if k.startswith('LOD')])
        self.ucx = self.lods.get('UCX')
        self._derive()

    def _derive(self):
        P, N, A = self.P, self.N, self.A
        lab = welded_components(self.V, self.T)
        labs, inv = np.unique(lab, return_inverse=True)
        area = np.bincount(inv, weights=A)
        self.shell_mask = inv == area.argmax()
        self.n_dressing_parts = len(labs) - 1
        S = P[self.shell_mask]
        SN = N[self.shell_mask]
        sv = S.reshape(-1, 3)
        self.shell_min, self.shell_max = sv.min(0), sv.max(0)
        self.zmax = float(self.V[:, 2].max())
        up = SN[:, 2] > 0.95
        self.slab = float(S[up][:, :, 2].max())          # walkway slab = top of the shell
        # plank level: dominant up-facing dressing area just above the slab
        D, DN, DA = P[~self.shell_mask], N[~self.shell_mask], A[~self.shell_mask]
        dz = D[:, :, 2].mean(1)
        m = (DN[:, 2] > 0.95) & (dz > self.slab - 2) & (dz < self.slab + 45)
        if m.any():
            h = np.bincount(np.round(dz[m] - self.slab + 2).astype(int), weights=DA[m])
            self.plank = float(self.slab - 2 + h.argmax()) if h.max() > 2e4 else None
        else:
            self.plank = None
        # ports: shell caps on the extreme horizontal faces whose lateral span is wall-like
        self.ports = []
        SA = A[self.shell_mask]
        for ax in (0, 1):
            lat = 1 - ax
            for s in (-1, 1):
                f = self.shell_max[ax] if s > 0 else self.shell_min[ax]
                c = S[:, :, ax].mean(1)
                mm = (SN[:, ax] * s > 0.9) & (s * (c - f) > -30.0)
                ar = SA[mm].sum()
                if ar < 4e4:
                    continue
                Q = S[mm].reshape(-1, 3)
                span = (float(Q[:, lat].min()), float(Q[:, lat].max()))
                if span[1] - span[0] > 360.0:
                    continue
                w = np.repeat(SA[mm], 3)
                nrm = np.zeros(3)
                nrm[ax] = s
                self.ports.append(dict(axis=ax, sign=s, plane=float(s * (s * Q[:, ax]).max()),
                                       center=(Q * w[:, None]).sum(0) / w.sum(), normal=nrm,
                                       lat_span=span, area_m2=ar / 1e4))
        for p in self.ports:
            self._port_profile(p)

    def _port_profile(self, p):
        """outer side (flared foot, else wire side) and foot top for one port."""
        ax, lat, s = p['axis'], 1 - p['axis'], p['sign']
        S = self.P[self.shell_mask]
        seg = plane_slice(S, ax, p['plane'] - s * 40.0)
        lo5, hi5 = _extent(line_crossings(seg, 2, 5.0, lat))
        lo3, hi3 = _extent(line_crossings(seg, 2, 300.0, lat))
        flare_hi, flare_lo = hi5 - hi3, lo3 - lo5
        if abs(flare_hi - flare_lo) > 5.0:
            p['outer_lat_sign'] = 1 if flare_hi > flare_lo else -1
            p['outer_rule'] = 'flared foot'
        else:
            mid = 0.5 * (p['lat_span'][0] + p['lat_span'][1])
            top = self.V[self.V[:, 2] > self.slab + 20]
            near = top[np.abs(top[:, ax] - p['plane']) < 400]
            p['outer_lat_sign'] = 1 if (len(near) == 0 or np.median(near[:, lat]) >= mid) else -1
            p['outer_rule'] = 'wire side'
        # foot top: first height where the outer face (contact slice) stops changing
        seg = plane_slice(S, ax, p['plane'] - s * CONTACT_IN)
        rows = np.arange(1.0, self.slab - 40, 2.0)
        outer = []
        for z in rows:
            x = line_crossings(seg, 2, z, lat)
            outer.append(np.nan if len(x) == 0 else (x.max() if p['outer_lat_sign'] > 0 else -x.min()))
        outer = np.array(outer)
        ft = 0.0
        for i in range(len(rows) - 10):
            w = outer[i:i + 10]
            if np.all(np.isfinite(w)) and np.ptp(w) < 1.0:
                ft = float(rows[i])
                break
        p['foot_top'] = ft


def _extent(x):
    if len(x) == 0:
        return (np.nan, np.nan)
    return (float(x.min()), float(x.max()))


def ensure_cache(fbx_dir, cache_dir, blender):
    fbx = sorted(glob.glob(os.path.join(fbx_dir, '*.fbx')))
    if not fbx:
        sys.exit('no FBX in ' + fbx_dir)
    stale = [f for f in fbx if not os.path.exists(os.path.join(cache_dir, os.path.basename(f)[:-4] + '.npz'))
             or os.path.getmtime(os.path.join(cache_dir, os.path.basename(f)[:-4] + '.npz')) < os.path.getmtime(f)]
    if stale:
        print('converting FBX with Blender ->', cache_dir, file=sys.stderr)
        subprocess.run([blender, '-b', '--factory-startup', '-P', os.path.abspath(__file__), '--',
                        '--export', fbx_dir, cache_dir], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return {os.path.basename(f)[:-4]: MeshData(os.path.basename(f)[:-4],
                                               os.path.join(cache_dir, os.path.basename(f)[:-4] + '.npz'))
            for f in fbx}


# --------------------------------------------------------------------------
# pieces
# --------------------------------------------------------------------------
class Piece:
    def __init__(self, idx, rec, mesh, loc, rot, scale, predicted=False):
        self.idx, self.rec, self.mesh, self.predicted = idx, rec, mesh, predicted
        self.kind, self.status, self.side = rec['kind'], rec['status'], rec.get('side')
        self.actor = rec.get('actor') or 'plan'
        self.loc = np.array(loc, float)
        self.rot = np.array(rot, float)
        self.scale = np.array(scale, float)
        self.R = ue_rot_matrix(*self.rot)
        self._wt = {}

    @property
    def label(self):
        a = self.actor.replace('Rus_Building_', '').replace('_Soviet_C', '')
        return '%s#%d%s' % (a, self.idx, '*' if self.predicted else '')

    def to_world(self, V):
        return self.loc + (V * self.scale) @ self.R

    def dir_world(self, d):
        return (np.asarray(d, float) * np.sign(self.scale)) @ self.R

    def tris(self, which):
        if which not in self._wt:
            m = self.mesh
            if which == 'ucx':
                self._wt[which] = np.zeros((0, 3, 3)) if m.ucx is None else self.to_world(m.ucx[0])[m.ucx[1]]
            else:
                W = self.to_world(m.V)[m.T]
                self._wt[which] = {'all': W, 'shell': W[m.shell_mask], 'dress': W[~m.shell_mask]}[which]
        return self._wt[which]

    def zs(self, local):
        return self.loc[2] + local * abs(self.scale[2])

    def world_ports(self):
        out = []
        for k, p in enumerate(self.mesh.ports):
            n = self.dir_world(p['normal'])
            n[2] = 0
            n /= np.linalg.norm(n)
            ax, lat = p['axis'], 1 - p['axis']
            a = np.zeros(3)
            b = np.zeros(3)
            a[ax] = b[ax] = p['plane']
            a[lat], b[lat] = p['lat_span']
            out.append(dict(piece=self, k=k, normal=n, plane_pt=self.to_world(a[None])[0],
                            lat_a=self.to_world(a[None])[0], lat_b=self.to_world(b[None])[0],
                            outer=self.dir_world(np.eye(3)[lat] * p['outer_lat_sign']), port=p,
                            name='%s%s' % ('+-'[p['sign'] < 0], 'XY'[ax])))
        return out


def player_rings(p):
    """@return (name, ring json) for the base ring, the keep and every annex the player has."""
    rings = [(p['walls'].get('name') or 'base', p['walls'])] if p.get('walls') else []
    if p.get('keep'):
        rings.append((p['keep'].get('name') or 'keep', p['keep']))
    for annex in p.get('annexes') or []:
        rings.append((annex.get('name') or 'annex', annex))
    return rings


def load_checkpoint(path, meshes):
    d = json.load(open(path))
    out = []
    for p in d['players']:
        for ring_name, w in player_rings(p):
            if not w or not w.get('pieces'):
                continue
            ring = load_ring(p, ring_name, w, meshes)
            ring['all_ring_actors'] = [rec for _, other in player_rings(p) for rec in other.get('pieces', [])]
            out.append(ring)
    return out


def load_ring(p, ring_name, w, meshes):
    pieces, issues = [], []
    for i, rec in enumerate(w['pieces']):
        mt = rec.get('mesh_transform')
        if not (mt and rec.get('mesh')):
            continue
        mname = rec['mesh'].split('.')[-1]
        if mname not in meshes:
            issues.append('piece %d: mesh %s has no FBX export' % (i, mname))
            continue
        pieces.append(Piece(i, rec, meshes[mname], mt['location'], mt['rotation_pyr'], mt['scale']))
    return dict(player=p.get('player'), ring=ring_name, walls=w, pieces=pieces, structures=p.get('structures', []),
                issues=issues, raw=w['pieces'])


def verify_bounds(pc):
    jmin, jmax = pc.rec.get('mesh_bounds_min'), pc.rec.get('mesh_bounds_max')
    if jmin is None:
        return None
    W = pc.to_world(pc.mesh.all_v)
    return float(max(np.abs(W.min(0) - jmin).max(), np.abs(W.max(0) - jmax).max()))


# --------------------------------------------------------------------------
# neighbours from end-face geometry
# --------------------------------------------------------------------------
def find_joints(pieces):
    ports = [p for pc in pieces for p in pc.world_ports()]
    cands = []
    for i, a in enumerate(ports):
        for j in range(i + 1, len(ports)):
            b = ports[j]
            if a['piece'] is b['piece'] or np.dot(a['normal'], b['normal']) > -0.95:
                continue
            n = a['normal']
            along = float(np.dot(b['plane_pt'] - a['plane_pt'], n))
            sc = max(abs(a['piece'].scale[0]), abs(b['piece'].scale[0]))
            if abs(along) > 150.0 * sc:
                continue
            lat = np.array([-n[1], n[0], 0.0])
            ia = sorted([np.dot(a['lat_a'], lat), np.dot(a['lat_b'], lat)])
            ib = sorted([np.dot(b['lat_a'], lat), np.dot(b['lat_b'], lat)])
            if min(ia[1], ib[1]) - max(ia[0], ib[0]) < 50.0:
                continue
            cands.append((abs(along), i, j))
    cands.sort()
    used, joints = set(), []
    for _, i, j in cands:
        if i in used or j in used:
            continue
        used.update((i, j))
        joints.append((ports[i], ports[j]))
    return joints, [p for k, p in enumerate(ports) if k not in used]


# --------------------------------------------------------------------------
# joint measurement
# --------------------------------------------------------------------------
def to_frame(P, o, u, v):
    d = P - o
    return np.stack([d @ u, d @ v, P[..., 2]], -1)


def window(P, lo, hi):
    if len(P) == 0:
        return P
    return P[(P[:, :, 0].max(1) >= lo) & (P[:, :, 0].min(1) <= hi)]


def stats(arr, rows, lo, hi):
    m = (rows >= lo) & (rows <= hi) & np.isfinite(arr)
    if not m.any():
        return None
    a, r = arr[m], rows[m]
    return dict(max=float(a.max()), max_z=float(r[a.argmax()]), min=float(a.min()), min_z=float(r[a.argmin()]),
                median=float(np.median(a)), lo=float(lo), hi=float(hi), n=int(m.sum()))


def abs_stats(arr, rows, lo, hi):
    m = (rows >= lo) & (rows <= hi) & np.isfinite(arr)
    if not m.any():
        return None
    a, r = arr[m], rows[m]
    k = int(np.abs(a).argmax())
    return dict(worst=float(a[k]), z=float(r[k]), median=float(np.median(a)), lo=float(lo), hi=float(hi))


def face_profile(P, u_cut, rows):
    seg = plane_slice(P, 0, u_cut)
    vin, vout = [], []
    for z in rows:
        x = line_crossings(seg, 2, z, 1)
        vin.append(x.min() if len(x) else np.nan)
        vout.append(x.max() if len(x) else np.nan)
    return np.array(vin), np.array(vout)


def measure_joint(pa, pb, centre, verbose=False):
    A, B = pa['piece'], pb['piece']
    u = pa['normal'].copy()
    v = np.array([-u[1], u[0], 0.0])
    o = 0.5 * (pa['plane_pt'] + pb['plane_pt'])
    o[2] = 0.0
    if np.dot((o - centre)[:2], v[:2]) < 0:
        v = -v
    # (u, v, z) is a mirrored frame when v was flipped: up-facing normals then read as down-facing
    up_sign = 1.0 if (u[0] * v[1] - u[1] * v[0]) > 0 else -1.0
    ua = float(np.dot(pa['plane_pt'] - o, u))
    ub = float(np.dot(pb['plane_pt'] - o, u))
    W = 200.0 * max(abs(A.scale[0]), abs(B.scale[0]))
    F = {}
    for tag, pc in (('A', A), ('B', B)):
        for which in ('shell', 'all', 'dress', 'ucx'):
            F[tag + which] = window(to_frame(pc.tris(which), o, u, v), -W, W)
    r = dict(A=A.label, B=B.label, kinds='%s-%s' % (A.kind, B.kind), predicted=A.predicted or B.predicted,
             portA=pa['name'], portB=pb['name'], end_face_A=ua, end_face_B=ub, end_face_gap=ub - ua,
             zA=float(A.loc[2]), zB=float(B.loc[2]), dz=float(B.loc[2] - A.loc[2]),
             yawA=float(A.rot[1]), yawB=float(B.rot[1]), scaleA=float(A.scale[0]), scaleB=float(B.scale[0]))
    z_lo = max(A.loc[2], B.loc[2])
    slabA, slabB = A.zs(A.mesh.slab), B.zs(B.mesh.slab)
    slab_lo = min(slabA, slabB)
    foot = max(A.zs(pa['port']['foot_top']), B.zs(pb['port']['foot_top']), z_lo)
    rows = np.arange(min(A.loc[2], B.loc[2]) + 0.5, slab_lo - 0.5, 1.0)
    r['bands'] = dict(ground=z_lo, foot_top=foot, slab_A=slabA, slab_B=slabB)
    # ---- face profiles (shell only) ----
    # contact = what is visible either side of the seam: just before the first end face and just
    # after the last one (when the pieces overlap, B is cut beyond A's buried end, not inside it)
    cinA, coutA = face_profile(F['Ashell'], min(ua, ub) - CONTACT_IN, rows)
    cinB, coutB = face_profile(F['Bshell'], max(ua, ub) + CONTACT_IN, rows)
    sinA, soutA = face_profile(F['Ashell'], ua - SETTLED_IN, rows)
    sinB, soutB = face_profile(F['Bshell'], ub + SETTLED_IN, rows)
    for nm, arr in (('out_contact', coutB - coutA), ('in_contact', cinB - cinA),
                    ('out_settled', soutB - soutA), ('in_settled', sinB - sinA)):
        r[nm + '_foot'] = abs_stats(arr, rows, z_lo, foot)
        r[nm + '_body'] = abs_stats(arr, rows, foot, slab_lo)
    zprobe = [z for z in (z_lo + 10, foot + 60, 0.5 * (foot + slab_lo), slab_lo - 30) if rows[0] < z < rows[-1]]
    r['profiles'] = []
    for z in zprobe:
        k = int(np.argmin(np.abs(rows - z)))
        r['profiles'].append({'z': float(rows[k]), 'A': [_f(cinA[k]), _f(coutA[k])], 'B': [_f(cinB[k]), _f(coutB[k])],
                              'A30': [_f(sinA[k]), _f(soutA[k])], 'B30': [_f(sinB[k]), _f(soutB[k])]})
    # ---- gaps along u ----
    gap = np.full(len(rows), np.nan)
    notch = np.full(len(rows), np.nan)
    notch_v = np.full(len(rows), np.nan)
    see = np.full(len(rows), np.nan)
    c0, c1 = min(ua, ub) - SEE_WINDOW, max(ua, ub) + SEE_WINDOW
    only_a = only_b = 0
    for k, z in enumerate(rows):
        sa = plane_slice(F['Ashell'], 2, z)
        sb = plane_slice(F['Bshell'], 2, z)
        if len(sa) and len(sb):
            gap[k] = sb[:, :, 0].min() - sa[:, :, 0].max()
        elif len(sa):
            only_a += 1
        elif len(sb):
            only_b += 1
        lo_v = np.nanmax([sinA[k], sinB[k]])     # thickness both pieces share once settled
        hi_v = np.nanmin([soutA[k], soutB[k]])
        if np.isfinite(lo_v) and np.isfinite(hi_v) and hi_v - lo_v > 6:
            worst = -np.inf
            for vk in np.linspace(lo_v + 2, hi_v - 2, 5):
                xa = line_crossings(sa, 1, vk, 0)
                xb = line_crossings(sb, 1, vk, 0)
                if len(xa) and len(xb):
                    g = xb.min() - xa.max()
                    if g > worst:
                        worst, wv = g, vk
            if np.isfinite(worst):
                notch[k], notch_v[k] = worst, wv
        ivs = []
        for P in (F['Aall'], F['Ball']):
            s = plane_slice(P, 2, z)
            if len(s):
                us = s[:, :, 0]
                ivs += [(max(a, c0), min(b, c1)) for a, b in zip(us.min(1), us.max(1)) if b >= c0 and a <= c1]
        iv = merge_intervals(ivs)
        if not iv:
            see[k] = c1 - c0
        else:
            see[k] = max([0.0] + [iv[i + 1][0] - iv[i][1] for i in range(len(iv) - 1)]
                         + ([iv[0][0] - c0] if iv[0][0] > ua - 1 else []) + ([c1 - iv[-1][1]] if iv[-1][1] < ub + 1 else []))
    r['gap_foot'] = stats(gap, rows, z_lo, foot)
    r['gap_body'] = stats(gap, rows, foot, slab_lo)
    r['notch'] = stats(notch, rows, z_lo, slab_lo)
    if r['notch']:
        k = int(np.nanargmax(np.where(np.isfinite(notch), notch, -np.inf)))
        r['notch']['v'] = float(notch_v[k])
    r['seethru'] = stats(see, rows, z_lo, slab_lo)
    r['rows_only_A'], r['rows_only_B'] = only_a, only_b
    # dressing above the slab (wire, posts, planks): informational
    trows = np.arange(slab_lo + 0.5, max(A.zs(A.mesh.zmax), B.zs(B.mesh.zmax)), 2.0)
    tg = np.full(len(trows), np.nan)
    for k, z in enumerate(trows):
        sa = plane_slice(F['Aall'], 2, z)
        sb = plane_slice(F['Ball'], 2, z)
        if len(sa) and len(sb):
            tg[k] = sb[:, :, 0].min() - sa[:, :, 0].max()
    r['gap_dressing'] = stats(tg, trows, slab_lo, trows[-1] if len(trows) else slab_lo)
    r.update(measure_walkway(A, B, F, ua, ub, up_sign))
    r.update(measure_ucx(A, B, F, ua, ub, z_lo, slab_lo, r))
    if verbose:
        r['_rows'] = dict(z=rows.tolist(), gap=gap.tolist(), notch=notch.tolist(), see=see.tolist())
    return r


def _f(x):
    return None if x is None or not np.isfinite(x) else float(x)


def _up_tris(P, zlo, zhi, up_sign):
    if len(P) == 0:
        return P
    N, _ = tri_normals(P)
    zc = P[:, :, 2].mean(1)
    return P[(N[:, 2] * up_sign > 0.9) & (zc > zlo) & (zc < zhi)]


def _vrange(D, u_lo, u_hi):
    if len(D) == 0:
        return None
    m = (D[:, :, 0].max(1) >= u_lo) & (D[:, :, 0].min(1) <= u_hi)
    if not m.any():
        return None
    Q = D[m].reshape(-1, 3)
    return float(Q[:, 1].min()), float(Q[:, 1].max())


def _walk_rows(DA, DB, lo, hi):
    rows = []
    for vrow in np.linspace(lo + 3, hi - 3, 7):
        sa, sb = plane_slice(DA, 1, vrow), plane_slice(DB, 1, vrow)
        if len(sa) == 0 or len(sb) == 0:
            rows.append(dict(v=float(vrow), missing='A' if len(sa) == 0 else 'B'))
            continue
        a_end, b_start = float(sa[:, :, 0].max()), float(sb[:, :, 0].min())
        za = float(sa[sa[:, :, 0].max(1) > a_end - 30][:, :, 2].max())
        zb = float(sb[sb[:, :, 0].min(1) < b_start + 30][:, :, 2].max())
        rows.append(dict(v=float(vrow), a_end=a_end, b_start=b_start, gap=b_start - a_end, zA=za, zB=zb, step=zb - za))
    good = [x for x in rows if 'gap' in x]
    summ = None
    if good:
        summ = dict(gap_min=min(x['gap'] for x in good), gap_max=max(x['gap'] for x in good),
                    step_median=float(np.median([x['step'] for x in good])),
                    step_worst=max((x['step'] for x in good), key=abs),
                    zA=float(np.median([x['zA'] for x in good])), zB=float(np.median([x['zB'] for x in good])),
                    rows_missing=len(rows) - len(good))
    return rows, summ


def measure_walkway(A, B, F, ua, ub, up_sign):
    out = {}
    sA, sB = A.zs(A.mesh.slab), B.zs(B.mesh.slab)
    DA = _up_tris(F['Ashell'], sA - 3, sA + 3, up_sign)
    DB = _up_tris(F['Bshell'], sB - 3, sB + 3, up_sign)
    ra, rb = _vrange(DA, ua - 40, ua + 5), _vrange(DB, ub - 5, ub + 40)
    out['slab_vrange_A'], out['slab_vrange_B'] = ra, rb
    out['slab'] = None
    if ra and rb:
        lo, hi = max(ra[0], rb[0]), min(ra[1], rb[1])
        out['walk_shared_width'] = hi - lo
        out['walk_width_A'], out['walk_width_B'] = ra[1] - ra[0], rb[1] - rb[0]
        if hi - lo > 10:
            out['slab_rows'], out['slab'] = _walk_rows(DA, DB, lo, hi)
    out['plank'] = None
    if A.mesh.plank is not None and B.mesh.plank is not None:
        pA, pB = A.zs(A.mesh.plank), B.zs(B.mesh.plank)
        PA = _up_tris(F['Adress'], pA - 4, pA + 4, up_sign)
        PB = _up_tris(F['Bdress'], pB - 4, pB + 4, up_sign)
        qa, qb = _vrange(PA, ua - 60, ua + 5), _vrange(PB, ub - 5, ub + 60)
        out['plank_vrange_A'], out['plank_vrange_B'] = qa, qb
        if qa and qb and min(qa[1], qb[1]) - max(qa[0], qb[0]) > 10:
            out['plank_rows'], out['plank'] = _walk_rows(PA, PB, max(qa[0], qb[0]), min(qa[1], qb[1]))
    # walk surface: topmost up-facing surface of the WHOLE render mesh between slab and just above
    # the planks (below the wire), sampled across the narrower piece's walk strip
    def walk_tris(pc, P):
        return _up_tris(P, pc.zs(pc.mesh.slab - 5.0), pc.zs((pc.mesh.plank or pc.mesh.slab) + 15.0), up_sign)
    WA, WB = walk_tris(A, F['Aall']), walk_tris(B, F['Ball'])
    strips = []
    for pc, P, u0, sgn in ((A, F['Adress'], ua, -1), (B, F['Bdress'], ub, 1)):
        if pc.mesh.plank is not None:
            q = _vrange(_up_tris(P, pc.zs(pc.mesh.plank) - 4, pc.zs(pc.mesh.plank) + 4, up_sign),
                        min(u0, u0 + sgn * 60), max(u0, u0 + sgn * 60))
            if q:
                strips.append(q)
    if not strips:
        strips = [x for x in (ra, rb) if x]
    out['walk'] = None
    if strips:
        lo, hi = min(strips, key=lambda q: q[1] - q[0])
        out['walk_strip'] = (lo, hi)
        rows = []
        for vrow in np.linspace(lo + 3, hi - 3, 9):
            sa, sb = plane_slice(WA, 1, vrow), plane_slice(WB, 1, vrow)
            sa = sa[sa[:, :, 0].max(1) > ua - 80] if len(sa) else sa
            sb = sb[sb[:, :, 0].min(1) < ub + 80] if len(sb) else sb
            row = dict(v=float(vrow))
            if len(sa):
                row['a_end'] = float(sa[:, :, 0].max())
                row['zA'] = float(sa[sa[:, :, 0].max(1) > row['a_end'] - 30][:, :, 2].max())
            if len(sb):
                row['b_start'] = float(sb[:, :, 0].min())
                row['zB'] = float(sb[sb[:, :, 0].min(1) < row['b_start'] + 30][:, :, 2].max())
            if 'zA' in row and 'zB' in row:
                row['gap'] = row['b_start'] - row['a_end']
                row['step'] = row['zB'] - row['zA']
            rows.append(row)
        good = [x for x in rows if 'gap' in x]
        out['walk_rows'] = rows
        if good:
            out['walk'] = dict(step_median=float(np.median([x['step'] for x in good])),
                               step_worst=max((x['step'] for x in good), key=abs),
                               gap_min=min(x['gap'] for x in good), gap_max=max(x['gap'] for x in good),
                               zA=float(np.median([x['zA'] for x in good])), zB=float(np.median([x['zB'] for x in good])),
                               rows_ok=len(good), rows=len(rows), strip=(lo, hi))
    return out


def measure_ucx(A, B, F, ua, ub, z_lo, slab_lo, r):
    out = {}
    UA, UB = F['Aucx'], F['Bucx']
    if len(UA) == 0 or len(UB) == 0:
        return out
    rows = np.arange(z_lo + 1.0, max(A.zs(A.mesh.zmax), B.zs(B.mesh.zmax)), 2.0)
    gap = np.full(len(rows), np.nan)
    for k, z in enumerate(rows):
        sa, sb = plane_slice(UA, 2, z), plane_slice(UB, 2, z)
        if len(sa) and len(sb):
            ea, sb_ = sa[:, :, 0].max(), sb[:, :, 0].min()
            if ea > ua - 80 and sb_ < ub + 80:   # both hulls reach the joint at this height
                gap[k] = sb_ - ea
    out['ucx_gap_below_slab'] = stats(gap, rows, z_lo, slab_lo)
    out['ucx_gap_above_slab'] = stats(gap, rows, slab_lo, rows[-1])
    open_rows = rows[np.isfinite(gap) & (gap > 1.0) & (rows < slab_lo)]
    out['ucx_open_z'] = _runs(open_rows, 2.0)
    # collision top on the walkway centre line (shared slab width), 30 and 100 cm from each end face
    vr = r.get('slab_vrange_A') or r.get('slab_vrange_B')
    if vr:
        if r.get('slab_vrange_B') and r.get('slab_vrange_A'):
            lo = max(r['slab_vrange_A'][0], r['slab_vrange_B'][0])
            hi = min(r['slab_vrange_A'][1], r['slab_vrange_B'][1])
            vc = 0.5 * (lo + hi)
        else:
            vc = 0.5 * (vr[0] + vr[1])
        tops = {}
        for tag, U, us in (('A', UA, (ua - 30, ua - 100)), ('B', UB, (ub + 30, ub + 100))):
            seg = plane_slice(U, 1, vc)
            for uu in us:
                x = line_crossings(seg, 0, uu, 2)
                tops['%s@%+.0f' % (tag, uu - (ua if tag == 'A' else ub))] = float(x.max()) if len(x) else None
        out['ucx_top'] = tops
        out['ucx_walk_v'] = vc
        if tops.get('A@-30') is not None and tops.get('B@+30') is not None:
            out['ucx_top_step'] = tops['B@+30'] - tops['A@-30']
    return out


def _runs(z, step):
    if len(z) == 0:
        return []
    out = [[z[0], z[0]]]
    for x in z[1:]:
        if x - out[-1][1] <= step + 1e-6:
            out[-1][1] = x
        else:
            out.append([x, x])
    return [(float(a), float(b)) for a, b in out]


# --------------------------------------------------------------------------
# ring-level checks
# --------------------------------------------------------------------------
def ring_centre(pl):
    ic = pl['walls'].get('inner_corners')
    if ic:
        c = np.mean(np.array(ic, float), 0)
    else:
        c = np.mean([pc.loc for pc in pl['pieces']], 0)
    return np.array([c[0], c[1], 0.0])


def orientation_checks(pieces, centre):
    out = []
    for pc in pieces:
        for p in pc.world_ports():
            mid = 0.5 * (p['lat_a'] + p['lat_b']) - centre
            n = p['normal']
            lat = np.array([-n[1], n[0], 0.0])
            if np.sign(np.dot(p['outer'], lat)) != np.sign(np.dot(mid, lat)):
                out.append('%s port %s: its outer side (%s) faces the ring centre' % (pc.label, p['name'], p['port']['outer_rule']))
    return out


def side_summary(pieces):
    rows, by = [], {}
    for pc in pieces:
        by.setdefault(pc.side, []).append(pc)
    for s in sorted(by, key=lambda x: (x is None, x)):
        ps = by[s]
        med = float(np.median([pc.loc[2] for pc in ps]))
        rows.append(dict(side=s, n=len(ps), kinds=sorted({pc.kind for pc in ps}),
                         yaws=sorted({round(wrap180(pc.rot[1]), 2) for pc in ps}),
                         pitch_roll=sorted({(round(pc.rot[0], 2), round(pc.rot[2], 2)) for pc in ps}),
                         z_median=med,
                         z_outliers=[(pc.label, round(float(pc.loc[2] - med), 1)) for pc in ps if abs(pc.loc[2] - med) > 0.5]))
    return rows


def corner_turns(joints):
    """per corner: yaw of the straight-type neighbour on each arm, and the turn between them."""
    out = []
    by = {}
    for a, b in joints:
        for p, q in ((a, b), (b, a)):
            if p['piece'].kind == 'corner':
                by.setdefault(p['piece'].label, {})[p['name']] = q['piece']
    for lab, arms in sorted(by.items()):
        names = sorted(arms)
        d = dict(corner=lab, arms={k: '%s yaw %.1f' % (arms[k].label, arms[k].rot[1]) for k in names})
        if len(names) == 2:
            d['turn'] = wrap180(arms[names[0]].rot[1] - arms[names[1]].rot[1])
        out.append(d)
    return out


def predicted_pieces(pl, kind_mesh, meshes):
    zs = {}
    for pc in pl['pieces']:
        zs.setdefault(pc.side, []).append(pc.loc[2])
    allz = [pc.loc[2] for pc in pl['pieces']] or [0.0]
    out, missing = [], []
    for i, rec in enumerate(pl['raw']):
        if rec.get('mesh_transform'):
            continue
        km = kind_mesh.get(rec['kind'])
        if km is None:
            missing.append('%s#%d' % (rec['kind'], i))
            continue
        sc = rec.get('plan_scale', 1.0)
        out.append(Piece(i, rec, meshes[km], [rec['plan_pivot'][0], rec['plan_pivot'][1],
                                              float(np.median(zs.get(rec.get('side'), allz)))],
                         [0.0, rec.get('plan_yaw', 0.0), 0.0], [sc, sc, sc], predicted=True))
    return out, missing


def holes_report(pl, open_ports):
    holes, used = [], set()
    for i, a in enumerate(open_ports):
        if i in used:
            continue
        best = None
        for j, b in enumerate(open_ports):
            if j == i or j in used or np.dot(a['normal'], b['normal']) > -0.95:
                continue
            d = b['plane_pt'] - a['plane_pt']
            d[2] = 0
            along = float(np.dot(d, a['normal']))
            lat = float(np.linalg.norm(d - along * a['normal']))
            if along > 0 and lat < 400 and (best is None or along < best[0]):
                best = (along, j)
        used.add(i)
        if best is None:
            # missing corner: nearest unmatched end face turned 90 degrees, ahead of this one
            cbest = None
            for j, b in enumerate(open_ports):
                if j == i or j in used or abs(np.dot(a['normal'], b['normal'])) > 0.1:
                    continue
                d = b['plane_pt'] - a['plane_pt']
                d[2] = 0
                if np.dot(d, a['normal']) > 0 and np.dot(-d, b['normal']) > 0:
                    dist = float(np.dot(d, a['normal']) + np.dot(-d, b['normal']))
                    if dist < 8000 and (cbest is None or dist < cbest[0]):
                        cbest = (dist, j)
            if cbest is None:
                holes.append(dict(a=a['piece'].label + ' ' + a['name'], b=None, length=None, pieces=[]))
                continue
            used.add(cbest[1])
            b = open_ports[cbest[1]]
            inside = []
            lo = np.minimum(a['plane_pt'], b['plane_pt'])[:2] - 700
            hi = np.maximum(a['plane_pt'], b['plane_pt'])[:2] + 700
            for k, rec in enumerate(pl['raw']):
                pv = np.array(rec['plan_pivot'][:2])
                if not rec.get('mesh_transform') and np.all(pv > lo) and np.all(pv < hi):
                    inside.append('%s#%d(%s)' % (rec['kind'], k, rec['status']))
            holes.append(dict(a=a['piece'].label + ' ' + a['name'], b=b['piece'].label + ' ' + b['name'],
                              length=cbest[0], pieces=inside, corner=True))
            continue
        used.add(best[1])
        b = open_ports[best[1]]
        n = a['normal']
        inside = []
        for k, rec in enumerate(pl['raw']):
            if rec.get('mesh_transform'):
                continue
            d = np.array([rec['plan_pivot'][0], rec['plan_pivot'][1], 0.0]) - a['plane_pt']
            d[2] = 0
            t = float(np.dot(d, n))
            if -400 < t < best[0] + 400 and np.linalg.norm(d - t * n) < 700:
                inside.append('%s#%d(%s)' % (rec['kind'], k, rec['status']))
        holes.append(dict(a=a['piece'].label + ' ' + a['name'], b=b['piece'].label + ' ' + b['name'],
                          length=best[0], pieces=inside))
    return holes


def non_neighbour_overlaps(pieces, joints):
    pairs = set()
    for a, b in joints:
        pairs.add((id(a['piece']), id(b['piece'])))
        pairs.add((id(b['piece']), id(a['piece'])))
    boxes = []
    for pc in pieces:
        W = pc.to_world(pc.mesh.P[pc.mesh.shell_mask].reshape(-1, 3))
        boxes.append((W.min(0), W.max(0)))
    out = []
    for i in range(len(pieces)):
        for j in range(i + 1, len(pieces)):
            if (id(pieces[i]), id(pieces[j])) in pairs:
                continue
            ext = np.minimum(boxes[i][1], boxes[j][1]) - np.maximum(boxes[i][0], boxes[j][0])
            if np.all(ext > 1.0):
                out.append('%s and %s: shells intersect (box %.0f x %.0f x %.0f cm) but no matched end faces'
                           % (pieces[i].label, pieces[j].label, *ext))
    return out


# --------------------------------------------------------------------------
# report
# --------------------------------------------------------------------------
def fmt(x, nd=1):
    if x is None or (isinstance(x, float) and not np.isfinite(x)):
        return '-'
    return ('%.' + str(nd) + 'f') % x


def g(d, k):
    return None if not d else d.get(k)


HEADER = ('%-28s %-28s %-24s %5s | %-14s %-14s %6s %6s | %-20s %-20s %-13s %-13s | %-17s %-13s %5s %6s | %-14s'
          % ('A', 'B', 'kinds', 'dZ', 'gap body', 'gap foot', 'notch', 'seeth',
             'out body c/s/worst', 'in body c/s/worst', 'out foot c/s', 'in foot c/s',
             'walk dz med/worst', 'walk gap', 'rows', 'slabdz', 'ucx gap <slab'))


def joint_row(r):
    def rng(d, nd=1):
        return '%s..%s' % (fmt(g(d, 'min'), nd), fmt(g(d, 'max'), nd))
    sl, wk = r.get('slab'), r.get('walk')
    def cs(nm):
        c, s_ = r[nm % 'contact'], r[nm % 'settled']
        w = max([x for x in (g(c, 'worst'), g(s_, 'worst')) if x is not None] or [None], key=lambda x: abs(x) if x is not None else 0)
        return '%6s/%6s/%-6s' % (fmt(g(c, 'median')), fmt(g(s_, 'median')), fmt(w))
    return ('%-28s %-28s %-24s %5s | %-14s %-14s %6s %6s | %-20s %-20s %6s/%-6s %6s/%-6s | %7s/%-9s %-13s %5s %6s | %-14s'
            % (r['A'], r['B'], r['kinds'], fmt(r['dz']),
               rng(r['gap_body'], 2), rng(r['gap_foot'], 2), fmt(g(r['notch'], 'max'), 2), fmt(g(r['seethru'], 'max'), 2),
               cs('out_%s_body'), cs('in_%s_body'),
               fmt(g(r['out_contact_foot'], 'median')), fmt(g(r['out_settled_foot'], 'median')),
               fmt(g(r['in_contact_foot'], 'median')), fmt(g(r['in_settled_foot'], 'median')),
               fmt(g(wk, 'step_median')), fmt(g(wk, 'step_worst')),
               ('%s..%s' % (fmt(g(wk, 'gap_min')), fmt(g(wk, 'gap_max')))) if wk else '-',
               ('%d/%d' % (wk['rows_ok'], wk['rows'])) if wk else '0',
               fmt(g(sl, 'step_median')), rng(r.get('ucx_gap_below_slab'))))


def print_detail(r):
    print('      %s -> %s  ports %s/%s  end-face gap %.1f  bands %s' % (
        r['A'], r['B'], r['portA'], r['portB'], r['end_face_gap'], {k: round(x, 1) for k, x in r['bands'].items()}))
    for k in ('gap_foot', 'gap_body', 'notch', 'seethru', 'gap_dressing', 'out_contact_body', 'in_contact_body',
              'out_settled_body', 'in_settled_body', 'out_contact_foot', 'in_contact_foot'):
        print('        %-18s %s' % (k, {a: (round(b, 1) if isinstance(b, float) else b) for a, b in (r.get(k) or {}).items()}))
    for p in r['profiles']:
        print('        profile z %.0f  A in/out %s  B in/out %s   (30 cm in: A %s B %s)' % (
            p['z'], [fmt(x) for x in p['A']], [fmt(x) for x in p['B']], [fmt(x) for x in p['A30']], [fmt(x) for x in p['B30']]))
    print('        walkway: slab vA %s vB %s; plank levels %s' % (
        [fmt(x) for x in (r.get('slab_vrange_A') or [])], [fmt(x) for x in (r.get('slab_vrange_B') or [])],
        [fmt(x) for x in (r.get('plank_vrange_A') or [])] + [fmt(x) for x in (r.get('plank_vrange_B') or [])]))
    for nm in ('walk', 'slab', 'plank'):
        print('        %s %s' % (nm, {a: (round(b, 1) if isinstance(b, float) else b) for a, b in (r.get(nm) or {}).items()}))
        for row in r.get(nm + '_rows', []):
            print('           ', {a: (round(b, 1) if isinstance(b, float) else b) for a, b in row.items()})
    print('        ucx below slab %s; open z %s; tops %s' % (
        {a: (round(b, 1) if isinstance(b, float) else b) for a, b in (r.get('ucx_gap_below_slab') or {}).items()},
        r.get('ucx_open_z'), {a: fmt(b) for a, b in (r.get('ucx_top') or {}).items()}))


def analyse_player(key, pl, meshes, kind_mesh, do_pred, verbose):
    w, raw = pl['walls'], pl['raw']
    print('\n' + '=' * 120)
    print('== %s  closed=%s front_side=%s  pieces %d, spawned %d (%s)' % (
        key, w.get('closed'), w.get('front_side'), len(raw), len(pl['pieces']),
        ', '.join('%s %d' % (s, sum(1 for x in raw if x['status'] == s)) for s in sorted({x['status'] for x in raw}))))
    for m in pl['issues']:
        print('  !!', m)
    centre = ring_centre(pl)
    worst = sorted(((verify_bounds(pc), pc.label) for pc in pl['pieces'] if verify_bounds(pc) is not None), reverse=True)
    if worst:
        print('  FBX->world conversion check vs JSON mesh_bounds: worst %.2f cm (%s)%s' % (
            worst[0][0], worst[0][1], '  !! CONVERSION SUSPECT' if worst[0][0] > 1.0 else ''))
    pm = []
    for pc in pl['pieces']:
        rec = pc.rec
        dxy = math.hypot(pc.loc[0] - rec['plan_pivot'][0], pc.loc[1] - rec['plan_pivot'][1])
        dyaw = wrap180(pc.rot[1] - rec.get('plan_yaw', 0.0))
        if dxy > 0.5 or abs(dyaw) > 0.05 or abs(pc.scale[0] - rec.get('plan_scale', 1.0)) > 1e-3:
            pm.append('%s: placed %.1f cm / %.2f deg off plan (scale %s vs %s)' % (pc.label, dxy, dyaw, pc.scale[0], rec.get('plan_scale')))
        at = rec.get('actor_transform')
        if at and np.abs(np.array(at['location']) - pc.loc).max() > 0.5:
            pm.append('%s: mesh location differs from actor location by %s' % (pc.label, np.round(np.array(at['location']) - pc.loc, 1)))
    print('  placed vs plan pose:', 'every spawned piece sits at its plan pivot/yaw/scale' if not pm else '')
    for m in pm:
        print('    !!', m)
    # Actors of the player's other rings (keep, annexes) are theirs, not orphans of this one.
    names = {x.get('actor') for x in pl.get('all_ring_actors') or raw}
    orph = [s['name'] for s in pl['structures'] if any(k in s.get('class', '') for k in ('Wall', 'Gate')) and s['name'] not in names]
    print('  wall/gate structures in no ring of the player:', orph or 'none')
    sides = side_summary(pl['pieces'])
    for s in sides:
        print('  side %s: %2d spawned %-38s yaw %s pitch/roll %s z median %.1f%s' % (
            s['side'], s['n'], s['kinds'], s['yaws'], s['pitch_roll'], s['z_median'],
            ('  !! Z OUTLIERS ' + ', '.join('%s %+.1f' % o for o in s['z_outliers'])) if s['z_outliers'] else ''))
    orient = orientation_checks(pl['pieces'], centre)
    for m in orient:
        print('  !!', m)
    joints, open_ports = find_joints(pl['pieces'])
    res = sorted((measure_joint(a, b, centre, verbose) for a, b in joints), key=lambda r: (r['kinds'] != 'straight-straight', r['A']))
    print('  measured joints (%d), cm:' % len(res))
    print('    ' + HEADER)
    for r in res:
        print('    ' + joint_row(r))
    if verbose:
        for r in res:
            print_detail(r)
    for c in corner_turns(joints):
        print('  corner %s arms %s turn %s' % (c['corner'], c['arms'], fmt(c.get('turn'))))
    ov = non_neighbour_overlaps(pl['pieces'], joints)
    for m in ov:
        print('  !!', m)
    holes = holes_report(pl, open_ports)
    print('  plan status per side (from walls.pieces) and approx. open wall length (unspawned pieces x mesh length):')
    for sd in sorted({x.get('side') for x in raw}, key=lambda x: (x is None, x)):
        recs = [x for x in raw if x.get('side') == sd]
        cnt = {st: sum(1 for x in recs if x['status'] == st) for st in sorted({x['status'] for x in recs})}
        miss = 0.0
        for x in recs:
            if x.get('mesh_transform') or kind_mesh.get(x['kind']) not in meshes:
                continue
            mm = meshes[kind_mesh[x['kind']]]
            miss += (mm.shell_max[1] - mm.shell_min[1]) * x.get('plan_scale', 1.0)
        print('    side %s: %s  -> about %.0f cm of the side not built%s' % (
            sd, cnt, miss, '  (front side)' if sd == w.get('front_side') else ''))
    print('  ring closure: %d unmatched end faces among spawned pieces -> %d holes, %.0f cm of wall line open'
          % (len(open_ports), len(holes), sum(h['length'] or 0 for h in holes)))
    for h in holes:
        print('    %s %s -> %s : %s cm; unspawned plan pieces there: %s' % (
            'corner hole' if h.get('corner') else 'hole', h['a'], h['b'], fmt(h['length'], 0),
            ', '.join(h['pieces']) or '-'))
    entry = dict(joints=res, holes=holes, sides=sides, overlaps=ov, plan_mismatch=pm, orientation=orient,
                 bounds_worst=worst[:3], corner_turns=corner_turns(joints))
    if do_pred:
        virt, missing = predicted_pieces(pl, kind_mesh, meshes)
        allp = pl['pieces'] + virt
        vj, vopen = find_joints(allp)
        vres = sorted((measure_joint(a, b, centre, verbose) for a, b in vj if a['piece'].predicted or b['piece'].predicted),
                      key=lambda r: (r['kinds'] != 'straight-straight', r['A']))
        print('  PREDICTED joints: unspawned pieces (*) at plan pivot/yaw/scale, z = side median (%d):' % len(vres))
        print('    ' + HEADER)
        for r in vres:
            print('    ' + joint_row(r))
        if verbose:
            for r in vres:
                if 'gate' in r['kinds']:
                    print_detail(r)
        if missing:
            print('    cannot place (kind never spawned in this run):', ', '.join(missing))
        print('  predicted full ring: %d unmatched end faces%s' % (len(vopen), (': ' + ', '.join(
            '%s %s' % (p['piece'].label, p['name']) for p in vopen)) if vopen else ''))
        for m in non_neighbour_overlaps(allp, vj):
            if '*' in m:
                print('    !! predicted:', m)
        for m in orientation_checks(virt, centre):
            print('    !! predicted:', m)
        entry['predicted'] = vres
    return entry


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-'):
        print(__doc__)
        sys.exit(1)

    def opt(name, default=None):
        return args[args.index(name) + 1] if name in args else default

    run = args[0]
    meshes = ensure_cache(opt('--fbx', DEFAULT_FBX), opt('--cache', os.path.join(tempfile.gettempdir(), 'check_wall_ring_cache')),
                          opt('--blender', DEFAULT_BLENDER))
    verbose = '--verbose' in args
    print('== meshes (from geometry, local cm, scale 1; Y already converted to Unreal)')
    for m in meshes.values():
        print('  %-46s shell X %6.1f..%-6.1f Y %7.1f..%-7.1f slab %.1f plank %s top %.1f dressing parts %d' % (
            m.name, m.shell_min[0], m.shell_max[0], m.shell_min[1], m.shell_max[1], m.slab, fmt(m.plank), m.zmax,
            m.n_dressing_parts))
        for p in m.ports:
            print('      port %s%s @ %.2f  across %.1f..%.1f  cap %.1f m2  outer %s (%s)  foot top %.0f' % (
                '+-'[p['sign'] < 0], 'XY'[p['axis']], p['plane'], p['lat_span'][0], p['lat_span'][1], p['area_m2'],
                '+' if p['outer_lat_sign'] > 0 else '-', p['outer_rule'], p['foot_top']))
        for ax in (0, 1):
            pair = [p for p in m.ports if p['axis'] == ax]
            if len(pair) == 2:
                print('      port-to-port length along %s: %.2f cm (use as pitch at scale 1)' % (
                    'XY'[ax], abs(pair[0]['plane'] - pair[1]['plane'])))
    files = sorted(glob.glob(os.path.join(run, '[0-9][0-9]_t*.json')))
    if opt('--checkpoint'):
        files = [f for f in files if opt('--checkpoint') in os.path.basename(f)]
    kind_mesh = {}
    for f in files:
        for p in json.load(open(f))['players']:
            for _, ring in player_rings(p):
                for rec in ring.get('pieces', []):
                    if not rec.get('mesh'):
                        continue
                    kind_mesh.setdefault(rec['kind'], rec['mesh'].split('.')[-1])
    print('  kind -> mesh in this run:', kind_mesh)
    out = {}
    for f in files:
        for pl in load_checkpoint(f, meshes):
            key = '%s P%s %s' % (os.path.basename(f), pl['player'], pl['ring'])
            out[key] = analyse_player(key, pl, meshes, kind_mesh, '--no-predicted' not in args, verbose)
    if opt('--json'):
        with open(opt('--json'), 'w') as fh:
            json.dump(out, fh, indent=1, default=lambda o: o.tolist() if hasattr(o, 'tolist') else str(o))
        print('\nwrote', opt('--json'))


if __name__ == '__main__':
    main()
