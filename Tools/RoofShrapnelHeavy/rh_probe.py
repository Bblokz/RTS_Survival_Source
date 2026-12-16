"""Read-only probe for the heavy roof shrapnel concepts. RH_PROBE lines."""
import unreal
log = lambda m: unreal.log("RH_PROBE " + m)
H = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
for p in ["Ger_Heavy/JagdPanther/SM_JagdPanther_TrainingPreview", "Ger_Heavy/TigerII/SM_KingTiger_TrainingPreview",
          "Ger_Heavy/PantherG/SM_PantherG_TrainingPreview", "Ger_Heavy/Tiger/SM_Tiger1_TrainingPreview",
          "Ger_Heavy/JagdTiger/SM_JagdTiger_TrainingPreview"]:
    m = unreal.load_asset(H + p)
    if m:
        b = m.get_bounding_box()
        body = m.get_editor_property("body_setup")
        log("%s min=(%.0f,%.0f,%.0f) max=(%.0f,%.0f,%.0f) trace=%s" % (p.split("/")[-1], b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z,
            body.get_editor_property("collision_trace_flag") if body else None))
    else:
        log("missing " + p)
for n in ["SM_Shrapnel_Base", "SM_Shrapnel_Swivel", "SM_Shrapnel_Yoke", "SM_Shrapnel_Slide", "SM_Shrapnel_Case"]:
    m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusShrapnel/" + n)
    b = m.get_bounding_box()
    log("%s min=(%.0f,%.0f,%.0f) max=(%.0f,%.0f,%.0f)" % (n, b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z))
cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/Ger_EIT_RoofShrapnel")
cdo = unreal.get_default_object(cls)
s = cdo.get_editor_property("SoldierMesh")
log("soldier %s mats=%s anim=%s loc=%s rot=%s scale=%s" % (s.get_skeletal_mesh_asset().get_path_name(),
    [m.get_path_name() if m else None for m in s.get_editor_property("override_materials")], s.get_editor_property("anim_class"),
    s.get_editor_property("relative_location"), s.get_editor_property("relative_rotation"), s.get_editor_property("relative_scale3d")))
skel = s.get_skeletal_mesh_asset().get_editor_property("skeleton")
reg = unreal.AssetRegistryHelpers.get_asset_registry()
f = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "AnimSequence")], recursive_paths=True, package_paths=["/Game"])
n = 0
for a in reg.get_assets(f):
    nm = str(a.asset_name)
    if any(k in nm.lower() for k in ("idle", "mg42", "mg_", "aim")):
        try:
            t = str(a.get_tag_value("Skeleton"))
        except Exception:
            t = ""
        if skel.get_name() in t:
            log("anim %s" % a.package_name)
            n += 1
            if n > 25:
                break
