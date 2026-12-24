"""Read-only: export the live Soviet Bofors pit, gun, ammo and materials' textures to Saved/RusBoforsPit/source and log the layout.
Headless: UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -nullrhi"""
import json, os
import unreal
OUT = "D:/UE5Projects/RTS_Survival/Saved/RusBoforsPit/source/"
R = "/Game/RTS_Survival/Blueprints/"
B = R + "Buildings/BuildingExpansions/"
log = lambda m: unreal.log("BP_EXPORT " + str(m))
reg = unreal.AssetRegistryHelpers.get_asset_registry()
info = {"meshes": {}, "materials": {}, "bps": {}}
lib = unreal.SubobjectDataBlueprintFunctionLibrary
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
meshes = {B + "RusBunkers/WeaponPosition/WeaponPosition", R + "Turrets/EmbeddedTurrets/Bofors/Meshes/SM_Bofors_Base",
          R + "Squads/TeamWeapons/Soviet/Bofors40MM/SM_Bofors_Wreck"}  # static copy of the gun; skeletal export needs a RHI
EXTRA = [l.strip() for l in open(OUT + "extra_meshes.txt") if l.strip()] if os.path.exists(OUT + "extra_meshes.txt") else []
meshes |= set(EXTRA)
soldier = [str(x.package_name) for x in reg.get_assets_by_path("/Game/RTS_Survival", True) if str(x.asset_name) == "SK_RussianSoldier"]
for bp in (B + "RusBunkers/Rus_BXP_Bofors", R + "Turrets/EmbeddedTurrets/Bofors/RTS_BP_EmbTurret_Bofors",
           R + "Squads/TeamWeapons/Soviet/Bofors40MM/Rus_TW_Bofors"):
    a = unreal.load_asset(bp); rows = []
    for h in sds.k2_gather_subobject_data_for_blueprint(a):
        o = lib.get_object_for_blueprint(lib.get_data(h), a)
        if o is None: continue
        row = {"name": o.get_name(), "class": o.get_class().get_name()}
        if isinstance(o, unreal.SceneComponent):
            l, r, s = (o.get_editor_property(p) for p in ("relative_location", "relative_rotation", "relative_scale3d"))
            row.update(loc=[l.x, l.y, l.z], rot=[r.roll, r.pitch, r.yaw], scale=[s.x, s.y, s.z])
        for p in ("static_mesh", "skeletal_mesh_asset", "child_actor_class"):
            try:
                m = o.get_editor_property(p)
                if m: row[p] = m.get_path_name()
                if m and p == "static_mesh": meshes.add(m.get_path_name().split(".")[0])
            except Exception: pass
        if row["class"].endswith("CrewComponent"):
            for p in ("crew_tag", "props", "crew"):
                try: row[p] = str(o.get_editor_property(p))
                except Exception: pass
        rows.append(row)
    info["bps"][bp.split("/")[-1]] = rows
for p in soldier:
    info["soldier"] = [p, [str(m.material_interface.get_path_name()) for m in unreal.load_asset(p).materials]]
mats = {m.split(".")[0] for m in info.get("soldier", ["", []])[1]} | {B + "RusBunkers/Materials/" + n for n in ("MI_SovietConcrete", "MI_Rus_BunkerConcrete_05", "M_RusBunker_Concrete", "M_Rus_CamoNet")}
texs = {R + "GroundVehicles/TrackBasedVehicle/MasterMaterials/FactionFlags/T_FactionFlag_SovietStar",
        B + "RusBuildings/FactoryA2/Marks/T_RusFactoryMark_Star15"}
opt = unreal.AssetRegistryDependencyOptions()
def deps(p, seen, depth=0):
    if p in seen or depth > 4: return
    seen.add(p)
    for d in (reg.get_dependencies(p, opt) or []):
        d = str(d)
        if not d.startswith("/Game"): continue
        x = reg.get_assets_by_package_name(d)
        c = str(x[0].asset_class_path.asset_name) if x else ""
        if c == "Texture2D": seen.add(d); found.add(d)
        elif c.startswith("Material"): deps(d, seen, depth + 1)
def export(o, f, ex, opts=None):
    t = unreal.AssetExportTask(); t.object = o; t.filename = OUT + f; t.automated = True; t.prompt = False; t.replace_identical = True
    t.exporter = ex; t.options = opts
    return unreal.Exporter.run_asset_export_task(t)
for m in sorted(meshes):
    o = unreal.load_asset(m)
    if o is None or m.startswith("/Engine"): log("skip " + m); continue
    n = m.split("/")[-1]; fo = unreal.FbxExportOption(); fo.collision = False; fo.level_of_detail = False
    sk = isinstance(o, unreal.SkeletalMesh)
    sl = o.materials if sk else o.static_materials
    e = {"path": m, "slots": [[str(s.material_slot_name), s.material_interface.get_path_name() if s.material_interface else None] for s in sl]}
    if not sk:
        b = o.get_bounding_box(); e["box"] = [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z]
        e["tris"] = o.get_num_triangles(0)
    e["ok"] = export(o, n + ".fbx", unreal.SkeletalMeshExporterFBX() if sk else unreal.StaticMeshExporterFBX(), fo)
    info["meshes"][n] = e
    for s in e["slots"]:
        if s[1]: mats.add(s[1].split(".")[0])
for m in sorted(mats):
    found = set(); deps(m, set()); texs |= found; info["materials"][m] = sorted(found)
json.dump(info, open(OUT + "info.json", "w"), indent=1)
WANT = ("T_concrete2_bc", "T_SandBag_DesertColor", "T_RussianSoldierAtlas_Diffuse", "T_bofors_DesertCamo",
        "bofors40mm_Normal_OpenGL", "bofors40mm_RAOM", "RussianCamoNet_Base", "T_FactionFlag_SovietStar", "T_RusFactoryMark_Star15", "T_ger_AmmoBox_Base", "T_Messing_Base",
        "T_SovietConcrete_Camoe")
for t in sorted(x for x in texs if x.split("/")[-1] in WANT):
    o = unreal.load_asset(t)
    if o: log("tex %s %s" % (t, export(o, t.split("/")[-1] + ".tga", unreal.TextureExporterTGA())))
json.dump(info, open(OUT + "info.json", "w"), indent=1)
log("DONE")
