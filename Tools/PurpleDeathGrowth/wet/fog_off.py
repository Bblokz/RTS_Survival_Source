"""Inside a game: takes only the picture of the fog of war away. The haze of the dusk light is a post process material too, so ShowFlag.PostProcessMaterial must stay on. Logs the sun, to prove which light the map has."""
import unreal as E
w = next(c.get_world() for c in E.ObjectIterator(E.StaticMeshComponent) if c.get_world() and c.get_owner() and c.get_world().get_name().startswith("Coop_"))
n = 0
for a in E.GameplayStatics.get_all_actors_of_class(w, E.Actor):
    if "FogOfWar_Manager" in a.get_class().get_name():
        for pp in a.get_components_by_class(E.PostProcessComponent):
            pp.set_editor_property("enabled", False); n += 1
for a in E.GameplayStatics.get_all_actors_of_class(w, E.DirectionalLight):
    E.log("PD_LIGHT match sun %s intensity %.2f, fog pictures off %d" % (a.get_actor_rotation(), a.light_component.intensity, n))
E.SystemLibrary.execute_console_command(w, "ShowFlag.PostProcessMaterial 1")
E.SystemLibrary.execute_console_command(w, "scalability 3")
