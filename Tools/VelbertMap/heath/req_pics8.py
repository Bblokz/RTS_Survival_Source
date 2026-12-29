"""Round 8 on a throwaway copy of the saved map: samples side by side, then the places of the critic with strength 2 everywhere (HEATH_LIVE=1: the live assets, no swap). Saves nothing. -> ue_<tag>/"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Heath_Scratch"
import vel_pics
importlib.reload(vel_pics)
pc.open_map()
import json, os
_H = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/"
_o = "V:/RR_Velbert/heath/ue_%s/" % os.environ.get("HEATH_TAG", "u8")
os.makedirs(_o, exist_ok=True)
_live = bool(os.environ.get("HEATH_LIVE"))
_W = json.load(open("V:/RR_Velbert/heath/round8.json"))
_new = {} if _live else {n: unreal.load_asset(_H + "TrialR8/Meshes/" + n) for n in _W}
_mi = {} if _live else {k + str(i): unreal.load_asset(_H + "TrialR8/Materials/MI_VEL_%s%d" % (k, i)) for k in ("Broom", "Oak") for i in (1, 2, 3)}
assert all(_new.values()) and all(_mi.values()), "trial assets are missing"
_n = dict(broom=0, crust=0, oak=0)
if not _live:
    for _a in pc.all_actors():
        for _c in _a.get_components_by_class(unreal.StaticMeshComponent):
            _m = _c.static_mesh.get_name() if _c.static_mesh else ""
            if _m in _new:
                _c.set_static_mesh(_new[_m])
                _n["crust" if "Crust" in _m else "broom"] += 1
            elif "Tree_Oak_" in _m:
                _c.set_material(0, _mi["Oak2"])
                _n["oak"] += 1
unreal.log_warning("HEATH PICS8 swapped %s" % _n)
_X, _Y = -20800, 15200                                    # empty land round the north-west oak
_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _put(mesh, x, y, mat=None, yaw=0, s=1.0):
    a = _sub.spawn_actor_from_object(mesh, unreal.Vector(x, y, pc.ground_z(x, y)), unreal.Rotator(0, 0, yaw))
    a.set_actor_scale3d(unreal.Vector(s, s, s))
    c = a.static_mesh_component
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    if mat:
        c.set_material(0, mat)
    return a


if not _live:                                             # left to right: today, strength 1, 2, 3
    _old = {k: unreal.load_asset(_H + "Meshes/SM_VEL_" + k) for k in ("Veg_Broom_A", "Veg_Broom_B", "Tree_Oak_a", "RadCrust_a")}
    for _i in range(4):
        _y = _Y - 2700 + 1800 * _i
        _t = "Veg_Broom_"
        for _k, (_dx, _dy, _q) in enumerate(((0, 0, "A"), (150, 170, "B"), (-190, 120, "B"), (30, 330, "A"), (-160, -200, "A"))):
            _put(_old[_t + _q] if _i == 0 else _new["SM_VEL_" + _t + _q], _X - 1700 + _dx, _y + _dy, None if _i == 0 else _mi["Broom%d" % _i], 70 * _k, 1.0)
        _put(_old["Tree_Oak_a"], _X + 1500, _y, None if _i == 0 else _mi["Oak%d" % _i], 40)
    _put(_old["RadCrust_a"], _X - 3300, _Y - 900)
    _put(_new["SM_VEL_RadCrust_a"], _X - 3300, _Y + 900)
_V = [("samples", _X - 300, _Y, 5200, 58), ("samples_near", _X - 1700, _Y, 2600, 55), ("oak_north", 22800, 3600, 3600, 58), ("rad3", 17100, -17600, 5200, 58), ("rad3_near", 17100, -17600, 2400, 55), ("rad1", -25200, -19000, 5200, 58),
      ("form_heath", 27000, -6200, 5200, 58), ("form_hill", 6000, -14000, 5200, 58)]
_only = os.environ.get("HEATH_VIEWS", "").split()
_jobs = []
for n, x, y, arm, pitch in _V:
    if _only and n not in _only:
        continue
    at, p, w = vel_pics.orbit(x, y, pc.ground_z(x, y), arm, pitch, 0)
    _jobs.append((_o + n + ".png", at, p, w))
_jobs.append(_jobs[0][:1] and (_o + "again_" + _jobs[0][0].split("/")[-1],) + _jobs[0][1:])
json.dump({j[0].split("/")[-1][:-4]: [list(j[1]), j[2], j[3]] for j in _jobs}, open(_o + "cameras.json", "w"))
_defer = vel_pics.start(_jobs)
