import unreal as u
root='/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusShrapnel/'
m=u.MaterialEditingLibrary
p=u.MaterialProperty
def asset(name):
    x=u.load_asset(root+name)
    assert x,name
    return x
paint=asset('MI_Shrapnel_IS3')
parent=paint.get_editor_property('parent')
assert parent==u.load_asset('/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2/Meshes/SM_IS-3_Hull').get_material(0)
assert parent.get_name()=='M_IS-3'
for prop,expected in [(p.MP_METALLIC,'R'),(p.MP_ROUGHNESS,'G')]:
    op=m.get_inputs_for_material_expression(parent,m.get_material_property_input_node(parent,prop))[0]
    tex=m.get_inputs_for_material_expression(parent,op)[0]
    channel=m.get_input_node_output_name_for_material_expression(op,tex)
    u.log('ART_CHECK '+str(prop)+' '+str(channel))
    assert str(channel)==expected
assert str(m.get_material_property_input_node_output_name(parent,p.MP_AMBIENT_OCCLUSION))=='B'
for param,key in [('IS3Diffuse','BC'),('NormalMap','N'),('MetalRoughMap','MRA')]:
    t=m.get_material_instance_texture_parameter_value(paint,param)
    assert t==asset('T_Shrapnel_'+key)
    assert t.get_editor_property('srgb')==(key=='BC')
    assert t.blueprint_get_size_x()==2048 and t.blueprint_get_size_y()==2048
    u.log('ART_CHECK '+param+' '+t.get_name())
for index in range(1,5):
    assert m.get_material_instance_scalar_parameter_value(paint,'EnableIcon'+str(index))==0.0
for k in ('Base','Swivel','Yoke','Slide','Case'):
    mesh=asset('SM_Shrapnel_'+k)
    assert mesh.get_material(0)==paint and len(mesh.static_materials)==1
    u.log('ART_CHECK '+k+' '+str(mesh.get_material(0).get_name()))
for name in ['Ash','Dust','Steam','Guide','Trail','Heat','Burst']:
    fx=asset('M_Shrapnel_'+name)
    assert fx.get_editor_property('used_with_instanced_static_meshes')
    for prop in (p.MP_EMISSIVE_COLOR,p.MP_OPACITY):
        mask=m.get_material_property_input_node(fx,prop)
        shader=m.get_inputs_for_material_expression(fx,mask)[0]
        assert isinstance(shader,u.MaterialExpressionCustom)
    u.log('ART_CHECK '+name+' '+str(fx.get_editor_property('blend_mode'))+' '+str([a.get_editor_property('texture').get_name() for a in m.get_inputs_for_material_expression(fx,shader) if isinstance(a,u.MaterialExpressionTextureObject)]))
    if name in ('Burst','Ash','Dust','Steam'):
        textures=[a.get_editor_property('texture').get_name() for a in m.get_inputs_for_material_expression(fx,shader) if isinstance(a,u.MaterialExpressionTextureObject)]
        expected=['T_muzzlefalsh_tank_2_front','T_Flare_1'] if name=='Burst' else ['T_Smoke_1']
        assert sorted(textures)==sorted(expected)
    if name=='Burst':
        assert 'lobes' in shader.get_editor_property('code')
assert len(asset('SM_Shrapnel_Streak').static_materials)>0
u.log('ART_CHECK PASSED')

