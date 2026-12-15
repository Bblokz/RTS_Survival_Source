"""Headless Unreal: imports veterancy camo textures and wires them into veterancy materials and DA_VeterancyCamo.

Reads every <ROOT>/out/<texture id>/spec.json listed in <ROOT>/apply_list.txt (one texture id per line):
{
  "texture": "/Game/.../SourceCamoTexture",          # the camo texture the vehicle materials use now
  "plain": "<png>",                                   # base only: every slot on these materials gets this
  "marked": [{"name": "VetMarked", "png": "<png>", "meshes": ["/Game/.../SM_Hull", ...]}]   # optional
}
For each camo material of the texture (work_table.json) it makes <Material>_VetPlain and <Material>_<marked name>:
material instances get the texture parameter that held the source texture set to the new texture; standalone
materials are duplicated with their texture nodes repointed. DA_VeterancyCamo gets one entry per camo material.
Writes <ROOT>/apply_report.json.
"""
import json
import os
import unreal

ROOT = "C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/"
FOLDER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo"
DATA_ASSET = FOLDER + "/DA_VeterancyCamo"
WORK = json.load(open(ROOT + "work_table.json"))
SOURCES = json.load(open(ROOT + "sources.json"))
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
report = {"textures": {}, "errors": []}
PROPERTIES = [getattr(unreal.MaterialProperty, n) for n in (
    "MP_BASE_COLOR", "MP_EMISSIVE_COLOR", "MP_ROUGHNESS", "MP_METALLIC", "MP_SPECULAR", "MP_NORMAL", "MP_OPACITY",
    "MP_OPACITY_MASK", "MP_AMBIENT_OCCLUSION", "MP_WORLD_POSITION_OFFSET") if hasattr(unreal.MaterialProperty, n)]


def package(path):
    return path.split(".")[0]


def import_texture(png, folder, name, source):
    task = unreal.AssetImportTask()
    task.filename = png
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    texture = unreal.load_asset(folder + "/" + name)
    for prop in ("srgb", "compression_settings", "lod_group", "mip_gen_settings", "never_stream", "filter",
                 "address_x", "address_y", "max_texture_size"):
        try:
            texture.set_editor_property(prop, source.get_editor_property(prop))
        except Exception:
            pass
    eal.save_loaded_asset(texture)
    return texture


def texture_parameters_holding(instance, source_path):
    """Names of texture parameters whose current value (own or inherited) is the source texture."""
    names = set()
    current = instance
    while isinstance(current, unreal.MaterialInstance):
        for value in current.get_editor_property("texture_parameter_values"):
            if value.parameter_value and package(value.parameter_value.get_path_name()) == source_path:
                names.add(str(value.parameter_info.name))
        current = current.get_editor_property("parent")
    if current:
        for name in mel.get_texture_parameter_names(current):
            default = mel.get_material_default_texture_parameter_value(current, name)
            if default and package(default.get_path_name()) == source_path:
                names.add(str(name))
    # A child may override a parameter away from the source: keep only names whose effective value is the source.
    return [n for n in names if package(mel.get_material_instance_texture_parameter_value(instance, n).get_path_name())
            == source_path]


def texture_nodes(material):
    seen, stack, found = set(), [], []
    for prop in PROPERTIES:
        node = mel.get_material_property_input_node(material, prop)
        if node:
            stack.append(node)
    while stack:
        node = stack.pop()
        key = node.get_path_name()
        if key in seen:
            continue
        seen.add(key)
        if isinstance(node, unreal.MaterialExpressionTextureBase):
            found.append(node)
        for child in mel.get_inputs_for_material_expression(material, node) or []:
            if child:
                stack.append(child)
    # Named reroutes hide nodes from the walk above: also find texture nodes by their object names.
    base = material.get_path_name()
    for kind in ("TextureSample", "TextureSampleParameter2D", "TextureObject", "TextureObjectParameter"):
        for index in range(300):
            node = unreal.find_object(None, "%s:MaterialExpression%s_%d" % (base, kind, index))
            if node and node.get_path_name() not in seen:
                seen.add(node.get_path_name())
                found.append(node)
    return found


PARENT_COPIES = {}   # (material path, suffix) -> veterancy copy made in this run


def first_material_parent(instance):
    current = instance
    while isinstance(current, unreal.MaterialInstance):
        current = current.get_editor_property("parent")
    return current


# The veterancy camo's red, sRGB (0.50, 0.075, 0.055), in linear: MF_TeamColor_CamoSwap recolours it to the owner.
TEAM_KEY = {"TC_KeyColor": unreal.LinearColor(0.2140, 0.0070, 0.0044, 1.0), "TC_KeyColor2": unreal.LinearColor(0, 0, 0, 0)}
TEAM_KEY_SCALARS = {"TC_KeyMin": 0.08, "TC_KeyMax": 0.15, "TC_Strength": 0.95}


def set_team_key(copy, key2=None):
    """Keys team colour on the veterancy red. Instances get overrides; standalone copies get their parameter node
    defaults edited (found by object name, since named reroutes hide them from graph walks). Returns what was set."""
    done = []
    values_v = dict(TEAM_KEY)
    if key2:
        # Optional second key (spec "team_key2": [r, g, b] linear) for a source red that differs from the kit red.
        values_v["TC_KeyColor2"] = unreal.LinearColor(key2[0], key2[1], key2[2], 1.0)
    if isinstance(copy, unreal.MaterialInstanceConstant):
        names_v = [str(n) for n in mel.get_vector_parameter_names(copy)]
        names_s = [str(n) for n in mel.get_scalar_parameter_names(copy)]
        for name, value in values_v.items():
            if name in names_v:
                mel.set_material_instance_vector_parameter_value(copy, name, value)
                done.append(name)
        for name, value in TEAM_KEY_SCALARS.items():
            if name in names_s:
                mel.set_material_instance_scalar_parameter_value(copy, name, value)
                done.append(name)
        mel.update_material_instance(copy)
        return done
    base = copy.get_path_name()
    for kind, values in (("VectorParameter", values_v), ("ScalarParameter", TEAM_KEY_SCALARS)):
        for index in range(200):
            node = unreal.find_object(None, "%s:MaterialExpression%s_%d" % (base, kind, index))
            if not node:
                continue
            name = str(node.get_editor_property("parameter_name"))
            if name in values:
                node.set_editor_property("default_value", values[name])
                done.append(name)
    if done:
        mel.recompile_material(copy)
    return done


def make_variant(material, source_path, new_texture, folder, suffix, team_key=True, key2=None):
    # One copy per (material, suffix) per run: a parent copy may already serve another instance's copy.
    cache_key = (material.get_path_name(), suffix)
    if cache_key in PARENT_COPIES:
        return PARENT_COPIES[cache_key]
    name = material.get_name() + "_" + suffix
    target = folder + "/" + name
    if eal.does_asset_exist(target):
        eal.delete_asset(target)
    copy = tools.duplicate_asset(name, folder, material)
    if isinstance(copy, unreal.MaterialInstanceConstant):
        params = texture_parameters_holding(material, source_path)
        if params:
            for param in params:
                mel.set_material_instance_texture_parameter_value(copy, param, new_texture)
        else:
            # The camo is a fixed texture in the parent material: parent the copy to a veterancy copy of that material.
            parent = first_material_parent(material)
            if not parent:
                raise RuntimeError("no texture parameter holds the camo on " + material.get_path_name())
            parent_copy = make_variant(parent, source_path, new_texture, folder, suffix, team_key, key2)
            mel.set_material_instance_parent(copy, parent_copy)
        # MM_Ger_PostApoTank blends a separate camo texture over the diffuse (Tiger E); the veterancy paint replaces it.
        if "CamoAlphaStrenght" in [str(n) for n in mel.get_scalar_parameter_names(copy)]:
            mel.set_material_instance_scalar_parameter_value(copy, "CamoAlphaStrenght", 0.0)
        mel.update_material_instance(copy)
    else:
        nodes = [n for n in texture_nodes(copy) if n.get_editor_property("texture")
                 and package(n.get_editor_property("texture").get_path_name()) == source_path]
        if not nodes:
            raise RuntimeError("no texture node samples the camo on " + material.get_path_name())
        for node in nodes:
            node.set_editor_property("texture", new_texture)
        mel.recompile_material(copy)
    keyed = set_team_key(copy, key2) if team_key else ["kept source key"]
    if team_key and "TC_KeyColor" not in keyed:
        report["errors"].append("no team colour key on %s (set: %s)" % (copy.get_path_name(), keyed))
    report.setdefault("team_key", {})[copy.get_path_name()] = keyed
    eal.save_loaded_asset(copy)
    PARENT_COPIES[cache_key] = copy
    return copy


def load_data_asset():
    asset = unreal.load_asset(DATA_ASSET)
    if asset:
        return asset
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.VeterancyCamoData)
    return tools.create_asset("DA_VeterancyCamo", FOLDER, unreal.VeterancyCamoData, factory)


def apply(texture_id):
    spec = json.load(open(ROOT + "out/" + texture_id + "/spec.json"))
    source_path = package(spec["texture"])
    source = unreal.load_asset(source_path)
    folder = FOLDER + "/" + texture_id
    entry = {"materials": {}}
    plain_texture = import_texture(spec["plain"], folder, "T_" + texture_id + "_VetPlain", source)
    marked = []
    for mark in spec.get("marked", []):
        texture = import_texture(mark["png"], folder, "T_" + texture_id + "_" + mark["name"], source)
        marked.append((mark, texture))
    swaps = []
    # "team_key": false keeps the source material's key (E-50 / E-75 keep their own black-red camo).
    team_key = spec.get("team_key", True)
    key2 = spec.get("team_key2")
    for material_path in WORK[source_path]["materials"]:
        material = unreal.load_asset(material_path)
        plain = make_variant(material, source_path, plain_texture, folder, "VetPlain", team_key, key2)
        per_mesh = {}
        for mark, texture in marked:
            variant = make_variant(material, source_path, texture, folder, mark["name"], team_key, key2)
            for mesh_path in mark["meshes"]:
                per_mesh[unreal.load_asset(mesh_path)] = variant
        # Hand-made marked materials from other work (spec "extra_marked": {camo material: {mesh: material}}),
        # e.g. the Flak 88 team weapon on the Brummbaer camo; kept on every re-import.
        for mesh_path, extra_path in spec.get("extra_marked", {}).get(package(material_path), {}).items():
            extra = unreal.load_asset(extra_path)
            if extra:
                per_mesh[unreal.load_asset(mesh_path)] = extra
            else:
                report["errors"].append("extra_marked material missing: " + extra_path)
        swap = unreal.VeterancyCamoSwap()
        swap.set_editor_property("camo_material", material)
        swap.set_editor_property("plain_veterancy_material", plain)
        swap.set_editor_property("marked_material_per_mesh", per_mesh)
        swaps.append(swap)
        entry["materials"][material_path] = {"plain": plain.get_path_name(), "marked_meshes": len(per_mesh)}
    return swaps, entry


ids = [l.strip() for l in open(ROOT + "apply_list.txt") if l.strip() and not l.startswith("#")]
data_asset = load_data_asset()
all_swaps = list(data_asset.get_editor_property("m_swaps"))
for texture_id in ids:
    try:
        swaps, entry = apply(texture_id)
        replaced = {s.get_editor_property("camo_material").get_path_name() for s in swaps}
        all_swaps = [s for s in all_swaps if not s.get_editor_property("camo_material")
                     or s.get_editor_property("camo_material").get_path_name() not in replaced] + swaps
        report["textures"][texture_id] = entry
    except Exception as error:
        report["errors"].append("%s: %s" % (texture_id, error))
data_asset.set_editor_property("m_swaps", all_swaps)
eal.save_loaded_asset(data_asset)
report["data_asset_entries"] = len(all_swaps)
json.dump(report, open(ROOT + "apply_report.json", "w"), indent=1)
