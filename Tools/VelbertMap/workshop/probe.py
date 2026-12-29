"""Sizes, triangles, slots of candidate meshes and PNG / FBX exports for the Blender previews (read only). WS_MODE=list|export, WS_FILE=<txt with paths>."""
import json
import os

import unreal

OUT = "V:/RR_Velbert/workshop/probe/"
REG = unreal.AssetRegistryHelpers.get_asset_registry()
MODE = os.environ.get("WS_MODE", "list")
G = "/Game/RTS_Survival/Blueprints/"


def meshes(words, roots, cls="StaticMesh"):
    out = []
    for root in roots:
        for a in REG.get_assets_by_path(root, True):
            if str(a.asset_class_path.asset_name) == cls and (not words or any(w.lower() in str(a.asset_name).lower() for w in words)):
                out.append(str(a.package_name))
    return sorted(set(out))


def row(path):
    m = unreal.load_asset(path)
    if m is None:
        return None
    if isinstance(m, unreal.SkeletalMesh):
        b = m.get_bounds()
        o, e = b.origin, b.box_extent
        return dict(path=path, lo=[round(v) for v in (o.x - e.x, o.y - e.y, o.z - e.z)], hi=[round(v) for v in (o.x + e.x, o.y + e.y, o.z + e.z)], tris=-1,
                    mats=[s.material_interface.get_path_name().split(".")[0] if s.material_interface else None for s in m.materials])
    b = m.get_bounding_box()
    return dict(path=path, lo=[round(b.min.x), round(b.min.y), round(b.min.z)], hi=[round(b.max.x), round(b.max.y), round(b.max.z)], tris=m.get_num_triangles(0),
                lods=m.get_num_lods(), mats=[s.material_interface.get_path_name().split(".")[0] if s.material_interface else None for s in m.static_materials])


def export(path, folder):
    a = unreal.load_asset(path)
    t = unreal.AssetExportTask()
    t.object, t.automated, t.prompt, t.replace_identical = a, True, False, True
    if isinstance(a, unreal.Texture2D):
        t.filename, t.exporter = folder + a.get_name() + ".png", unreal.TextureExporterPNG()
    else:
        t.filename = folder + a.get_name() + ".fbx"
        t.exporter = unreal.StaticMeshExporterFBX() if isinstance(a, unreal.StaticMesh) else unreal.SkeletalMeshExporterFBX()
        o = unreal.FbxExportOption()
        for k, v in dict(level_of_detail=False, collision=False, vertex_color=False).items():
            o.set_editor_property(k, v)
        t.options = o
    unreal.log("WSP export %s %s" % (path, unreal.Exporter.run_asset_export_task(t)))


if MODE == "list":
    paths = meshes(["TrainingPreview"], [G + "GroundVehicles"]) + meshes(["Hull", "Turret", "Track", "Engine", "Barrel", "Wheel", "Weapon"], [G + "GroundVehicles/TrackBasedVehicle/Ger_" + k for k in ("Heavy", "Medium", "Light")])
    paths += meshes(["Tracks", "Turret", "Weapon"], [G + "GroundVehicles/TrackBasedVehicle/Ger_Heavy", G + "GroundVehicles/TrackBasedVehicle/Ger_Medium"], "SkeletalMesh")
    paths += meshes([], [G + "Buildings/ShieldRail/Meshes", "/Game/LowPolyForest/Models/Train_Tracks", "/Game/LowPolyForest/Models/Vehicles", G + "GroundVehicles/Trains", G + "GroundVehicles/SupplyTruck",
                         G + "Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared", G + "Environment/Wrack/Kit", "/Game/Hangar/Meshes", G + "Environment/ScavengeObjects"])
    paths += meshes(["Train", "RailRoad", "CamoNet", "Camo_Net", "Netting", "Scrap", "Coal", "Crane", "Hoist", "Workbench", "Anvil", "Toolbox", "Welding", "Trolley", "Winch", "Gantry"], ["/Game"])
    rows = [r for r in (row(p) for p in dict.fromkeys(paths)) if r]
    json.dump(rows, open(OUT + "meshes.json", "w"), indent=0)
    unreal.log("WSP rows %d" % len(rows))
    tex = []
    for root in ("/Game",):
        for a in REG.get_assets_by_path(root, True):
            n = str(a.asset_name).lower()
            if str(a.asset_class_path.asset_name) == "Texture2D" and any(w in n for w in ("brick", "stone_wall", "stonewall", "slate", "plaster", "timber", "plank", "corrug", "rust", "roof", "gravel", "ballast", "coal", "wood_")):
                tex.append(str(a.package_name))
    json.dump(tex, open(OUT + "textures.json", "w"), indent=0)
else:
    for line in open(os.environ["WS_FILE"], encoding="utf-8"):
        if line.strip():
            try:
                export(line.strip(), OUT + ("tex/" if "/T_" in line or line.startswith("T ") else "mesh/"))
            except Exception as error:  # noqa: BLE001
                unreal.log("WSP FAILED %s %s" % (line, error))
unreal.log("WSP DONE")
