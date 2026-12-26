# After load.py: how many actors the loaded map holds, by label prefix, and where the pieces of the collision fix stand
import collections
import paris_common as pc
_n = collections.Counter()
for _a in pc.all_actors():
    _l = _a.get_actor_label()
    _n["_".join(_l.split("_")[:2]) if _l.startswith(("PAR_", "PNAV_")) else _l.split("_")[0] if "_" in _l else "other"] += 1
    if _l in ("PAR_TOWER_GirderA_1", "PAR_TOWER_GirderA_3", "PAR_TOWER_GirderB_1", "PAR_TOWER_Tangle_1", "RES_metal_1_4", "RES_metal_2_4", "RES_metal_orsay_2"):
        _p = _a.get_actor_location(); print(_l, _a.get_class().get_name(), round(_p.x), round(_p.y))
print("actors", sum(_n.values()), "PAR_", sum(v for k, v in _n.items() if k.startswith("PAR_")), dict(sorted(_n.items())))
