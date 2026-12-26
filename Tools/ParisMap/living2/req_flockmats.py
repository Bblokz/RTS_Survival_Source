"""Reads which material, mesh and settings every flock on the open map really has. Changes nothing."""
for a in sorted(unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors(), key=lambda a: a.get_actor_label()):
    n = a.get_actor_label()
    if "Flock" not in n: continue
    c = a.get_editor_property("BirdInstances"); f = a.get_editor_property("FlightSettings"); m = c.get_material(0); mesh = c.get_editor_property("static_mesh")
    print(n, "|", m.get_name() if m else None, "| parent", m.get_editor_property("parent").get_name() if isinstance(m, unreal.MaterialInstance) else "-", "| overrides", [o.get_name() if o else None for o in c.get_editor_property("override_materials")], "| mesh", mesh.get_name(), "| birds", c.get_instance_count(), "speed", f.get_editor_property("speed"), "var", f.get_editor_property("speed_variation"), "scale", round(f.get_editor_property("min_scale"), 2), round(f.get_editor_property("max_scale"), 2), "lod", c.get_editor_property("forced_lod_model"), "min draw", c.get_editor_property("cached_max_draw_distance"), "wpo dist", c.get_editor_property("world_position_offset_disable_distance"), "mob", c.get_editor_property("mobility"))
