"""How high are the buildings of the Soviet base? Spawned one by one far from everything on the private copy (never saved), measured, removed. -> yard_heights.json
Every visible mesh counts, also those of child actors (turrets, crane arm). Wires, particles and lights do not."""
_R = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
_B = {"refinery": "RusBuildings/SovietRefinery/Rus_Building_SovietRefinery_G2_Concrete", "research": "RusBuildings/Rus_Building_ResearchCenter_Concrete", "airdrop": "RusBuildings/AirDropField/Rus_Bxp_AirDropField_Concrete",
      "fuel": "RusBunkers/Rus_BXP_FuelDepot", "crane": "RusBuildings/ConstructionCrane/Rus_Bxp_ConstructionCrane_Concrete", "mortar": "RusBuildings/ColdMortar/Rus_Bxp_ColdMortar_Concrete",
      "factory": "RusBuildings/Rus_Building_Factory_Concrete", "barracks": "RusBuildings/Rus_Building_Barracks_Concrete"}
import sys
for _d in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain"):
    if _d not in sys.path: sys.path.insert(0, _d)
import paris_common as pc
if "TMP_" not in W2.get_path_name(): raise RuntimeError("only on a private copy")
_sub, _out = unreal.get_editor_subsystem(unreal.EditorActorSubsystem), {}; _spawn = pc._NullSpawner(_sub).spawn_actor_from_class      # the plain spawn asks what is under the mouse and crashes
for _n, _p in _B.items():
    _c = unreal.EditorAssetLibrary.load_blueprint_class(_R + _p); _w0 = {x.get_path_name() for x in _sub.get_all_level_actors()}
    _a = _spawn(_c, unreal.Vector(0, 0, 50000.0), unreal.Rotator(0, 0, 0))
    _rows, _acts = [], [_a] + list(_a.get_all_child_actors(True))
    for _q in _acts:
        for _m in _q.get_components_by_class(unreal.MeshComponent):
            if not _m.get_editor_property("visible") or isinstance(_m, unreal.WidgetComponent): continue      # the health bar is no obstacle
            _o, _e, _r = unreal.SystemLibrary.get_component_bounds(_m)
            if _e.length() > 1.0: _rows.append((round(_o.z + _e.z - 50000.0), _m.get_name(), _m.get_class().get_name(), round(_e.z)))
    _rows.sort(reverse=True); _out[_n] = _rows[0][0] if _rows else None; print(_n, "| highest", _rows[:4], "| meshes", len(_rows)); _a.destroy_actor()
json.dump(_out, open("D:/UE5Projects/RTS_Survival/Saved/Paris/living2/yard_heights.json", "w")); print(_out)
