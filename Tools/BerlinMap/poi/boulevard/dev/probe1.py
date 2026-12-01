import unreal, json
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
print("world", w.get_name(), "actors", len(EAS.get_all_level_actors()))
land = [a for a in EAS.get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)]
print("land", [l.get_name() for l in land])
info = unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land[0])
print("grid", info, land[0].get_actor_transform())
tl = land[0].get_editor_property("target_layers")
print("layers", [str(k) for k in tl.keys()])
def mb(path):
    m = unreal.load_asset(path)
    if m is None: return path + " MISSING"
    if isinstance(m, unreal.StaticMesh):
        bb = m.get_bounding_box()
        mats = [ (str(s.material_slot_name), s.material_interface.get_path_name() if s.material_interface else None) for s in m.static_materials]
        return "%s bb (%.0f,%.0f,%.0f)-(%.0f,%.0f,%.0f) mats %s" % (m.get_name(), bb.min.x, bb.min.y, bb.min.z, bb.max.x, bb.max.y, bb.max.z, mats)
    return m.get_name() + " " + m.get_class().get_name()
for p in ["/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Mesh/SM_Sturmovic_Frame",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/SM_Rus_SovietBanner",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/SM_RusBannerHolder",
          "/Game/RTS_Survival/Blueprints/Environment/Prypyat/DeadSpruces/Meshes/SM_PolesieDeadSpruce_04_WindFlag",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetLong_Net",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetLong",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetBase",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNetDark",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Meshes/SM_DShKPit",
          "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_LongArc",
          "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_SingleStraight",
          "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_Composition_U_Position_Codex",
          "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_Composition_Rounded_Corner_Codex",
          "/Game/RTS_Survival/Blueprints/Environment/FrozenLake/BurntConvoy/Meshes/SM_FL_ConvoyC_Truck1",
          "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/GAZMM_72K/Meshes/SM_Hull_GAZMM72K",
          ]:
    print(mb(p))
# Gate materials
gate = [a for a in EAS.get_all_level_actors() if a.get_actor_label() == "POI_BrandenburgGateRuin"][0]
mats = set()
for c in gate.get_components_by_class(unreal.StaticMeshComponent):
    for m in c.get_materials():
        if m: mats.add(m.get_path_name())
print("gate mats", sorted(mats))
for lab in ["RUIN_B3_Facade4St_0103","RUIN_E6_HeapFin_B_0399","RUIN_E6_HeapFin_B_0415","RUIN_E7_HalfHouse_A_0501","RUIN_E7_HalfHouse_B_0523","RUIN_E7_HalfHouse_B_0543","POI_BrandenburgGateRuin","RT_PatrolRoute_Gate"]:
    a = [x for x in EAS.get_all_level_actors() if x.get_actor_label() == lab]
    if a:
        o, e = a[0].get_actor_bounds(False)
        print(lab, "bounds x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f" % (o.x-e.x, o.x+e.x, o.y-e.y, o.y+e.y, o.z-e.z, o.z+e.z))
nb = [x for x in EAS.get_all_level_actors() if x.get_class().get_name().startswith("RTS_BP_NavBlocker_CharOnly")][0]
print("navblocker", nb.get_class().get_path_name(), [c.get_class().get_name() + ":" + c.get_name() for c in nb.get_components_by_class(unreal.ActorComponent)])
o, e = nb.get_actor_bounds(False); print("nb extent", e, nb.get_actor_scale3d(), nb.get_attach_parent_actor(), nb.get_owner())
tree = [x for x in EAS.get_all_level_actors() if x.get_class().get_name() == "BP_Scorch_Dest_DeadTree_C"][0]
print("tree comps", [c.get_class().get_name() + ":" + c.get_name() for c in tree.get_components_by_class(unreal.ActorComponent)])
print("tree attached", [a.get_actor_label() for a in tree.get_attached_actors()])
