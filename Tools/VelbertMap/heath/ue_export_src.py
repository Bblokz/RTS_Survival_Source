"""Exports existing scanned textures as PNG (automatic exporter only) for use as detail in our own texture sets."""
import unreal, os
OUT = 'V:/RR_Velbert/heath/src/'
os.makedirs(OUT, exist_ok=True)
B = '/Game/'
P = ['Brushify/Materials/Landscape/Textures/Cliffs/T_CliffSurface_D', 'Brushify/Materials/Landscape/Textures/Cliffs/T_CliffSurface_N', 'Brushify/Materials/Landscape/Textures/Cliffs/T_CliffSurface_H',
     'Brushify/Materials/Landscape/ProceduralMeshes/Rocks/Scree_01/Textures/T_Scree_01_D', 'Brushify/Materials/Landscape/ProceduralMeshes/Rocks/Scree_01/Textures/T_Scree_01_N',
     'Brushify/Materials/Landscape/ProceduralMeshes/Rocks/Scree_02/T_Scree_02_D', 'Brushify/Materials/Landscape/ProceduralMeshes/Rocks/Scree_02/T_Scree_02_N',
     'MilitaryAirport/Landscape/LandscapeTextures/T_Cliff_BaseColor_Height', 'MilitaryAirport/Landscape/LandscapeTextures/T_Cliff_Normal', 'MilitaryAirport/Landscape/LandscapeTextures/T_Cliff_SRM',
     'MillitaryBase/Landscape/Textures/T_Cliff10_1_BaseColor', 'MillitaryBase/Landscape/Textures/T_Cliff10_1_Normal', 'MillitaryBase/Landscape/Textures/T_Cliff3_1_BaseColor', 'MillitaryBase/Landscape/Textures/T_Cliff3_1_Normal',
     'MillitaryBase/Landscape/Textures/T_Cliff7_2_BaseColor', 'MillitaryBase/Landscape/Textures/T_Cliff7_2_Normal', 'MillitaryBase/Landscape/Textures/T_Moss002_2K_Color', 'MillitaryBase/Landscape/Textures/T_Moss002_2K_NormalDX',
     'Megascans/3D_Assets/Canyon_Sandstone_Cliff_umsocbyfa/Preview/T_Canyon_Sandstone_Cliff_umsocbyfa_1K_D', 'Megascans/3D_Assets/Desert_Western_Cliff_Layered_Xl_14_vjrmfb1ab/T_Desert_Western_Cliff_Layered_Xl_14_vjrmfb1ab_1K_D',
     'Megascans/Surfaces/Desert_Western_Ground_Gravel_Slate_01_venoehv/T_Desert_Western_Ground_Gravel_Slate_01_venoehv_2K_D', 'Megascans/Surfaces/Desert_Western_Ground_Gravel_Slate_01_venoehv/T_Desert_Western_Ground_Gravel_Slate_01_venoehv_2K_N',
     'Megascans/Surfaces/Desert_Western_Ground_Gravel_Slate_01_venoehv/T_DesertWesternGroundGravelSlate01_venoehv_2K_ORDp',
     'Megascans/Surfaces/Dried_Grass_wjcpehl', 'Greek_island/Textures/T_treebark_01/T_treebark_D', 'Greek_island/Textures/T_treebark_01/T_treebark_N', 'Greek_island/Textures/T_treebark_01/T_treebark_AORM', 'Greek_island/Textures/T_treebark_01/T_treebark_H',
     'RTS_Survival/Blueprints/Environment/WpoTreeFoliage/Spruces/Meshes/Mats/Spruce_Bark_tex', 'RTS_Survival/Blueprints/Environment/WpoTreeFoliage/Spruces/Meshes/Mats/Spruce_Bark_tex_Normal',
     'QuarryEnv/Textures/MeshTextures/T_Soil_1_DRO', 'Megascans/Surfaces/Burnt_Forest_Floor_uhxnacwn']
for p in P:
    paths = [B + p] if not unreal.EditorAssetLibrary.does_directory_exist(B + p) else [a.split('.')[0] for a in unreal.EditorAssetLibrary.list_assets(B + p) if '/T_' in a]
    for q in paths:
        t = unreal.load_asset(q) if unreal.EditorAssetLibrary.does_asset_exist(q) else None
        if not isinstance(t, unreal.Texture2D) or t.get_editor_property('virtual_texture_streaming'):
            unreal.log_warning('EXP skip ' + q + (' VT' if t else ' missing'))
            continue
        k = unreal.AssetExportTask()
        k.object, k.filename = t, OUT + q.split('/')[-1] + '.png'
        k.automated, k.prompt, k.replace_identical = True, False, True
        unreal.log_warning('EXP %s %s' % (q.split('/')[-1], unreal.Exporter.run_asset_export_task(k)))
