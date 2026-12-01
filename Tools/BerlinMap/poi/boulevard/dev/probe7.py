import unreal
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
MEL = unreal.MaterialEditingLibrary
m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/M_SovietBanner")
print("banner tex", MEL.get_material_default_texture_parameter_value(m, "Banner"))
for p in ["/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Bofors/Meshes/SM_Bofors_Base", "/Game/RTS_Survival/Meshes/Nature/Trees/DeadTrees/SM_RTS_DeadTree_Stump"]:
    s = unreal.load_asset(p); bb = s.get_bounding_box(); print(p.rsplit("/",1)[1], bb.min, bb.max)
def show(path, loc):
    bp = unreal.load_asset(path)
    a = EAS.spawn_actor_from_object(bp, unreal.Vector(*loc), unreal.Rotator(0, 0, 0))
    for c in a.get_components_by_class(unreal.SceneComponent):
        l = c.get_world_location() - a.get_actor_location()
        extra = ""
        if isinstance(c, unreal.PrimitiveComponent):
            o, e, r = unreal.SystemLibrary.get_component_bounds(c)
            extra = "ext (%.0f,%.0f,%.0f) col %s nav %s vis %s" % (e.x, e.y, e.z, c.get_collision_profile_name(), c.get_editor_property("can_ever_affect_navigation"), c.is_visible())
        print("   ", c.get_name(), c.get_class().get_name(), "rel (%.0f,%.0f,%.0f)" % (l.x, l.y, l.z), extra)
    for ch in a.get_components_by_class(unreal.ChildActorComponent):
        ca = ch.get_editor_property("child_actor")
        if ca:
            print("   child", ca.get_class().get_name(), [c.get_name() + ":" + c.get_class().get_name() for c in ca.get_components_by_class(unreal.SceneComponent)][:30])
    EAS.destroy_actor(a)
show("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_Bofors", (-2200, -20000, 0))
show("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Env_Dest_Zil_Fuel", (-2200, -20000, 0))
