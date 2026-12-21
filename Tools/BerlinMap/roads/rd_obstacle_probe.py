"""Editor (no numpy): trace down on a 1 m grid within REACH cm of every lane/road path and record what stands
above the landscape. Writes Saved/Berlin/roads/land_<TAG>/obstacles.json: list of [i, j, top_z, land_z, label]
for cells where something other than the landscape is hit first (decals are not hit)."""
import json
import math
import unreal

TAG = globals().get("TAG", "Ger")
REACH = 1800.0
LAYOUT = "D:/UE5Projects/RTS_Survival/Saved/Berlin/terrain/Ger_Berlin_layout.json"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Berlin/roads/land_%s/obstacles.json" % TAG
ORIGIN = -59850.0


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def run():
    lay = json.load(open(LAYOUT))
    segs = []
    for p in lay["paths"]:
        if p["kind"] in ("lane", "road"):
            pts = p["points"]
            segs += [(pts[k][0], pts[k][1], pts[k + 1][0], pts[k + 1][1]) for k in range(len(pts) - 1)]
    cells = set()
    for ax, ay, bx, by in segs:
        x0, x1 = min(ax, bx) - REACH, max(ax, bx) + REACH
        y0, y1 = min(ay, by) - REACH, max(ay, by) + REACH
        for i in range(int((x0 - ORIGIN) / 100), int((x1 - ORIGIN) / 100) + 1):
            for j in range(int((y0 - ORIGIN) / 100), int((y1 - ORIGIN) / 100) + 1):
                x, y = ORIGIN + i * 100.0, ORIGIN + j * 100.0
                if seg_dist(x, y, ax, ay, bx, by) <= REACH:
                    cells.add((i, j))
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    out = []
    for i, j in sorted(cells):
        x, y = ORIGIN + i * 100.0, ORIGIN + j * 100.0
        hits = unreal.SystemLibrary.line_trace_multi(world, unreal.Vector(x, y, 6000), unreal.Vector(x, y, -3000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [],
                                                     unreal.DrawDebugTrace.NONE, True)
        top, topl, land = None, "", None
        for h in hits:
            t = h.to_tuple()
            a = t[9]
            if a is None:
                continue
            if isinstance(a, unreal.LandscapeProxy):
                land = t[4].z
                continue
            if top is None or t[4].z > top:
                top, topl = t[4].z, a.get_actor_label()
        if top is not None:
            out.append([i, j, round(top, 1), None if land is None else round(land, 1), topl])
    json.dump({"cells": len(cells), "hits": out}, open(OUT, "w"))
    print("cells", len(cells), "hits", len(out))


run()
