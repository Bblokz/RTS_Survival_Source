"""Writes only the points into DA_Velbert_Layout (one file), when a single place of tuning.json moved; tells which points changed. Started with job.sh py:<this file>."""
import sys
import traceback

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content")

import unreal                   # noqa: E402
import check_content            # noqa: E402
import plan                     # noqa: E402
import ue                       # noqa: E402


def read(asset):
    return {str(name): (round(spot.x), round(spot.y)) for name, spot in asset.get_editor_property("points").items()}


def run():
    points, yaws, paths = plan.positions()
    check_content.PROBLEMS.clear()
    check_content.check_positions(points, yaws, paths)
    if check_content.PROBLEMS:
        raise RuntimeError("layout refused: " + "; ".join(check_content.PROBLEMS))
    asset = ue.data_asset("DA_Velbert_Layout", unreal.VelbertLayout)
    before = read(asset)
    ue.put(asset, "Points", plan.map_t3d({name: plan.spot(p) for name, p in points.items()}))
    after = read(asset)
    changed = sorted(name for name in set(before) | set(after) if before.get(name) != after.get(name))
    ue.log("points %d, changed: %s" % (len(after), "; ".join("%s %s -> %s" % (n, before.get(n), after.get(n)) for n in changed) or "none"))
    if len(after) != len(points):
        ue.problem("DA_Velbert_Layout holds %d of %d points" % (len(after), len(points)))
    if not ue.PROBLEMS and changed:
        ue.save(ue.DATA + "DA_Velbert_Layout")


try:
    run()
except Exception:
    ue.problem(traceback.format_exc())
ue.finish("points")
