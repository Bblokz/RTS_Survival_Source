"""Run in the UE editor Python commandlet after surface.py and model.py."""
from pathlib import Path
import unreal as u
E=u.EditorAssetLibrary
M=u.MaterialEditingLibrary
A=u.AssetToolsHelpers.get_asset_tools()
P=u.MaterialProperty
ROOT='/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusShrapnel'
FX='/Game/RTS_Survival/SpecialEffects/ArmyVFX/Textures/'
BUILD=Path(__file__).parent/'Build'
E.make_directory(ROOT)
def save(a):
    assert E.save_loaded_asset(a,False),a
    u.log('SHARD_SAVED '+a.get_path_name())
def load(path):
    asset=u.load_asset(path)
    assert asset,path
    return asset
def imp(name,ext):
    task=u.AssetImportTask()
    task.filename=str(BUILD/(name+ext))
    task.destination_path=ROOT
    task.destination_name=name
    task.automated=True
    task.replace_existing=True
    task.save=False
    if ext=='.fbx':
        opt=u.FbxImportUI()
        opt.automated_import_should_detect_type=False
        opt.mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH
        opt.import_materials=False
        opt.import_textures=False
        opt.import_as_skeletal=False
        opt.static_mesh_import_data.combine_meshes=True
        opt.static_mesh_import_data.auto_generate_collision=False
        opt.static_mesh_import_data.generate_lightmap_u_vs=False
        task.options=opt
    A.import_asset_tasks([task])
    return load(ROOT+'/'+name)
def material(key,fx=False,add=False):
    global mat
    name='M_Shrapnel_'+key
    path=ROOT+'/'+name
    mat=load(path) if E.does_asset_exist(path) else A.create_asset(name,ROOT,u.Material,u.MaterialFactoryNew())
    if M.get_material_property_input_node(mat,P.MP_EMISSIVE_COLOR) or M.get_material_property_input_node(mat,P.MP_BASE_COLOR):
        return mat
    if fx:
        mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
        mat.set_editor_property('blend_mode',u.BlendMode.BLEND_ADDITIVE if add else u.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property('two_sided',True)
        mat.set_editor_property('used_with_instanced_static_meshes',True)
    return mat
def node(typ,x,y,**opts):
    n=M.create_material_expression(mat,getattr(u,'MaterialExpression'+typ),x,y)
    for k,v in opts.items():
        n.set_editor_property(k,v)
    return n
def output(n,p,pin=''):
    assert M.connect_material_property(n,pin,p),str(p)
def wire(n,target,pin,src=''):
    assert M.connect_material_expressions(n,src,target,pin),pin
def done():
    M.layout_material_expressions(mat)
    M.recompile_material(mat)
    save(mat)
def texture_asset(key):
    tex=imp('T_Shrapnel_'+key,'.png')
    if key!='BC':
        tex.set_editor_property('srgb',False)
        tex.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_NORMALMAP if key=='N' else u.TextureCompressionSettings.TC_MASKS)
    save(tex)
    return tex
def create_body(hull_only):
    hull=load('/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2/Meshes/SM_IS-3_Hull')
    parent=hull.get_material(0)
    assert parent.get_name()=='M_IS-3'
    name='MI_Shrapnel_IS3'
    path=ROOT+'/'+name
    paint=load(path) if E.does_asset_exist(path) else A.create_asset(name,ROOT,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(paint,parent)
    for param,key in [('IS3Diffuse','BC'),('NormalMap','N'),('MetalRoughMap','MRA')]:
        tex=load(ROOT+'/T_Shrapnel_'+key) if hull_only and key!='MRA' else texture_asset(key)
        M.set_material_instance_texture_parameter_value(paint,param,tex)
        assert M.get_material_instance_texture_parameter_value(paint,param)==tex,param
    # The hull's flag positions are specific to its UVs. The turret carries its own painted insignia.
    for index in range(1,5):
        M.set_material_instance_scalar_parameter_value(paint,'EnableIcon'+str(index),0.0)
    M.update_material_instance(paint)
    save(paint)
    for part in ('Base','Swivel','Yoke','Slide','Case'):
        name='SM_Shrapnel_'+part
        mesh=load(ROOT+'/'+name) if hull_only else imp(name,'.fbx')
        assert len(mesh.static_materials)==1
        mesh.set_material(0,paint)
        save(mesh)
def effect(key,textures,code,add=True):
    material(key,True,add)
    # Existing nodes can be rooted through native default objects. Keep their graph and edit the shader in place.
    mask=M.get_material_property_input_node(mat,P.MP_EMISSIVE_COLOR)
    if mask:
        shader=M.get_inputs_for_material_expression(mat,mask)[0]
        assert isinstance(shader,u.MaterialExpressionCustom)
        shader.set_editor_property('code',code)
        M.recompile_material(mat)
        save(mat)
        return
    pins={'Coords':node('TextureCoordinate',-1050,-50),'Phase':node('ScalarParameter',-1050,100,parameter_name='Phase',default_value=.25)}
    for index,(param,path) in enumerate(textures.items()):
        pins[param]=node('TextureObject',-1050,270+index*270,texture=load(FX+path))
    inputs=[]
    for name in pins:
        pin=u.CustomInput()
        pin.set_editor_property('input_name',name)
        inputs.append(pin)
    sh=node('Custom',-580,0,description=key,inputs=inputs,code=code,output_type=u.CustomMaterialOutputType.CMOT_FLOAT4)
    for name,value in pins.items():
        wire(value,sh,name)
    for alpha,prop in [(False,P.MP_EMISSIVE_COLOR),(True,P.MP_OPACITY)]:
        mask=node('ComponentMask',-260,200*int(alpha),r=not alpha,g=not alpha,b=not alpha,a=alpha)
        wire(sh,mask,'')
        output(mask,prop)
    done()
def create_fx():
    if not E.does_asset_exist(ROOT+'/SM_Shrapnel_Streak') or '-ShardFxOnly' not in u.SystemLibrary.get_command_line():
        save(imp('SM_Shrapnel_Streak','.fbx'))
    effect('Burst',{'Blaze':'T_muzzlefalsh_tank_2_front','Halo':'T_Flare_1'}, """
float frame=min(15.,floor(Phase*16.));
float2 tile=float2(fmod(frame,4.),floor(frame/4.));
float4 fire=Texture2DSample(Blaze,BlazeSampler,(tile+Coords)*.25);
float3 halo=Texture2DSample(Halo,HaloSampler,Coords).rgb;
float fall=1.-saturate(Phase);
float3 hot=float3(1.,.16,.009)*fire.r+float3(1.,.57,.14)*fire.g;
float2 offset=Coords-.5;
float angle=atan2(offset.y,offset.x+.00001);
float lobes=.043*sin(angle*7.+Phase)+.024*sin(angle*11.-Phase*2.)+.032*cos(angle*4.);
float rim=1.-smoothstep(.165,.405+lobes,length(offset));
float3 radiance=hot*(6.*fall)+halo*float3(16.,7.,1.4)*fall*fall;
return float4(radiance*rim*rim,1.);
""")
    effect('Trail',{}, """
float axial=saturate(Coords.x);
float hot=smoothstep(.04,.8,axial);
return float4(lerp(float3(3.,.21,.005),float3(21.,5.,.68),hot),.32+.67*axial);
""")
    effect('Guide',{},'return float4(2.1,.38,.01,.58);')
    effect('Heat',{},'return float4(2.6,.083,.01,Phase*Phase);')
    for key,color,opacity in [('Dust','float3(.37,.212,.102)',.83),('Ash','float3(.073,.064,.061)',.85),('Steam','float3(.82,.78,.70)',.52)]:
        effect(key,{'Cloud':'T_Smoke_1'}, """
float frame=min(63.,floor(Phase*64.));
float2 tile=float2(fmod(frame,8.),floor(frame/8.));
float4 puff=Texture2DSample(Cloud,CloudSampler,(tile+.02+.96*Coords)/8.);
float fade=1.-smoothstep(.42,1.,Phase);
return float4(COLOR*(.3+.85*puff.r),puff.a*fade*DENSITY);
""".replace('COLOR',color).replace('DENSITY',str(opacity)),False)
args=u.SystemLibrary.get_command_line()
if '-ShardFxOnly' not in args:
    create_body('-ShardHullOnly' in args)
if '-ShardHullOnly' not in args:
    create_fx()
u.log('SHARD_ART_DONE')

