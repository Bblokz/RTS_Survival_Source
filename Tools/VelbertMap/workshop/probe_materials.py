"""Read only: parameters and textures of the vehicle and net materials -> V:/RR_Velbert/workshop/probe/materials.json"""
import json

import unreal

MEL = unreal.MaterialEditingLibrary
HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop/Vehicles/SM_VEL_Still_"
MESHES = [HOME + n for n in ("PantherG", "TigerH1", "TigerII", "PanzerIV", "JagdPanther", "OpelSupply")] + [
    "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetBase",
    "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Meshes/H1/SM_Tiger1_H_Hull", "/Game/Hangar/Meshes/SM_TrainBoxCarRad"]
out = {}
for path in MESHES:
    mesh = unreal.load_asset(path)
    for s in mesh.static_materials:
        m = s.material_interface
        if m is None or m.get_path_name() in out:
            continue
        chain, p = [], m
        while isinstance(p, unreal.MaterialInstance):
            p = p.get_editor_property("parent")
            chain.append(p.get_path_name().split(".")[0])
        inst = isinstance(m, unreal.MaterialInstanceConstant)
        d = dict(mesh=mesh.get_name(), parents=chain)
        d["scalar"] = {str(n): (MEL.get_material_instance_scalar_parameter_value(m, n) if inst else MEL.get_material_default_scalar_parameter_value(m, n)) for n in MEL.get_scalar_parameter_names(m)}
        d["vector"] = {}
        for n in MEL.get_vector_parameter_names(m):
            c = MEL.get_material_instance_vector_parameter_value(m, n) if inst else MEL.get_material_default_vector_parameter_value(m, n)
            d["vector"][str(n)] = [round(v, 3) for v in (c.r, c.g, c.b, c.a)]
        d["texture"] = {}
        for n in MEL.get_texture_parameter_names(m):
            t = MEL.get_material_instance_texture_parameter_value(m, n) if inst else MEL.get_material_default_texture_parameter_value(m, n)
            d["texture"][str(n)] = t.get_path_name().split(".")[0] if t else None
        d["used"] = [t.get_path_name().split(".")[0] for t in MEL.get_used_textures(p if chain else m)] if hasattr(MEL, "get_used_textures") else []
        out[m.get_path_name()] = d
json.dump(out, open("V:/RR_Velbert/workshop/probe/materials.json", "w"), indent=1)
unreal.log("WSP RESULT %d materials" % len(out))
