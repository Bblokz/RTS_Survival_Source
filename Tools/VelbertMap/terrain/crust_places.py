"""crust.json: x, y, yaw, half length, half width (cm) of every crust plate that the package Heath places. Run again when its placement changes.

    python crust_places.py <placement.json>
"""
import json
import os
import sys

HALF = {"a": (400.0, 325.0), "b": (250.0, 220.0), "c": (550.0, 250.0)}      # heath/gen_land.py
out = []
for e in json.load(open(sys.argv[1], encoding="utf-8"))["actors"]:
    if "RadCrust" in e["class"]:
        long, wide = HALF[e["class"][-3]]
        out.append([e["at"][0], e["at"][1], e["yaw"], long * e["scale"], wide * e["scale"]])
json.dump(out, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "crust.json"), "w"))
print(len(out), "crust plates")
