import unreal
OUT = r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/GlassBorder/probe_graph_out.txt"
lines = []
def log(s): lines.append(str(s))
MEL = unreal.MaterialEditingLibrary
ar = unreal.AssetRegistryHelpers.get_asset_registry()
paths = [
 "/Game/RTS_Survival/Blueprints/GameUI/MiniMap/M_UI_MiniMapGlass",
 "/Game/RTS_Survival/Blueprints/GameUI/ResourceUI/Materials/M_UI_GlassResourceIcon",
 "/Game/RTS_Survival/Textures/GameUI/Skins/_Shared/M_UI_GlassPane",
 "/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Style/M_InfoTakeover_GlassOverArt",
]
# find TKO glass
f = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath("/Script/Engine","Material")], package_paths=["/Game/RTS_Survival"], recursive_paths=True)
for a in ar.get_assets(f):
    n = str(a.asset_name)
    if "Glass" in n:
        log("GLASSMAT %s" % a.package_name)
        if str(a.package_name) not in paths: paths.append(str(a.package_name))
def desc(e):
    cls = e.get_class().get_name()
    s = cls
    for p in ["parameter_name","r","const_a","const_b","default_value","mask_r"]:
        try:
            v = e.get_editor_property(p)
            s += " %s=%s" % (p, v)
            break
        except: pass
    return s
def walk(m, e, depth, seen):
    if e is None: return
    key = e.get_name()
    log("  " * depth + "- %s [%s]" % (desc(e), key) + (" (seen)" if key in seen else ""))
    if key in seen: return
    seen.add(key)
    cls = e.get_class().get_name()
    if cls == "MaterialExpressionCustom":
        ins = e.get_editor_property("inputs")
        log("  "*depth + "  inputs=" + ", ".join(str(i.get_editor_property("input_name")) for i in ins) + " out=%s" % e.get_editor_property("output_type"))
        log("  "*depth + "  CODE<<<\n" + e.get_editor_property("code") + "\n>>>")
    if cls == "MaterialExpressionMaterialFunctionCall":
        try: log("  "*depth + "  func=%s" % e.get_editor_property("material_function").get_path_name())
        except: pass
    if "Texture" in cls:
        try: log("  "*depth + "  tex=%s" % e.get_editor_property("texture").get_path_name())
        except: pass
    try:
        ins = MEL.get_inputs_for_material_expression(m, e)
    except Exception as ex:
        ins = []
    for i in ins:
        walk(m, i, depth+1, seen)
for p in paths:
    m = unreal.load_asset(p)
    log("=================== %s" % p)
    if m is None: continue
    if isinstance(m, unreal.Material):
        log(" domain=%s blend=%s" % (m.get_editor_property("material_domain"), m.get_editor_property("blend_mode")))
        try:
            for n in MEL.get_scalar_parameter_names(m): log("  S %s = %s" % (n, MEL.get_material_default_scalar_parameter_value(m, n)))
            for n in MEL.get_vector_parameter_names(m): log("  V %s = %s" % (n, MEL.get_material_default_vector_parameter_value(m, n)))
            for n in MEL.get_texture_parameter_names(m): log("  T %s = %s" % (n, MEL.get_material_default_texture_parameter_value(m, n).get_path_name()))
        except Exception as ex: log("perr %s" % ex)
        seen = set()
        for prop in [unreal.MaterialProperty.MP_EMISSIVE_COLOR, unreal.MaterialProperty.MP_OPACITY, unreal.MaterialProperty.MP_OPACITY_MASK, unreal.MaterialProperty.MP_BASE_COLOR]:
            n = MEL.get_material_property_input_node(m, prop)
            log(" OUT %s" % prop)
            walk(m, n, 1, seen)
open(OUT, "w", encoding="utf-8").write("\n".join(lines))
