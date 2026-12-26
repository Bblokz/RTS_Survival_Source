"""Reads a map fresh from disk and counts: our actors against placed2.json, collision, navigation, tick."""
import collections
_p = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/living2/placed2.json")); _want = {p["label"]: p for p in _p["placed"]}; _bad = []; _n = collections.Counter(); _hosts = set(); _spots = set(); _old = 0; _sounds = {}; _fog = {}
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    n = a.get_actor_label(); _old += n.startswith("PAR_LIVING_")
    for t in a.get_editor_property("tags"):
        t = str(t)
        if t.startswith("SpotHost_PARLIV2_"): _hosts.add(t[9:])
        if t.startswith("SpotOf_PARLIV2_"): _spots.add(t[7:])
    for _start, _new in (("PAR_LIVING_Litter_", "NS_PAR_LIV2_StreetLitter"), ("PAR_LIVING_FireBarrel_", "NS_PAR_LIV2_BarrelFire")):
        if n.startswith(_start):
            _c = a.get_component_by_class(unreal.NiagaraComponent); _e = _c.get_editor_property("asset"); _e = _e.get_name() if _e else None; _fog[_start] = _fog.get(_start, 0) + (_e == _new)
            if _e != _new: _bad.append((n, "effect", _e))
    if not n.startswith("PAR_LIV2_"): continue
    _n[n[9:].rsplit("_", 1)[0]] += 1; q = a.get_actor_location()
    if n not in _want or max(abs(q.x - _want[n]["at"][0]), abs(q.y - _want[n]["at"][1]), abs(q.z - _want[n]["at"][2])) > 2: _bad.append((n, "place"))
    for c in a.get_components_by_class(unreal.PrimitiveComponent):
        if c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION: _bad.append((n, c.get_name(), "collision"))
        if c.get_editor_property("can_ever_affect_navigation"): _bad.append((n, c.get_name(), "navigation"))
    _kind = a.get_class().get_name()[12:-2] if a.get_class().get_name().startswith("BP_PAR_LIV2_") else None
    if _kind and not _kind.startswith("Flock") and _kind not in ("TowerIron", "NaveWind", "BridgeWind", "MetroEmpty"):
        _m = [c.static_mesh.get_name() if c.static_mesh else None for c in a.get_components_by_class(unreal.StaticMeshComponent)]
        if _m != ["SM_PAR_LIV2_" + _kind]: _bad.append((n, "mesh", _m))
    if _kind and _kind != "FlockStork":
        _s = [c.get_editor_property("sound").get_name() if c.get_editor_property("sound") else None for c in a.get_components_by_class(unreal.AudioComponent)]; _sounds[_kind] = _s
        if len(_s) != 1 or _s[0] is None: _bad.append((n, "sound", _s))
print("ours", sum(_n.values()), "wanted", len(_want), dict(_n)); print("first set", _old, "effects under the fog of war", _fog); print("host tags without a partner", _hosts ^ _spots); print("sounds", _sounds); print("faults", _bad[:20], len(_bad))
_file = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/others_before.json"      # written by req_save_real.py just before the placement
_was = json.load(open(_file)); _now = {a.get_path_name().split('.', 1)[1]: json.loads(json.dumps((a.get_actor_label(), a.get_class().get_name(), tuple(round(v, 1) for v in a.get_actor_location().to_tuple()), tuple(round(v, 1) for v in a.get_actor_rotation().to_tuple()), tuple(round(v, 2) for v in a.get_actor_scale3d().to_tuple())))) for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if not a.get_actor_label().startswith("PAR_LIV2_")}
def _same(p, q): return p[:2] == q[:2] and all(abs(x - y) <= 0.11 for i in (2, 4) for x, y in zip(p[i], q[i])) and all(abs((x - y + 180) % 360 - 180) <= 0.11 for x, y in zip(p[3], q[3]))
_diff = [k for k in sorted(set(_was) | set(_now)) if k not in _was or k not in _now or not _same(_was[k], _now[k])]
print("others read back", len(_now), "of", len(_was), "| PAR_ATMO_", sum(v[0].startswith("PAR_ATMO_") for v in _now.values()), "| PAR_LIVING_", sum(v[0].startswith("PAR_LIVING_") for v in _now.values()), "| others changed", len(_diff), [(_was.get(k), _now.get(k)) for k in _diff[:8]])

import sys
if "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2" not in sys.path: sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2")
import living2_air as A
A.check(W2, "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/air_after_load.json")
