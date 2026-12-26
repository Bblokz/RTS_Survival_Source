"""Sent into the editor of esc_test.py: which agents stand where at the stairs and the Mostowa head, which actors are near, and the searched walks.
Writes Saved/Warsaw/escarpment/test/probe.json (nav_probe_draw.py makes the picture)."""
import json
import math
import sys

import unreal

R = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/"
for p in (R + "escarpment", R + "terrain"):
    if p not in sys.path:
        sys.path.insert(0, p)
import esc_line as E
import warsaw_common as pc
import warsaw_nav_check as nc

navs, filt = nc.navs_and_filters()
print("world", pc.world().get_path_name(), "navs", sorted(navs))
WIN = {"North": (6800, 10600, -11600, -5400), "Mid": (-3200, 300, -11000, -4600), "South": (-11800, -7600, -9600, -3800), "Mostowa": (8800, 12600, -13200, -9800), "Ksiazeca": (-23200, -18000, -9600, 600), "Karowa": (-7600, -2600, -11800, -3400)}
out = {}


def on(a, x, y, f=True, r=30):
    q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, pc.ground_z(x, y) + 40), navs[a], filt[a] if f else None, unreal.Vector(r, r, 250))
    return q is not None and (q.x, q.y, q.z) != (0.0, 0.0, 0.0)


print("open ground, with and without filter:", on("Character", 9132, -3100), on("Character", 9132, -3100, False))
acts = []
for a in pc.all_actors():
    c, h = a.get_actor_bounds(True)
    if h.x < 6000 and h.y < 6000 and h.x > 5:
        acts.append((a.get_actor_label(), c.x, c.y, c.z, h.x, h.y, h.z))
for n, (x0, x1, y0, y1) in WIN.items():
    g = {a: ["".join("1" if on(a, x, y) else "0" for x in range(x0, x1, 50)) for y in range(y0, y1, 50)] for a in ("Character", "LightTank", "MediumTank", "HeavyTank")}
    near = [q for q in acts if q[1] + q[4] > x0 and q[1] - q[4] < x1 and q[2] + q[5] > y0 and q[2] - q[5] < y1 and not q[0].startswith("WAR_ESC_NavLine")]
    out[n] = dict(win=(x0, x1, y0, y1), grid=g, near=near)


def walk(a, p, q):
    r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), nc._point(p), nc._point(q), navs[a], filt[a])
    ok = r and r.is_valid()
    return dict(agent=a, a=p, b=q, partial=bool(ok and r.is_partial()), m=r.get_path_length() / 100 if ok else None, pts=[(round(v.x), round(v.y), round(v.z)) for v in r.path_points] if ok else [])


out["walks"] = []
for n, x in E.STAIRS.items():
    fr = E.frame(x)
    s, c = math.sin(math.radians(fr[2])), math.cos(math.radians(fr[2]))
    at = lambda d: (fr[0] + s * d, fr[1] - c * d)
    for d0, d1 in ((-100, 1300), (1300, 2550), (-100, 2680)):
        out["walks"].append(dict(walk("Character", at(d0), at(d1)), stair=n, d=(d0, d1)))
head = lambda d: (8200 + d, -9320)
out["walks"] += [walk("Character", (9132, -3100), (9900, -11400)), walk("Character", (8200, -6000), (9000, -9320)), walk("Character", (9000, -9320), (9900, -11400)),
                 walk("Character", (8110, -8000), (9900, -11400))]
for a in ("LightTank", "MediumTank", "HeavyTank"):
    out["walks"] += [walk(a, E.ramp_at("mostowa", 6000)[:2], q) for q in ((10250, -11300), (9560, -12010), (12500, -12750), (9000, -11300))]
for rid in E.ramps():
    for a in ("LightTank", "MediumTank", "HeavyTank"):
        L = E.ramps()[rid]["length"]
        w = walk(a, E.ramp_at(rid, 100)[:2], E.ramp_at(rid, L - 100)[:2])
        out["walks"].append(w)
        print("RAMP", rid, a, w["m"], [(round(E.ramp_near(p[:2])[2]), round(E.ramp_near(p[:2])[1]), p) for p in w["pts"]])
json.dump(out, open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/escarpment/test/probe.json", "w"))
for w in out["walks"][:20]:
    print({k: (len(v) if k == "pts" else v) for k, v in w.items()})
