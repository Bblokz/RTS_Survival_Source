"""Pieces of other packages that stand in or within 1.5 m of a piece of placement.json. Pivots only: a big neighbour needs a look at the map."""
import glob, json, math, os
DROP = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/"
SIZE = {"TestBed": (400, 150), "Barge": (2600, 1200), "FirstTruck": (900, 900)}
rects = []
for a in json.load(open(DROP + "death/placement.json"))["actors"]:
    size = a["props"].get("rectangle_cm") or next(v for k, v in SIZE.items() if k in a["label"])
    rects.append((a["label"], a["at"], math.radians(a["yaw"]), size))
hits = 0
for path in sorted(glob.glob(DROP + "*/placement.json")):
    package = os.path.basename(os.path.dirname(path))
    if package == "death":
        continue
    for b in json.load(open(path, encoding="utf-8-sig"))["actors"]:
        for label, at, yaw, size in rects:
            dx, dy = b["at"][0] - at[0], b["at"][1] - at[1]
            u, v = dx * math.cos(yaw) + dy * math.sin(yaw), dy * math.cos(yaw) - dx * math.sin(yaw)
            if abs(u) < size[0] / 2 + 150 and abs(v) < size[1] / 2 + 150:
                hits += 1
                print("%s: %s %s stands in %s at local %d %d" % (package, b["label"], b["class"].rsplit("/", 1)[-1], label, u, v))
    print("checked", package)
print("overlaps", hits)
