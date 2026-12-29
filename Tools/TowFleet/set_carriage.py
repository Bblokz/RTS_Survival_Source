"""Editor commandlet Python: writes guns/<mesh>.json into the mesh as TowedCarriageData and reads it back.
TOW_GUNS=SK_A,SK_B says which; TOW_CHECK=1 only reads."""
import json, os
import unreal
HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/TowFleet/"
POSES = json.load(open("D:/UE5Projects/RTS_Survival/Saved/TowFleet/poses.json"))
ROLES = {"Fixed": unreal.TowedAxleRole.FIXED, "Steered": unreal.TowedAxleRole.STEERED, "Roller": unreal.TowedAxleRole.ROLLER}
CHECK = os.environ.get("TOW_CHECK") == "1"
vector = lambda v: unreal.Vector(*v)


def bone_pose(name, bone, centre):
    if name not in POSES:  # a travelling carriage: its bones stand on the wheel centres
        return unreal.Transform(location=vector(centre))
    row = POSES[name]["bones"][bone]["packed"]
    return unreal.Transform(location=vector(row["at"]), rotation=unreal.Quat(*row["quat"]).rotator(), scale=vector(row["scale"]))


def write(name, spec, data):
    if "travel_carriage" in spec:
        data.set_editor_property("travel_carriage", unreal.load_asset(spec["travel_carriage"]))
        data.set_editor_property("height_on_travel_carriage", spec["height_on_travel_carriage"])
        return
    layout, tuning = unreal.TowedCarriageLayout(), unreal.TowedCarriageTuning()
    axles = []
    for row in spec["axles"]:
        axle = unreal.TowedCarriageAxle()
        for side in ("left", "right"):
            axle.set_editor_property(side + "_bone", row[side + "_bone"])
            axle.set_editor_property(side + "_centre", vector(row[side + "_centre"]))
            axle.set_editor_property(side + "_bone_pose", bone_pose(name, row[side + "_bone"], row[side + "_centre"]))
        axle.set_editor_property("radius", row["radius"])
        axle.set_editor_property("track_thickness", row.get("track_thickness", 0.0))
        axle.set_editor_property("role", ROLES[row["role"]])
        axle.set_editor_property("carries_weight", row["carries_weight"])
        axles.append(axle)
    layout.set_editor_property("axles", axles)
    for field in ("tow_eye", "centre_of_mass", "hull_size"):
        layout.set_editor_property(field, vector(spec[field]))
    layout.set_editor_property("drawbar_play", spec["drawbar_play"])
    for field, value in spec.get("tuning", {}).items():
        tuning.set_editor_property(field, value)
    data.set_editor_property("layout", layout)
    data.set_editor_property("tuning", tuning)


for name in os.environ["TOW_GUNS"].split(","):
    spec = json.load(open(HERE + "guns/" + name + ".json"))
    mesh = unreal.load_asset(spec["mesh"])
    present = list(mesh.get_editor_property("asset_user_data"))
    mine = [d for d in present if isinstance(d, unreal.TowedCarriageData)]
    if not CHECK:
        data = mine[0] if mine else unreal.new_object(unreal.TowedCarriageData, mesh)
        write(name, spec, data)
        if not mine:
            mesh.set_editor_property("asset_user_data", present + [data])
        mesh.modify()
        saved = unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
        print("ZZ", name, "saved" if saved else "NOT SAVED")
    mine = [d for d in mesh.get_editor_property("asset_user_data") if isinstance(d, unreal.TowedCarriageData)]
    print("ZZ", name, "carriages:", len(mine), mine[0].get_editor_property("travel_carriage"),
          mine[0].get_editor_property("layout").export_text() if mine else "")
