"""Import the baked ORM/normal maps (prypyat_pbr_bake.py) and wire them into M_Prypyat_PropMetal, M_Prypyat_PropPaint,
M_PolesieSigns and their _WallHoles masters. Incremental and safe to re-run; saves only these packages.
Headless with -AllowCommandletRendering (for instruction counts and shader errors)."""
import unreal

PNG = 'D:/UE5Projects/RTS_Survival/Saved/Pripyat/assets/pbr/'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Prypyat/'
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
P = unreal.MaterialProperty
# folder, master, texture prefix, luminance gain for the bare-steel base colour
SETS = [('Airfield', 'M_Prypyat_PropMetal', 'T_Prypyat_PropMetal', 2.4),
        ('Airfield', 'M_Prypyat_PropPaint', 'T_Prypyat_PropPaint', 2.4),
        ('Signs', 'M_PolesieSigns', 'T_PolesieSigns', 1.2)]
# Scraped steel needs a light base colour or it renders black; rust and oxide (metal < 0.45) keep theirs.
CODE = ('float L = dot(Base, float3(0.3, 0.59, 0.11));\n'
        'return lerp(Base, max(L * %.1f, 0.3).xxx, saturate((Metal - 0.45) * 2.5));')


def stats(label, material):
    s = MEL.get_statistics(material)
    unreal.log('PBR %s %s ps=%d samp=%d' % (label, material.get_name(), s.num_pixel_shader_instructions, s.num_samplers))


def save(asset):
    if unreal.EditorLoadingAndSavingUtils.save_packages([asset.get_outermost()], False):
        unreal.log('PBR saved ' + asset.get_path_name())
    else:   # usually error 32: another process holds the file; it stays dirty, save it again later
        unreal.log_warning('PBR SAVE FAILED ' + asset.get_path_name())


def import_texture(folder, name, normal):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = PNG + name + '.png', ROOT + folder + '/Textures', name
    task.automated, task.replace_existing, task.save = True, True, False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(ROOT + folder + '/Textures/' + name)
    texture.set_editor_property('srgb', False)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP if normal
                                else unreal.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property('flip_green_channel', False)
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
    save(texture)
    return texture


def node(material, cls, y):
    return MEL.create_material_expression(material, cls, -500, y)


def link(a, out, b, pin):
    if not MEL.connect_material_expressions(a, out, b, pin):
        raise RuntimeError('link %s.%s -> %s.%s' % (a.get_name(), out, b.get_name(), pin))


def output(a, out, prop):
    if not MEL.connect_material_property(a, out, prop):
        raise RuntimeError('property %s %s' % (a.get_name(), prop))


def wire(path, orm, normal, gain):
    if not EAL.does_asset_exist(path):
        unreal.log_warning('PBR missing, skipped ' + path)
        return
    material = unreal.load_asset(path)
    stats('before', material)
    if MEL.get_material_property_input_node(material, P.MP_NORMAL):
        unreal.log('PBR %s already wired' % material.get_name())
        return
    holes = path.endswith('_WallHoles')
    old_rough = MEL.get_material_property_input_node(material, P.MP_ROUGHNESS)
    old_metal = MEL.get_material_property_input_node(material, P.MP_METALLIC)
    base = MEL.get_material_property_input_node(material, P.MP_BASE_COLOR)
    if holes:
        tint = MEL.get_inputs_for_material_expression(material, base)[0]      # rim scorch lerp
        sample, scorch = MEL.get_inputs_for_material_expression(material, tint)[:2]
        rough_constant, rim = [n for n in MEL.get_inputs_for_material_expression(material, old_rough) if n]
    else:
        sample = base
    if not isinstance(sample, unreal.MaterialExpressionTextureSample):
        raise RuntimeError(path + ': unexpected base colour graph')
    s_orm = node(material, unreal.MaterialExpressionTextureSample, 300)
    s_orm.set_editor_property('texture', orm)
    s_orm.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    s_normal = node(material, unreal.MaterialExpressionTextureSample, 600)
    s_normal.set_editor_property('texture', normal)
    s_normal.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    steel = node(material, unreal.MaterialExpressionCustom, 0)
    steel.set_editor_property('description', 'BareSteelColor')
    steel.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    steel.set_editor_property('code', CODE % gain)
    pins = []
    for name in ('Base', 'Metal'):
        pin = unreal.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    steel.set_editor_property('inputs', pins)
    link(sample, 'RGB', steel, 'Base')
    link(s_orm, 'B', steel, 'Metal')
    output(s_normal, 'RGB', P.MP_NORMAL)
    output(s_orm, 'R', P.MP_AMBIENT_OCCLUSION)
    if holes:
        link(steel, '', tint, 'A')
        link(steel, '', scorch, 'A')
        link(s_orm, 'G', old_rough, 'A')
        metal = node(material, unreal.MaterialExpressionLinearInterpolate, 450)   # broken rim stays non-metal
        metal.set_editor_property('const_b', 0.0)
        link(s_orm, 'B', metal, 'A')
        link(rim, '', metal, 'Alpha')
        output(metal, '', P.MP_METALLIC)
        MEL.delete_material_expression(material, rough_constant)
    else:
        output(steel, '', P.MP_BASE_COLOR)
        output(s_orm, 'G', P.MP_ROUGHNESS)
        output(s_orm, 'B', P.MP_METALLIC)
        MEL.delete_material_expression(material, old_rough)
    MEL.delete_material_expression(material, old_metal)
    MEL.recompile_material(material)
    stats('after', material)
    save(material)


for folder, master, prefix, gain in SETS:
    orm = import_texture(folder, prefix + '_orm', False)
    normal = import_texture(folder, prefix + '_normal', True)
    for suffix in ('', '_WallHoles'):
        wire(ROOT + folder + '/Materials/' + master + suffix, orm, normal, gain)
unreal.log('PBR apply done')
