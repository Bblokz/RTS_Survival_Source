import unreal
D = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
subs = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
for path in sorted(unreal.EditorAssetLibrary.list_assets(D, True, False)):
    if "Radixite" not in path and "Ruin1" not in path:
        continue
    bp = unreal.load_asset(path.split(".")[0])
    if not isinstance(bp, unreal.Blueprint):
        continue
    out = []
    for h in subs.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object_for_blueprint(lib.get_data(h), bp)
        if isinstance(o, unreal.StaticMeshComponent) and o.static_mesh:
            out.append("%s %s mats=%s" % (o.get_name(), o.static_mesh.get_name(), [m.get_path_name().split(".")[0] if m else None for m in o.get_materials()]))
        elif isinstance(o, unreal.DecalComponent):
            out.append("%s DECAL %s" % (o.get_name(), o.get_decal_material().get_name() if o.get_decal_material() else None))
        elif "esource" in type(o).__name__:
            out.append(type(o).__name__ + " " + " ".join("%s=%s" % (k, o.get_editor_property(k)) for k in ("total_amount", "resource_type", "gather_amount") if hasattr(o, k)))
    unreal.log_warning("WARSAW_RAD %s | %s" % (path.split("/")[-1].split(".")[0], " | ".join(out)))
