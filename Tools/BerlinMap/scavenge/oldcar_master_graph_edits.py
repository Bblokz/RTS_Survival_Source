# Graph edits that turn BP_Cover_OldCarMaster (reparented from BP_NaturalCover to native AScavengeableObject, with
# DefaultSceneRoot / MainMesh / ProgressBarWidget re-added) into a scavengeable, still crushable cover car.
# Run inline through UECP execute_uecp_script (allow_destructive=True) with P set to the master's path. Node ids s1..s26
# are the GEID ids the master was synthesized with (they survive duplication, so the same edits ran on a rehearsal copy).
P = "/Game/RTS_Survival/Blueprints/Environment/Props/OldCars/BP_Cover_OldCarMaster"
PARENT_BEGIN_PLAY = "B68EBFDA487CCB4F787DA486C12341E2"
SMOKE = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke.NS_DestructionSmoke"
METAL_SFX = ("/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingMetal/MetalObject/"
             "Cue_MetalObj_Destruction.Cue_MetalObj_Destruction")
ATTENUATION = "/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse.Att_Collapse"
CONCURRENCY = "/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse.SC_Collapse"

# 1) BeginPlay: drop the HealthComp max-health call (the component is gone), wire the progress bar like
#    BP_ScavengeableObject, Health = MaxHealth, then the crush collision before SetupCrushDestructionOverlap (s5).
uecp.blueprint.delete_nodes(blueprint_path=P, graph_name="EventGraph", node_ids=["s2", "s3"], allow_destructive=True)
uecp.blueprint.build_blueprint_graph(blueprint_path=P, graph_name="EventGraph", nodes=[
    {"id": "sc_gPB", "handle": "var.get.ProgressBarWidget"},
    {"id": "sc_getUW", "handle": "fn.WidgetComponent.GetUserWidgetObject"},
    {"id": "sc_cast", "handle": "k2.Cast To TimeProgressBarWidget"},
    {"id": "sc_initBar", "handle": "fn.TimeProgressBarWidget.InitTimeProgressComponent"},
    {"id": "sc_initScav", "handle": "fn.Self.InitScavObject"},
    {"id": "sc_setHealth", "handle": "var.set.Health"},
    {"id": "sc_collide", "handle": "fn.Self.SetupComponentCollisions"},
    {"id": "sc_meshArr", "handle": "k2.Make Array"},
    {"id": "sc_geoArr", "handle": "k2.Make Array"},
    {"id": "sc_gMesh", "handle": "var.get.MainMesh"},
], connections=[
    {"from": "sc_geoArr", "from_pin": "Array", "to": "sc_collide", "to_pin": "GeometryComponents"},
    {"from": "sc_gPB", "from_pin": "ProgressBarWidget", "to": "sc_getUW", "to_pin": "self"},
    {"from": PARENT_BEGIN_PLAY, "from_pin": "then", "to": "sc_cast", "to_pin": "execute"},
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
    {"from": "sc_gMesh", "from_pin": "MainMesh", "to": "sc_meshArr", "to_pin": "[0]"},
    {"from": "sc_meshArr", "from_pin": "Array", "to": "sc_collide", "to_pin": "MeshComponents"},
    {"from": "sc_collide", "from_pin": "then", "to": "s5", "to_pin": "execute"},
], defaults=[{"node_id": "sc_collide", "pin_name": "bOverlapTanks", "value": True}])

# 2) BP_OnUnitDies: a Scavenging death only sinks the intact car with a little smoke (no wreck swap, fire, explosion
#    or burnt CPD 12); every other death keeps the old sequence on the branch's else arm.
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

# 3) Construction script: the car body is the scavenge mesh (same mesh as the crush overlap, like ScavObj_PostApo_Car_*).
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
print(uecp.asset_management.compile_blueprint(blueprint_path=P))
