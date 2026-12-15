"""Read-only: where the BXP/capture components live and what the game will get. FR_DIAG lines."""
import unreal
G = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
C = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/"
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
log = lambda m: unreal.log("FR_DIAG " + m)
for path in (G + "Ger_BXP_GerPit_Flak37", G + "Ger_BXP_GerPit_Pak40", C + "BP_CaptureGerPit_Flak37"):
    bp = unreal.load_asset(path)
    log("== %s parent=%s" % (path.split("/")[-1], unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp) if hasattr(unreal.BlueprintEditorLibrary, "get_blueprint_parent_class") else "?"))
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = lib.get_data(h)
        o = lib.get_object(d)
        o2 = lib.get_object_for_blueprint(d, bp) if hasattr(lib, "get_object_for_blueprint") else None
        if o is None:
            continue
        row = "%s outer=%s inherited=%s native=%s" % (o.get_name(), o.get_outer().get_path_name() if o.get_outer() else None,
              lib.is_inherited_component(d) if hasattr(lib, "is_inherited_component") else "?",
              lib.is_native_component(d) if hasattr(lib, "is_native_component") else "?")
        for ob, tag in ((o, "get_object"), (o2, "for_bp")):
            if isinstance(ob, unreal.SceneComponent):
                l = ob.get_editor_property("relative_location")
                x, y, z = float(l.x), float(l.y), float(l.z)
                s = ob.get_editor_property("relative_scale3d")
                row += " | %s %s loc=(%.0f,%.0f,%.0f) scale=(%.2f,%.2f,%.2f)" % (tag, ob.get_name(), x, y, z, float(s.x), float(s.y), float(s.z))
            if isinstance(ob, unreal.BoxComponent):
                e = ob.get_editor_property("box_extent")
                row += " ext=(%.0f,%.0f,%.0f)" % (float(e.x), float(e.y), float(e.z))
        log(row)
    cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
    cdo = unreal.get_default_object(cls)
    for n in ("GunTransform", "Gun2Transform", "BorderTransform"):
        try:
            t = cdo.get_editor_property(n)
            log("  cdo %s %s s=%s" % (n, t.translation, t.scale3d))
        except Exception:
            pass
    for n in ("PropTransforms", "DirtTransforms", "aim_offset_points"):
        try:
            v = cdo.get_editor_property(n)
            log("  cdo %s %s" % (n, [str(getattr(x, "translation", x)) for x in v]))
        except Exception:
            pass
