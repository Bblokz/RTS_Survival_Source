# no map: the sludge material of the Seine kit, and which of my instanced materials may be used on instances in a cooked game
import unreal
mel = unreal.MaterialEditingLibrary
P = "/Game/RTS_Survival/Blueprints/Environment/Paris/"
for p in ("Seine/Materials/MI_PSeine_Sludge",):
    mi = unreal.load_asset(P + p)
    print = unreal.log
    print("PROBE %s <- %s" % (mi.get_name(), mi.get_editor_property("parent").get_path_name()))
    print("PROBE scalars %s" % {str(n): round(mel.get_material_instance_scalar_parameter_value(mi, n), 3) for n in mel.get_scalar_parameter_names(mi)})
    print("PROBE vectors %s" % {str(n): [round(c, 3) for c in mel.get_material_instance_vector_parameter_value(mi, n).to_tuple()] for n in mel.get_vector_parameter_names(mi)})
    print("PROBE textures %s" % {str(n): mel.get_material_instance_texture_parameter_value(mi, n).get_name() for n in mel.get_texture_parameter_names(mi)})
    print("PROBE switches %s" % {str(n): mel.get_material_instance_static_switch_parameter_value(mi, n) for n in mel.get_static_switch_parameter_names(mi)})
for p in ("/Engine/BasicShapes/BasicShapeMaterial", P + "Haussmann/Materials/MI_ParisRuin_Rubble", P + "Haussmann/Materials/MI_ParisRuin_Wall", P + "Streets/Materials/MI_ParisStreets", "/Game/LowPolyForest/Materials/MI_Railway_Track_01",
          "/Game/LowPolyForest/Materials/MI_Gravel_01", "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Rubble_Foot"):
    unreal.log("PROBE usage %s %s" % (p, unreal.load_asset(p).get_base_material().get_editor_property("used_with_instanced_static_meshes")))
