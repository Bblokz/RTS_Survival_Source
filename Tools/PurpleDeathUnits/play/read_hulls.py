# Read only: the simple collision shapes of the hulls that the map test shoots and drills at.
import unreal

ROOT = "/Game/RTS_Survival/Blueprints"
WANTED = ("Ger_Vehicle_Marder", "Ger_Vehicle_PanzerII_Luchs", "Ger_Vehicle_Panzer38T", "BP_PD_Ram", "BP_PD_QuillWalker")


def describe(mesh):
    body = mesh.get_editor_property("body_setup") if isinstance(mesh, unreal.StaticMesh) else None
    if not body:
        return "no body setup"
    geom = body.get_editor_property("agg_geom")
    counts = {k: len(geom.get_editor_property(k)) for k in ("box_elems", "sphyl_elems", "sphere_elems", "convex_elems")}
    return "flag=%s %s bounds=%s" % (body.get_editor_property("collision_trace_flag"), counts, mesh.get_bounding_box())


registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.search_all_assets(True)
subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
for data in registry.get_assets_by_class(unreal.TopLevelAssetPath("/Script/Engine", "Blueprint")):
    if str(data.asset_name) not in WANTED:
        continue
    blueprint = data.get_asset()
    unreal.log("PDPLAY_HULL == %s" % data.package_name)
    seen = set()
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        part = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(subsystem.k2_find_subobject_data_from_handle(handle))
        if not isinstance(part, unreal.StaticMeshComponent) or part.get_name() in seen:
            continue
        seen.add(part.get_name())
        mesh = part.get_editor_property("static_mesh")
        unreal.log("PDPLAY_HULL %s mesh=%s z=%s %s" % (part.get_name(), mesh.get_path_name() if mesh else None,
                   part.get_editor_property("relative_location"), describe(mesh) if mesh else ""))
unreal.log("PDPLAY_DONE step=hulls errors=0")
