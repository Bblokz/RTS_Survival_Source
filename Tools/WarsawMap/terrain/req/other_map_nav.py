# how a map that works in the game answers in the moment of loading (Coop_Paris: only read, never saved)
unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/COOP/Coop_Paris")
_w = unreal.EditorLevelLibrary.get_editor_world()
for _n in [a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if isinstance(a, unreal.RecastNavMesh)]:
    _hits = sum(1 for i in range(-20, 21) for j in range(-30, 31) if (lambda q: q is not None and (q.x, q.y, q.z) != (0, 0, 0))(unreal.NavigationSystemV1.project_point_to_navigation(_w, unreal.Vector(i * 1000.0, j * 1000.0, 200.0), _n, None, unreal.Vector(400, 400, 1500))))
    print(_n.get_actor_label(), "points on its mesh", _hits, "of", 41 * 61, "building", unreal.NavigationSystemV1.is_navigation_being_built(_w))
