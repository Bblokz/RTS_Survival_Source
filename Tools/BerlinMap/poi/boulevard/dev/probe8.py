import unreal
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
bp = unreal.load_asset("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_Bofors")
a = EAS.spawn_actor_from_object(bp, unreal.Vector(-2200, -20000, 0), unreal.Rotator(0, 0, 0))
c = [c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "BuildingMeshComponent"][0]
sm = c.static_mesh
print(sm.get_path_name(), sm.get_bounding_box().min, sm.get_bounding_box().max)
print([(str(s.material_slot_name), s.material_interface.get_path_name() if s.material_interface else None) for s in sm.static_materials])
print("tris", sm.get_num_triangles(0) if hasattr(sm, "get_num_triangles") else "?")
EAS.destroy_actor(a)
bp = unreal.load_asset("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Rus_ArmoredCar_ZilFuel")
a = EAS.spawn_actor_from_object(bp, unreal.Vector(-2200, -20000, 0), unreal.Rotator(0, 0, 0))
for c in a.get_components_by_class(unreal.SceneComponent):
    l = c.get_world_location() - a.get_actor_location()
    r = c.get_world_rotation()
    m = ""
    if isinstance(c, unreal.StaticMeshComponent) and c.static_mesh: m = c.static_mesh.get_name()
    if isinstance(c, unreal.SkeletalMeshComponent):
        try: m = c.get_skeletal_mesh_asset().get_name()
        except Exception as e: m = str(e)[:40]
    print("  ", c.get_name(), c.get_class().get_name(), m, "rel (%.0f,%.0f,%.0f) rot (%.0f,%.0f,%.0f) attach %s" % (l.x, l.y, l.z, r.roll, r.pitch, r.yaw, c.get_attach_socket_name()))
EAS.destroy_actor(a)
