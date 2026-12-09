"""Offline dress lists for Field_BerlinKanal round-6+ set pieces -> r6/dress_<tag>.json, placed in the editor with
bku_r6.place_dress(tag) on the current height raster (z = ground + dz, trees get their RTS_BP_NavBlocker_CharOnly).

    python bku_r6_dress.py hill      # r9 Bahndamm-Truemmerberg (round 4)
"""
import json
import math
import sys

import numpy as np

import bku_r6_gen as G

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
HEAP = ENV + "Berlin/RuinKit/Cover/BP_BerlinCoverHeap_"
SAND = ENV + "DestructableEnvActor/NaturalCover/SandBagWalls/BP_Cover_RusSandbags_"
TREE = ENV + "DestructableEnvActor/BP_Scorch_Dest_Dead"
MASONRY = ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_10_MasonryBlock"
T34 = ENV + "DestructableEnvActor/Military/DestTanks/BP_Env_DestroyedT34"


def heights():
    return G.load_heights(G.TERRAIN + "BKU_height.raw")


def hill():
    rng = np.random.default_rng(94)
    Z = heights()
    added = np.load(G.R6 + "features_r9_added.npy")
    gx = -44100.0 + np.arange(G.V) * 100.0
    out = []

    def add(bp, label, x, y, yaw, s=1.0, kind="prop", dz=0.0, align=0.0):
        out.append({"align": align, "bp": bp, "label": "BKU_R6_Hill_" + label, "x": round(float(x), 1), "y": round(float(y), 1),
                    "yaw": round(float(yaw) % 360.0, 1), "s": round(float(s), 2), "kind": kind, "dz": dz,
                    "folder": "R6/Hill"})

    def a_at(x, y):
        return float(added[int(round((y + 44100) / 100)), int(round((x + 44100) / 100))])

    # crest = highest added cell
    j, i = np.unravel_index(np.argmax(added), added.shape)
    cx, cy = gx[i], gx[j]
    # the main road bend the post watches: (17500, -19000) -> yaw from crest
    look = math.degrees(math.atan2(-19000.0 - cy, 17500.0 - cx))
    add(SAND + "Cornered", "SandbagPost", cx + 150 * math.cos(math.radians(look)), cy + 150 * math.sin(math.radians(look)),
        look + 135.0, align=300.0)
    for k, off in enumerate((-55.0, 55.0)):
        t = math.radians(look + off)
        add(SAND + "LongArc", "Sandbags_%d" % k, cx + 900 * math.cos(t), cy + 900 * math.sin(t), look + off - 90.0, align=350.0)
    # heaps on the upper slopes, masonry blocks on the steep road-side scarp, dead trees in the lee
    cand = np.argwhere(added > 120.0)
    rng.shuffle(cand)
    placed = [(cx, cy)]

    def free(x, y, r):
        return all(math.hypot(x - px, y - py) > r for px, py in placed)

    n_heap = n_mas = n_tree = 0
    for jj, ii in cand:
        x, y = gx[ii] + rng.uniform(-40, 40), gx[jj] + rng.uniform(-40, 40)
        h = a_at(x, y)
        if n_heap < 8 and h > 350.0 and free(x, y, 1100.0):
            # the wide-skirted collapse heaps only on the gentle crest, the compact ones anywhere
            crest_zone = h > 600.0
            kind = rng.choice(["Collapse_L", "Collapse_S", "Brick"] if crest_zone else ["Brick", "Concrete_A", "Concrete_B"])
            add(HEAP + kind, "Heap_%d" % n_heap, x, y, rng.uniform(0, 360), rng.uniform(0.85, 1.1),
                align=700.0 if kind == "Collapse_L" else (540.0 if kind == "Collapse_S" else 340.0))
            n_heap += 1
        elif n_mas < 4 and 150.0 < h < 450.0 and (y - cy) > 600.0 and free(x, y, 900.0):
            add(MASONRY, "Masonry_%d" % n_mas, x, y, rng.uniform(0, 360), rng.uniform(0.9, 1.15), dz=-20.0, align=150.0)
            n_mas += 1
        elif n_tree < 5 and 120.0 < h < 400.0 and (y - cy) < -300.0 and free(x, y, 1000.0):
            add(TREE + ("Willow" if rng.random() < 0.2 else "Tree"), "DeadTree_%d" % n_tree, x, y, rng.uniform(0, 360),
                rng.uniform(0.9, 1.2), kind="tree")
            n_tree += 1
        else:
            continue
        placed.append((x, y))
    # a T-34 that tried the slope from the road side and burnt out at its toe
    toe = np.argwhere((added > 40.0) & (added < 90.0))
    best = min(toe, key=lambda p: abs(gx[p[0]] - (-21900.0)) + abs(gx[p[1]] - 17000.0))
    tx, ty = gx[best[1]], gx[best[0]]
    add(T34, "WreckT34", tx, ty, math.degrees(math.atan2(cy - ty, cx - tx)) + rng.uniform(-15, 15), dz=-10.0, align=300.0)
    print("crest", round(cx), round(cy), "look", round(look), "heaps", n_heap, "masonry", n_mas, "trees", n_tree,
          "T34", round(tx), round(ty))
    return out


if __name__ == "__main__":
    tag = sys.argv[1]
    items = {"hill": hill}[tag]()
    json.dump(items, open(G.R6 + "dress_%s.json" % tag, "w"), indent=0)
    print(len(items), "->", G.R6 + "dress_%s.json" % tag)
