"""Round 6 pictures on a throwaway copy: placement_r6.json, the new plants scattered on trial, the critic's poses (play_look.py) and the rims. Saves nothing. -> ue_<tag>/"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Heath_Scratch"      # own copy, made and deleted by look.sh
import vel_pics
importlib.reload(vel_pics)
pc.open_map()
import json, math, os, random, sys
_json0 = imp._json
imp._json = lambda package: json.load(open("V:/RR_Velbert/heath/" + os.environ.get("HEATH_PLACE", "placement_r6.json"), encoding="utf-8")) if package == "heath" else _json0(package)      # the live list stays untouched
imp.run("heath")
imp._json = _json0
# ---- terrain's round 6 plants: the denser list when it is there ----
import vel_dress_place as _dp
_f = [f for f in ("V:/RR_Velbert/terrain/gen_r6/dress_dense.json", "V:/RR_Velbert/terrain/gen_r6/dress.json") if os.path.exists(f)][0]
_all = [tuple(q) for q in json.load(open(_f))["plants"]]
pc.clear_prefix("PLANT_")
_groups = {}
for n, x, y, z, yaw, s in _all:
    _groups.setdefault((n, int((x + 30000) // 20001) * 3 + int((y + 37500) // 25001)), []).append(pc.transform(x, y, z, yaw, scale=s))
for (n, k), at in sorted(_groups.items()):
    _dp._group("PLANT_%s_%d" % (n, k), pc.FOLDER + "Plants", "/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/Meshes/SM_VEL_Veg_" + n, at, shadow=False, cull=15000)
unreal.log_warning("HEATH TRIAL %s plants %d, heath %d" % (_f, len(_all), sum(q[0].startswith("Heath_") for q in _all)))
unreal.SystemLibrary.execute_console_command(pc.world(), "scalability 3")
_tag = os.environ.get("HEATH_TAG", "u6")
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/bridges")
import brg_plan as brg
_U, _F = 3000, 5200                                       # usual zoom, form pictures of the critic
_nb2, _hb1 = brg.at("nb2", 26.0), brg.at("hb1", -26.0)
_g = json.load(open("V:/RR_Velbert/heath/round3.json"))["growth"]
_V = [("straw_camp", -22737, -35802, _U, 58, 0), ("form_camp", -21000, -29600, _F, 58, 0), ("rim1", 13900, -4600, 3600, 55, 0), ("rim2", 13800, 6500, 3600, 55, 0), ("rim3", 19300, 28500, 3600, 55, 0), ("rim_spur", 9800, -1700, 3000, 55, 0), ("rim_burnt", 18800, -26000, 3600, 55, 0), ("rim_n6", 13400, 16800, _U, 58, 0),
      ("ravine1_usual", 9000, -4300, _U, 58, 0), ("ravine_north_wall", 9500, -900, _U, 50, 0), ("bridge_hb1", _hb1[0], _hb1[1], 2600, 50, 0), ("head_nb2", _nb2[0], _nb2[1], 2600, 50, 0), ("ramp1_usual", -15600, -13800, _U, 58, 0),
      ("lie1_115m", -400, -10800, 11500, 58, 0), ("form_hill", 6000, -14000, _F, 58, 0), ("form_west", -25000, -18000, _F, 58, 0), ("growth_a", _g[4][0], _g[4][1], _U, 58, 0), ("growth_b", _g[12][0], _g[12][1], _U, 58, 0),
      ("hill_close", 6000, -14000, 1500, 50, 0), ("border_1", 30000, 0, _F, 58, 0), ("border_2", 30000, 20000, _F, 58, 0), ("form_graves", -26000, 33000, _F, 58, 0)]
_only = os.environ.get('HEATH_VIEWS', '').split()
_V = [v for v in _V if not _only or v[0] in _only]
_jobs = []
for n, x, y, arm, pitch, yaw in _V:
    at, p, w = vel_pics.orbit(x, y, pc.ground_z(x, y), arm, pitch, yaw)
    _jobs.append(("V:/RR_Velbert/heath/ue_%s/%s.png" % (_tag, n), at, p, w))
os.makedirs('V:/RR_Velbert/heath/ue_%s' % _tag, exist_ok=True)
json.dump({j[0].split('/')[-1][:-4]: [list(j[1]), j[2], j[3]] for j in _jobs}, open('V:/RR_Velbert/heath/ue_%s/cameras.json' % _tag, 'w'))
_defer = vel_pics.start(_jobs)
