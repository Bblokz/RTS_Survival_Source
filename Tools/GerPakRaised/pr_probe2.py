import unreal, json
out = {}
for p in ["/Game/RTS_Survival/Meshes/Props/SandBags/LooseSandBags/SM_Ger_LooseSandBag_%d" % i for i in (1, 2, 3, 4, 5)] + \
         ["/Game/RTS_Survival/Meshes/Props/SandBags/SM_Sandbags_0", "/Game/RTS_Survival/Meshes/Props/SandBags/SM_Sandbags_1",
          "/Game/RTS_Survival/Meshes/Props/SandBags/SM_Sandbags_2", "/Game/Greek_island/Assets/Scaffolding/SM_Ladder_01"]:
    m = unreal.load_asset(p)
    if not m: out[p] = None; continue
    b = m.get_bounding_box()
    out[p.split("/")[-1]] = [[round(b.min.x), round(b.min.y), round(b.min.z)], [round(b.max.x), round(b.max.y), round(b.max.z)],
                            [s.material_interface.get_name() if s.material_interface else None for s in m.get_editor_property("static_materials")]]
bp = unreal.EditorAssetLibrary.load_blueprint_class("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Turrets/RTS_BP_EmbTurret_GerPit_Pak40")
cdo = unreal.get_default_object(bp)
for c in cdo.get_components_by_class(unreal.SkeletalMeshComponent):
    m = c.get_editor_property("skeletal_mesh_asset"); out["turret_" + c.get_name()] = m.get_path_name() if m else None
print("PR_PROBE2 " + json.dumps(out))
