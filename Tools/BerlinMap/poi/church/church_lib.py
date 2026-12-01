"""Shared helpers for the Ger_Berlin church POI (pick A "Hallenkirche - Gruftweg", 2026-12-01).

Used by church_place.py, church_check.py and church_proof.py inside a -nullrhi throwaway editor (npoi_editor.sh).
Frame: Unreal cm, +X north, +Y east. Nothing here saves anything.
Spawning: only spawn_actor_from_object (StaticMesh / Blueprint asset). spawn_actor_from_class asks the viewport for a
placement point and crashes a -nullrhi editor (EXCEPTION_INT_DIVIDE_BY_ZERO, 2026-12-01).
"""
import math
import os
import struct

import unreal

PFX = "CHU_"
FOLDER = "Berlin/POI_Church"
SOVIET = 2
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Church"
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/church/"
LAND = OUT + "land/"
FILTER_PATH = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C"
AGENTS = (("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"),
          ("HeavyTank", "HeavyTanks"))
# the cleared footprint: the ruin block south of the south lane between the two diagonal side streets
# (inner street edges, bch_data.BLOCK). Convex, counter-clockwise order does not matter for the tests below.
BLOCK = [(-16500.0, -29500.0), (-16500.0, -20900.0), (-23300.0, -22000.0), (-22500.0, -30500.0)]
OTHER_POI = ("BLV_", "GSO_", "HBR_")

EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
NS = unreal.NavigationSystemV1


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def all_actors():
    return EAS.get_all_level_actors()


def by_label():
    return {a.get_actor_label(): a for a in all_actors()}


def load(path):
    a = unreal.load_asset(path)
    if a is None:
        raise RuntimeError("missing asset " + path)
    return a


def exists(path):
    return unreal.EditorAssetLibrary.does_asset_exist(path)


# ------------------------------------------------------------------ 2D geometry
def in_poly(x, y, poly):
    inside = False
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            inside = not inside
    return inside


def _axes(poly):
    out = []
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        ex, ey = x2 - x1, y2 - y1
        ln = math.hypot(ex, ey)
        if ln > 1e-6:
            out.append((-ey / ln, ex / ln))
    return out


def convex_overlap(a, b, margin=0.0):
    """Separating-axis test of two convex 2D polygons; margin > 0 grows the overlap (cm)."""
    for ax, ay in _axes(a) + _axes(b):
        pa = [p[0] * ax + p[1] * ay for p in a]
        pb = [p[0] * ax + p[1] * ay for p in b]
        if max(pa) + margin < min(pb) or max(pb) + margin < min(pa):
            return False
    return True


def rect(x0, x1, y0, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def obox(cx, cy, hx, hy, yaw_deg):
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return [(cx + u * hx * c - v * hy * s, cy + u * hx * s + v * hy * c) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))]


def seg_dist(p, a, b):
    ax, ay = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((p[0] - a[0]) * ax + (p[1] - a[1]) * ay) / (ax * ax + ay * ay or 1.0)))
    return math.hypot(p[0] - a[0] - ax * t, p[1] - a[1] - ay * t)


# ------------------------------------------------------------------ ground
def landscape():
    return [a for a in all_actors() if isinstance(a, unreal.LandscapeProxy)][0]


def ground(x, y):
    """Current landscape height (cm) at (x, y), ignoring every non-landscape hit."""
    ignore = []
    for _ in range(24):
        hit = unreal.SystemLibrary.line_trace_single(world(), unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                     unreal.DrawDebugTrace.NONE, True)
        if hit is None:
            return 0.0
        t = hit.to_tuple()
        if isinstance(t[9], unreal.LandscapeProxy):
            return t[4].z
        ignore.append(t[9])
    return 0.0


_G0 = {}


def ground0(x, y):
    """ORIGINAL (pre-trench) landscape height at (x, y), bilinear on Saved/.../land/orig_height.r16. Falls back to a
    trace outside the stored region."""
    if not _G0:
        i0, j0, i1, j1 = [int(v) for v in open(LAND + "region.txt").read().split()[:4]]
        nx, ny = i1 - i0 + 1, j1 - j0 + 1
        h = struct.unpack("<%dH" % (nx * ny), open(LAND + "orig_height.r16", "rb").read())
        tf = landscape().get_actor_transform()
        _G0.update(i0=i0, j0=j0, nx=nx, ny=ny, h=h, inv=tf.inverse(), sz=tf.scale3d.z, tz=tf.translation.z)
    g = _G0
    lp = g["inv"].transform_location(unreal.Vector(x, y, 0))
    fi, fj = lp.x - g["i0"], lp.y - g["j0"]
    i, j = int(math.floor(fi)), int(math.floor(fj))
    if i < 0 or j < 0 or i + 1 >= g["nx"] or j + 1 >= g["ny"]:
        return ground(x, y)
    ti, tj = fi - i, fj - j

    def z(ii, jj):
        return (g["h"][jj * g["nx"] + ii] - 32768) * g["sz"] / 128.0 + g["tz"]
    return ((z(i, j) * (1 - ti) + z(i + 1, j) * ti) * (1 - tj) + (z(i, j + 1) * (1 - ti) + z(i + 1, j + 1) * ti) * tj)


# ------------------------------------------------------------------ spawning
def tag(actor, label, folder=FOLDER):
    actor.set_actor_label(PFX + label)
    actor.set_folder_path(folder)
    return actor


def spawn(asset, label, loc, yaw=0.0, pitch=0.0, roll=0.0, scale=None, folder=FOLDER):
    """asset: StaticMesh or Blueprint. Label gets the CHU_ prefix."""
    actor = EAS.spawn_actor_from_object(asset, unreal.Vector(*loc), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
    if actor is None:
        raise RuntimeError("spawn failed for " + label)
    if scale is not None:
        actor.set_actor_scale3d(unreal.Vector(*scale))
    return tag(actor, label, folder)


def mesh_actor(path_or_mesh, label, loc, yaw=0.0, pitch=0.0, roll=0.0, scale=None, nav=True, collision=True,
               folder=FOLDER):
    mesh = load(path_or_mesh) if isinstance(path_or_mesh, str) else path_or_mesh
    a = spawn(mesh, label, loc, yaw, pitch, roll, scale, folder)
    comp = a.static_mesh_component
    if not collision:
        comp.set_collision_profile_name("NoCollision")
    comp.set_editor_property("can_ever_affect_navigation", bool(nav and collision))
    return a


# ------------------------------------------------------------------ nav queries
def navs():
    out = {}
    for nav in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.RecastNavMesh):
        name = nav.get_name()
        key = next((a for a, _ in AGENTS[1:] if a in name), "Character")
        out.setdefault(key, nav)
    return out


def filters():
    return {a: unreal.load_class(None, FILTER_PATH % (n, n)) for a, n in AGENTS}


def project(nav, p, ext=(60.0, 60.0, 120.0)):
    q = NS.project_point_to_navigation(world(), unreal.Vector(*p), nav, None, unreal.Vector(*ext))
    if q is None or (q.x == 0 and q.y == 0 and q.z == 0):
        return None
    return q


def path(nav, flt, a, b):
    """(ok, length m, points) for a full (not partial) path that ends within 80 cm of b (XY) and 150 cm in Z (so a path
    that ends on the tunnel roof does not count for a target on the trench floor)."""
    p = NS.find_path_to_location_synchronously(world(), unreal.Vector(*a), unreal.Vector(*b), nav, flt)
    pts = list(p.get_editor_property("path_points")) if p else []
    if not pts or p.is_partial():
        return False, 0.0, pts
    end = pts[-1]
    ln = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)) / 100.0
    return math.hypot(end.x - b[0], end.y - b[1]) < 80.0 and abs(end.z - b[2]) < 150.0, round(ln, 1), pts


def nav_building():
    return NS.is_navigation_being_built(world())


def rebuild_nav_defer(then, settle=20.0):
    """RebuildNavigation, then call then() once the build has been idle `settle` s (returns a _defer callable)."""
    import time
    unreal.SystemLibrary.execute_console_command(world(), "RebuildNavigation")
    st = {"t0": time.time(), "ok_since": None}

    def _wait():
        now = time.time()
        if nav_building():
            st["ok_since"] = None
        elif st["ok_since"] is None:
            st["ok_since"] = now
        if st["ok_since"] is not None and now - st["ok_since"] > settle and now - st["t0"] > 30:
            print("nav rebuilt in %.0f s" % (now - st["t0"]))
            then()
            return True
        if now - st["t0"] > 2400:
            raise RuntimeError("nav never finished")
        return False
    return _wait


def ensure_dir(p):
    os.makedirs(p, exist_ok=True)
