"""SK_Wrack hangar plating that heavy tanks break (2026-12-12; design: "Heavy tanks can break the hangar plating on both
long sides for a third, straight lane").

Blueprints BP_WRK_Plating_A/B: copies of BP_Dest_PostApo_ConcreteFence on the fence breach system, like the cathedral's
heavy blocks (dom_r6_build.py, group coverH): AnySideHeavy, heavy vehicles of every player break them; infantry, light
and medium vehicles go round (baked nav area RTS_NavArea_BlockCharLightMedium). Meshes are the kit's
SM_WRK_Plating_A/B (wr_map_build.step_kit); their wall line, thickness and aim points come from wrk_kit.json. Shell
holes on a masked field copy of M_WRK_SteelScorch (the scorched wall steel, 2026-12-12). Health from their own table DT_WRK_Plating.

Run in an editor that has no placed piece loaded, after wr_map_build.step_kit() and before the dressing step:
    import wr_breach_build as B; print(B.run())
"""
import json
import os
import sys

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/"
for _p in (TOOLS + "SkirmishMaps", TOOLS + "BerlinMap/garden", TOOLS + "WallChunks"):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import garden_walls_build as GW                # noqa: E402  (source Blueprint, dust, sound settings, mesh template)
import make_wall_field_holes_material as F     # noqa: E402  (field master builder)
import wr_map_build as WM                      # noqa: E402

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
KIT_HOME = WM.KIT_HOME
MATS = KIT_HOME + "/Materials"
HOME = ENV + "Wrack/Breach"
SHARED_DT = ENV + "DestructableEnvActor/DestructableData/DT_RTS_DestructableEnvActorData"
DT_PATH = HOME + "/DT_WRK_Plating"
NAV = "/Game/RTS_Survival/Blueprints/Nav/SpecificNavTypeBlockers/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Wrack/"
EDITS = OUT + "breach_health_pin_edits.json"
REPORT = OUT + "breach_build_report.json"
METAL_SOUND = "/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingMetal/MetalObject/Cue_MetalObj_Destruction"
FIELD_MI = "MI_WRK_Steel_HolesField"
ARGS = {"AnySideHeavy": 1, "HeavyOnly": 1, "Unowned": 1, "Crumble": 1, "MeshNoNav": "StaticMesh", "SideMargin": 40,
        "VSlope": 0.3, "EdgeBand": 80, "StubHeight": 25, "RubblePieces": 22, "RubbleMaxScale": 1.6, "HeavyShare": 0.45}
NAV_AREA = NAV + "RTS_NavArea_BlockCharLightMedium"
HEALTH = {"SM_WRK_Plating_A": 2600.0, "SM_WRK_Plating_B": 2400.0}
DEBRIS = "|".join(KIT_HOME + "/SM_WRK_Debris_" + k for k in "ABC")


def load_kit():
    kit = json.load(open(WM.KIT_SRC + "wrk_kit.json"))["meshes"]
    return {k: v for k, v in kit.items() if v.get("group") == "plating"}


def bp_name(mesh_name):
    return "BP_" + mesh_name[3:]                # SM_WRK_Plating_A -> BP_WRK_Plating_A


def row_name(mesh_name):
    return "Dest_" + mesh_name[3:]


def step_materials(rebuild=False):
    """The masked hole-field copy of the steel master and a two-sided instance of it with rusted-steel insides."""
    WM.kit_materials(False)
    field = F.field_master_for(MATS + "/M_WRK_SteelScorch", rebuild=rebuild)   # the plating is a wall: scorched steel
    path = MATS + "/" + FIELD_MI
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        FIELD_MI, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, field)
    MEL.set_material_instance_scalar_parameter_value(mi, F.REBAR, 0.0)
    MEL.set_material_instance_scalar_parameter_value(mi, F.INNER_DARKEN, 0.6)
    MEL.set_material_instance_vector_parameter_value(mi, F.INNER_COLOR, unreal.LinearColor(0.07, 0.045, 0.03, 1.0))
    overrides = mi.get_editor_property("base_property_overrides")
    overrides.set_editor_property("override_two_sided", True)
    overrides.set_editor_property("two_sided", True)
    mi.set_editor_property("base_property_overrides", overrides)
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi, False)
    return path


def ensure_piece(name, mesh_name, health, aim):
    path = HOME + "/" + name
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(GW.SOURCE_BP, path)
    if bp is None:
        raise RuntimeError("could not create " + path)
    comp = GW._mesh_template(bp)
    comp.set_editor_property("static_mesh", unreal.load_asset(KIT_HOME + "/" + mesh_name))
    comp.set_editor_property("override_materials", [])
    comp.set_editor_property("relative_location", unreal.Vector(0, 0, 0))
    comp.set_editor_property("relative_rotation", unreal.Rotator(0, 0, 0))
    comp.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
    comp.set_editor_property("receives_decals", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("health", float(health))
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(float(x), float(y), float(z)) for x, y, z in aim])
    return bp


def step_pieces(field_path, save=True):
    done = []
    for mesh_name, spec in load_kit().items():
        name, health = bp_name(mesh_name), HEALTH[mesh_name]
        bp = ensure_piece(name, mesh_name, health, spec["aim_cm"])
        thickness = float(spec["thickness_cm"])
        extra = " ".join("%s=%s" % kv for kv in ARGS.items())
        line = ";".join("%d,%d" % (round(x), round(y)) for x, y in spec["path_cm"])
        field = "|".join([field_path] * len(spec["slot_names"]))
        command = ("RTS.WallBreach.ConfigureRusWall Blueprint=%s/%s Materials=%s Path=%s Thickness=%d NavHalfDepth=%d %s "
                   "SetDebris=%s NavArea=%s Dust=%s Sound=%s Attenuation=%s Concurrency=%s%s"
                   % (HOME, name, field, line, thickness, thickness / 2.0 + 15.0, extra, DEBRIS, NAV_AREA, GW.DUST,
                      METAL_SOUND, GW.ATTENUATION, GW.CONCURRENCY, "" if save else " NoSave=1"))
        unreal.log_warning("WR_BREACH " + command)
        unreal.SystemLibrary.execute_console_command(None, command)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("health", float(health))
        if save:
            EAL.save_loaded_asset(bp, False)
        done.append(name)
    return done


def step_health():
    """Own health table and the copied GetDataTableRow pins pointed at it (garden_walls_health.py)."""
    table = unreal.load_asset(DT_PATH) if EAL.does_asset_exist(DT_PATH) else EAL.duplicate_asset(SHARED_DT, DT_PATH)
    wanted = {row_name(mesh): health for mesh, health in HEALTH.items()}
    rows = [{"Name": name, "Health": health} for name, health in wanted.items()]
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
        raise RuntimeError("could not fill " + DT_PATH)
    after = {row["Name"]: row["Health"] for row in json.loads(table.export_to_json_string())}
    if after != wanted:
        raise RuntimeError("table holds %s, wanted %s" % (after, wanted))
    if not EAL.save_loaded_asset(table, False):
        raise RuntimeError("could not save " + DT_PATH)
    entries = []
    for mesh in HEALTH:
        for graph in ("EventGraph", "UserConstructionScript"):
            for node in ["K2Node_GetDataTableRow_%d" % i for i in range(6)]:
                entries.append({"blueprint": HOME + "/" + bp_name(mesh),
                                "edits": [{"graph": graph, "node": node, "pin": "DataTable",
                                           "value": DT_PATH + "." + DT_PATH.split("/")[-1]},
                                          {"graph": graph, "node": node, "pin": "RowName", "value": row_name(mesh)}]})
    json.dump(entries, open(EDITS, "w"), indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.Blueprint.SetPinDefaults " + EDITS)
    return after


def verify():
    out, bad = [], []
    for mesh_name in load_kit():
        path = HOME + "/" + bp_name(mesh_name)
        if not EAL.does_asset_exist(path):
            bad.append(path + " missing")
            continue
        cdo = unreal.get_default_object(unreal.load_asset(path).generated_class())
        out.append("%s health %.0f" % (bp_name(mesh_name), cdo.get_editor_property("health")))
    return out + ["PROBLEMS: %s" % (bad or "none")]


def run(save=True):
    os.makedirs(OUT, exist_ok=True)
    report = {"materials": step_materials()}
    report["pieces"] = step_pieces(report["materials"], save)
    report["health"] = step_health() if save else "skipped (NoSave)"
    report["verify"] = verify()
    json.dump(report, open(REPORT, "w"), indent=1)
    return json.dumps(report, indent=1)
