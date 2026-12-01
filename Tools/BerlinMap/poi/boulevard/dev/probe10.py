import unreal, collections, sys, importlib
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard")
import boulevard_layout as L; importlib.reload(L)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
MEL = unreal.MaterialEditingLibrary
for p in ["/Game/RTS_Survival/Blueprints/Environment/Landmarks/BrandenburgGate/MI_BG_Sandstone",
          "/Game/RTS_Survival/Blueprints/Environment/Landmarks/BrandenburgGate/M_BG_BronzePatina",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/ReichstagRuin/Banners/Materials/MI_ShieldBanner_Iron",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/ForgeStation/MI_FS_Canvas",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/ForgeStation/MI_FS_PaintedSteel",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/DemeterPod/MI_DP_BerlinMud",
          "/Game/RTS_Survival/Meshes/Nature/Trees/DeadTrees/Materials/MI_Env_DeadTree_1",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/FactoryMeshes/Materials/MI_SovietCamonet"]:
    m = unreal.load_asset(p)
    if m is None:
        print("MISSING", p); continue
    out = [m.get_class().get_name()]
    out.append("S" + str([str(n) for n in MEL.get_scalar_parameter_names(m)]))
    out.append("V" + str([str(n) for n in MEL.get_vector_parameter_names(m)]))
    if isinstance(m, unreal.MaterialInstance):
        out.append("vals " + str([(str(v.parameter_info.name), (round(v.parameter_value.r, 2), round(v.parameter_value.g, 2), round(v.parameter_value.b, 2))) for v in m.get_editor_property("vector_parameter_values")]))
    print(p.rsplit("/", 1)[1], " | ".join(out))
# Il-2 atlas + sandbag materials
for name in ["M_SturmovicAtlas", "MI_Rus_SandBag_01"]:
    r = unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_package_name  # noqa
ar = unreal.AssetRegistryHelpers.get_asset_registry()
flt = unreal.ARFilter(package_paths=["/Game/RTS_Survival"], recursive_paths=True, class_paths=[])
for want in ["M_SturmovicAtlas", "MI_Rus_SandBag_01", "M_RusSandBags_001"]:
    hits = [str(a.package_name) for a in ar.get_assets_by_path("/Game/RTS_Survival", True) if str(a.asset_name) == want]
    print(want, hits[:3])
sm = unreal.load_asset("/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Mesh/SM_Sturmovic_Frame")
print("sturmovic mats", [m.get_path_name() if m else None for m in [s.material_interface for s in sm.static_materials]])
sb = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_SingleStraight")
print("sandbag mats", [s.material_interface.get_path_name() if s.material_interface else None for s in sb.static_materials] if sb else "missing")
# ISM owners with instances in the corridor
acts = EAS.get_all_level_actors()
own = collections.Counter()
for a in acts:
    if isinstance(a, unreal.LandscapeProxy):
        continue
    for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        n = 0
        for i in range(c.get_instance_count()):
            t = c.get_instance_transform(i, True).translation
            if L.corridor((t.x, t.y)) and not L.in_keepout((t.x, t.y)):
                n += 1
        if n:
            own[(a.get_actor_label()[:28], a.get_class().get_name(), c.get_class().get_name(), c.static_mesh.get_name() if c.static_mesh else None)] += n
for k, v in sorted(own.items()):
    print("ISM", v, k)
# nav blockers: parents
par = collections.Counter()
for a in acts:
    if a.get_class().get_name().startswith("RTS_BP_NavBlocker"):
        l = a.get_actor_location()
        p = a.get_attach_parent_actor()
        inside = L.corridor((l.x, l.y))
        par[(a.get_class().get_name(), p.get_class().get_name() if p else None, inside)] += 1
for k, v in sorted(par.items(), key=str):
    print("NB", v, k)
