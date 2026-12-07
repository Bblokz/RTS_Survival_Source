"""Berlin small-street ground path splines (Field_BerlinKanal round 5, 2026-12-07).

    import bku_lane_build as lb; lb.run()          # in an editor (bku_editor_server); re-runnable

Textures: D:/Blender/BlenderProjects/BlenderTanks/GroundPath/gen_berlin_lanes.py -> out_berlinlane/.
Assets in /Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/:
  T_GroundPath_BerlinSett_BC/_N/_M, T_GroundPath_BerlinTrack_BC/_N/_M
  MI_GroundPath_BerlinSett, MI_GroundPath_BerlinTrack   instances of the shared road master M_GroundPath_Road
      (its texture parameters RoadColor/RoadNormal/RoadMasks swapped; its procedural asphalt cracks switched off)
  BP_GroundPathSpline_BerlinSett (700 cm), BP_GroundPathSpline_BerlinTrack (500 cm)
      children of BP_GroundPathSpline_Road: same 16 ribbon slices, ground snap and 3.6 tile ratio, so the texture
      repeats every PathWidth * 3.6 (25.2 m / 18 m), matching the atlases.
Nothing shared is edited (the road master, its instances and the parent Blueprints stay as they are).
"""
import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/GroundPath/out_berlinlane"
DIR = "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane"
ROAD = "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/Road"
MASTER = ROAD + "/M_GroundPath_Road"
PARENT = ROAD + "/BP_GroundPathSpline_Road"
TC = unreal.TextureCompressionSettings
TG = unreal.TextureGroup
KINDS = {
    # name: (width cm, scalar overrides)
    "BerlinSett": (700.0, {"CrackAmount": 0.0, "AlligatorAmount": 0.0, "HairAmount": 0.0, "WeedAmount": 0.0,
                           "EdgeCrackBoost": 0.0, "DustAmount": 0.35, "DampAmount": 0.45, "GroundBlend": 0.8}),
    "BerlinTrack": (500.0, {"CrackAmount": 0.0, "AlligatorAmount": 0.0, "HairAmount": 0.0, "WeedAmount": 0.0,
                            "EdgeCrackBoost": 0.0, "DustAmount": 0.25, "DampAmount": 0.5, "GroundBlend": 0.85}),
}
mel = unreal.MaterialEditingLibrary


def import_textures(kind):
    tasks = []
    for suf in ("BC", "N", "M"):
        t = unreal.AssetImportTask()
        t.filename = "%s/T_GroundPath_%s_%s.png" % (SRC, kind, suf)
        t.destination_path = DIR
        t.destination_name = "T_GroundPath_%s_%s" % (kind, suf)
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    out = {}
    for suf, comp, srgb, group in (("BC", TC.TC_DEFAULT, True, TG.TEXTUREGROUP_WORLD),
                                   ("N", TC.TC_NORMALMAP, False, TG.TEXTUREGROUP_WORLD_NORMAL_MAP),
                                   ("M", TC.TC_MASKS, False, TG.TEXTUREGROUP_WORLD)):
        tex = unreal.load_asset("%s/T_GroundPath_%s_%s" % (DIR, kind, suf))
        tex.set_editor_property("compression_settings", comp)
        tex.set_editor_property("srgb", srgb)
        tex.set_editor_property("lod_group", group)
        unreal.EditorAssetLibrary.save_loaded_asset(tex, False)
        out[suf] = tex
    return out


def make_instance(kind, tex, scalars):
    name = "MI_GroundPath_" + kind
    mi = unreal.load_asset("%s/%s" % (DIR, name))
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", unreal.load_asset(MASTER))
    for pname, suf in (("RoadColor", "BC"), ("RoadNormal", "N"), ("RoadMasks", "M")):
        mel.set_material_instance_texture_parameter_value(mi, pname, tex[suf])
    for key, value in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, key, value)
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    return mi


def make_blueprint(kind, mi, width):
    name = "BP_GroundPathSpline_" + kind
    path = "%s/%s" % (DIR, name)
    bp = unreal.load_asset(path)
    if bp is None:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.load_asset(PARENT).generated_class())
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DIR, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("PathMaterial", mi)
    cdo.set_editor_property("PathWidth", width)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    return bp


def run(textures=True):
    out = {}
    for kind, (width, scalars) in KINDS.items():
        tex = import_textures(kind) if textures else {s: unreal.load_asset("%s/T_GroundPath_%s_%s" % (DIR, kind, s))
                                                      for s in ("BC", "N", "M")}
        mi = make_instance(kind, tex, scalars)
        bp = make_blueprint(kind, mi, width)
        cdo = unreal.get_default_object(bp.generated_class())
        out[kind] = (bp.get_path_name(), cdo.get_editor_property("PathWidth"),
                     cdo.get_editor_property("TileLengthRatio"), len(cdo.get_editor_property("PathMeshes")))
    print("lane build", out)
    return out
