"""Ger_Berlin gardens + footprint decals (owner 2026-12-10): shared world data for the offline planner.
Reads dump.json (actors from the owner's editor) and the BerlinMap layout (lanes, features)."""
import json
import math
import sys

import numpy as np

HERE = "D:/UE5Projects/RTS_Survival/Saved/BerlinGardens/"
LAYOUT = "D:/UE5Projects/RTS_Survival/Saved/Berlin/terrain/Ger_Berlin_layout.json"

# half x (depth, local x = out of the front), half y (frontage), centre offset x, y  (spi_terrain_gen KIT / B_DIMS)
KIT = {
    "E1_CornerTower": (928.0, 1078.0, 147.0, -147.0), "E2_Courtyard": (1322.0, 930.0, 91.0, 0.0),
    "E3_CoreRow": (700.0, 1300.0, 0.0, 0.0),
    "E4_StubRing_A": (475.0, 528.0, 0.0, 0.0), "E4_StubRing_B": (475.0, 528.0, 0.0, 0.0),
    "E5_Shell1St_A": (528.0, 630.0, 0.0, 0.0), "E5_Shell1St_B": (529.0, 628.0, 0.0, 0.0),
    "E6_HeapFin_A": (476.0, 530.0, 0.0, 0.0), "E6_HeapFin_B": (477.0, 530.0, 0.0, 0.0),
    "E7_HalfHouse_A": (331.0, 425.0, 0.0, 0.0), "E7_HalfHouse_B": (324.0, 425.0, 0.0, 0.0),
    "B5_CornerL": (422.0, 430.0, 71.0, 80.0),          # mesh bounds (kit_bounds.json)
    "B1_Facade1St_A": (60.0, 450.0, 0.0, 0.0), "B1_Facade1St_B": (60.0, 450.0, 0.0, 0.0),
    "B2_Facade2St_A": (60.0, 600.0, 0.0, 0.0), "B2_Facade2St_B": (60.0, 600.0, 0.0, 0.0),
    "B3_Facade4St": (60.0, 600.0, 0.0, 0.0), "B4_Firewall": (60.0, 600.0, 0.0, 0.0),
    "B6_Stub_A": (60.0, 450.0, 0.0, 0.0), "B6_Stub_B": (60.0, 450.0, 0.0, 0.0),
    "B7_WallCore": (60.0, 300.0, 0.0, 0.0), "B8_DebrisBed": (572.0, 450.0, 0.0, 0.0)}


def rect_pts(cx, cy, hx, hy, yaw_deg):
    ca, sa = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return [(cx + x * ca - y * sa, cy + x * sa + y * ca) for x, y in ((hx, hy), (hx, -hy), (-hx, -hy), (-hx, hy))]


class World:
    def __init__(self):
        self.acts = json.load(open(HERE + "dump.json"))
        self.lay = json.load(open(LAYOUT))
        self.ruins = []
        for a in self.acts:
            if not a["cls"].startswith("BP_BerlinRuin_"):
                continue
            piece = a["cls"][len("BP_BerlinRuin_"):-2]
            dims = KIT.get(piece)
            if dims is None:
                continue
            hx, hy, ox, oy = dims
            sx, sy = a["s"][0], a["s"][1]
            ca, sa = math.cos(math.radians(a["yaw"])), math.sin(math.radians(a["yaw"]))
            cx, cy = a["x"] + (ox * ca - oy * sa) * sx, a["y"] + (ox * sa + oy * ca) * sy
            self.ruins.append(dict(a, piece=piece, cx=cx, cy=cy, hx=hx * sx, hy=hy * sy))
        self.lanes = [p for p in self.lay["paths"]]
        self.features = self.lay["features"]


if __name__ == "__main__":
    W = World()
    print(len(W.ruins), "ruins")
    for p in W.lanes:
        print(p["id"], p["kind"], p["width"], len(p["points"]))
    for f in W.features:
        print(f["id"], f["kind"], f.get("radius"), f["points"][:1])
    import collections
    print(collections.Counter(a["cls"] for a in W.acts if a["cls"].startswith("BP_BerlinRuin_") and
                              a["cls"][len("BP_BerlinRuin_"):-2] not in KIT))
    print(collections.Counter((round(a["s"][0], 2), round(a["s"][1], 2)) for a in W.ruins).most_common(8))
    print(collections.Counter(a["folder"] for a in W.ruins))
    print(collections.Counter(a["label"].split("_")[0] for a in W.ruins))
