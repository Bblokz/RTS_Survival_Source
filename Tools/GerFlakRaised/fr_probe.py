import unreal
G = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
for p in (G + "Meshes/SM_GerPit_Flak", G + "Meshes/SM_GerPit_Flak_TrenchNeck_Rear",
          "/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Meshes/SM_FieldTrench_Straight_500_A",
          "/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Meshes/SM_FieldTrench_End"):
    m = unreal.load_asset(p)
    if m is None:
        unreal.log("FR_PROBE missing " + p); continue
    b = m.get_bounding_box()
    unreal.log("FR_PROBE %s min=(%.0f,%.0f,%.0f) max=(%.0f,%.0f,%.0f) slots=%s" % (p.split("/")[-1], b.min.x, b.min.y, b.min.z,
               b.max.x, b.max.y, b.max.z, [s.material_slot_name for s in m.static_materials]))
    for n in ("TrenchPort_Rear", "Port_A", "Port_B", "Port_0", "Port_1"):
        s = m.find_socket(n)
        if s:
            l = s.get_editor_property("relative_location"); r = s.get_editor_property("relative_rotation")
            unreal.log("FR_PROBE   socket %s (%.1f,%.1f,%.1f) yaw %.0f" % (n, l.x, l.y, l.z, r.yaw))
bp = G + "Ger_BXP_GerPit_Flak37"
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
for h in sds.k2_gather_subobject_data_for_blueprint(unreal.load_asset(bp)):
    o = lib.get_object(lib.get_data(h))
    if isinstance(o, unreal.SceneComponent):
        l = o.get_editor_property("relative_location")
        extra = o.get_editor_property("child_actor_class").get_name() if isinstance(o, unreal.ChildActorComponent) and o.get_editor_property("child_actor_class") else ""
        unreal.log("FR_PROBE comp %s %s (%.0f,%.0f,%.0f) %s" % (o.get_name(), o.get_class().get_name(), l.x, l.y, l.z, extra))
    elif o is not None and "Anchor" in o.get_class().get_name():
        try:
            unreal.log("FR_PROBE anchors %s" % o.get_editor_property("anchors"))
        except Exception as ex:
            unreal.log("FR_PROBE anchors err %s" % ex)
