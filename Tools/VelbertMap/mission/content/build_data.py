"""Fills every data asset of the mission except the layout: tuning, strip material, forces, checkpoints, films, messages, director.

The values stand in the JSON files next to this script and in Tools/VelbertMap/cinema; a run writes them again over the assets.
"""
import re

import unreal

import plan
import ue

STRIP = ue.DATA + "M_Velbert_Strip"
RING = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/ShellRing/M_Velbert_ShellRing"
INFANTRY_RING = ue.DATA + "InfantryRing/M_Velbert_InfantryRing"


def strip_material():
    """Dashes on the ground beside the road of the column: unlit, one colour that the code sets. Made once."""
    if ue.EAL.does_asset_exist(STRIP):
        return
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Velbert_Strip", ue.DATA.rstrip("/"), unreal.Material, unreal.MaterialFactoryNew())
    if material is None:
        raise RuntimeError("could not make " + STRIP)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    edit = unreal.MaterialEditingLibrary
    colour = edit.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -300, 0)
    colour.set_editor_property("parameter_name", "Color")
    colour.set_editor_property("default_value", unreal.LinearColor(1.0, 0.6, 0.1, 1.0))
    if not edit.connect_material_property(colour, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        ue.problem("M_Velbert_Strip: the colour is not connected")
    edit.recompile_material(material)
    ue.save(STRIP)


def tuning():
    asset, data = ue.data_asset("DA_Velbert_Tuning", unreal.VelbertTuning), plan.read("tuning.json")
    rows = ["(%s, (%s))" % (name, ",".join("%s=%s" % pair for pair in row.items())) for name, row in data["difficulties"].items()]
    ue.put(asset, "Difficulties", "(" + ",".join(rows) + ")")
    ue.put(asset, "Payout", "(" + ",".join("%s=%d" % pair for pair in data["payout"].items()) + ")")
    for name, key in (("DummyCost", "dummy_cost"), ("BridgeCost", "bridge_cost")):
        ue.put(asset, "World." + name, "(" + ",".join("(%s, %d)" % pair for pair in data[key].items()) + ")")
    ue.put(asset, "Clock.Attacks.LaterSeconds", "(%s)" % ",".join("%.1f" % value for value in data["attacks_later"]))
    ue.put(asset, "World.StripMaterial", plan.quoted(ue.ref(STRIP)))
    ue.put(asset, "World.ShellRingMaterial", plan.quoted(ue.ref(RING)))
    # Only the material: the switch World.bShowsInfantryRings belongs to whoever edits the asset.
    ue.put(asset, "World.InfantryRingMaterial", plan.quoted(ue.ref(INFANTRY_RING)))
    ue.save(ue.DATA + "DA_Velbert_Tuning")


def _posts():
    return "(" + ",".join("(%s, (Posts=(%s)))" % (plan.quoted(name), ",".join(
        "(At=(X=%.1f,Y=%.1f),Yaw=%.2f,Fits=%s)" % (row["at"][0], row["at"][1], plan.turned(row["yaw"]), plan.FITS[row["fits"]])
        for row in rows)) for name, rows in plan.posts().items()) + ")"


def _groups(rows):
    return "(" + ",".join("(Units=%s)" % plan.units_t3d(plan.units(row)) for row in rows) + ")"


def forces():
    asset, data = ue.data_asset("DA_Velbert_Forces", unreal.VelbertForces), plan.read("forces.json")
    rows = ["(Point=%s,StandAt=%s,Radius=%s,bIsDugIn=%s,Units=%s)" % (
        plan.quoted(name), plan.quoted(row.get("stand_at", "None")), row.get("radius", 1500), row.get("dug_in", False),
        plan.units_t3d(plan.units(row["units"]))) for name, row in data["garrisons"].items()]
    ue.put(asset, "Garrisons", "(" + ",".join(rows) + ")")
    ue.put(asset, "Posts", _posts())
    written = {str(k): len(v.get_editor_property("posts")) for k, v in asset.get_editor_property("posts").items()}
    if written != {k: len(v) for k, v in plan.posts().items()}:
        ue.problem("DA_Velbert_Forces does not hold the posts of posts.json")
    ue.put(asset, "Attacks", _groups(data["attacks"]))
    ue.put(asset, "SmallAttacks", _groups(data["small_attacks"]))
    for name, key in (("Division", "division"), ("DivisionReserve", "division_reserve"), ("Howitzers", "howitzers"),
                      ("HowitzerEscort", "howitzer_escort"), ("AmmoTruck", "ammo_truck"), ("Column", "column"),
                      ("RescueSquad", "rescue_squad")):
        ue.put(asset, name + ".Units", plan.units_t3d(plan.units(data[key])))
    ue.put(asset, "RepairedTanks", "(" + ",".join("(%s, (Units=%s))" % (faction, plan.units_t3d(plan.units(row)))
                                                  for faction, row in data["repaired_tanks"].items()) + ")")
    if len(asset.get_editor_property("repaired_tanks")) != len(data["repaired_tanks"]):
        ue.problem("DA_Velbert_Forces lacks repaired tanks")
    if not ue.EAL.does_asset_exist(data["spotter_plane"]):
        ue.problem("no spotter plane " + data["spotter_plane"])
    ue.put(asset, "SpotterPlane", plan.quoted(ue.ref(data["spotter_plane"]) + "_C"))
    ue.save(ue.DATA + "DA_Velbert_Forces")


def _checkpoint(row):
    lie = "(bIsLit=%s,Dummies=(%s),Conviction=%.1f,FromWrecks=%.1f)" % (row["lit"], ",".join(row["dummies"]), row["conviction"], row["wrecks"])
    fields = {"Name": plan.quoted(row["name"]), "LookAt": plan.quoted(row["look_at"]), "Stage": row["stage"], "Clock": row["clock"],
              "StageClock": row["stage_clock"], "FlightIn": row["flight_in"], "bIsHqDeployed": row["hq"], "bIsDark": row["dark"],
              "Sites": "(%s)" % ",".join(row["sites"]), "bIsBridgeMended": row["bridge"], "Lie": lie, "AttacksSent": row["attacks"],
              "bAreGunsMoving": row["guns_moving"], "LostMills": "(%s)" % ",".join(str(mill) for mill in row["lost_mills"]),
              "LiesFallen": row["lies_fallen"], "bAreGunsDestroyed": row["guns_destroyed"], "ColumnIn": row["column_in"], "Clues": row["clues"],
              "HoldLeft": row["hold_left"], "RepairPoints": "%.1f" % row["repair"], "TanksRepaired": row["tanks"], "DeadGarrisons": "(%s)" % ",".join(plan.quoted(name) for name in row["dead"]),
              "Force": plan.units_t3d(row["force"]), "ForcePoint": plan.quoted(row["point"])}
    return "(" + ",".join("%s=%s" % pair for pair in fields.items()) + ")"


def checkpoints():
    asset = ue.data_asset("DA_Velbert_Checkpoints", unreal.VelbertCheckpoints)
    ue.put(asset, "Checkpoints", "(" + ",".join(_checkpoint(row) for row in plan.checkpoints()) + ")")
    if len(asset.get_editor_property("checkpoints")) != len(plan.checkpoints()):
        ue.problem("DA_Velbert_Checkpoints lacks checkpoints")
    ue.save(ue.DATA + "DA_Velbert_Checkpoints")


SPAWNER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner"
SPAWNER_LISTS = ["Setup%s%sVehicles" % (weight, side) for weight in ("Light", "Medium", "Heavy") for side in ("Rus", "Ger")] + ["SetupRusSquads", "SetupGerSquads"]


def unit_types():
    """Every unit type in our data must be one the unit spawner can make: SU-152 is in the enum and has no Blueprint."""
    spawner = unreal.load_asset(SPAWNER).generated_class()
    known = {}
    for name in SPAWNER_LISTS:
        known.update(re.findall(r'(?:Tank|Squad)Subtype=(\w+),UnitClass="?([^",)]+)', ue.TEXT.get_text(spawner, name)))
    used = set()
    for asset, fields in (("DA_Velbert_Forces", ("Garrisons", "Attacks", "SmallAttacks", "Division", "DivisionReserve", "Howitzers",
                                                 "HowitzerEscort", "AmmoTruck", "Column", "RepairedTanks", "RescueSquad")), ("DA_Velbert_Checkpoints", ("Checkpoints",))):
        for field in fields:
            found = set(re.findall(r"(?:Vehicle|Squad)Subtype=(\w+)", ue.TEXT.get_text(unreal.load_asset(ue.DATA + asset), field)))
            if not found:
                ue.problem("%s.%s names no unit" % (asset, field))
            used |= found
    used -= {"Tank_None", "Squad_None"}
    for name in sorted(used):
        path = known.get(name, "")
        if not path:
            ue.problem("the unit spawner has no Blueprint for " + name)
        elif not ue.EAL.does_asset_exist(re.sub(r"^.*?(/Game/[^.']+).*$", r"\1", path)):
            ue.problem("the Blueprint of %s is missing: %s" % (name, path))
    ue.log("unit types: %d used, %d known to the spawner" % (len(used), len(known)))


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
    _filled_map("DA_Velbert_Films", unreal.VelbertFilms, "Films", plan.films(has_asset))
    _filled_map("DA_Velbert_Cues", unreal.VelbertCues, "Cues", plan.cues(has_asset))
    ue.log("voice lines: %d of %d exist" % (sum(recorded.values()), len(recorded)))


DIRECTOR_DATA = ("Tuning", "Layout", "Forces", "Checkpoints", "Cues", "Films")


def director():
    path = ue.STAGES + "BP_VelbertDirector"
    made = ue.blueprint(path, unreal.VelbertDirector)
    for name in DIRECTOR_DATA:
        ue.put(made, name, ue.ref(ue.DATA + "DA_Velbert_" + name))
    # Without a compile after the values an actor placed in this process starts without them, and the map keeps it that way.
    unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(path))
    made = unreal.load_asset(path).generated_class()
    for name in DIRECTOR_DATA:
        if "DA_Velbert_" + name not in ue.TEXT.get_text(made, name):
            ue.problem("BP_VelbertDirector did not take " + name)
    ue.save(path)


def run():
    strip_material()
    tuning()
    forces()
    checkpoints()
    unit_types()
    words()
    director()
