# Step 1 of making the crushable cover cars scavengeable (run inline in the editor's Python, before
# oldcar_master_graph_edits.py): reparent BP_Cover_OldCarMaster from BP_NaturalCover to native AScavengeableObject,
# re-add MainMesh + ProgressBarWidget under the auto-created DefaultSceneRoot, and set the car scavenge rewards.
# Step 3 (after the graph edits compile): reapply_children() re-sets each child's MainMesh static mesh, because the
# children's overrides were stored against BP_NaturalCover's MainMesh node and are orphaned by the reparent.
# Backup of the 9 original .uasset files: Saved/Backups/OldCarsScavenge_20261202/ (also in git history).
import unreal

SUB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
BEL = unreal.BlueprintEditorLibrary
ROOT = "/Game/RTS_Survival/Blueprints/Environment/Props/OldCars"
MASTER = ROOT + "/BP_Cover_OldCarMaster"
PROGRESS_WIDGET = "/Game/RTS_Survival/Blueprints/GameUI/InLevelAttachmentWidgets/W_BP_TimeProgressBarWidget.W_BP_TimeProgressBarWidget_C"
CHILD_MESHES = {name: f"{ROOT}/Meshes/SM_OldCar_{name}" for name in
                ("Cabriolet", "Compact", "Coupe", "Fastback", "Limousine", "PanelVan", "Pickup", "Sedan")}
# Same reward and time as ScavObj_PostApo_Car_* at runtime (DT_ResourceSettings row CarScavengable = 100 parts, 5 s).
CAR_VEHICLE_PARTS = 100
CAR_SCAVENGE_TIME = 5.0


def templates(bp):
    out = {}
    for handle in SUB.k2_gather_subobject_data_for_blueprint(bp):
        obj = LIB.get_object_for_blueprint(LIB.get_data(handle), bp)
        if obj is not None:
            out[obj.get_name().replace("_GEN_VARIABLE", "")] = (handle, obj)
    return out


def add_component(bp, parent_handle, component_class, name):
    params = unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=component_class, blueprint_context=bp)
    handle, fail_reason = SUB.add_new_subobject(params)
    SUB.rename_subobject(handle, unreal.Text(name))
    return handle


def reparent_master():
    bp = unreal.load_asset(MASTER)
    BEL.reparent_blueprint(bp, unreal.load_class(None, "/Script/RTS_Survival.ScavengeableObject"))
    comps = templates(bp)
    root_handle = comps["DefaultSceneRoot"][0]
    if "MainMesh" not in comps:
        add_component(bp, root_handle, unreal.StaticMeshComponent, "MainMesh")
    if "ProgressBarWidget" not in comps:
        add_component(bp, root_handle, unreal.WidgetComponent, "ProgressBarWidget")
    BEL.compile_blueprint(bp)
    comps = templates(bp)
    mesh = comps["MainMesh"][1]
    mesh.set_editor_property("static_mesh", unreal.load_asset(CHILD_MESHES["Sedan"]))
    mesh.set_editor_property("generate_overlap_events", True)
    widget = comps["ProgressBarWidget"][1]
    widget.set_editor_property("widget_class", unreal.load_class(None, PROGRESS_WIDGET))
    widget.set_editor_property("draw_size", unreal.IntPoint(1200, 1200))
    widget.set_editor_property("space", unreal.WidgetSpace.WORLD)
    widget.set_editor_property("relative_location", unreal.Vector(0, 0, 325))
    widget.set_editor_property("pivot", unreal.Vector2D(0.5, 0.5))
    widget.set_editor_property("draw_at_desired_size", False)
    return bp


def set_master_rewards():
    bp = unreal.load_asset(MASTER)
    cdo = unreal.get_default_object(bp.generated_class())
    amount = unreal.ScavengeAmount()
    amount.set_editor_property("is_set_amount", True)
    amount.set_editor_property("set_amount", CAR_VEHICLE_PARTS)
    amount.set_editor_property("min", 0)
    amount.set_editor_property("max", 0)
    amount.set_editor_property("chance", 100)
    cdo.set_editor_property("scavenge_resources", {unreal.RTSResourceType.RESOURCE_VEHICLE_PARTS: amount})
    cdo.set_editor_property("scavenge_time", CAR_SCAVENGE_TIME)


def reapply_children():
    out = []
    for name, mesh_path in CHILD_MESHES.items():
        bp = unreal.load_asset(f"{ROOT}/Cover/BP_Cover_OldCar_{name}")
        BEL.compile_blueprint(bp)
        templates(bp)["MainMesh"][1].set_editor_property("static_mesh", unreal.load_asset(mesh_path))
        BEL.compile_blueprint(bp)
        out.append(name)
    return out
