"""Round 7 pictures on a throwaway copy: placement_r7.json with the trial assets of Heath/TrialR7 (HEATH_LIVE=1: the live ones), the poses of critic 3. Saves nothing. -> ue_<tag>/"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Heath_Scratch"      # own copy, made and deleted by look.sh
import vel_pics
importlib.reload(vel_pics)
pc.open_map()
import json, math, os, random, sys
_json0 = imp._json
_d = json.load(open("V:/RR_Velbert/heath/placement_r7.json", encoding="utf-8"))
_trial = not os.environ.get("HEATH_LIVE")
_x = [n.replace("SM_", "BP_", 1) + "." for n in json.load(open("V:/RR_Velbert/heath/extra7.json"))]
if _trial:
    for _a in _d["actors"]:
        if "_n7." in _a["class"] or any(n in _a["class"] for n in _x):
            _a["class"] = _a["class"].replace("/Velbert/Heath/", "/Velbert/Heath/TrialR7/", 1)
imp._json = lambda package: _d if package == "heath" else _json0(package)      # the live list stays untouched
imp.run("heath")
imp._json = _json0
if _trial:                                                      # south faces keep their meshes; they get the trial cap too
    _m = {n: unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/TrialR7/Materials/" + n) for n in ("MI_VEL_Cap", "MI_VEL_Wall6A", "MI_VEL_Wall6B")}
    _k = 0
    for _a in pc.all_actors():
        if _a.get_actor_label().startswith("VEL_HEATH_Wall_") and "_r6" in _a.get_actor_label():
            for _c in _a.get_components_by_class(unreal.StaticMeshComponent):
                for _i in range(_c.get_num_materials()):
                    _o = _c.get_material(_i)
                    if _o and _o.get_name() in _m:
                        _c.set_material(_i, _m[_o.get_name()])
                        _k += 1
    unreal.log_warning("HEATH TRIAL cap on %d slots of the south pieces" % _k)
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
_r3 = brg.at("r3", 15.0)[:2]
_V = [("form_hill", 6000, -14000, _F, 58, 0), ("form_heath", 27000, -6200, _F, 58, 0), ("border_2", 30000, 20000, _F, 58, 0), ("border_ravine1", 9000, -4300, _F, 58, 0), ("ravine1_usual", 9000, -4300, _U, 58, 0), ("top_r3", _r3[0], _r3[1], _U, 58, 0),
      ("rim_spur", 9800, -1700, 3000, 55, 0), ("rim2", 13800, 6500, 3600, 55, 0), ("rim_burnt", 18800, -26000, 3600, 55, 0), ("lie1_115m", -400, -10800, 11500, 58, 0), ("milestone_2", -5150, 25200, _F, 58, 0), ("oak_road", -16500, -9761, 3600, 58, 0), ("oak_north", 22800, 3600, 3600, 58, 0), ("hole_a", -13959, -23468, 2200, 55, 0), ("rad3_new", 17100, -17600, _F, 58, 0)]
_only = os.environ.get('HEATH_VIEWS', '').split()
_V = [v for v in _V if not _only or v[0] in _only]
_jobs = []
for n, x, y, arm, pitch, yaw in _V:
    at, p, w = vel_pics.orbit(x, y, pc.ground_z(x, y), arm, pitch, yaw)
    _jobs.append(("V:/RR_Velbert/heath/ue_%s/%s.png" % (_tag, n), at, p, w))
os.makedirs('V:/RR_Velbert/heath/ue_%s' % _tag, exist_ok=True)
json.dump({j[0].split('/')[-1][:-4]: [list(j[1]), j[2], j[3]] for j in _jobs}, open('V:/RR_Velbert/heath/ue_%s/cameras.json' % _tag, 'w'))
_defer = vel_pics.start(_jobs)
