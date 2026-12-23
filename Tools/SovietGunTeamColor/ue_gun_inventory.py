"""Read-only, headless: how every Soviet field gun material feeds Base Color, what else uses it, and which guns the
Soviet pits carry. Writes the JSON given with --report=. Changes and saves nothing."""
import json, sys, traceback
import unreal
ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
S = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/"
B = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
MEL = unreal.MaterialEditingLibrary
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.search_all_assets(True)
R = {"materials": {}, "users": {}, "pits": {}, "errors": []}


def cls(path):
    a = reg.get_assets_by_package_name(path)
    return str(a[0].asset_class_path.asset_name) if a else "?"


def users(path):
    o = unreal.AssetRegistryDependencyOptions(True, True, False, False, False)
    return sorted("%s|%s" % (cls(str(p)), p) for p in (reg.get_referencers(path, o) or []))


def node(e, mat, depth=0):
    if e is None:
        return None
    d = {"class": e.get_class().get_name().replace("MaterialExpression", "")}
    for p in ("parameter_name", "texture", "material_function", "sampler_type"):
        try:
            v = e.get_editor_property(p)
            d[p] = v.get_path_name() if hasattr(v, "get_path_name") else str(v)
        except Exception:
            pass
    if depth < 5:
        try:
            names = MEL.get_material_expression_input_names(e)
            ins = MEL.get_inputs_for_material_expression(mat, e)
            d["in"] = {str(n): node(i, mat, depth + 1) for n, i in zip(names, ins)}
        except Exception as x:
            d["in_error"] = str(x)
    return d


try:
    mats = [str(a.package_name) for a in reg.get_assets_by_path(S, True)
            if str(a.asset_class_path.asset_name) in ("Material", "MaterialInstanceConstant")]
    mats += ["/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Bofors/Materials/M_Bofors",
             "/Game/RTS_Survival/Blueprints/Turrets/Russian/HullWeapons/Zis-3_Bunker/Material/M_ZIS_3",
             "/Game/RTS_Survival/Meshes/Military/M_MasterPainter1",
             B + "RusDShKPit/Meshes/M_DShKPit_Gun", B + "RusAmpulometPit/Meshes/M_AmpulometPit_Gun"]
    for m in mats:
        a = unreal.load_asset(m)
        e = {"class": a.get_class().get_name(), "users": users(m)}
        if isinstance(a, unreal.MaterialInstanceConstant):
            e["parent"] = a.get_editor_property("parent").get_path_name()
            e["textures"] = {str(p.parameter_info.name): p.parameter_value.get_path_name() if p.parameter_value else None
                             for p in a.get_editor_property("texture_parameter_values")}
            e["scalars"] = {str(p.parameter_info.name): p.parameter_value for p in a.get_editor_property("scalar_parameter_values")}
        elif isinstance(a, unreal.Material):
            e["base"] = node(MEL.get_material_property_input_node(a, unreal.MaterialProperty.MP_BASE_COLOR), a)
            e["base_output"] = str(MEL.get_material_property_input_node_output_name(a, unreal.MaterialProperty.MP_BASE_COLOR))
        R["materials"][m] = e
    pits = [str(a.package_name) for a in reg.get_assets_by_path(B, True) if "/Rus" in str(a.package_name) and "Turret" in str(a.package_name)
            and str(a.asset_class_path.asset_name) == "Blueprint"]
    for p in pits:
        bp = unreal.load_asset(p)
        sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        out = []
        for h in sub.k2_gather_subobject_data_for_blueprint(bp):
            data = sub.k2_find_subobject_data_from_handle(h)
            o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data, bp)
            if isinstance(o, unreal.MeshComponent):
                mesh = o.get_editor_property("skeletal_mesh_asset" if isinstance(o, unreal.SkeletalMeshComponent) else "static_mesh") \
                    if isinstance(o, (unreal.SkeletalMeshComponent, unreal.StaticMeshComponent)) else None
                out.append([o.get_name(), mesh.get_path_name() if mesh else None,
                            [m.get_path_name() if m else None for m in o.get_materials()]])
        R["pits"][p] = out
except Exception:
    R["errors"].append(traceback.format_exc())
json.dump(R, open(ARGS["report"], "w"), indent=1)
