"""Makes or renews M_Velbert_InfantryRing, the quiet ring under the player's own soldiers. Run: bash mission/job.sh py:<this file>

It lies on the same decal as the game's own infantry rings (half size 64 cm) and has their shape, a little thinner than the red ring of enemies.
The light is its own (emissive) and the base colour is black, like the ring of a selected soldier: a pale base colour would turn orange under the
lamps of a lie, close to the red of enemies. Light 0.34 stands against 1.5 of the selected ring.
"""
import sys
import traceback

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content")
import ue                       # noqa: E402

FOLDER = ue.DATA + "InfantryRing"
NAME = "M_Velbert_InfantryRing"
PATH = FOLDER + "/" + NAME
mel = unreal.MaterialEditingLibrary

HLSL = """
// 0 in the middle of the decal, 1 at the middle of each edge.
float r = length(Place - 0.5) * 2.0;
// About two pixels wide at the usual zoom, and never lost when the camera is far away.
float width = clamp(CameraCm * WidthPerCameraCm, MinWidthCm, MaxWidthCm) / DecalHalfSizeCm;
float soft = width * 0.2;
float halo = width * HaloWidthFraction;
float inner = OuterRadius - width;
#define BAND(In, Out) (smoothstep((In) - soft, (In) + soft, r) - smoothstep((Out) - soft, (Out) + soft, r))
float ring = BAND(inner, OuterRadius);
float dark = BAND(inner - halo, OuterRadius + halo);
return float4(RingColor * (Light * ring), max(ring * RingOpacity, dark * HaloOpacity));
"""
SCALARS = (("DecalHalfSizeCm", 64.0), ("OuterRadius", 0.8), ("WidthPerCameraCm", 0.0024), ("MinWidthCm", 4.5), ("MaxWidthCm", 11.0),
           ("HaloWidthFraction", 0.45), ("HaloOpacity", 0.35), ("RingOpacity", 0.9), ("Light", 0.34))
GREY_WHITE = unreal.LinearColor(0.97, 0.98, 1.0, 1.0)


def main():
    if ue.EAL.does_asset_exist(PATH):
        material = unreal.load_asset(PATH)
        mel.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    if material is None:
        raise RuntimeError("could not make " + PATH)
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    def node(kind, x, y, **props):
        made = mel.create_material_expression(material, getattr(unreal, "MaterialExpression" + kind), x, y)
        for key, value in props.items():
            made.set_editor_property(key, value)
        return made

    def join(source, target, pin):
        if not mel.connect_material_expressions(source, "", target, pin):
            raise RuntimeError("not connected: %s" % pin)

    distance = node("Distance", -900, -500)
    join(node("CameraPositionWS", -1200, -550), distance, "A")
    join(node("WorldPosition", -1200, -400), distance, "B")
    sources = [("Place", node("TextureCoordinate", -900, -700)), ("CameraCm", distance)]
    sources += [(name, node("ScalarParameter", -900, -300 + 100 * at, parameter_name=name, default_value=value)) for at, (name, value) in enumerate(SCALARS)]
    # Three channels only: a vector parameter gives RGB on its first pin.
    sources.append(("RingColor", node("VectorParameter", -900, 700, parameter_name="RingColor", default_value=GREY_WHITE)))
    inputs = []
    for name, _ in sources:
        row = unreal.CustomInput()
        row.set_editor_property("input_name", name)
        inputs.append(row)
    ring = node("Custom", -400, 0, code=HLSL, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4, description="Quiet ring", inputs=inputs)
    names = [str(name) for name in mel.get_material_expression_input_names(ring)]
    for name, source in sources:
        if name not in names:
            raise RuntimeError("the custom node has no input %s: %s" % (name, names))
        join(source, ring, name)
    light = node("ComponentMask", -100, 0, r=True, g=True, b=True, a=False)
    cover = node("ComponentMask", -100, 200, r=False, g=False, b=False, a=True)
    join(ring, light, "")
    join(ring, cover, "")
    black = node("Constant", -100, -200, r=0.0)
    for source, slot in ((black, unreal.MaterialProperty.MP_BASE_COLOR), (light, unreal.MaterialProperty.MP_EMISSIVE_COLOR), (cover, unreal.MaterialProperty.MP_OPACITY)):
        if not mel.connect_material_property(source, "", slot):
            raise RuntimeError("not connected: %s" % slot)
    mel.layout_material_expressions(material)
    mel.recompile_material(material)
    ue.OWN.add(PATH)
    ue.save(PATH)
    ue.log("infantry ring: %d nodes, inputs %d" % (mel.get_num_material_expressions(material), len(sources)))


try:
    main()
except Exception:
    ue.problem(traceback.format_exc())
ue.finish("infantry ring")
