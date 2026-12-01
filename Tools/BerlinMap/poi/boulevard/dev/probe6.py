import unreal
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
acts = {a.get_actor_label(): a for a in EAS.get_all_level_actors()}
pr = acts["RT_PatrolRoute_Gate"]
for p in ["patrol_points", "points", "route_points", "waypoints"]:
    try:
        print(p, pr.get_editor_property(p))
    except Exception as e:
        pass
print([x for x in dir(pr) if not x.startswith("_") and "point" in x.lower() or "route" in x.lower()][:40])
for lab, a in acts.items():
    c = a.get_class().get_name()
    if c in ("BerlinReichstagPatrolRoute", "EnemyStrongpoint", "EnemyWaveSpawner", "BP_RusWallGateA_C", "BP_RusWallGateC_C", "BP_NavBlocker_VolumeBlockTanks_C", "EnemyAirPatrolBase", "BP_MissionManager_C"):
        l = a.get_actor_location()
        print(c, lab, round(l.x), round(l.y), round(l.z), str(a.get_folder_path()))
mm = [a for a in acts.values() if a.get_class().get_name() == "BP_MissionManager_C"][0]
props = [x for x in dir(mm) if "zone" in x.lower() or "detect" in x.lower()]
print("mm props", props)
