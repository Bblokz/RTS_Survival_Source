"""The one import of positions: warsaw_C.layout.json -> DA_Warschau_Layout and the raid rows of DA_Warschau_Tuning.

Stops before it writes anything when a point, a path or the end of a raid is not where the mission needs it.
"""
import unreal

import check_content
import plan
import ue


def spot(point):
    return "(X=%.3f,Y=%.3f)" % (point[0], point[1])


def run():
    points, yaws, paths = plan.positions()
    check_content.PROBLEMS.clear()
    check_content.check_positions(points, yaws, paths)
    if check_content.PROBLEMS:
        raise RuntimeError("layout refused: " + "; ".join(check_content.PROBLEMS))
    layout = ue.data_asset("DA_Warschau_Layout", unreal.WarsawLayout)
    ue.put(layout, "Points", plan.map_t3d({name: spot(p) for name, p in points.items()}))
    ue.put(layout, "Yaws", plan.map_t3d({name: "%.3f" % yaw for name, yaw in yaws.items()}))
    ue.put(layout, "Paths", plan.map_t3d({name: "(Points=(%s))" % ",".join(spot(p) for p in path) for name, path in paths.items()}))
    found = [len(layout.get_editor_property(name)) for name in ("points", "yaws", "paths")]
    if found != [len(points), len(yaws), len(paths)]:
        ue.problem("DA_Warschau_Layout holds %s entries" % found)
    ue.save(ue.DATA + "DA_Warschau_Layout")
    tuning = ue.data_asset("DA_Warschau_Tuning", unreal.WarsawTuning)
    rows = ["(Target=%s,Weight=%d,Place=%s,Path=%s)" % (r["target"], r["weight"], spot(r["place"]), plan.quoted(r["path"]))
            for r in plan.raid_rows(paths)]
    ue.put(tuning, "Clock.Raids", "(" + ",".join(rows) + ")")
    ue.save(ue.DATA + "DA_Warschau_Tuning")
    ue.log("layout: %d points, %d facings, %d paths, %d raids" % (*found, len(rows)))
