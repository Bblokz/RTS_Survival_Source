"""Read-only: parameter values of the Berlin landscape and skirt instances, and the asset lists of kits used by Paris."""
import json
import unreal
mel = unreal.MaterialEditingLibrary
out = {}
for p in ("/Game/RTS_Survival/Materials/ground/Landscape/Berlin/MI_RTS_Landscape_Berlin_Film",
          "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/MI_Berlin_HorizonSkirt_Film"):
    mi = unreal.load_asset(p)
    d = {"parent": mi.get_editor_property("parent").get_path_name()}
    d["scalars"] = {str(n): round(mel.get_material_instance_scalar_parameter_value(mi, n), 4) for n in mel.get_scalar_parameter_names(mi)}
    d["vectors"] = {str(n): [round(c, 4) for c in mel.get_material_instance_vector_parameter_value(mi, n).to_tuple()] for n in mel.get_vector_parameter_names(mi)}
    d["switches"] = {str(n): mel.get_material_instance_static_switch_parameter_value(mi, n) for n in mel.get_static_switch_parameter_names(mi)}
    d["textures"] = [str(n) for n in mel.get_texture_parameter_names(mi)]
    out[p] = d
for folder in ("Environment/Berlin/Atmosphere", "Environment/Berlin/Roads", "Environment/Berlin/RubbleDecals", "Environment/Berlin/FieldCraters",
               "Environment/Berlin/Boulevard", "Environment/Berlin/ScavengeCars", "Environment/Berlin/ScavengeWrecks", "Environment/Berlin/Furniture",
               "Environment/Berlin/Ambient", "Environment/Berlin/RuinKit", "Environment/Berlin/GardenWalls", "Environment/DestructableEnvActor"):
    out[folder] = [str(a).split(".")[-1] for a in unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival/Blueprints/" + folder, True)]
json.dump(out, open("D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/logs/probe_params.json", "w"), indent=1)
unreal.log_warning("PARIS_ params done")
