import unreal
out = []
unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/Skirmish/SK_Domruine")
try:
    import sys
    sys.path.append("D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import dom_map_build as D
    D.L()
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in sub.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight):
            c = a.get_component_by_class(unreal.DirectionalLightComponent)
            out.append("DIR %s rot %s fwd %s intensity %s atmo %s" % (a.get_actor_label(), a.get_actor_rotation(), a.get_actor_forward_vector(),
                       c.get_editor_property("intensity"), c.get_editor_property("atmosphere_sun_light")))
    for n in ("SM_Dom_Pew_A", "SM_Dom_Pew_B"):
        m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/" + n)
        b = m.get_bounding_box()
        out.append("MESH %s %s %s mats %s" % (n, b.min, b.max, [s.material_interface.get_path_name() if s.material_interface else None for s in m.static_materials]))
except Exception:
    import traceback
    out.append(traceback.format_exc())
open("D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/ambient/moon.txt", "w").write("\n".join(out))
