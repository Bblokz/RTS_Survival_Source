"""One-off, 2026-12-23, owner's OK: M_DystopianAtlas (SturmKommando, LightBringer, their corpses, the MP46) read Metallic from
green and Ambient Occlusion from blue of T_DystopianAtlas_RAOM, which rendered it nearly black. Green is the occlusion and blue
the metal. Safe to run again."""
import os
import unreal

MEL, MP = unreal.MaterialEditingLibrary, unreal.MaterialProperty
PATH = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/Dystopian/DysAtlas/M_DystopianAtlas"
FILE = "D:/UE5Projects/RTS_Survival/Content" + PATH[5:] + ".uasset"
material = unreal.load_asset(PATH)
sample = MEL.get_material_property_input_node(material, MP.MP_METALLIC)
ok = sample.get_editor_property("texture").get_name() == "T_DystopianAtlas_RAOM"
ok = ok and MEL.connect_material_property(sample, "B", MP.MP_METALLIC) and MEL.connect_material_property(sample, "G", MP.MP_AMBIENT_OCCLUSION)
if ok:
    MEL.recompile_material(material)
    before = os.path.getmtime(FILE)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False) and os.path.getmtime(FILE) > before
pins = {n: str(MEL.get_material_property_input_node_output_name(material, p)) for n, p in (
    ("metallic", MP.MP_METALLIC), ("occlusion", MP.MP_AMBIENT_OCCLUSION), ("roughness", MP.MP_ROUGHNESS))}
unreal.log("ITB saved=%s %s base=%s" % (ok, pins, MEL.get_material_property_input_node(material, MP.MP_BASE_COLOR).get_class().get_name()))
