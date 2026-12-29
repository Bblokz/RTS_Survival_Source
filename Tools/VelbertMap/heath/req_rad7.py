"""What are the pale plates at the old Radixite field 3 (seen in ue_u7/rad3_new)? The saved map as it is, no import: every actor and material there, then live_1, live_2 (after a wait) and live_noheath (all heath actors hidden). Saves nothing."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Heath_Scratch"
import vel_pics
importlib.reload(vel_pics)
pc.open_map()
import json, os
_o = "V:/RR_Velbert/heath/ue_%s/" % os.environ.get("HEATH_TAG", "rad7")
os.makedirs(_o, exist_ok=True)
_rows = []
for _a in pc.all_actors():
    _p = _a.get_actor_location()
    if abs(_p.x - 18000) > 2600 or abs(_p.y + 13000) > 2600:
        continue
    for _c in _a.get_components_by_class(unreal.PrimitiveComponent) + _a.get_components_by_class(unreal.DecalComponent):
        _w = _c.get_world_location()
        _mesh = _c.get_editor_property("static_mesh") if isinstance(_c, unreal.StaticMeshComponent) else None
        _mats = [m.get_path_name() if m else "NONE" for m in _c.get_materials()] if hasattr(_c, "get_materials") else [str(_c.get_editor_property("decal_material") and _c.get_editor_property("decal_material").get_path_name())]
        _b = _mesh.get_bounds().box_extent if _mesh else None
        _rows.append(dict(actor=_a.get_actor_label(), cls=_a.get_class().get_name(), comp=_c.get_name(), type=_c.get_class().get_name(), at=[round(_w.x), round(_w.y), round(_w.z)], mesh=_mesh.get_path_name() if _mesh else None, half=[round(_b.x), round(_b.y), round(_b.z)] if _b else None, mats=_mats))
json.dump(_rows, open(_o + "actors.json", "w"), indent=1)
unreal.log_warning("HEATH RAD7 components %d" % len(_rows))
_pose = ((14344.4, -17600.0, 4417.7), -58, 0)
_near = ((17000.0, -13000.0, 2600.0), -70, 0)


def _hide():
    for _a in pc.all_actors():
        if _a.get_actor_label().startswith("VEL_HEATH_"):
            _a.set_is_temporarily_hidden_in_editor(True)


_jobs = [(_o + "live_1.png",) + _pose, (_o + "live_2.png",) + _pose, (_o + "live_near.png",) + _near, (_o + "live_noheath.png",) + _pose + (_hide,)]
_defer = vel_pics.start(_jobs, warm=30)
