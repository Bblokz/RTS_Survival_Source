import unreal
OUT = r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/GlassBorder/probe_glass_out.txt"
lines = []
def log(s): lines.append(str(s))
MEL = unreal.MaterialEditingLibrary
paths = [
 "/Game/RTS_Survival/Blueprints/GameUI/MiniMap/M_UI_MiniMapGlass",
 "/Game/RTS_Survival/Blueprints/GameUI/ResourceUI/Materials/M_UI_GlassResourceIcon",
 "/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Style/M_InfoTakeover_GlassOverArt",
 "/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Style/_StyleOptions/M_TKO_GlassOverArt",
 "/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Style/_StyleOptions2/M_TKO2_GlassOverArt",
]
ar = unreal.AssetRegistryHelpers.get_asset_registry()
def dump_mat(p):
    m = unreal.load_asset(p)
    log("=== %s : %s" % (p, m))
    if m is None: return
    for prop in ["material_domain","blend_mode","shading_model"]:
        try: log("  %s=%s" % (prop, m.get_editor_property(prop)))
        except Exception as e: log("  %s ERR %s" % (prop,e))
    try:
        for n in MEL.get_scalar_parameter_names(m): log("  S %s = %s" % (n, MEL.get_material_default_scalar_parameter_value(m, n)))
        for n in MEL.get_vector_parameter_names(m): log("  V %s = %s" % (n, MEL.get_material_default_vector_parameter_value(m, n)))
        for n in MEL.get_texture_parameter_names(m): log("  T %s = %s" % (n, MEL.get_material_default_texture_parameter_value(m, n)))
    except Exception as e: log(" param err %s" % e)
    # expressions
    try:
        exprs = m.get_editor_property("expression_collection").get_editor_property("expressions")
    except Exception as e:
        exprs = []
        log(" exprs err %s" % e)
    log("  num exprs %d" % len(exprs))
    for e in exprs:
        cls = e.get_class().get_name()
        info = cls
        try: info += " name=%s" % e.get_editor_property("parameter_name")
        except: pass
        try: info += " pos=(%d,%d)" % (e.get_editor_property("material_expression_editor_x"), e.get_editor_property("material_expression_editor_y"))
        except: pass
        log("   - " + info)
        if cls == "MaterialExpressionCustom":
            try:
                log("     desc=%s out=%s" % (e.get_editor_property("description"), e.get_editor_property("output_type")))
                ins = e.get_editor_property("inputs")
                log("     inputs=" + ", ".join(str(i.get_editor_property("input_name")) for i in ins))
                try:
                    ao = e.get_editor_property("additional_outputs")
                    log("     addouts=" + ", ".join("%s:%s"%(o.get_editor_property("output_name"),o.get_editor_property("output_type")) for o in ao))
                except Exception as ex: pass
                log("     CODE<<<\n" + e.get_editor_property("code") + "\n>>>")
            except Exception as ex: log("     custom err %s" % ex)
        if cls == "MaterialExpressionMaterialFunctionCall":
            try: log("     func=%s" % e.get_editor_property("material_function"))
            except: pass
        if cls in ("MaterialExpressionTextureSample","MaterialExpressionTextureSampleParameter2D","MaterialExpressionTextureObjectParameter","MaterialExpressionTextureObject"):
            try: log("     tex=%s" % e.get_editor_property("texture").get_path_name())
            except: pass
    # final inputs
    for prop in [unreal.MaterialProperty.MP_EMISSIVE_COLOR, unreal.MaterialProperty.MP_OPACITY, unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_OPACITY_MASK]:
        try:
            n = MEL.get_material_property_input_node(m, prop)
            log("  OUT %s <- %s" % (prop, n.get_class().get_name() if n else None))
        except Exception as e: log("  OUT err %s" % e)
for p in paths:
    try: dump_mat(p)
    except Exception as e: log("FAIL %s %s" % (p, e))
# instances in folders
for folder in ["/Game/RTS_Survival/Blueprints/GameUI/ResourceUI/Materials","/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/Style","/Game/RTS_Survival/Blueprints/GameUI/MiniMap","/Game/RTS_Survival/Textures/GameUI/Skins/_Shared/GlassButtons"]:
    assets = ar.get_assets_by_path(folder, recursive=True)
    log("### folder %s" % folder)
    for a in assets:
        log("   %s %s" % (a.asset_class_path.asset_name, a.package_name))
        if str(a.asset_class_path.asset_name) == "MaterialInstanceConstant" and "Glass" in str(a.asset_name):
            mi = unreal.load_asset(str(a.package_name))
            try:
                log("      parent=%s" % mi.get_editor_property("parent").get_path_name())
                for sp in mi.get_editor_property("scalar_parameter_values"):
                    log("      S %s=%s" % (sp.get_editor_property("parameter_info").get_editor_property("name"), sp.get_editor_property("parameter_value")))
                for vp in mi.get_editor_property("vector_parameter_values"):
                    log("      V %s=%s" % (vp.get_editor_property("parameter_info").get_editor_property("name"), vp.get_editor_property("parameter_value")))
                for tp in mi.get_editor_property("texture_parameter_values"):
                    tv = tp.get_editor_property("parameter_value")
                    log("      T %s=%s" % (tp.get_editor_property("parameter_info").get_editor_property("name"), tv.get_path_name() if tv else None))
            except Exception as e: log("      mi err %s" % e)
open(OUT, "w", encoding="utf-8").write("\n".join(lines))
