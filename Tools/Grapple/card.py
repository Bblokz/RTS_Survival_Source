import unreal as u,json
E=u.EditorAssetLibrary
F='/Game/RTS_Survival/Blueprints/Squads/Grapple'
table='/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb'
def tableop(name,**args):
    raw=u.UECPScriptBridge.dispatch('data',name,json.dumps(dict(table_path=table,**args)))
    return json.loads(raw,strict=False)
def rows():
    return tableop('get_data_table_rows',row_names=['IdGrapple'])['rows']
asset=u.load_asset(table)
before={str(x) for x in u.DataTableFunctionLibrary.get_data_table_row_names(asset)}
if 'IdGrapple' not in before:
    row=dict(row_name='IdGrapple',Title='<Text_Title>Grapple & Rappel</>',Description='Choose ground or a wall top within <Text_Exp>12 m</>. The squad walks into range first. Use this ability again to leave a wall.',Icon="/Script/Engine.Texture2D'"+F+"/T_AB_Grapple.T_AB_Grapple'")
    result=tableop('add_data_table_rows',rows=[row])
    print('GRAPPLE add',result)
    assert result.get('ok')
    assert set(str(x) for x in u.DataTableFunctionLibrary.get_data_table_row_names(asset))==before|{'IdGrapple'}
    assert 'T_AB_Grapple' in rows()[0]['fields']['Icon']
    assert E.save_loaded_asset(asset,False)
print('GRAPPLE card',rows())
