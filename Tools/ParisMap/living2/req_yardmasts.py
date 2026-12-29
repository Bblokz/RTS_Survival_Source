"""The Soviet base as it will stand (places of base_ground/final2.json), spawned on a private copy that is never saved. What reaches into the flight band of FlockPigeons "Harvest base"?
Prints every mesh over 9 m with its box on the map, the reach of skeletal meshes and all particle components with place and system. -> yard_masts.json"""
import sys, math
for _d in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain"):
    if _d not in sys.path: sys.path.insert(0, _d)
import paris_common as pc
if "TMP_" not in W2.get_path_name(): raise RuntimeError("only on a private copy")
_R = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
_P = {"Rus_Building_SovietRefinery_G2_Concrete": "RusBuildings/SovietRefinery/", "Rus_Building_ResearchCenter_Concrete": "RusBuildings/", "Rus_Bxp_AirDropField_Concrete": "RusBuildings/AirDropField/", "Rus_BXP_FuelDepot": "RusBunkers/",
      "Rus_Bxp_ConstructionCrane_Concrete": "RusBuildings/ConstructionCrane/", "Rus_Bxp_ColdMortar_Concrete": "RusBuildings/ColdMortar/", "Rus_Building_Factory_Concrete": "RusBuildings/", "Rus_Building_Barracks_Concrete": "RusBuildings/"}
_F = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/mission/base_ground/final2.json")); _sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem); _spawn = pc._NullSpawner(_sub).spawn_actor_from_class
_todo = [(n, p, y, False) for n, p, y in _F["actors"]] + [("Rus_Building_Factory_Concrete", _F["factory"][:2], round(math.degrees(_F["factory"][2])) % 360, True)] + [("Rus_Building_Barracks_Concrete", b[:2], round(math.degrees(b[2])) % 360, True) for b in _F["barracks"]]
_bounds = lambda c: unreal.SystemLibrary.get_component_bounds(c)
_all = []
for _n, _p, _y, _centre in _todo:
    _a = _spawn(unreal.EditorAssetLibrary.load_blueprint_class(_R + _P[_n] + _n), unreal.Vector(_p[0], _p[1], 0), unreal.Rotator(0, 0, _y))
    if _centre:      # the list gives the middle of the footprint, not the actor
        _q = [c for c in _a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "BuildingMeshComponent"][0]; _o = _bounds(_q)[0]; _l = _a.get_actor_location(); _a.set_actor_location(unreal.Vector(_l.x + _p[0] - _o.x, _l.y + _p[1] - _o.y, 0), False, True)
    _acts = [_a] + list(_a.get_all_child_actors(True)); print("==", _n, [round(v) for v in _a.get_actor_location().to_tuple()], _y)
    for _x in _acts:
        for _c in _x.get_components_by_class(unreal.PrimitiveComponent):
            if isinstance(_c, unreal.WidgetComponent): continue
            _o, _e, _r = _bounds(_c); _k = _c.get_class().get_name(); _w = _c.get_world_location(); _fx = isinstance(_c, unreal.FXSystemComponent)
            if _fx or (_o.z + _e.z > 900 and _e.length() > 1):
                _s = _c.get_asset().get_name() if _fx and isinstance(_c, unreal.NiagaraComponent) and _c.get_asset() else ""
                _row = [_n, _c.get_name(), _k, [round(_o.x - _e.x), round(_o.x + _e.x), round(_o.y - _e.y), round(_o.y + _e.y), round(_o.z - _e.z), round(_o.z + _e.z)], [round(v) for v in _w.to_tuple()], _s, bool(_c.get_editor_property("auto_activate"))]
                _all.append(_row); print("  ", _row[1:])
json.dump(_all, open("D:/UE5Projects/RTS_Survival/Saved/Paris/living2/yard_masts.json", "w"), indent=0)
