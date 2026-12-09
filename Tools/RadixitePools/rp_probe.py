import unreal
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
for n in ("Resource_Radixite_Crystal", "Resource_Radixite_Crystal_NoDecal", "Resource_Radixite_Crystal_SmallDecal", "Resource_Radixite_Crater0"):
    bp = unreal.load_asset("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/" + n)
    print("RP_PROBE BP", n, bp.get_path_name())

    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = SDL.get_object(SDL.get_data(h))
        if o is None or isinstance(o, unreal.Actor):
            continue
        line = "RP_PROBE   %s %s" % (o.get_class().get_name(), o.get_name())
        if isinstance(o, unreal.DecalComponent):
            line += " size %s mat %s rot %s scale %s" % (o.get_editor_property("decal_size"), o.get_editor_property("decal_material"), o.get_editor_property("relative_rotation"), o.get_editor_property("relative_scale3d"))
        if isinstance(o, unreal.StaticMeshComponent):
            line += " mesh %s scale %s" % (o.get_editor_property("static_mesh"), o.get_editor_property("relative_scale3d"))
        print(line)
for p in ("/Game/RTS_Survival/Blueprints/Resources/Crystals/SM_Crystal1",):
    m = unreal.load_asset(p)
    print("RP_PROBE mat", [m.get_material(i).get_path_name() for i in range(len(m.get_editor_property("static_materials")))])
