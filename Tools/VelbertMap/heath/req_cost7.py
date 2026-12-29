"""Tries the switch cost_rims.py on a copy of the map. Saves nothing."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import os
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/" + os.environ.get("HEATH_MAP", "Heath_Scratch")
pc.open_map()
_ns = {"__name__": "cost_rims"}
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/cost_rims.py").read(), _ns)
for _m in ("oldrims", "noplants", "all"):
    print(_ns["main"](_m, pc.world()))
print(sorted({c.get_editor_property("static_mesh").get_name() for c in _ns["S"].plants})[:60])
print("static again:", {str(c.get_editor_property("mobility")) for c, _n, _o in _ns["S"].rims})
