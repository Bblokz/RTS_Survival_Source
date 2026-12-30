"""Inside the game, only for the pictures: the chimney of the enemy gives the player sight, as one of their own would, so the fog of war hides neither it nor the map."""
import unreal as E
for c in E.ObjectIterator(E.PDCloudChimneyComponent):
    a = c.get_owner()
    if not a or not c.get_world() or "Default__" in a.get_name(): continue
    for f in a.get_components_by_class(E.FowComp): f.start_fow(E.FowBehaviour.FOW_ACTIVE, True)
    a.set_actor_hidden_in_game(False); n = 0
    for m in E.GameplayStatics.get_all_actors_of_class(a, E.Actor):
        if "FogOfWar_Manager" in m.get_class().get_name():
            for pp in m.get_components_by_class(E.PostProcessComponent): pp.set_editor_property("enabled", False); n += 1
    E.log("PDCHIMNEY sight of %s, hidden %s, fog pictures off %d" % (a.get_name(), a.get_editor_property("hidden"), n))
