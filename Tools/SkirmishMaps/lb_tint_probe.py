"""Tint probes on a map-local child MI of DesertPaintable, applied to the bench swatch (never saved except the MI)."""
import unreal
import lb_shader_bench as b

DATA = "/Game/RTS_Survival/Maps/Skirmish/SK_Leitungsbruch/"
MI = DATA + "MI_LB_Landscape_DesertPaintable"
PARENT = "/Game/RTS_Survival/Materials/ground/Landscape/DesertPaintable/MI_RTS_Landscape_DesertPaintable"
mel = unreal.MaterialEditingLibrary


def get_mi():
    mi = unreal.load_asset(MI)
    if mi is None:
        unreal.EditorAssetLibrary.make_directory(DATA[:-1])
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mi = tools.create_asset("MI_LB_Landscape_DesertPaintable", DATA[:-1], unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, unreal.load_asset(PARENT))
    return mi


def apply(params):
    mi = get_mi()
    for k, v in params.items():
        if isinstance(v, (tuple, list)):
            mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
        else:
            mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    mel.update_material_instance(mi)
    for a in b.sub().get_all_level_actors():
        if a.get_actor_label() == b.LABEL + "DesertPaintable":
            a.set_editor_property("landscape_material", mi)
    return mi


def shoot(tag):
    m = b.manifest()["DesertPaintable"]
    import math
    out = []
    for li, layer in enumerate(m["layers"][:6]):
        tx, ty = (li + 0.5) * m["size_x"] / len(m["layers"]), m["size_y"] * 0.62
        eye = (tx, ty - 3200.0 * math.cos(math.radians(55)), b.Z + 3200.0 * math.sin(math.radians(55)))
        out.append(b._capture("%s_%02d_%s" % (tag, li, layer), eye, unreal.Rotator(0.0, -55.0, 90.0), (480, 270), 0.0))
    return out
