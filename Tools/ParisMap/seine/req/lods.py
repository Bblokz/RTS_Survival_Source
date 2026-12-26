for n in ("BirHakeim_Structure", "Concorde_Structure", "BirHakeim_Viaduct"):
    m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/Meshes/SM_PSeine_" + n)
    print(n, [m.get_num_triangles(i) for i in range(m.get_num_lods())], unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_lod_screen_sizes(m))
