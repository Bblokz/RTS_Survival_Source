"""Cathedral-ruin ground path splines for SK_Domruine (2026-12-09).

    g = {}; exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_lane_build.py").read(), g); g["run"]()
    (in a live editor through execute_python; never `py <file>` there. Re-runnable.)

Textures: D:/Blender/BlenderProjects/BlenderTanks/GroundPath/gen_dom_lanes.py -> out_domlane/.
Assets in /Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/DomLane/:
  T_GroundPath_DomRubble_BC/_N/_M, T_GroundPath_DomTile_BC/_N/_M
  MI_GroundPath_DomRubble, MI_GroundPath_DomTile   instances of the shared road master M_GroundPath_Road
      (texture parameters RoadColor/RoadNormal/RoadMasks swapped; procedural asphalt cracks and weeds off; the damp
      darkening kept low so the paths stay in the mid value of the ruin floor)
  BP_GroundPathSpline_DomRubble (800 cm), BP_GroundPathSpline_DomTile (1100 cm)
      children of BP_GroundPathSpline_Road, as the Berlin lanes (bku_lane_build.py): same 16 ribbon slices, ground
      snap and 3.6 tile ratio, so the texture repeats every PathWidth * 3.6 (28.8 m / 39.6 m). DomTile's tiles are
      PathWidth * 0.06 square (66 cm at 1100, 60 cm at 1000).
Nothing shared is edited and no level is touched.
"""
import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/GroundPath/out_domlane"
DIR = "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/DomLane"
ROAD = "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/Road"
MASTER = ROAD + "/M_GroundPath_Road"
PARENT = ROAD + "/BP_GroundPathSpline_Road"
TC = unreal.TextureCompressionSettings
TG = unreal.TextureGroup
KINDS = {
    # name: (width cm, scalar overrides)
    "DomRubble": (800.0, {"CrackAmount": 0.0, "AlligatorAmount": 0.0, "HairAmount": 0.0, "WeedAmount": 0.0,
                          "EdgeCrackBoost": 0.0, "DustAmount": 0.3, "DampAmount": 0.15, "GroundBlend": 0.85}),
    "DomTile": (1100.0, {"CrackAmount": 0.0, "AlligatorAmount": 0.0, "HairAmount": 0.0, "WeedAmount": 0.0,
                         "EdgeCrackBoost": 0.0, "DustAmount": 0.3, "DampAmount": 0.15, "GroundBlend": 0.8}),
}
mel = unreal.MaterialEditingLibrary
saves = {}


def save(asset):
    """Save one asset once; a False (for example error 32, file held by another process) is reported, not retried."""
    saves[asset.get_name()] = bool(unreal.EditorAssetLibrary.save_loaded_asset(asset, False))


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
        save(tex)
        out[suf] = tex
    return out


def make_instance(kind, tex, scalars):
    name = "MI_GroundPath_" + kind
    mi = unreal.load_asset("%s/%s" % (DIR, name)) if unreal.EditorAssetLibrary.does_asset_exist("%s/%s" % (DIR, name)) else None
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", unreal.load_asset(MASTER))
    for pname, suf in (("RoadColor", "BC"), ("RoadNormal", "N"), ("RoadMasks", "M")):
        mel.set_material_instance_texture_parameter_value(mi, pname, tex[suf])
    for key, value in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, key, value)
    mel.update_material_instance(mi)
    save(mi)
    return mi


def make_blueprint(kind, mi, width):
    name = "BP_GroundPathSpline_" + kind
    path = "%s/%s" % (DIR, name)
    bp = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if bp is None:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.load_asset(PARENT).generated_class())
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DIR, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("PathMaterial", mi)
    cdo.set_editor_property("PathWidth", width)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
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
    print("dom lane build", out)
    print("dom lane saves", saves)
    return out, dict(saves)
