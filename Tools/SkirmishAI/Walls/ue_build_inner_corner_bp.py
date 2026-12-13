"""Rus_Building_WallInnerCorner_Soviet: the inward wall corner as a building expansion, copied from the straight's
Blueprint (Rus_Building_Wall_Soviet: cargo walkway, health, holes, nav blocker) with the inner corner mesh. Also exports
gate C's meshes to Saved/SkirmishAI/Walls/fbx for the joint renders.

Run headless (DebugGame-Cmd -run=pythonscript -nullrhi). The init-node mesh pins the copy carries are fixed afterwards
by ue_wall_construction_mesh.py (needs the UECP script bridge).
"""
import os

import unreal

WALL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/"
# Like the straight: a parent with the init graph (its construction mesh pin) and a _Soviet child for the AI.
SOURCE_PARENT = WALL + "Rus_Building_Wall"
SOURCE_CHILD = WALL + "Rus_Building_Wall_Soviet"
NEW_PARENT = WALL + "Rus_Building_WallInnerCorner"
NEW_CHILD = WALL + "Rus_Building_WallInnerCorner_Soviet"
MESH = "/Game/RTS_Survival/Meshes/RustedRefinery/SM_RustedRefinery_WalkableWallInnerCorner"
GATE_MESHES = ["/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Gates/Meshes/SM_RusWallGateC_Frame",
               "/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Gates/Meshes/SM_RusWallGateC_Leaf"]
FBX_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "SkirmishAI", "Walls", "fbx")
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary


def log(*args):
    unreal.log("RTS_INNER_CORNER_BP " + " ".join(str(a) for a in args))


def set_component_mesh(bp, mesh):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None and obj.get_name().split("_GEN_VARIABLE")[0] == "BuildingMeshComponent":
            obj.set_editor_property("static_mesh", mesh)
            return True
    return False


def export(path):
    asset = unreal.load_asset(path)
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = os.path.join(FBX_DIR, asset.get_name() + ".fbx")
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.StaticMeshExporterFBX()
    log("export", asset.get_name(), unreal.Exporter.run_asset_export_task(task))


def make(source, target):
    if not unreal.EditorAssetLibrary.does_asset_exist(target):
        unreal.EditorAssetLibrary.duplicate_asset(source, target)
    return unreal.load_asset(target)


def main():
    mesh = unreal.load_asset(MESH)
    parent = make(SOURCE_PARENT, NEW_PARENT)
    log("parent mesh set", set_component_mesh(parent, mesh))
    unreal.BlueprintEditorLibrary.compile_blueprint(parent)
    child = make(SOURCE_CHILD, NEW_CHILD)
    parent_class = unreal.BlueprintEditorLibrary.generated_class(parent)
    log("reparent", unreal.BlueprintEditorLibrary.reparent_blueprint(child, parent_class))
    log("child mesh set", set_component_mesh(child, mesh))
    unreal.BlueprintEditorLibrary.compile_blueprint(child)
    log("child parent now", unreal.BlueprintEditorLibrary.generated_class(child).get_super_class().get_name()
        if hasattr(unreal.BlueprintEditorLibrary.generated_class(child), "get_super_class") else "?")
    log("saved", unreal.EditorLoadingAndSavingUtils.save_packages([parent.get_outermost(), child.get_outermost()], False))
    os.makedirs(FBX_DIR, exist_ok=True)
    for path in GATE_MESHES:
        if not os.path.exists(os.path.join(FBX_DIR, path.split("/")[-1] + ".fbx")):
            export(path)


main()
