# After load.py, PARIS_GEN = the new data: puts one test block of it on the loaded map and leaves the rest alone.  Never saves.
# PARIS_SITE="x,y,radius"
import math, os, paris_dress_place as pd; importlib.reload(pd)
_x, _y, _rad = [float(v) for v in os.environ.get("PARIS_SITE", "-10800,18800,5500").split(",")]
_in = lambda x, y: math.hypot(x - _x, y - _y) < _rad
_gone = 0
for _a in pc.all_actors():
    _l = _a.get_actor_label()
    if _l.startswith("CITY_") and _in(_a.get_actor_location().x, _a.get_actor_location().y): pc.actors_sub().destroy_actor(_a); _gone += 1
_d, _all = pd._load(), None
_all = dict(_d)
_d["ruins"] = [e for e in _d["ruins"] if _in(e["x"], e["y"])]; _d["actors"] = [e for e in _d["actors"] if _in(e["x"], e["y"]) and e["kind"] != "Resources"]
pc.clear_prefix_real = pc.clear_prefix; pc.clear_prefix = lambda p: 0                      # keep the city outside the site
_load_real = pd._load; pd._load = lambda: _d
pd.step_city(); pd.step_backs(_d["ruins"])
pd._load = _load_real; pc.clear_prefix = pc.clear_prefix_real
pc.clear_prefix("FOOT_")
_dust = unreal.load_asset(pd.RUIN_KIT + "Materials/MI_BerlinRuin_Rubble_Foot")
import json
_old = json.load(open(pc.WORK + "gen_r4/Coop_Paris_dress.json"))["feet"]
_feet = [f for f in _old if not _in(f[1], f[2])] + [f for f in _d["feet"] if _in(f[1], f[2])]
pd._instances("FOOT_", [[(pd.HAUS if f[0].startswith("SM_Paris") else pd.RUIN_KIT) + "Footprints/" + f[0]] + f[1:] for f in _feet], pc.FOLDER + "Try", _dust)
print("test block: removed", _gone, "placed", len(_d["ruins"]), "ruins", {k: sum(e["kind"] == k for e in _d["ruins"]) for k in {e["kind"] for e in _d["ruins"]}}, "missing", sorted(pc.MISSING))
