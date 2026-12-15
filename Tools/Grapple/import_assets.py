import unreal as u,json
from pathlib import Path
art=Path('D:/UE5Projects/RTS_Survival/Saved/GrappleArt')
F='/Game/RTS_Survival/Blueprints/Squads/Grapple'
E=u.EditorAssetLibrary
A=u.AssetToolsHelpers.get_asset_tools()
mat=u.load_asset('/Game/RTS_Survival/Meshes/Industrial/Zone/Textures/Atlas/M_ZoneIndustry_Atlas2')
assert mat
for src in sorted(art.glob('*Grapple*')):
    if src.suffix not in ['.fbx','.wav','.png']:continue
    dest=F+'/'+src.stem
    if not E.does_asset_exist(dest):
        t=u.AssetImportTask()
        t.filename=str(src)
        t.destination_path=F
        t.destination_name=src.stem
        t.automated=True
        t.save=False
        if src.suffix=='.fbx':
            o=u.FbxImportUI()
            o.automated_import_should_detect_type=False
            o.mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH
            o.import_mesh=True
            o.import_as_skeletal=o.import_materials=o.import_textures=False
            data=o.static_mesh_import_data
            data.set_editor_property('combine_meshes',True)
            data.set_editor_property('auto_generate_collision',False)
            data.set_editor_property('generate_lightmap_u_vs',False)
            data.normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
            t.options=o
            t.factory=u.FbxFactory()
        A.import_asset_tasks([t])
    ob=u.load_asset(dest)
    assert ob,dest
    if isinstance(ob,u.StaticMesh):
        ob.set_material(0,mat)
        print('GRAPPLE bounds',ob.get_bounds())
    if isinstance(ob,u.Texture2D):
        ob.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_EDITOR_ICON)
        ob.set_editor_property('lod_group',u.TextureGroup.TEXTUREGROUP_UI)
    assert E.save_loaded_asset(ob,False)
    print('GRAPPLE saved',dest)
table='/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb'
def tableop(name,**args):
    raw=u.UECPScriptBridge.dispatch('data',name,json.dumps(dict(table_path=table,**args)))
    return json.loads(raw,strict=False)
print('GRAPPLE data',tableop('get_data_table_rows',row_names=['IdMove','IdPatrol','IdGrapple']))
