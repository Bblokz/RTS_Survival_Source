# Opens the SAVED Ger_Warschau as it is (nothing placed, nothing saved) and compares the River pieces in it with placement.json and instances.json.
import json, os, sys
sys.dont_write_bytecode = True
for p in ("terrain", "river"):
    p = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/" + p
    if p not in sys.path:
        sys.path.insert(0, p)
import warsaw_common as pc
if os.environ.get("RIVER_NULL"):
    pc.without_graphics()
pc.open_map(); pc.load_layout()
_S = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/"
_d = json.load(open(_S + "placement.json")); _want = _d if isinstance(_d, list) else _d.get("actors", _d)
_inst = json.load(open(_S + "instances.json"))
_mine = {a.get_actor_label(): a for a in pc.all_actors() if a.get_actor_label().startswith("WAR_RIV_")}
_bad = []
for w in _want:
    a = _mine.get("WAR_RIV_" + w["label"])
    if a is None:
        _bad.append("missing " + w["label"]); continue
    l = a.get_actor_location()
    if abs(l.x - w["at"][0]) > 2 or abs(l.y - w["at"][1]) > 2 or a.get_class().get_path_name() != w["class"]:
        _bad.append("%s at (%d, %d) class %s" % (w["label"], l.x, l.y, a.get_class().get_name()))
_n = {}
for a in _mine.values():
    for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        m = c.get_editor_property("static_mesh"); _n[m.get_name() if m else "NO MESH"] = _n.get(m.get_name() if m else "NO MESH", 0) + c.get_instance_count()
for k, v in _inst.items():
    if _n.get(k, 0) != len(v):
        _bad.append("%s: %d instances, wanted %d" % (k, _n.get(k, 0), len(v)))
_sl = [c for a in _mine.values() if "Sludge" in a.get_actor_label() for c in a.get_components_by_class(unreal.StaticMeshComponent)]
print("river actors in the saved map", len(_mine), "= placement", len(_want), "+ instance actors", len(_mine) - len(_want), "| instances", sum(_n.values()), "of", sum(len(v) for v in _inst.values()), "| sludge tiles", len(_sl))
print("differences:", _bad or "none", "| stand-ins", [a.get_actor_label() for a in pc.all_actors() if a.get_actor_label().startswith("STAND_river")], "| all actors", len(pc.all_actors()))
