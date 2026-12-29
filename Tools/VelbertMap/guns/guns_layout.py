"""Numbers of the package guns: where the places, pads and single things stand. Unreal frame, metres (x north, y east), yaw in degrees (0 = north, 90 = east).

    python guns_layout.py      writes V:/RR_Velbert/guns/pads.json and prints the distances
"""
import json
import math

PLACES = {1: dict(at=(238, -218, 0), pads=((-2.0, -14.0), (1.5, 0.0), (-2.0, 14.0)), aim=[(-44, -257), (-44, -300), (-44, -344)], names=["mill 3", "mill 2", "mill 1"]),
          2: dict(at=(266, 25, 0), pads=((-1.0, -13.2), (2.5, 1.2), (-3.0, 14.6)), aim=[(42, 112)], names=["lie 2"]),
          3: dict(at=(279, 266, 0), pads=((1.5, -12.6), (-2.5, 0.8), (2.0, 13.4)), aim=[(110, 320)], names=["lie 3"])}


def bearing(a, b):
    return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])) % 360


def pad_yaw(n, k):
    p = PLACES[n]
    c = (p["at"][0] + p["pads"][k][0], p["at"][1] + p["pads"][k][1])
    t = p["aim"]
    return bearing(c, (sum(q[0] for q in t) / len(t), sum(q[1] for q in t) / len(t)))


if __name__ == "__main__":
    out = dict(note="Pads for the howitzers. cm, Unreal frame. 'free_radius': nothing of mine stands inside. Entry from the north (drive due south onto the pad): a lane 4 m wide is free of things over 0.3 m in states 0 and 1.", places={})
    for n, p in PLACES.items():
        rows = []
        for k, (x, y) in enumerate(p["pads"]):
            c = (p["at"][0] + x, p["at"][1] + y)
            yaw = pad_yaw(n, k)
            d = {m: round(math.dist(c, t), 1) for m, t in zip(p["names"], p["aim"])}
            rows.append(dict(pad="ABC"[k], at=[round(c[0] * 100), round(c[1] * 100), p["at"][2] * 100], yaw=round(yaw, 1), free_radius=500, distance_m=d))
            print(n, "ABC"[k], c, "yaw %.0f" % yaw, d)
        out["places"]["VEL_GunPlace_%d" % n] = dict(actor_at=[v * 100 for v in p["at"]], actor_yaw=0, pads=rows)
    json.dump(out, open("V:/RR_Velbert/guns/pads.json", "w"), indent=1)
