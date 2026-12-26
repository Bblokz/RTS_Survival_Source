# After load.py, settle.py: the metro gap blocker and the moved pile on the loaded map only (nothing is saved).
import sys, math
for _p in ("seine",):
    if "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/" + _p not in sys.path: sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/" + _p)
if not [a for a in pc.all_actors() if a.get_actor_label() == "PNAV_MetroGap"]: pm.step_metro_gap()
for _a in pc.all_actors():
    if _a.get_actor_label() == "RES_metal_palais_2":
        _l = _a.get_actor_location(); _a.set_actor_location_and_rotation(unreal.Vector(9250.0, 13600.0, _l.z), pc.rot(90.0), False, False); print("pile", _l, "->", _a.get_actor_location())
    if _a.get_actor_label() == "PNAV_MetroGap":
        for _b in _a.get_components_by_class(unreal.BoxComponent): print(_b.get_collision_profile_name(), _b.get_collision_enabled(), _b.get_collision_response_to_channel(unreal.CollisionChannel.ECC_PAWN), _b.get_world_location())
