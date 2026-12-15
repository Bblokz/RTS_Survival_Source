"""Unreal Python commandlet. Run after bake_rotors and before generating Niagara systems."""
import unreal as u

folder = '/Game/RTS_Survival/Blueprints/Aircraft/RadixiteVtolEngines'
work = u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()) + 'RadixiteVTOL/'
assets = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
mel = u.MaterialEditingLibrary
prop = u.MaterialProperty


def material(name, **settings):
    global mat
    path = folder + '/' + name
    mat = u.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        name, folder, u.Material, u.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    settings['shading_model'] = u.MaterialShadingModel.MSM_UNLIT
    for k, v in settings.items():
        mat.set_editor_property(k, v)


def node(kind, x, y, **settings):
    obj = mel.create_material_expression(mat, getattr(u, 'MaterialExpression'+kind), x, y)
    for k, v in settings.items():
        obj.set_editor_property(k, v)
    return obj


def custom(code, inputs, y):
    ports = []
    for pin in inputs:
        port = u.CustomInput()
        port.set_editor_property('input_name', pin)
        ports.append(port)
    obj = node('Custom', -600, y, code=code, inputs=ports, output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
    for pin, src in inputs.items():
        assert mel.connect_material_expressions(src, '', obj, pin)
    return obj


def save():
    mel.recompile_material(mat)
    assert assets.save_loaded_asset(mat, False)
    u.log('RTS_VTOL saved '+mat.get_name())


def plasma():
    material('M_VTOL_Plasma', blend_mode=u.BlendMode.BLEND_ADDITIVE, used_with_niagara_sprites=True)
    uv = node('TextureCoordinate', -1050, 0)
    color = node('ParticleColor', -1050, 240)
    glow = custom('float2 p=UV*2-1; float r=saturate(1-dot(p,p)); return Tint.rgb*r*r*(0.65+3.2*r*r*r*r);',
                  dict(UV=uv, Tint=color), 0)
    assert mel.connect_material_property(glow, '', prop.MP_EMISSIVE_COLOR)
    assert mel.connect_material_property(color, 'A', prop.MP_OPACITY)
    save()


def rotors(plane):
    task = u.AssetImportTask()
    task.filename = work+'SM_'+plane+'_VtolEngines_VAT.exr'
    task.destination_path = folder
    task.destination_name = 'T_VTOL_'+plane
    task.automated = task.replace_existing = True
    tools.import_asset_tasks([task])
    tex = u.load_asset(folder+'/'+task.destination_name)
    tex.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_HDR)
    tex.set_editor_property('srgb', False)
    tex.set_editor_property('mip_gen_settings', u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('filter', u.TextureFilter.TF_BILINEAR)
    tex.set_editor_property('address_y', u.TextureAddress.TA_WRAP)
    assert assets.save_loaded_asset(tex, False)
    material('M_VTOL_Rotor_'+plane, two_sided=True)
    uv = node('TextureCoordinate', -1100, 0, coordinate_index=1)
    phase = node('ScalarParameter', -1100, 180, parameter_name='RotorTurns',
                 use_custom_primitive_data=True, primitive_data_index=0)
    vat = node('TextureObjectParameter', -1100, 420, parameter_name='RotorVAT', texture=tex,
               sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    offset = custom('return Texture2DSampleLevel(VAT,VATSampler,float2(UV.x,Turns+0.5/64.0),0).rgb;',
                    dict(VAT=vat, UV=uv, Turns=phase), 170)
    world = node('Transform', -280, 180, transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                 transform_type=u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    assert mel.connect_material_expressions(offset, '', world, '')
    assert u.NomadicDeployEditorLibrary.connect_world_position_offset(world, '')
    tip = '1.9,0.68,0.09' if plane=='JU390' else '.12,1.8,.46'
    paint = custom('return lerp(float3(.055,.078,.085)+.12*UV.y,float3('+tip+'),smoothstep(.85,.89,UV.y));',
                   dict(UV=uv), -160)
    assert mel.connect_material_property(paint, '', prop.MP_EMISSIVE_COLOR)
    save()


plasma()
for aircraft in ('JU390', 'PE8'):
    rotors(aircraft)
