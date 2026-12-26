# Which metal resource is dull? Reads the materials and amounts of all metal resources (commandlet, nothing saved).
import unreal
D = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal"
for p in unreal.EditorAssetLibrary.list_assets(D, recursive=True):
    cls = unreal.EditorAssetLibrary.load_blueprint_class(p.split(".")[0])
    if cls is None: continue
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); seen = set()
    for h in sub.k2_gather_subobject_data_for_blueprint(unreal.load_asset(p.split(".")[0])):
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(sub.k2_find_subobject_data_from_handle(h))
        if o is None or o.get_name() in seen: continue
        seen.add(o.get_name())
        t = ""
        for f in ("total_amount", "resource_amount", "max_amount"):
            try: t += " %s=%s" % (f, o.get_editor_property(f))
            except Exception: pass
        if t: unreal.log_warning("WARSAW_METAL %s %s%s" % (p.rsplit(".")[-1], o.get_name(), t))
        if isinstance(o, unreal.StaticMeshComponent) and o.static_mesh:
            for m in o.get_materials():
                if m is None: continue
                v = {n: round(unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(m, n), 2) for n in unreal.MaterialEditingLibrary.get_scalar_parameter_names(m) if any(k in str(n).lower() for k in ("rough", "metal", "spec"))} if isinstance(m, unreal.MaterialInstance) else {}
                unreal.log_warning("WARSAW_METAL %s %s mesh %s material %s base %s %s" % (p.rsplit(".")[-1], o.get_name(), o.static_mesh.get_name(), m.get_name(), m.get_base_material().get_name(), {str(k): x for k, x in v.items()}))
