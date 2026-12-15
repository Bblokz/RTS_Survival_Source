import unreal, json
out = {}
sml = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for p in ["/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/SM_GerPit_Pak",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/SM_GerPit_Flak"]:
    m = unreal.load_asset(p)
    d = {}
    d["lods"] = sml.get_lod_count(m)
    d["tris"] = [sml.get_number_verts(m, i) for i in range(d["lods"])]
    d["reduction"] = [str(sml.get_lod_reduction_settings(m, i).percent_triangles) for i in range(d["lods"])]
    d["screen"] = [x for x in sml.get_lod_screen_sizes(m)] if hasattr(sml, "get_lod_screen_sizes") else None
    bs = m.get_editor_property("body_setup")
    d["collision_trace"] = str(bs.get_editor_property("collision_trace_flag")) if bs else None
    if True:
        d["simple"] = bs.get_editor_property("agg_geom").get_editor_property("convex_elems").__len__() if bs else None

    d["sockets"] = {}
    for sn in ("TrenchPort_Rear", "TrenchPort_RearLeft", "TrenchPort_RearRight", "Muzzle", "PitOrigin"):
        so = m.find_socket(sn)
        if so: d["sockets"][sn] = [round(so.relative_location.x), round(so.relative_location.y), round(so.relative_location.z)]
    d["slots"] = [(str(s.material_slot_name), s.material_interface.get_name() if s.material_interface else None) for s in m.get_editor_property("static_materials")]
    d["nanite"] = m.get_editor_property("nanite_settings").enabled
    d["lod_group"] = str(m.get_editor_property("lod_group"))
    d["cpu"] = m.get_editor_property("allow_cpu_access")
    ai = m.get_editor_property("asset_import_data")
    d["src"] = [f for f in ai.extract_filenames()] if ai else None
    out[p.split("/")[-1]] = d
# who references SM_GerPit_Pak
ar = unreal.AssetRegistryHelpers.get_asset_registry()
opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
out["refs"] = [str(x) for x in ar.get_referencers("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/SM_GerPit_Pak", opt)]
out["refs_bxp"] = [str(x) for x in ar.get_referencers("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Pak40", opt)]
print("PR_PROBE3 " + json.dumps(out, default=str))
