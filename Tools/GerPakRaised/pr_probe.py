"""Probe assets for the wall weapon platform concepts. Headless: -run=pythonscript -nullrhi. Writes Saved/SkirmishAI/WallPlatform/probe.json."""
import json, os
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "GerPakRaised"); os.makedirs(OUT, exist_ok=True)
B = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
G = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
T = "/Game/RTS_Survival/Blueprints/Environment/Trenches/"
BPS = [G + "Ger_BXP_GerPit_Pak40", G + "Turrets/RTS_BP_EmbTurret_GerPit_Pak40", G + "Ger_BXP_GerPit_Panzerschreck",
       G + "Turrets/RTS_BP_EmbTurret_GerPit_Panzerschreck", G + "RailPakBunker/Ger_BXP_RailPakBunker", T + "FieldTrench/BP_FieldTrench"]
MESHES = [G + "Meshes/SM_GerPit_Pak", G + "Meshes/SM_GerPit_Pak_TrenchNeck_Rear", G + "Meshes/SM_GerPanzerschreckPit",
          G + "RailPakBunker/Meshes/SM_GerRailPakBunker", T + "FieldTrench/Meshes/SM_FieldTrench_Straight_500_A",
          T + "FieldTrench/Meshes/SM_FieldTrench_Straight_250_A", T + "FieldTrench/Meshes/SM_FieldTrench_End",
          T + "TrenchPositions/Meshes/SM_TrenchPosition_Step", T + "TrenchPositions/Meshes/SM_TrenchPosition_GunPost",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/PZ38TTurretBunker/Mesh/SM_BF_PZ38T_TurretBunker"]
MATS = ["/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/Flak88Bunker/Mesh/MI_BF_Flak88Bunker_Concrete",
        "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/FlakBunker/Material/MI_GerFlakBunker",
        "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/MI_BF_SootedFortress_UVTile",
        "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/MI_BF_Props_1"]
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); SLIB = unreal.SubobjectDataBlueprintFunctionLibrary
v = lambda x: [round(x.x, 1), round(x.y, 1), round(x.z, 1)]
def mesh_info(m):
    if m is None: return None
    d = {"path": m.get_path_name()}
    try:
        bb = m.get_bounding_box(); d["min"], d["max"] = v(bb.min), v(bb.max)
    except Exception:
        try:
            b = m.get_bounds(); d["origin"], d["extent"] = v(b.origin), v(b.box_extent)
        except Exception as e: d["err"] = str(e)
    mats = []
    try:
        for s in m.get_editor_property("static_materials"): mats.append(str(s.material_interface.get_path_name() if s.material_interface else None))
    except Exception:
        try:
            for s in m.get_editor_property("materials"): mats.append(str(s.material_interface.get_path_name() if s.material_interface else None))
        except Exception: pass
    d["mats"] = mats
    return d
res = {"bps": {}, "meshes": {}, "mats": {}}
for p in BPS:
    bp = unreal.load_asset(p)
    if bp is None: res["bps"][p] = "missing"; continue
    comps = []
    try:
        handles = SDS.k2_gather_subobject_data_for_blueprint(bp)
        for h in handles:
            o = SLIB.get_object(SLIB.get_data(h))
            if o is None: continue
            e = {"name": o.get_name(), "class": o.get_class().get_name()}
            if isinstance(o, unreal.SceneComponent):
                e["loc"] = v(o.get_editor_property("relative_location")); r = o.get_editor_property("relative_rotation"); e["rot"] = [round(r.pitch,1), round(r.yaw,1), round(r.roll,1)]; e["scale"] = v(o.get_editor_property("relative_scale3d"))
                try: e["attach"] = str(o.get_attach_parent().get_name()) if o.get_attach_parent() else None
                except Exception: pass
            if isinstance(o, unreal.StaticMeshComponent): e["mesh"] = mesh_info(o.get_editor_property("static_mesh")); e["overrides"] = [str(m.get_path_name()) if m else None for m in o.get_editor_property("override_materials")]
            if isinstance(o, unreal.SkeletalMeshComponent): e["mesh"] = mesh_info(o.get_editor_property("skeletal_mesh_asset"))
            if isinstance(o, unreal.ChildActorComponent):
                c = o.get_editor_property("child_actor_class"); e["child"] = c.get_path_name() if c else None
            comps.append(e)
    except Exception as ex: comps.append({"err": str(ex)})
    res["bps"][p] = {"comps": comps}
for p in MESHES:
    m = unreal.load_asset(p); res["meshes"][p] = mesh_info(m) if m else "missing"
for p in MATS:
    m = unreal.load_asset(p)
    if m is None: res["mats"][p] = "missing"; continue
    d = {"class": m.get_class().get_name()}
    if not isinstance(m, unreal.MaterialInstance): res["mats"][p] = d; continue
    d["parent"] = m.get_editor_property("parent").get_path_name() if m.get_editor_property("parent") else None
    d["scalars"] = {str(s.parameter_info.name): s.parameter_value for s in m.get_editor_property("scalar_parameter_values")}
    d["vectors"] = {str(s.parameter_info.name): str(s.parameter_value) for s in m.get_editor_property("vector_parameter_values")}
    d["textures"] = {str(s.parameter_info.name): (s.parameter_value.get_path_name() if s.parameter_value else None) for s in m.get_editor_property("texture_parameter_values")}
    res["mats"][p] = d
json.dump(res, open(os.path.join(OUT, "probe.json"), "w"), indent=1)
print("PR_PROBE done")
