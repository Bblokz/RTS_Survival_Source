import unreal
for n in ("Resource_Metal_Ruin1", "Resource_Metal_Rails", "Resource_Metal_Barrels"):
    cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/" + n)
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    bp = unreal.load_asset("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/" + n)
    seen = set()
    for h in sub.k2_gather_subobject_data_for_blueprint(bp):
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h), bp)
        if not isinstance(o, unreal.StaticMeshComponent) or o.get_path_name() in seen:
            continue
        seen.add(o.get_path_name())
        mesh = o.get_editor_property("static_mesh")
        print("VELBERT_", n, o.get_name(), mesh.get_path_name() if mesh else None, [m.get_path_name() if m else None for m in o.get_materials()])
        for m in o.get_materials():
            if m and m.get_path_name() not in seen:
                seen.add(m.get_path_name())
                lib = unreal.MaterialEditingLibrary
                base = m.get_base_material()
                print("VELBERT_   ", m.get_name(), type(m).__name__, "base", base.get_path_name(), "scalars", [(str(p), round(lib.get_material_instance_scalar_parameter_value(m, p), 3) if isinstance(m, unreal.MaterialInstanceConstant) else "-") for p in lib.get_scalar_parameter_names(base)])
                print("VELBERT_   ", "textures", [(str(p), lib.get_material_instance_texture_parameter_value(m, p).get_path_name() if isinstance(m, unreal.MaterialInstanceConstant) else "-") for p in lib.get_texture_parameter_names(base)])
                print("VELBERT_   ", "vectors", [str(p) for p in lib.get_vector_parameter_names(base)])
                if not isinstance(m, unreal.MaterialInstanceConstant):
                    print("VELBERT_   ", "used", [t.get_path_name() for t in lib.get_used_textures(m)])
