"""Raised Pak 40 + Flak 37 pits: set the INHERITED component overrides (selection box, decal, progress bar, nav
modifier; capture spots) through get_object_for_blueprint (the child's ICH template). get_object on an inherited
component returns the PARENT Blueprint's template: edits there are lost (or worse, saved into the parent).
FR_FIX_CHECK=1 only reports. FR_FIX lines."""
import os
import unreal
G = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
C = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/"
V = unreal.Vector
# path -> component -> {property: value}
BXP = {
    G + "Ger_BXP_GerPit_Pak40": {
        "bpSelectionArea": {"relative_location": V(0, 0, 200), "relative_scale3d": V(1, 1, 1), "box_extent": V(598, 598, 200)},
        "SelectedDecal": {"relative_scale3d": V(1, 43.75, 43.75)},
        "ProgressBarWidget": {"relative_location": V(0, 0, 630)},
        "NavModifier": {"failsafe_extent": V(880, 880, 400)},
    },
    G + "Ger_BXP_GerPit_Flak37": {
        "bpSelectionArea": {"relative_location": V(0, 0, 160), "relative_scale3d": V(1, 1, 1), "box_extent": V(600, 600, 160)},
        "SelectedDecal": {"relative_scale3d": V(1, 43.4, 43.4)},
        "ProgressBarWidget": {"relative_location": V(0, 0, 410)},
        "NavModifier": {"failsafe_extent": V(720, 720, 300)},
    },
    C + "BP_CaptureGerPit_Flak37": {"CapturePoints": {"relative_scale3d": V(8.2, 8.2, 1)}},
    C + "BP_CaptureGerPit_Pak40": {"CapturePoints": {"relative_scale3d": V(10, 10, 1)}},
}
check = os.environ.get("FR_FIX_CHECK") == "1"
only = os.environ.get("FR_FIX_ONLY")
if only:
    BXP = {k: v for k, v in BXP.items() if k.endswith(only)}
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
log = lambda m: unreal.log("FR_FIX " + m)


def show(v):
    return "(%.1f,%.1f,%.1f)" % (float(v.x), float(v.y), float(v.z)) if hasattr(v, "x") else str(v)


for path, comps in BXP.items():
    bp = unreal.load_asset(path)
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = lib.get_data(h)
        o = lib.get_object_for_blueprint(d, bp)
        name = o.get_name().replace("_GEN_VARIABLE", "").replace("ICH-", "") if o else ""
        if name not in comps:
            continue
        for prop, val in comps[name].items():
            try:
                before = show(o.get_editor_property(prop))
            except Exception as ex:
                log("%s %s.%s unreadable %s" % (path.split("/")[-1], name, prop, ex))
                continue
            if not check:
                o.set_editor_property(prop, val)
            log("%s %s.%s %s%s  [%s]" % (path.split("/")[-1], name, prop, before, "" if check else " -> " + show(val),
                                         o.get_outer().get_name()))
    if not check:
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        log("saved %s %s" % (path.split("/")[-1], unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)))

if not check and (not only or only == "BP_CaptureGerPit_Flak37"):
    # dirt piles on the ground outside the plinth, clear of the rear cut and the trench (|y| < 200 behind x -645)
    path = C + "BP_CaptureGerPit_Flak37"
    cdo = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(path))
    old = cdo.get_editor_property("DirtTransforms")
    spots = [V(-770, -430, 0), V(-760, 440, 0)]
    cdo.set_editor_property("DirtTransforms", [unreal.Transform(p, t.rotation.rotator(), t.scale3d) for p, t in zip(spots, old)])
    b = cdo.get_editor_property("BorderTransform")
    cdo.set_editor_property("BorderTransform", unreal.Transform(b.translation, b.rotation.rotator(), V(b.scale3d.x, 900 / 256.0, 900 / 256.0)))
    log("dirt %s" % [show(t.translation) for t in cdo.get_editor_property("DirtTransforms")])
    unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(path))
    log("saved dirt %s" % unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False))
