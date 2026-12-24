# Builds the burnt car and truck wrecks of Ger_Berlin that can be scavenged for 100-200 radixite (owner, 2026-12-24):
# BP_Berlin_ScavCarWreck_<Type> in /Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeCars/, children of
# BP_Berlin_ScavCarWreck_Master. mission/berlin_car_wrecks_map.py puts them on the map.
#
# The master is a copy of BP_Berlin_ScavCar_Master with two graph differences (made once through UECP):
#   - construction script: custom primitive data 12 (Burnt) is 1 instead of 0, so M_OldCar draws soot and rust;
#   - BP_OnUnitDies: every death sinks the wreck with smoke and a metal sound. The original's wreck swap, fire and
#     explosion make no sense for a car that burnt out long ago.
# Medium and heavy tanks still crush it, and infantry still takes cover at the mesh sockets, as with the intact cars.
#
# Run inline in the editor's Python (paste the text plus `print(build())`; never `py <file>`). Re-runnable.
import unreal

SUB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
BEL = unreal.BlueprintEditorLibrary
EAL = unreal.EditorAssetLibrary

DEST = "/Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeCars"
MASTER = DEST + "/BP_Berlin_ScavCarWreck_Master"
CAR_MESH = "/Game/RTS_Survival/Blueprints/Environment/Props/OldCars/Meshes/SM_OldCar_%s_Wreck"
TRUCK_MESH = "/Game/RTS_Survival/Blueprints/Environment/FrozenLake/BurntConvoy/Meshes/SM_FL_ConvoyC_Truck1"
CAR_TYPES = ("Cabriolet", "Compact", "Coupe", "Limousine", "PanelVan", "Sedan")
RADIXITE_MIN, RADIXITE_MAX = 100, 200
CAR_SCAVENGE_TIME, TRUCK_SCAVENGE_TIME = 5.0, 10.0
# The look the instanced wrecks had: their custom primitive data 8-11.
SOOT = unreal.LinearColor(0.08, 0.065, 0.055, 1.0)
WEAR = 1.0
SINK_EXTRA_CM = 30.0


def templates(bp):
    out = {}
    for handle in SUB.k2_gather_subobject_data_for_blueprint(bp):
        obj = LIB.get_object_for_blueprint(LIB.get_data(handle), bp)
        if obj is not None:
            out[obj.get_name().replace("_GEN_VARIABLE", "")] = obj
    return out


def radixite_reward():
    amount = unreal.ScavengeAmount()
    for name, value in (("is_set_amount", False), ("set_amount", 0), ("min", RADIXITE_MIN), ("max", RADIXITE_MAX),
                        ("chance", 100)):
        amount.set_editor_property(name, value)
    return {unreal.RTSResourceType.RESOURCE_RADIXITE: amount}


def set_up_master():
    bp = unreal.load_asset(MASTER)
    cdo = unreal.get_default_object(bp.generated_class())
    for name, value in (("RandomPaint", False), ("Paint", SOOT), ("Wear", WEAR), ("scavenge_time", CAR_SCAVENGE_TIME),
                        ("scavenge_resources", radixite_reward())):
        cdo.set_editor_property(name, value)
    templates(bp)["MainMesh"].set_editor_property("static_mesh", unreal.load_asset(CAR_MESH % "Sedan"))
    BEL.compile_blueprint(bp)
    return bp


def build_child(name, mesh_path, scavenge_time, max_health):
    path = "%s/BP_Berlin_ScavCarWreck_%s" % (DEST, name)
    if not EAL.does_asset_exist(path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.load_asset(MASTER).generated_class())
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(path.rsplit("/", 1)[1], DEST, unreal.Blueprint, factory)
    bp = unreal.load_asset(path)
    mesh = unreal.load_asset(mesh_path)
    box = mesh.get_bounding_box()
    half = (box.max - box.min) * 0.5
    parts = templates(bp)
    parts["MainMesh"].set_editor_property("static_mesh", mesh)
    parts["NavModifier"].set_editor_property("failsafe_extent", half)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("scavenge_time", scavenge_time)
    cdo.set_editor_property("MaxHealth", max_health)
    cdo.set_editor_property("CollapseDeltaZ", half.z * 2.0 + SINK_EXTRA_CM)
    BEL.compile_blueprint(bp)
    return bp


def build():
    bps = [set_up_master()]
    for name in CAR_TYPES:
        intact = unreal.get_default_object(unreal.load_asset(DEST + "/BP_Berlin_ScavCar_" + name).generated_class())
        bps.append(build_child(name, CAR_MESH % name, CAR_SCAVENGE_TIME, intact.get_editor_property("MaxHealth")))
    bps.append(build_child("Truck", TRUCK_MESH, TRUCK_SCAVENGE_TIME, 1300.0))
    report = []
    for bp in bps:
        saved = EAL.save_loaded_asset(bp, False)
        cdo, parts = unreal.get_default_object(bp.generated_class()), templates(bp)
        report.append("%s saved=%s mesh=%s nav=%s hp=%s sink=%s time=%s paint=%s wear=%s random=%s reward=%s" % (
            bp.get_name(), saved, parts["MainMesh"].get_editor_property("static_mesh").get_name(),
            parts["NavModifier"].get_editor_property("failsafe_extent").to_tuple(),
            *(cdo.get_editor_property(p) for p in ("MaxHealth", "CollapseDeltaZ", "scavenge_time")),
            cdo.get_editor_property("Paint").to_tuple(), cdo.get_editor_property("Wear"),
            cdo.get_editor_property("RandomPaint"),
            {str(k): v.export_text() for k, v in cdo.get_editor_property("scavenge_resources").items()}))
    return "\n".join(report)
