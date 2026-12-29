"""Export the colour textures prypyat_pbr_bake.py reads (headless, no exporter set on the task)."""
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/Pripyat/assets/pbr/'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Prypyat/'
for path in ('Airfield/Textures/T_Prypyat_PropMetal', 'Airfield/Textures/T_Prypyat_PropPaint', 'Signs/Textures/T_PolesieSigns'):
    task = unreal.AssetExportTask()
    task.object = unreal.load_asset(ROOT + path + '_base_color')
    task.filename = OUT + path.split('/')[-1] + '_base_color.tga'
    task.automated, task.prompt, task.replace_identical = True, False, True
    unreal.log('PBR export %s %s' % (path, unreal.Exporter.run_asset_export_task(task)))
