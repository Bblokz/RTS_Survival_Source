"""Points the Soviet wall Blueprints at the stripe material and opts them into team colour. Headless, needs the build
with ABuildingExpansion::bShowPlayerTeamColor:
  UnrealEditor-Win64-DebugGame-Cmd RTS_Survival.uproject -run=pythonscript "-script=<this file> --report=<json>"
- BuildingMeshComponent slot 0: M_Nuclear_Tower_Soviet -> M_Nuclear_Tower_Soviet_WallStripe,
  M_Nuclear_Tower_Soviet2 -> MI_WallStripe_NuclearTowerSoviet2 (anything else is left alone and reported).
- Class default bShowPlayerTeamColor = true. Re-running is safe.
"""
import json
import os
import sys
import traceback

import unreal

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
EAL = unreal.EditorAssetLibrary
WALL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/"
TEX = "/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/"
SWAP = {TEX + "M_Nuclear_Tower_Soviet.M_Nuclear_Tower_Soviet":
        WALL + "TeamStripe/M_Nuclear_Tower_Soviet_WallStripe",
        TEX + "M_Nuclear_Tower_Soviet2.M_Nuclear_Tower_Soviet2":
        WALL + "TeamStripe/MI_WallStripe_NuclearTowerSoviet2"}
STRIPE = set(SWAP.values())
BLUEPRINTS = ["Rus_Building_Wall_Soviet", "Rus_Building_Wall_Soviet_Variation", "Rus_Building_WallFlag_Soviet",
              "Rus_Building_WallHalf_Soviet", "Rus_Building_WallQuarter_Soviet", "Rus_Building_WallInnerCorner_Soviet",
              "Rus_Building_WallLeftConnection_Soviet", "Rus_Building_WallLeftConnection_Flag_Soviet",
              "Rus_Building_WallRightConnection_Soviet", "Rus_Building_WallRightConnection_Flag_Soviet",
              "Rus_Building_GateWired_Soviet", "Rus_Building_GateWired_Soviet_Variation"]
COMPONENT = "BuildingMeshComponent"
REPORT = {"log": [], "saved": {}, "errors": []}


def log(message):
    unreal.log("WALLBP " + message)
    REPORT["log"].append(message)


def disk_file(asset):
    package = asset.get_path_name().split(".")[0]
    return unreal.Paths.convert_relative_path_to_full(
        unreal.Paths.project_content_dir() + package[len("/Game/"):] + ".uasset")


def save(asset):
    path = disk_file(asset)
    before = os.path.getmtime(path) if os.path.exists(path) else 0
    ok = EAL.save_loaded_asset(asset, only_if_is_dirty=False)
    after = os.path.getmtime(path) if os.path.exists(path) else 0
    REPORT["saved"][asset.get_name()] = {"saved": bool(ok), "file_rewritten": after > before}
    if not ok or after <= before:
        REPORT["errors"].append("save failed or file not rewritten: " + asset.get_path_name())


def mesh_template(bp):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        data = lib.get_data(handle)
        if str(lib.get_variable_name(data)) == COMPONENT:
            return lib.get_object_for_blueprint(data, bp)
    return None


def slot_materials(template):
    overrides = list(template.get_editor_property("override_materials"))
    mesh = template.get_editor_property("static_mesh")
    count = len(mesh.get_editor_property("static_materials")) if mesh else len(overrides)
    while len(overrides) < count:
        overrides.append(None)
    return overrides


def update(name):
    bp = unreal.load_asset(WALL + name)
    template = mesh_template(bp)
    if template is None:
        REPORT["errors"].append("%s: no %s" % (name, COMPONENT))
        return
    overrides = slot_materials(template)
    current = overrides[0]
    current_path = current.get_path_name() if current else None
    if current_path in SWAP:
        overrides[0] = unreal.load_asset(SWAP[current_path])
        template.set_editor_property("override_materials", overrides)
    elif current_path is None or current_path.split(".")[0] not in STRIPE:
        REPORT["errors"].append("%s: slot 0 is %s, left alone" % (name, current_path))
        return
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(bp))
    cdo.set_editor_property("show_player_team_color", True)
    save(bp)
    after = slot_materials(template)
    log("%s slot0 %s -> %s; show_player_team_color=%s" % (
        name, current_path.rsplit("/", 1)[1] if current_path else None,
        after[0].get_name() if after[0] else None, cdo.get_editor_property("show_player_team_color")))


try:
    for blueprint in BLUEPRINTS:
        update(blueprint)
except Exception:
    REPORT["errors"].append(traceback.format_exc())
    unreal.log_error("WALLBP failed " + traceback.format_exc())
finally:
    with open(ARGS["report"], "w") as handle:
        json.dump(REPORT, handle, indent=1)
    unreal.SystemLibrary.quit_editor()
