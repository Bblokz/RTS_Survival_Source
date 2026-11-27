"""Per-agent navmesh checks for Field_DesertFelsentor (run in the build editor after RebuildNavigation).

    import dfs_nav_check; dfs_nav_check.run()

For each RecastNavMesh agent (Character, LightTank, MediumTank, HeavyTank): paths from the HQ to every ambush spot,
the Adlerhorst, the director; the director to the HQ through each ridge gap alone is not testable on one navmesh, so
the ridge is probed by its three crossings (north foot -> south foot of each gap): the canyon and the east pass for
every agent, the goat slot for infantry only (tanks must detour). The project's nav filters make the tank blocker work,
so each tank agent is queried with its RTS_NavFilter_* class when one exists.
"""
import math

import unreal

import dfs_map_build as bb

FILTERS = {"LightTank": "RTS_NavFilter_LightTanks", "MediumTank": "RTS_NavFilter_MediumTanks",
           "HeavyTank": "RTS_NavFilter_HeavyTanks"}


def _nav_datas():
    out = {}
    for actor in bb.actors_sub().get_all_level_actors():
        if isinstance(actor, unreal.RecastNavMesh):
            out[actor.get_actor_label().replace("RecastNavMesh-", "")] = actor
    return out


def _filter_class(agent):
    name = FILTERS.get(agent)
    if not name:
        return None
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    for data in reg.get_assets_by_class(unreal.TopLevelAssetPath("/Script/Engine", "Blueprint"), True):
        if str(data.asset_name) == name:
            return unreal.EditorAssetLibrary.load_blueprint_class(str(data.package_name))
    return None


def _v(p, lift=60.0):
    return unreal.Vector(p[0], p[1], bb.gz(p[0], p[1]) + lift)


def _path(nav, a, b, flt):
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(bb.W.world(), a, b, nav, flt)
    if path is None:
        return None, False
    pts = list(path.get_editor_property("path_points"))
    length = sum(math.dist((p.x, p.y, p.z), (q.x, q.y, q.z)) for p, q in zip(pts, pts[1:]))
    end_ok = bool(pts) and math.hypot(pts[-1].x - b.x, pts[-1].y - b.y) < 400.0
    return length / 100.0, end_ok and not path.is_partial()


def _gap_ends(fid, reach=4200.0):
    f = next(x for x in bb.spec()["features"] if x["id"] == fid)
    pts = f.get("path") or f.get("ends")
    (ax, ay), (bx, by) = pts[0], pts[-1]
    n = math.hypot(bx - ax, by - ay)
    ux, uy = (bx - ax) / n, (by - ay) / n
    cx, cy = (ax + bx) / 2.0, (ay + by) / 2.0
    return (cx - ux * reach, cy - uy * reach), (cx + ux * reach, cy + uy * reach)


def run():
    navs = _nav_datas()
    hq = bb.xy("hq")
    tests = [("hq -> " + f["id"], hq, f["at"]) for f in bb.spec()["features"] if "ambush_rank" in f]
    tests += [("hq -> director", hq, bb.xy("director")), ("hq -> exit", hq, bb.xy("conv_exit")),
              ("hq -> entry", hq, bb.xy("conv_entry"))]
    for fid in ("canyon", "pass_east", "slot_goat"):
        a, b = _gap_ends(fid)
        tests.append(("across " + fid, a, b))
    lines = []
    for name, a, b in tests:
        row = []
        for agent in ("Character", "LightTank", "MediumTank", "HeavyTank"):
            nav = navs.get(agent)
            if nav is None:
                row.append("%s: no navdata" % agent)
                continue
            length, ok = _path(nav, _v(a), _v(b), _filter_class(agent))
            row.append("%s %s m%s" % (agent, "-" if length is None else "%.0f" % length, "" if ok else " PARTIAL"))
        lines.append("%-26s %s" % (name, " | ".join(row)))
    for line in lines:
        bb.log("nav " + line)
    return lines
