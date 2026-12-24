"""In-memory control for ku_trench_test.py: dress this map's trenches in another kit. NEVER save afterwards; reload the map."""
import unreal as u


def dress(kit):
    n = 0
    for a in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors():
        if isinstance(a, u.RTSFieldTrenchSpline):
            a.set_editor_property("kit", getattr(u.FieldTrenchKit, kit))
            n += 1
            if n == 1:
                print(a.get_editor_property("kit"), sorted({c.static_mesh.get_name() for c in a.get_components_by_class(u.StaticMeshComponent) if c.static_mesh})[:4])
    print("dressed", n, kit)


def restore():
    u.get_editor_subsystem(u.LevelEditorSubsystem).load_level("/Game/RTS_Survival/Maps/Skirmish/SK_Kursk")
