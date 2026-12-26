# no map: sizes of props for the Soviet yard, and what tints the Haussmann walls
import unreal
R = "/Game/RTS_Survival/"
mel = unreal.MaterialEditingLibrary
for p in ("Meshes/Civilian/Rails/SM_RTS_Railway_Track_01", "Meshes/Military/AmmoBoxes/SM_AmmoBoxCollection_1", "Meshes/Military/AmmoBoxes/SM_AmmoBoxCollection_2", "Meshes/Props/Ammo/AmmoCrate1",
          "Blueprints/Environment/Prypyat/Airfield/Meshes/SM_Prypyat_FuelDrums", "Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/FieldSupply/SM_BF_Barrel_3_Oil",
          "Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/FieldSupply/SM_BF_Jerrycan_Stack", "Meshes/Military/Barriers/SM_RTS_Barrier_BarbWire", "Meshes/Military/Barriers/SM_RTS_Barrier_BarbWire2",
          "Blueprints/Buildings/ShieldRail/Meshes/SM_ShieldRail_Sleeper_460_A", "Blueprints/Environment/Berlin/Furniture/Meshes/SM_BerlinFurn_30_BarrelAndCrates", "Blueprints/Environment/Berlin/Furniture/Meshes/SM_BerlinFurn_32_HandCart",
          "Blueprints/Environment/Paris/Haussmann/Meshes/SM_ParisHaus_F2_Facade12", "Blueprints/Environment/Paris/Haussmann/Meshes/SM_ParisHaus_Heap_S"):
    m = unreal.load_asset(R + p)
    if not m:
        unreal.log("PROBE no " + p); continue
    b = m.get_bounding_box()
    unreal.log("PROBE %s x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f tris %d lods %d mats %s" % (p.rsplit("/", 1)[1], b.min.x, b.max.x, b.min.y, b.max.y, b.min.z, b.max.z, m.get_num_triangles(0), m.get_num_lods(), [s.material_interface.get_path_name().split(".")[0] if s.material_interface else None for s in m.static_materials]))
seen = set()
for s in unreal.load_asset(R + "Blueprints/Environment/Paris/Haussmann/Meshes/SM_ParisHaus_F2_Facade12").static_materials:
    mi = s.material_interface
    if mi.get_name() in seen or not isinstance(mi, unreal.MaterialInstanceConstant):
        continue
    seen.add(mi.get_name())
    unreal.log("PROBE MI %s" % ((mi.get_name(), "<-", mi.get_editor_property("parent").get_name(), {str(n): round(mel.get_material_instance_scalar_parameter_value(mi, n), 3) for n in mel.get_scalar_parameter_names(mi)},
          {str(n): [round(c, 3) for c in mel.get_material_instance_vector_parameter_value(mi, n).to_tuple()] for n in mel.get_vector_parameter_names(mi)}),))
for d in ("Blueprints/Environment/DestructableEnvActor/Military",):
    unreal.log("PROBE BPs %s" % sorted(a.split("/")[-1].split(".")[0] for a in unreal.EditorAssetLibrary.list_assets(R + d, True) if "/BP_" in a)[:70])
