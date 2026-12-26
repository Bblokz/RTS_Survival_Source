"""Reads the fog of war post process, the shared bird masters and the fog manager. Changes nothing."""
import unreal
MEL = unreal.MaterialEditingLibrary
SKIP = {"material", "function", "graph_node", "desc", "material_expression_editor_x", "material_expression_editor_y"}
def log(*a): unreal.log("PARLIV2 " + " ".join(str(x) for x in a))
def short(v): return v.get_path_name().split("/")[-1] if isinstance(v, unreal.Object) else str(v).replace("\n", " ")[:900]
def expressions(owner): return [e for e in unreal.ObjectIterator(unreal.MaterialExpression) if e.get_path_name().startswith(owner.get_path_name() + ":")]
PROPS = ("code", "parameter_name", "collection", "texture", "default_value", "r", "constant", "scene_texture_id", "material_function", "const_a", "const_b", "const_alpha", "input_name", "output_name", "sampler_type", "sampler_source", "coordinate_index", "mask", "transform_source_type", "transform_type", "blend_mode", "function_input_type", "min_default", "max_default")
def dump(o):
    log("#### ", o.get_path_name())
    for p in ("material_domain", "blendable_location", "blendable_priority", "blend_mode", "shading_model", "translucency_pass", "translucency_lighting_mode", "two_sided", "opacity_mask_clip_value"):
        try: log("  ", p, o.get_editor_property(p))
        except Exception: pass      # noqa: BLE001
    if isinstance(o, unreal.Material):
        for p in (unreal.MaterialProperty.MP_EMISSIVE_COLOR, unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_OPACITY, unreal.MaterialProperty.MP_OPACITY_MASK, unreal.MaterialProperty.MP_NORMAL, unreal.MaterialProperty.MP_ROUGHNESS, unreal.MaterialProperty.MP_SPECULAR, unreal.MaterialProperty.MP_METALLIC, unreal.MaterialProperty.MP_SUBSURFACE_COLOR):
            n = MEL.get_material_property_input_node(o, p)
            if n: log("   PIN", p, "<-", n.get_name(), MEL.get_material_property_input_node_output_name(o, p))
    for e in expressions(o):
        v = []
        for p in PROPS:
            try: v.append("%s=%s" % (p, short(e.get_editor_property(p))))
            except Exception: pass      # noqa: BLE001
        try: i = ["%s<-%s" % (a, b.get_name() if b else None) for a, b in zip(MEL.get_material_expression_input_names(e), MEL.get_inputs_for_material_expression(o, e))] if isinstance(o, unreal.Material) else MEL.get_material_expression_input_names(e)
        except Exception as x: i = str(x)[:80]      # noqa: BLE001
        log("  ", e.get_name().replace("MaterialExpression", ""), "|", "; ".join(v), "| IN", i)
F = "/Game/RTS_Survival/Blueprints/FowSystem/"
for p in (F + "Materials/PostProcess/MPP_FogOfWar_01", F + "Materials/Functions/MF_PP_FogOfWarCoords", "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/Materials/M_PAR_LIV2_BirdTextured_VAT", "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/Materials/M_PAR_LIV2_Bird_VAT"): dump(unreal.load_asset(p))
c = unreal.load_asset(F + "Materials/Collections/MPC_FogOfWar")
for k in ("scalar_parameters", "vector_parameters"): log("MPC", k, [(str(x.get_editor_property("parameter_name")), str(x.get_editor_property("default_value"))) for x in c.get_editor_property(k)])
d = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(F + "BP_FogOfWar_Manager"))
for p in ("active_rt", "passive_rt", "map_extent", "render_target_size", "ActiveRT", "PassiveRT", "MapExtent", "RenderTargetSize"):
    try: log("manager", p, d.get_editor_property(p))
    except Exception as x: log("manager", p, str(x)[:60])      # noqa: BLE001
for n in ("Pigeon", "Swift", "Stork"):
    m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/Materials/MI_PAR_LIV2_" + n); log("MI", n, "parent", m.get_editor_property("parent").get_name(), [(str(x.get_editor_property("parameter_info").get_editor_property("name")), x.get_editor_property("parameter_value")) for x in m.get_editor_property("scalar_parameter_values")])
