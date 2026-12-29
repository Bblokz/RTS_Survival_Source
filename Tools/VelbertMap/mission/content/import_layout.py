"""The one import of positions: decoy_C.layout.json -> DA_Velbert_Layout and the positions inside DA_Velbert_Tuning.

Stops before it writes anything when a point or a path is not where the mission needs it.
"""
import unreal

import check_content
import plan
import ue


def tuning(points):
    """The clock of the rules works without a map, so it carries the positions it needs itself."""
    asset, lines, flights = ue.data_asset("DA_Velbert_Tuning", unreal.VelbertTuning), plan.flight_lines(), plan.read("tuning.json")["flights"]
    ue.put(asset, "Clock.Places", plan.spots([points[name] for name in plan.PLACES]))
    ue.put(asset, "Clock.Guns.Places", plan.spots([points[name] for name in plan.GUN_PLACES]))
    ue.put(asset, "Clock.Guns.Pads", plan.spots(plan.pads()))
    ue.put(asset, "Clock.Mills", plan.spots(plan.mills()))
    ue.put(asset, "Clock.Flights.Lines", "(" + ",".join("(Points=%s)" % plan.spots(line) for line in lines) + ")")
    ue.put(asset, "Clock.Flights.Stages", "(" + ",".join(
        "(Stage=%s,Lines=(%s))" % (stage, ",".join(str(number - 1) for number in row)) for stage, row in flights.items()) + ")")
    ue.put(asset, "World.RingRadii", "(" + ",".join("%.1f" % radius for radius in plan.ring_radii()) + ")")
    ue.save(ue.DATA + "DA_Velbert_Tuning")
    return len(lines)


def run():
    points, yaws, paths = plan.positions()
    check_content.PROBLEMS.clear()
    check_content.check_positions(points, yaws, paths)
    if check_content.PROBLEMS:
        raise RuntimeError("layout refused: " + "; ".join(check_content.PROBLEMS))
    layout = ue.data_asset("DA_Velbert_Layout", unreal.VelbertLayout)
    ue.put(layout, "Points", plan.map_t3d({name: plan.spot(p) for name, p in points.items()}))
    ue.put(layout, "Yaws", plan.map_t3d({name: "%.3f" % yaw for name, yaw in yaws.items()}))
    ue.put(layout, "Paths", plan.map_t3d({name: "(Points=%s)" % plan.spots(path) for name, path in paths.items()}))
    found = [len(layout.get_editor_property(name)) for name in ("points", "yaws", "paths")]
    if found != [len(points), len(yaws), len(paths)]:
        ue.problem("DA_Velbert_Layout holds %s entries" % found)
    ue.save(ue.DATA + "DA_Velbert_Layout")
    ue.log("layout: %d points, %d facings, %d paths, %d flight lines" % (*found, tuning(points)))
