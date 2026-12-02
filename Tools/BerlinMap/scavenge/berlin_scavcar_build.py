# Builds the Berlin-only scavengeable cover cars in /Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeCars/:
# BP_Berlin_ScavCar_Master (a copy of OldCars/BP_Cover_OldCarMaster reparented to native AScavengeableObject) and
# BP_Berlin_ScavCar_<Type> (copies of OldCars/Cover/BP_Cover_OldCar_<Type>, reparented onto the copied master).
# The OldCars originals are never modified (they are used on 7 maps).
#
# Run inline in the editor's Python through UECP execute_uecp_script (paste the text plus a call such as
# `duplicate_and_reparent_children()`; never `py <file>`). Order:
#   1. duplicate_and_reparent_children()  - copies 9 BPs, children -> copied master (master still a BP_NaturalCover child)
#   2. reparent_master()                  - copied master -> AScavengeableObject, re-adds MainMesh + ProgressBarWidget
#   3. master_graph_edits()               - BeginPlay / death / construction-script edits (needs `uecp`)
#   4. reapply_children()                 - children's MainMesh overrides were stored against BP_NaturalCover's MainMesh;
#                                           their NavModifier extents are lost as well, so both are re-applied
# Never rename a UObject on top of another one (obj.rename): that crashed the owner's editor. Components are renamed
# only through SubobjectDataSubsystem.rename_subobject, and only when no leftover object of that name exists.
import unreal

SUB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
BEL = unreal.BlueprintEditorLibrary
EAL = unreal.EditorAssetLibrary

SRC = "/Game/RTS_Survival/Blueprints/Environment/Props/OldCars"
DEST = "/Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeCars"
MASTER = DEST + "/BP_Berlin_ScavCar_Master"
MASTER_GC_PATH = MASTER + ".BP_Berlin_ScavCar_Master_C"
TYPES = ("Cabriolet", "Compact", "Coupe", "Fastback", "Limousine", "PanelVan", "Pickup", "Sedan")
PROGRESS_WIDGET = ("/Game/RTS_Survival/Blueprints/GameUI/InLevelAttachmentWidgets/"
                   "W_BP_TimeProgressBarWidget.W_BP_TimeProgressBarWidget_C")
# Same reward and time as ScavObj_PostApo_Car_* (DT_ResourceSettings row CarScavengable = 100 parts; 5 s).
CAR_VEHICLE_PARTS = 100
CAR_SCAVENGE_TIME = 5.0


def child_path(name):
    return f"{DEST}/BP_Berlin_ScavCar_{name}"


def car_mesh(name):
    return unreal.load_asset(f"{SRC}/Meshes/SM_OldCar_{name}")


def templates(bp):
    out = {}
    for handle in SUB.k2_gather_subobject_data_for_blueprint(bp):
        obj = LIB.get_object_for_blueprint(LIB.get_data(handle), bp)
        if obj is not None:
            out[obj.get_name().replace("_GEN_VARIABLE", "")] = (handle, obj)
    return out


def duplicate_and_reparent_children():
    if not EAL.does_asset_exist(MASTER):
        EAL.duplicate_asset(SRC + "/BP_Cover_OldCarMaster", MASTER)
    master_class = unreal.load_asset(MASTER).generated_class()
    report = []
    for name in TYPES:
        path = child_path(name)
        if not EAL.does_asset_exist(path):
            EAL.duplicate_asset(f"{SRC}/Cover/BP_Cover_OldCar_{name}", path)
        bp = unreal.load_asset(path)
        BEL.reparent_blueprint(bp, master_class)
        BEL.compile_blueprint(bp)
        parent = unreal.AssetRegistryHelpers.get_asset_registry().get_asset_by_object_path(
            f"{path}.BP_Berlin_ScavCar_{name}").get_tag_value("ParentClass")
        report.append((name, str(parent)))
    return report


def reparent_master():
    bp = unreal.load_asset(MASTER)
    BEL.reparent_blueprint(bp, unreal.load_class(None, "/Script/RTS_Survival.ScavengeableObject"))
    BEL.compile_blueprint(bp)
    comps = templates(bp)
    root_handle = comps["DefaultSceneRoot"][0]
    for component_class, name in ((unreal.StaticMeshComponent, "MainMesh"), (unreal.WidgetComponent, "ProgressBarWidget")):
        if name in templates(bp):
            continue
        if unreal.find_object(None, f"{MASTER_GC_PATH}:{name}_GEN_VARIABLE") is not None:
            raise RuntimeError("leftover object named " + name + "; not renaming on top of it")
        params = unreal.AddNewSubobjectParams(parent_handle=root_handle, new_class=component_class, blueprint_context=bp)
        handle, fail_reason = SUB.add_new_subobject(params)
        if not SUB.rename_subobject(handle, unreal.Text(name)):
            raise RuntimeError("rename to " + name + " failed")
    BEL.compile_blueprint(bp)
    comps = templates(bp)
    mesh = comps["MainMesh"][1]
    mesh.set_editor_property("static_mesh", car_mesh("Sedan"))
    mesh.set_editor_property("generate_overlap_events", True)
    mesh.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    widget = comps["ProgressBarWidget"][1]
    widget.set_editor_property("widget_class", unreal.load_class(None, PROGRESS_WIDGET))
    widget.set_editor_property("draw_size", unreal.IntPoint(1200, 1200))
    widget.set_editor_property("space", unreal.WidgetSpace.WORLD)
    widget.set_editor_property("relative_location", unreal.Vector(0, 0, 325))
    widget.set_editor_property("pivot", unreal.Vector2D(0.5, 0.5))
    widget.set_editor_property("draw_at_desired_size", False)
    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    amount = unreal.ScavengeAmount()
    amount.set_editor_property("is_set_amount", True)
    amount.set_editor_property("set_amount", CAR_VEHICLE_PARTS)
    amount.set_editor_property("min", 0)
    amount.set_editor_property("max", 0)
    amount.set_editor_property("chance", 100)
    cdo.set_editor_property("scavenge_resources", {unreal.RTSResourceType.RESOURCE_VEHICLE_PARTS: amount})
    cdo.set_editor_property("scavenge_time", CAR_SCAVENGE_TIME)
    return {k: v[1].get_class().get_name() for k, v in templates(bp).items()}


def reapply_children():
    out = []
    for name in TYPES:
        bp = unreal.load_asset(child_path(name))
        BEL.compile_blueprint(bp)
        mesh = templates(bp)["MainMesh"][1]
        mesh.set_editor_property("static_mesh", car_mesh(name))
        # The NavModifier extent overrides of the children are lost too: copy them from the untouched originals.
        original_nav = templates(unreal.load_asset(f"{SRC}/Cover/BP_Cover_OldCar_{name}"))["NavModifier"][1]
        nav = templates(bp)["NavModifier"][1]
        nav.set_editor_property("area_class", original_nav.get_editor_property("area_class"))
        nav.set_editor_property("failsafe_extent", original_nav.get_editor_property("failsafe_extent"))
        BEL.compile_blueprint(bp)
        out.append((name, mesh.get_editor_property("static_mesh").get_name(), nav.get_editor_property("failsafe_extent").to_tuple()))
    return out


SMOKE = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke.NS_DestructionSmoke"
METAL_SFX = ("/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingMetal/MetalObject/"
             "Cue_MetalObj_Destruction.Cue_MetalObj_Destruction")
ATTENUATION = "/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse.Att_Collapse"
CONCURRENCY = "/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse.SC_Collapse"


def master_graph_edits():
    """Needs the UECP `uecp` module (execute_uecp_script). Node ids s2..s26 are the master's original GEID ids."""
    P = MASTER
    snap = uecp.blueprint.get_graph_snapshot(blueprint_path=P, graph_name="EventGraph", view="compact")
    ids = {n["id"]: n for n in snap["nodes"]}
    for need in ("s2", "s3", "s4", "s5", "s16", "s24"):
        assert need in ids, "missing node " + need
    assert ids["s3"]["detail"]["function"] == "SetMaxHealth"
    assert ids["s5"]["detail"]["function"] == "SetupCrushDestructionOverlap"
    parent_begin_play = [n["id"] for n in snap["nodes"] if n["node_class"] == "K2Node_CallParentFunction"
                         and n.get("detail", {}).get("function") == "ReceiveBeginPlay"][0]

    # 1) BeginPlay: HealthComp went away with BP_NaturalCover. Wire the progress bar like BP_ScavengeableObject,
    #    Health = MaxHealth, then the crush collision (overlap tanks) before SetupCrushDestructionOverlap (s5). That
    #    call replaces the block-all scavenge collision PostInitializeComponents put on MainMesh, the same way the
    #    decorative tank wrecks do it, so medium and heavy tanks overlap and crush the car.
    uecp.blueprint.delete_nodes(blueprint_path=P, graph_name="EventGraph", node_ids=["s2", "s3"], allow_destructive=True)
    uecp.blueprint.build_blueprint_graph(blueprint_path=P, graph_name="EventGraph", nodes=[
        {"id": "sc_gPB", "handle": "var.get.ProgressBarWidget"},
        {"id": "sc_getUW", "handle": "fn.WidgetComponent.GetUserWidgetObject"},
        {"id": "sc_cast", "handle": "k2.Cast To TimeProgressBarWidget"},
        {"id": "sc_initBar", "handle": "fn.TimeProgressBarWidget.InitTimeProgressComponent"},
        {"id": "sc_initScav", "handle": "fn.Self.InitScavObject"},
        {"id": "sc_setHealth", "handle": "var.set.Health"},
        {"id": "sc_collide", "handle": "fn.Self.SetupComponentCollisions"},
        {"id": "sc_gMesh", "handle": "var.get.MainMesh"},
    ], connections=[
        {"from": "sc_gPB", "from_pin": "ProgressBarWidget", "to": "sc_getUW", "to_pin": "self"},
        {"from": parent_begin_play, "from_pin": "then", "to": "sc_cast", "to_pin": "execute"},
        {"from": "sc_getUW", "from_pin": "ReturnValue", "to": "sc_cast", "to_pin": "Object"},
        {"from": "sc_cast", "from_pin": "then", "to": "sc_initBar", "to_pin": "execute"},
        {"from": "sc_cast", "from_pin": "AsTime Progress Bar Widget", "to": "sc_initBar", "to_pin": "self"},
        {"from": "sc_gPB", "from_pin": "ProgressBarWidget", "to": "sc_initBar", "to_pin": "WidgetComponentOfBar"},
        {"from": "sc_initBar", "from_pin": "then", "to": "sc_initScav", "to_pin": "execute"},
        {"from": "sc_cast", "from_pin": "AsTime Progress Bar Widget", "to": "sc_initScav", "to_pin": "NewProgressBarWidget"},
        {"from": "sc_initScav", "from_pin": "then", "to": "sc_setHealth", "to_pin": "execute"},
        {"from": "sc_cast", "from_pin": "CastFailed", "to": "sc_setHealth", "to_pin": "execute"},
        {"from": "s4", "from_pin": "MaxHealth", "to": "sc_setHealth", "to_pin": "Health"},
        {"from": "sc_setHealth", "from_pin": "then", "to": "sc_collide", "to_pin": "execute"},
        {"from": "sc_collide", "from_pin": "then", "to": "s5", "to_pin": "execute"},
    ], defaults=[{"node_id": "sc_collide", "pin_name": "bOverlapTanks", "value": True}])
    # build_blueprint_graph does not create "k2.Make Array" nodes; place them one by one and wire them.
    for array_node_id in ("sc_meshArr", "sc_geoArr"):
        uecp.blueprint.place_node(blueprint_path=P, graph_name="EventGraph", handle="k2.Make Array", id=array_node_id)
    uecp.blueprint.connect_pins(blueprint_path=P, graph_name="EventGraph", connections=[
        {"from_node": "sc_gMesh", "from_pin": "MainMesh", "to_node": "sc_meshArr", "to_pin": "[0]"},
        {"from_node": "sc_meshArr", "from_pin": "Array", "to_node": "sc_collide", "to_pin": "MeshComponents"},
        {"from_node": "sc_geoArr", "from_pin": "Array", "to_node": "sc_collide", "to_pin": "GeometryComponents"}])

    # 2) BP_OnUnitDies: a Scavenging death only sinks the stripped car with smoke and a metal collapse sound, like
    #    ScavObj_PostApo_Car_* (no explosion when scavenged): no wreck swap, fire, explosion or burnt CPD 12. Every
    #    other death keeps the old sequence on the branch's else arm.
    uecp.blueprint.build_blueprint_graph(blueprint_path=P, graph_name="EventGraph", nodes=[
        {"id": "sc_isScav", "handle": "k2.Equal (Enum)"},
    ], connections=[{"from": "s24", "from_pin": "DeathType", "to": "sc_isScav", "to_pin": "A"}],
        defaults=[{"node_id": "sc_isScav", "pin_name": "B", "value": "Scavenging"}])
    snap = uecp.blueprint.get_graph_snapshot(blueprint_path=P, graph_name="EventGraph", view="compact", include_hashes=True)
    event_hash = [n for n in snap["nodes"] if n["id"] == "s24"][0]["content_hash"]
    wrap = uecp.blueprint.splice_graph(blueprint_path=P, graph_name="EventGraph", patch=[{
        "op": "wrap_in_branch", "at": {"node_id": "s24", "pin_name": "then"},
        "condition": {"node_id": "sc_isScav", "pin_name": "ReturnValue"},
        "preserve_downstream_arm": "else", "expected_hash": event_hash}])
    branch_id = wrap["results"][0]["node_id"]
    uecp.blueprint.build_blueprint_graph(blueprint_path=P, graph_name="EventGraph", nodes=[
        {"id": "sc_sink", "handle": "fn.Self.VerticalDestruction"},
        {"id": "sc_sinkFx", "handle": "k2.Make Collapse FX"},
    ], connections=[
        {"from": branch_id, "from_pin": "then", "to": "sc_sink", "to_pin": "execute"},
        {"from": "s16", "from_pin": "RTSVerticalCollapseSettings", "to": "sc_sink", "to_pin": "CollapseSettings"},
        {"from": "sc_sinkFx", "from_pin": "CollapseFX", "to": "sc_sink", "to_pin": "CollapseFX"},
    ], defaults=[
        {"node_id": "sc_sinkFx", "pin_name": "CollapseVfx", "value": SMOKE},
        {"node_id": "sc_sinkFx", "pin_name": "CollapseSfx", "value": METAL_SFX},
        {"node_id": "sc_sinkFx", "pin_name": "FxLocationOffset", "value": "0,0,100"},
        {"node_id": "sc_sinkFx", "pin_name": "SfxAttenuation", "value": ATTENUATION},
        {"node_id": "sc_sinkFx", "pin_name": "SfxConcurrency", "value": CONCURRENCY},
    ])

    # 3) Construction script: the car body is the scavenge mesh (and the crush overlap mesh).
    ucs = uecp.blueprint.get_graph_snapshot(blueprint_path=P, graph_name="UserConstructionScript", view="compact")
    last = [n["id"] for n in ucs["nodes"] if n.get("detail", {}).get("function") == "SetDefaultCustomPrimitiveDataFloat"
            and any(p.get("name") == "DataIndex" and p.get("default") == "12" for p in n["pins"])][0]
    uecp.blueprint.build_blueprint_graph(blueprint_path=P, graph_name="UserConstructionScript", nodes=[
        {"id": "sc_gMesh", "handle": "var.get.MainMesh"},
        {"id": "sc_setScav", "handle": "fn.Self.SetScavengeMesh"},
    ], connections=[
        {"from": last, "from_pin": "then", "to": "sc_setScav", "to_pin": "execute"},
        {"from": "sc_gMesh", "from_pin": "MainMesh", "to": "sc_setScav", "to_pin": "NewMeshComp"},
    ])
    return uecp.asset_management.compile_blueprint(blueprint_path=P)
