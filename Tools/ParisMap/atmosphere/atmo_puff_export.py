"""Read only: the smoke puffs' picture as a file, for atmo_smoke_sim.py.   bash run_cmdlet.sh <this file> puff"""
import unreal
t = unreal.AssetExportTask()
t.object = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/AmbientFx/T_AmbientDust_Puffs")
t.filename = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/puff/puffs.tga"
t.automated, t.prompt, t.replace_identical, t.exporter = True, False, True, unreal.TextureExporterTGA()
unreal.log_warning("PARATMO export %s %s srgb %s" % (unreal.Exporter.run_asset_export_task(t), list(t.errors), t.object.get_editor_property("srgb")))
