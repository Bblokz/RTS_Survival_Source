"""Export the live SM_GerPit_Flak (LOD0, no collision) to Saved/GerFlakRaised/source/SM_GerPit_Flak_live.fbx and log its
settings. Headless -run=pythonscript -nullrhi."""
import os
import unreal
M = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/SM_GerPit_Flak"
OUT = "D:/UE5Projects/RTS_Survival/Saved/GerFlakRaised/source/"
os.makedirs(OUT, exist_ok=True)
mesh = unreal.load_asset(M)
sm = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
log = lambda m: unreal.log("FR_EXPORT " + m)
log("lods=%d screen=%s lodgroup=%s nanite=%s" % (mesh.get_num_lods(), list(sm.get_lod_screen_sizes(mesh)), mesh.get_editor_property("lod_group"),
    mesh.get_editor_property("nanite_settings").enabled))
for i in range(mesh.get_num_lods()):
    log("lod%d verts=%d" % (i, sm.get_number_verts(mesh, i)))
log("slots=%s" % [(s.material_slot_name, s.material_interface.get_name() if s.material_interface else None) for s in mesh.static_materials])
log("source=%s" % mesh.get_editor_property("asset_import_data").get_first_filename())
log("collision convex=%d trace=%s" % (unreal.EditorStaticMeshLibrary.get_convex_collision_count(mesh), mesh.get_editor_property("body_setup").get_editor_property("collision_trace_flag")))
log("cpu=%s" % mesh.get_editor_property("allow_cpu_access"))
s = mesh.find_socket("TrenchPort_Rear")
log("socket loc=%s rot=%s" % (s.get_editor_property("relative_location"), s.get_editor_property("relative_rotation")))
opts = unreal.FbxExportOption()
opts.collision = False
opts.level_of_detail = False
opts.vertex_color = True
task = unreal.AssetExportTask()
task.object = mesh
task.filename = OUT + "SM_GerPit_Flak_live.fbx"
task.automated = True
task.prompt = False
task.replace_identical = True
task.options = opts
task.exporter = unreal.StaticMeshExporterFBX()
log("export=%s" % unreal.Exporter.run_asset_export_task(task))
