import unreal
OUT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinBoulevard/Model/ue_export/"
for p in ["/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_SingleStraight",
          "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_LongArc"]:
    t = unreal.AssetExportTask()
    t.object = unreal.load_asset(p)
    t.filename = OUT + p.rsplit("/", 1)[1] + ".fbx"
    t.automated = True
    t.prompt = False
    t.replace_identical = True
    t.exporter = unreal.StaticMeshExporterFBX()
    opts = unreal.FbxExportOption()
    opts.collision = False
    opts.level_of_detail = False
    t.options = opts
    print(p.rsplit("/", 1)[1], unreal.Exporter.run_asset_export_task(t))
