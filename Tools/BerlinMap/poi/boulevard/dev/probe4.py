import unreal
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
def comps(a):
    out = []
    for c in a.get_components_by_class(unreal.ActorComponent):
        s = c.get_class().get_name() + ":" + c.get_name()
        if isinstance(c, unreal.StaticMeshComponent) and c.static_mesh:
            s += "(" + c.static_mesh.get_name() + ")"
        if isinstance(c, unreal.SkeletalMeshComponent):
            sk = c.get_editor_property("skeletal_mesh_asset") if hasattr(c, "skeletal_mesh_asset") else None
            s += "(sk)"
        if isinstance(c, unreal.ChildActorComponent):
            s += "(" + str(c.get_editor_property("child_actor_class")) + ")"
        out.append(s)
    return out
test = []
for path in ["/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_Bofors",
             "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Env_Dest_Zil_Fuel",
             "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Airport/BP_Airport_Dest_BarrelStack",
             "/Game/RTS_Survival/Blueprints/Environment/BP_Tree_Stump_Group"]:
    bp = unreal.load_asset(path)
    a = EAS.spawn_actor_from_object(bp, unreal.Vector(-2200, -20000, 50), unreal.Rotator(0, 0, 0))
    print("SPAWNED", path.rsplit("/", 1)[1], flush=True) if False else None
    print("SPAWNED", path.rsplit("/", 1)[1], a is not None)
    if a:
        a.set_actor_label("BLV_TEST_" + path.rsplit("/", 1)[1]); test.append(a)
        o, e = a.get_actor_bounds(False)
        print("  bounds ext", round(e.x), round(e.y), round(e.z), "centre off", round(o.x + 2200), round(o.y + 20000), round(o.z))
        print("  comps", comps(a))
        print("  rts", [ (c.get_name(), c.get_editor_property("owning_player")) for c in a.get_components_by_class(unreal.RTSComponent)])
def dspawn(cls, x, y, z, yaw=0.0):
    src = next(a for a in EAS.get_all_level_actors() if a.get_class() == cls.static_class())
    d = EAS.duplicate_actor(src, w, unreal.Vector(0, 0, 0))
    d.set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw), False, True)
    print("  dup of", src.get_actor_label(), "->", d.get_actor_label(), str(d.get_folder_path()))
    return d
m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Mesh/SM_Sturmovic_Frame")
a = EAS.spawn_actor_from_object(m, unreal.Vector(-2200, -21000, 50), unreal.Rotator(0, 0, 0))
print("SPAWNED mesh", a is not None, a.get_actor_label(), a.get_level().get_name() if a.get_level() else None); a.set_actor_label("BLV_TEST_mesh"); test.append(a)
sp = dspawn(unreal.EnemyStrongpoint, -2200, -22000, 50)
print("SPAWNED strongpoint", sp is not None); sp.set_actor_label("BLV_TEST_sp"); test.append(sp)
d = dspawn(unreal.DecalActor, -2200, -23000, 50)
print("SPAWNED decal", d is not None); d.set_actor_label("BLV_TEST_decal"); test.append(d)
print("labels now", [x.get_actor_label() for x in EAS.get_all_level_actors() if x.get_actor_label().startswith("BLV_TEST")])
for a in test:
    EAS.destroy_actor(a)
print("destroyed tests", [x.get_actor_label() for x in EAS.get_all_level_actors() if x.get_actor_label().startswith("BLV_TEST")])
