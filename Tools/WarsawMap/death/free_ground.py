"""Free ground of the Warsaw layout for the Purple Death: distance of a footprint to roads, lanes and solid things."""
import json, math, sys
from shapely.geometry import Polygon, LineString, Point, box
from shapely import affinity
from shapely.ops import unary_union
D = json.load(open("D:/UE5Projects/RTS_Survival/MapDesigner/Warsaw/warsaw_C.layout.json"))


def rect(at, size, yaw=0):
    return affinity.translate(affinity.rotate(box(-size[0] / 2, -size[1] / 2, size[0] / 2, size[1] / 2), yaw, origin=(0, 0)), at[0], at[1])


def shape(o):
    if "polygon" in o: return Polygon(o["polygon"]).buffer(0)
    if "rect" in o: return rect(o["rect"]["at"], o["rect"]["size"], o["rect"].get("yaw", 0))
    if "circle" in o: return Point(o["circle"]["at"]).buffer(o["circle"]["r"])
    if "blob" in o: return Point(o["blob"]["at"]).buffer(o["blob"]["r"])
    if "line" in o: return LineString(o["line"]).buffer(o["width"] / 2)
    if "ellipse" in o:
        e = o["ellipse"]; r = e.get("radii") or [s / 2 for s in e["size"]]
        return affinity.translate(affinity.rotate(affinity.scale(Point(0, 0).buffer(1, 32), r[0], r[1]), e.get("yaw", 0), origin=(0, 0)), *e["at"])


REG = {r["id"]: (r, shape(r)) for r in D["regions"]}
ROADS = {p["id"]: LineString(p["points"]).buffer(p["width"] / 2) for p in D["paths"] if p["kind"] in ("road", "wall")}
LANES = {p["id"]: LineString(p["points"]).buffer(p["width"] / 2) for p in D["paths"] if p["kind"] in ("lane", "track")}
SOLID = {i: s for i, (r, s) in REG.items() if r["kind"] == "rock" and s is not None}


def report(name, foot):
    def near(group, n=3):
        return ", ".join("%s %.1f" % (k, d / 100) for d, k in sorted((s.distance(foot), k) for k, s in group.items())[:n])
    feats = sorted((Point(f["at"]).distance(foot), f["id"]) for f in D["features"] if "at" in f)[:4]
    print("%s | roads %s | lanes %s | solid %s | near %s" % (name, near(ROADS), near(LANES), near(SOLID), ", ".join("%s %.0f" % (k, d / 100) for d, k in feats)))


if __name__ == "__main__":
    for i, (r, s) in REG.items():
        if s is None: print("no shape", i, {k: v for k, v in r.items() if k not in ("color",)})
