import unreal, collections
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
print("nav building", unreal.NavigationSystemV1.is_navigation_being_built(w))
navs = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.RecastNavMesh)
for n in navs:
    o, e = n.get_actor_bounds(False)
    print("nav", n.get_name(), e)
acts = EAS.get_all_level_actors()
cls = collections.Counter(a.get_class().get_name() for a in acts)
for k, v in sorted(cls.items()):
    if any(s in k.lower() for s in ("detect", "zone", "trigger", "gate", "volume", "strongpoint", "spawner", "mission", "patrol")):
        print(v, k)
for a in acts:
    c = a.get_class().get_name()
    if "Detection" in c or "DetectionZone" in a.get_actor_label() or a.get_actor_label().startswith("dz_"):
        l = a.get_actor_location(); o, e = a.get_actor_bounds(False)
        print("DZ", a.get_actor_label(), c, round(l.x), round(l.y), "ext", round(e.x), round(e.y), str(a.get_folder_path()))
sm = unreal.load_asset("/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Mesh/SM_Sturmovic_Frame")
bs = sm.get_editor_property("body_setup")
print("il2 body setup", bs, bs.get_editor_property("agg_geom") if bs else None)
print("TankSubtype", [n for n in dir(unreal.TankSubtype) if n.isupper()][:200])
print("SquadSubtype", [n for n in dir(unreal.SquadSubtype) if n.isupper() and "RUS" in n])
