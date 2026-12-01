import unreal
MEL = unreal.MaterialEditingLibrary
paths = ["/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Materials/M_BerlinFurniture",
 "/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Materials/MI_BerlinFurniture",
 "/Game/RTS_Survival/Blueprints/Environment/Berlin/ForgeStation/MI_FS_PaintedSteel",
 "/Game/RTS_Survival/Blueprints/Environment/Berlin/ForgeStation/MI_FS_Canvas",
 "/Game/RTS_Survival/Blueprints/Environment/Berlin/ForgeStation/MI_FS_BareSteel",
 "/Game/RTS_Survival/Blueprints/Environment/Landmarks/BrandenburgGate/MI_BG_Sandstone",
 "/Game/RTS_Survival/Blueprints/Environment/Landmarks/BrandenburgGate/M_BG_BronzePatina",
 "/Game/RTS_Survival/WorldCampaign/MapObjects/Missions/Landmarks/Moscow/MI_WL_Moscow_Gold",
 "/Game/RTS_Survival/Cinematics/Intro1976/Materials/MI_Intro_PinBrass",
 "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Materials/M_Rus_CamoNet",
 "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/FactoryMeshes/Materials/MI_SovietCamonet",
 "/Game/RTS_Survival/Meshes/Nature/Trees/DeadTrees/Materials/MI_Env_DeadTree_1",
 "/Game/RTS_Survival/Blueprints/Environment/GroundEnvActors/Desert/MI_RTS_DesertGround_Stones",
 "/Game/RTS_Survival/Blueprints/Environment/Berlin/DemeterPod/MI_DP_BerlinMud",
 "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Wall",
 "/Game/RTS_Survival/Blueprints/Environment/Berlin/ReichstagRuin/Banners/Materials/MI_ShieldBanner_Iron",
 "/Game/Bunkers/Materials/metal/MI_metal",
 "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/M_SovietBanner",
 "/Game/RTS_Survival/Meshes/Props/Barrels/M_MasterPropMaterial",
]
for p in paths:
    m = unreal.load_asset(p)
    if m is None:
        print("MISSING", p); continue
    out = [m.get_class().get_name()]
    try:
        base = m.get_base_material()
        out.append("base=" + base.get_name())
        out.append("blend=" + str(base.get_editor_property("blend_mode")))
        out.append("twosided=" + str(base.get_editor_property("two_sided")))
    except Exception as e:
        out.append(str(e))
    try:
        out.append("S" + str([str(n) for n in MEL.get_scalar_parameter_names(m)]))
        out.append("V" + str([str(n) for n in MEL.get_vector_parameter_names(m)]))
        out.append("T" + str([str(n) for n in MEL.get_texture_parameter_names(m)]))
    except Exception as e:
        out.append(str(e))
    if isinstance(m, unreal.MaterialInstance):
        out.append("vals " + str([(str(v.parameter_info.name), (round(v.parameter_value.r,2),round(v.parameter_value.g,2),round(v.parameter_value.b,2))) for v in m.get_editor_property("vector_parameter_values")]))
    print(p.rsplit("/",1)[1], " | ".join(out))
w = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Prypyat/DeadSpruces/Meshes/SM_PolesieDeadSpruce_04_WindFlag")
print("windflag slots", [(str(s.material_slot_name), s.material_interface.get_path_name() if s.material_interface else None) for s in w.static_materials])
