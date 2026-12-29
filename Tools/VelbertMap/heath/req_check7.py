"""The saved round 7 map on a throwaway copy, nothing imported, nothing saved (nav.sh: numbers, look.sh: numbers and pictures): is every heath actor of placement.json there, does the real landscape under oaks and holes match the heights the pieces were made for, and pictures. -> ue_<tag>/check.json, *.png"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import os
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/" + os.environ.get("HEATH_MAP", "Heath_Scratch")
import vel_pics
importlib.reload(vel_pics)
pc.open_map()
import json, math, os
_o = "V:/RR_Velbert/heath/ue_%s/" % os.environ.get("HEATH_TAG", "u7m")
os.makedirs(_o, exist_ok=True)
_P = json.load(open("V:/RR_Velbert/heath/placement.json"))["actors"]
_all = pc.all_actors()
_have = {a.get_actor_label(): a for a in _all}
_rep = dict(listed=len(_P), missing=[e["label"] for e in _P if e["label"] not in _have], extra=[l for l in _have if l.startswith("VEL_HEATH_") and l not in {e["label"] for e in _P}], wrong_class=[e["label"] for e in _P if e["label"] in _have and _have[e["label"]].get_class().get_name() != e["class"].split(".")[-1]])
_xy = [(a.get_actor_location().x, a.get_actor_location().y) for a in _all]
_land = [isinstance(a, unreal.LandscapeProxy) for a in _all]


def _z(x, y, _cache={}):
    k = (round(x, -3), round(y, -3))
    if k not in _cache:
        _cache[k] = [a for a, l, d in zip(_all, _land, [math.hypot(q[0] - x, q[1] - y) for q in _xy]) if not l and d < 6000]
    h = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x, y, 6000), unreal.Vector(x, y, -3000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, _cache[k], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h else None


_n = pc.ground_z                                           # terrain's height file, the one the pieces were made for
_rep["oaks"], _rep["holes"] = [], []
for e in _P:
    if e["label"] not in _have:
        continue
    if "Oak" in e["class"]:
        a = _have[e["label"]].get_actor_location()
        g = _z(a.x, a.y)
        _rep["oaks"].append((e["label"], round(a.x), round(a.y), g is not None and round(a.z - g, 1)))
    if "Break" in e["class"]:
        a = _have[e["label"]]
        x, y, w = a.get_actor_location().x, a.get_actor_location().y, math.radians(a.get_actor_rotation().yaw)
        d = []
        for r in (290, 350, 410, 470):
            for t in range(-80, 81, 20):
                p = (x + r * math.cos(w + math.radians(t)), y + r * math.sin(w + math.radians(t)))
                g = _z(*p)
                d.append(None if g is None else round(g - _n(*p), 1))
        ok = [q for q in d if q is not None]
        _rep["holes"].append(dict(piece=e["label"], z=round(a.get_actor_location().z, 1), traced=len(ok), landscape_minus_plan_cm=[min(ok), max(ok)] if ok else None))
json.dump(_rep, open(_o + "check.json", "w"), indent=1)
unreal.log_warning("HEATH CHECK7 listed %d missing %d extra %d wrong class %d oaks %s holes %s" % (len(_P), len(_rep["missing"]), len(_rep["extra"]), len(_rep["wrong_class"]), [q[3] for q in _rep["oaks"]], [q["landscape_minus_plan_cm"] for q in _rep["holes"]]))
_V = [("hole_%s" % "abcdef"[i], e["at"][0], e["at"][1], 1500, 52, 0) for i, e in enumerate(q for q in _P if "Break" in q["class"])]
_V += [("oak_%d" % i, e["at"][0], e["at"][1], 3600, 58, 0) for i, e in enumerate(q for q in _P if "Oak" in q["class"]) if i in (2, 4, 6, 8)]
_V += [("form_hill", 6000, -14000, 5200, 58, 0), ("form_heath", 27000, -6200, 5200, 58, 0), ("rim_spur", 9800, -1700, 3000, 55, 0), ("rim_burnt", 18800, -26000, 3600, 55, 0), ("rad3_new", 17100, -17600, 5200, 58, 0), ("rad3_again", 17100, -17600, 5200, 58, 0)]
_jobs = []
for n, x, y, arm, pitch, yaw in _V:
    at, p, w = vel_pics.orbit(x, y, pc.ground_z(x, y), arm, pitch, yaw)
    _jobs.append((_o + n + ".png", at, p, w))
json.dump({j[0].split("/")[-1][:-4]: [list(j[1]), j[2], j[3]] for j in _jobs}, open(_o + "cameras.json", "w"))
if not os.environ.get("VELBERT_NULL"):                     # nav.sh: numbers only
    _defer = vel_pics.start(_jobs)
