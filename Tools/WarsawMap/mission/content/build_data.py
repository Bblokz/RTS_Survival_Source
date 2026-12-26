"""Fills every data asset of the mission except the layout: tuning, grain truck, convoy, forces, checkpoints, films, messages, director.

The values stand in the JSON files next to this script and in Tools/WarsawMap/cinema; a run writes them again over the assets.
"""
import unreal

import copy_blueprint
import plan
import ue

ORE = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/Convoys/"
CONVOY_TEMPLATE = "/Game/RTS_Survival/Blueprints/Convoy/DA_Convoy_Fuel"
DEATH = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Death/DA_WAR_PurpleDeath"
MASTER, TRUCK = ue.STAGES + "BP_WAR_GrainTruckMaster", ue.STAGES + "BP_WAR_GrainTruck"
CARGO = "WarsawGrainCargo"
LOADS = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Vault/Meshes/SM_WAR_Truck_"
LOAD_PARTS = ("GrainLoad", "HarvestDress")
LORRY_KG = 20000.0


def tuning():
    asset, data = ue.data_asset("DA_Warschau_Tuning", unreal.WarsawTuning), plan.read("tuning.json")
    rows = ["(%s, (%s))" % (name, ",".join("%s=%s" % pair for pair in row.items())) for name, row in data["difficulties"].items()]
    ue.put(asset, "Difficulties", "(" + ",".join(rows) + ")")
    ue.put(asset, "Payout", "(" + ",".join("(FromSeedShare=%s,Blueprints=%d)" % tuple(row) for row in data["payout"]) + ")")
    ue.save(ue.DATA + "DA_Warschau_Tuning")


def _reparented_copy(source_path, path, parent):
    """Made once. A second run leaves the Blueprint as it is, so its later settings survive."""
    if ue.EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    source, copy = unreal.load_asset(source_path), ue.EAL.duplicate_asset(source_path, path)
    if source is None or copy is None:
        raise RuntimeError("could not copy %s to %s" % (source_path, path))
    unreal.BlueprintEditorLibrary.reparent_blueprint(copy, parent)
    unreal.BlueprintEditorLibrary.compile_blueprint(copy)
    copy_blueprint.copy_settings(source, copy)
    unreal.BlueprintEditorLibrary.compile_blueprint(copy)
    left = copy_blueprint.differences(source, copy)
    ue.log("%s from %s, differs in: %s" % (path.rsplit("/", 1)[1], source_path.rsplit("/", 1)[1], left or "nothing"))
    ue.save(path)
    return copy


def _show_grain(truck):
    """Loose grain and the Harvest dressing on the hull instead of the crates of the Ore Mountains."""
    for name, part in copy_blueprint.templates(truck).items():
        if name.startswith("Cargo_") and isinstance(part, unreal.StaticMeshComponent):
            part.set_editor_property("visible", False)
    for name in LOAD_PARTS:
        part = copy_blueprint.add_component(truck, unreal.StaticMeshComponent, "WAR_" + name, "Hull")
        part.set_editor_property("static_mesh", unreal.load_asset(LOADS + name))
        part.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        part.set_editor_property("can_ever_affect_navigation", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(truck)
    shown = sorted(name for name, part in copy_blueprint.templates(truck).items()
                   if isinstance(part, unreal.StaticMeshComponent) and part.get_editor_property("visible"))
    ue.log("truck parts shown: %s" % ", ".join(shown))


def grain_truck():
    """The surrendering Zil lorry of the Ore Mountains (white flag, lorry model) as an AWarsawGrainTruck that spills its load."""
    master = _reparented_copy(ORE + "BP_Ore_TruckMaster", MASTER, unreal.WarsawGrainTruck.static_class())
    truck = _reparented_copy(ORE + "BP_Ore_CargoTruck", TRUCK, master.generated_class())
    if not isinstance(unreal.get_default_object(truck.generated_class()), unreal.WarsawGrainTruck):
        raise RuntimeError(TRUCK + " is no grain truck")
    # The Ore Mountains copy lost the weight of its lorry (1.5 t instead of 20 t), so any tank would push it away.
    # The movement component decides it; an override on the body itself would only hide that.
    parts = copy_blueprint.templates(truck)
    for body in (copy_blueprint.root(truck), parts["Driver"]):
        body.set_mass_override_in_kg("None", 100.0, False)
    ue.put(parts["ChaosWheeledVehicleMovement"], "Mass", str(LORRY_KG))
    cargo = copy_blueprint.add_component(truck, unreal.WarsawGrainCargoComponent, CARGO)
    if ue.EAL.does_asset_exist(DEATH):
        ue.put(cargo, "Tuning", ue.ref(DEATH))
        unreal.BlueprintEditorLibrary.compile_blueprint(truck)
    else:
        ue.log("NOTE: %s does not exist yet; run again later, until then a dead truck spills nothing" % DEATH)
    _show_grain(truck)
    ue.save(TRUCK)
    return truck


def _enum(enum, name):
    """Python spells entries its own way (TANK_T34_76, TANK_KV_1_GARDEN ...), so compare without case and underscores."""
    wanted = name.replace("_", "").lower()
    for entry in enum:
        if entry.name.replace("_", "").lower() == wanted:
            return entry
    raise RuntimeError("no %s in %s" % (name, enum.__name__))


def _option(name):
    is_squad = name.startswith("Squad_")
    subtype = _enum(unreal.SquadSubtype if is_squad else unreal.TankSubtype, name)
    kind = unreal.AllUnitType.UN_TYPE_SQUAD if is_squad else unreal.AllUnitType.UN_TYPE_TANK
    return unreal.TrainingOption(unit_type=kind, subtype_value=int(subtype.value))


def convoy(truck):
    path, data = ue.DATA + "DA_Warschau_Convoy", plan.read("forces.json")["convoy"]
    if not ue.EAL.does_asset_exist(path) and ue.EAL.duplicate_asset(CONVOY_TEMPLATE, path) is None:
        raise RuntimeError("could not make " + path)
    asset = unreal.load_asset(path)
    spec = unreal.ConvoyTruckSpec()
    for name, value in (("truck_class", truck.generated_class()), ("training_option", _option("Tank_ZilAmmo")), ("count", data["trucks"]),
                        ("calibrated_cruise_speed_cms", float(data["calibrated_cms"]))):
        spec.set_editor_property(name, value)
    tiers = []
    for tier in data["tiers"]:
        escorts = [unreal.ConvoyEscortSpec(unit=_option(unit), count=1, station=_enum(unreal.ConvoyStation, station))
                   for unit, station in tier["escorts"]]
        tiers.append(unreal.ConvoyGuardTier(tier_name=tier["name"], escorts=escorts, extra_trucks=0))
    speed, cargo = asset.get_editor_property("speed"), asset.get_editor_property("cargo")
    combat = asset.get_editor_property("combat")
    combat.set_editor_property("leash_distance", float(data["leash_cm"]))
    spacing = asset.get_editor_property("spacing")
    for side in ("flank_vehicle_offset", "flank_squad_offset"):
        spacing.set_editor_property(side, float(data["flank_cm"]))
    speed.set_editor_property("truck_speed_fraction", data["speed_fraction"])
    cargo.set_editor_property("resources_per_guard_point", {})
    for name, value in (("display_name", "Grain convoy"), ("trucks", [spec]), ("guard_tiers", tiers), ("speed", speed), ("cargo", cargo), ("combat", combat), ("spacing", spacing)):
        asset.set_editor_property(name, value)
    ue.save(path)


def _existing(what, classes):
    """The Poles come from another agent, so a missing one is only a note; it joins with the next run."""
    found = [path for path in classes if ue.EAL.does_asset_exist(path)]
    for path in sorted(set(classes) - set(found)):
        (ue.log if "/Pol/" in path else ue.problem)("%s: no Blueprint %s yet, left out" % (what, path))
    return found


def forces():
    asset, data = ue.data_asset("DA_Warschau_Forces", unreal.WarsawForces), plan.read("forces.json")
    rows = ["(Point=%s,StandAt=%s,Radius=%s,bIsDugIn=%s,Units=%s)" % (
        plan.quoted(name), plan.quoted(row.get("stand_at", "None")), row.get("radius", 1500), row.get("dug_in", False),
        plan.units_t3d(plan.units(row["units"]))) for name, row in data["garrisons"].items()]
    ue.put(asset, "Garrisons", "(" + ",".join(rows) + ")")
    ue.put(asset, "Posts", "(" + ",".join("(%s, (Posts=(%s)))" % (plan.quoted(name), ",".join(
        "(At=(X=%.1f,Y=%.1f),Yaw=%.2f,Fits=%s)" % (row["at"][0], row["at"][1], plan.turned(row["yaw"]), plan.FITS[row["fits"]])
        for row in rows)) for name, rows in plan.posts().items()) + ")")
    ue.put(asset, "RaidsByWeight", "(" + ",".join("(Units=%s)" % plan.units_t3d(plan.units(r)) for r in data["raids_by_weight"]) + ")")
    written = asset.get_editor_property("posts")
    if {str(k): len(v.get_editor_property("posts")) for k, v in written.items()} != {k: len(v) for k, v in plan.posts().items()}:
        ue.problem("DA_Warschau_Forces does not hold the posts of posts.json")
    for name, key in (("PragaProbe", "praga_probe"), ("LateDivision", "late_division"), ("BatteryGuns", "battery_guns")):
        ue.put(asset, name + ".Units", plan.units_t3d(plan.units(data[key])))
    for name, key in (("BatteryPits", "battery_pits"), ("PocketDefenders", "pocket_defenders"), ("PowerGuns", "power_guns")):
        classes = _existing(name, plan.units(data[key]))
        ue.put(asset, name, "(" + ",".join(plan.quoted(ue.ref(path) + "_C") for path in classes) + ")")
    ue.put(asset, "Convoy", plan.quoted(ue.ref(ue.DATA + "DA_Warschau_Convoy")))
    if ue.EAL.does_asset_exist(DEATH):
        ue.put(asset, "PurpleDeath", plan.quoted(ue.ref(DEATH)))
    ue.put(asset, "GrainTruck", plan.quoted(ue.ref(TRUCK) + "_C"))
    ue.save(ue.DATA + "DA_Warschau_Forces")


def _checkpoint(row):
    pockets = ",".join("(Food=%.4f,Trucks=%d,Life=%s,bIsBlocked=%s)" % (p["Food"], p["Trucks"], p["Life"], p["bIsBlocked"])
                       for p in (row["pockets"][name] for name in plan.POCKETS))
    fields = {"Name": plan.quoted(row["name"]), "LookAt": plan.quoted(row["look_at"]), "Stage": row["stage"], "Clock": row["clock"],
              "LandingHeldAt": row["held"], "bIsHqDeployed": row["hq"], "bIsGrainTruckCaptured": row["grain_truck"], "Pockets": "(%s)" % pockets,
              "DugSeconds": row["dug"], "Sites": "(%s)" % ",".join(row["sites"]),
              "DeadGarrisons": "(%s)" % ",".join(plan.quoted(n) for n in row["dead"]), "bIsBreached": row["breached"],
              "bIsBreachedBySecondWay": row["second_way"], "BurnedSeconds": row["burned"], "Force": plan.units_t3d(row["force"]),
              "ForcePoint": plan.quoted(row["point"]), "WaitingTrucks": row["waiting_trucks"]}
    return "(" + ",".join("%s=%s" % pair for pair in fields.items()) + ")"


def checkpoints():
    asset = ue.data_asset("DA_Warschau_Checkpoints", unreal.WarsawCheckpoints)
    rows = [_checkpoint(row) for row in plan.checkpoints()]
    ue.put(asset, "Checkpoints", "(" + ",".join(rows) + ")")
    ue.save(ue.DATA + "DA_Warschau_Checkpoints")


def _filled_map(name, native, field, rows):
    asset = ue.data_asset(name, native)
    ue.put(asset, field, plan.map_t3d(rows))
    found = len(asset.get_editor_property(field.lower()))
    if found != len(rows):
        ue.problem("%s holds %d of %d entries" % (name, found, len(rows)))
    ue.save(ue.DATA + name)
    ue.log("%s: %d" % (name, found))


def words():
    recorded = {}

    def has_asset(package):
        recorded.setdefault(package, ue.EAL.does_asset_exist(package))
        return recorded[package]
    _filled_map("DA_Warschau_Films", unreal.WarsawFilms, "Films", plan.films(has_asset))
    _filled_map("DA_Warschau_Cues", unreal.WarsawCues, "Cues", plan.cues(has_asset))
    ue.log("voice lines: %d of %d exist" % (sum(recorded.values()), len(recorded)))


def director():
    path = ue.STAGES + "BP_WarsawDirector"
    made = ue.blueprint(path, unreal.WarsawDirector)
    for name in ("Tuning", "Layout", "Forces", "Checkpoints", "Cues", "Films"):
        ue.put(made, name, ue.ref(ue.DATA + "DA_Warschau_" + name))
        if "DA_Warschau_" + name not in ue.TEXT.get_text(made, name):
            ue.problem("BP_WarsawDirector did not take " + name)
    ue.save(path)


def run():
    tuning()
    convoy(grain_truck())
    forces()
    checkpoints()
    words()
    director()
