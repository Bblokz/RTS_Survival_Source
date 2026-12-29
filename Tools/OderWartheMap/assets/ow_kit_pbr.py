"""PBR detail for M_OW_Kit: import the baked detail/normal maps, upgrade the master in place, set up the instances.

    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -AllowCommandletRendering

Textures come from ow_kit_bake.py. The master is never rebuilt: upgrade_master() only adds nodes when the UseDetail
switch is missing. Both static switches default to off, so an instance not listed in CONFIG renders as before.
The kit, clue and station import scripts call apply(mi) so a rebuild keeps the look.

  UseDetail  DetailMap (R roughness offset around 0.5, G scraped steel, B AO), sampled with the BaseTex UVs.
             Roughness = Roughness + (R - 0.5) * DetailRoughness; Metallic = G * BareMetallic (the Metallic scalar is
             only used with the switch off); base colour goes to BareColor where G * BareMetallic.
  UseNormal  NormalMap, strength NormalStrength.
"""
import unreal

SRC = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/OderWarthe/Textures/'
KIT = '/Game/RTS_Survival/Blueprints/Environment/OderWarthe/Kit'
CLUES = '/Game/RTS_Survival/Blueprints/Environment/OderWarthe/Clues/Materials/'
STATIONS = '/Game/RTS_Survival/Blueprints/Environment/OderWarthe/Stations/Materials/'
BASES = ('RustSteel', 'Concrete', 'Wood', 'Granite')
GRASS_N = '/Game/Brushify/Materials/Landscape/Textures/Grass/T_GrassDry_N'
FABRIC_N = '/Game/Greek_island/Textures/T_fabric/T_fabric_N'

_MEL = unreal.MaterialEditingLibrary
_EAL = unreal.EditorAssetLibrary


def _cfg(base, rough=1.0, bare=0.0, normal=1.0, detail=True, normal_tex=None):
    return dict(detail=detail, map=base, rough=rough, bare=bare, normal=normal, normal_tex=normal_tex)


# instance name -> (folder, settings). Keyed to the instance's BaseTex so patches and boards line up.
CONFIG = {
    'MI_OW_RustSteel': (KIT + '/Materials/', _cfg('RustSteel', bare=0.9)),
    'MI_OW_DarkSteel': (KIT + '/Materials/', _cfg('RustSteel', bare=1.0)),
    'MI_OW_CastSteel': (KIT + '/Materials/', _cfg('RustSteel', rough=0.9, bare=0.9, normal=0.6)),
    'MI_OW_Concrete': (KIT + '/Materials/', _cfg('Concrete')),
    'MI_OW_ConcreteDark': (KIT + '/Materials/', _cfg('Concrete')),
    'MI_OW_Wood': (KIT + '/Materials/', _cfg('Wood')),
    'MI_OW_Granite': (KIT + '/Materials/', _cfg('Granite')),
    'MI_OW_Earth': (KIT + '/Materials/', _cfg(None, detail=False, normal=0.6, normal_tex=GRASS_N)),
    'MI_OW_DF_RedPaint': (STATIONS, _cfg('RustSteel', rough=0.8, bare=0.6, normal=0.6)),
    'MI_OW_DF_WhitePaint': (STATIONS, _cfg('Wood', rough=0.8, normal=0.6)),
    'MI_OW_DF_BlackPaint': (STATIONS, _cfg('Concrete', rough=0.8, normal=0.35)),
    'MI_OWClue_PaintRed': (CLUES, _cfg('Concrete', rough=0.8, normal=0.35)),
    'MI_OWClue_PaintWhite': (CLUES, _cfg('Concrete', rough=0.8, normal=0.35)),
    'MI_OWClue_RoofTar': (CLUES, _cfg('Concrete', rough=0.8, normal=0.5)),
    'MI_OWClue_WagonPaint': (CLUES, _cfg('Wood', rough=0.9, normal=0.8)),
    'MI_OWClue_Canvas': (CLUES, _cfg(None, detail=False, normal=0.8, normal_tex=FABRIC_N)),
}


def log(*a):
    unreal.log_warning('PBR OWKIT ' + ' '.join(str(x) for x in a))


def save(asset):
    if not _EAL.save_loaded_asset(asset, False):
        log('WARN save failed (file held?)', asset.get_path_name())
        return False
    return True


def import_textures():
    for base in BASES:
        for suffix, comp in (('Detail', unreal.TextureCompressionSettings.TC_MASKS),
                             ('N', unreal.TextureCompressionSettings.TC_NORMALMAP)):
            name = 'T_OW_%s_%s' % (base, suffix)
            task = unreal.AssetImportTask()
            task.filename = SRC + name + '.png'
            task.destination_path = KIT + '/Textures'
            task.destination_name = name
            task.automated, task.save, task.replace_existing = True, False, True
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
            tex = unreal.load_asset(KIT + '/Textures/' + name)
            if tex is None:
                raise RuntimeError('texture import failed ' + name)
            tex.set_editor_property('srgb', False)
            tex.set_editor_property('compression_settings', comp)
            save(tex)
            log('texture', name)


def upgrade_master():
    """Add the two switched branches to M_OW_Kit; does nothing when they are already there."""
    m = unreal.load_asset(KIT + '/Materials/M_OW_Kit')
    if 'UseDetail' in [str(n) for n in _MEL.get_static_switch_parameter_names(m)]:
        log('master already has the detail switches')
        return m
    P = unreal.MaterialProperty

    def inputs(n):
        return [x for x in _MEL.get_inputs_for_material_expression(m, n) if x is not None]

    base = _MEL.get_material_property_input_node(m, P.MP_BASE_COLOR)
    rough = _MEL.get_material_property_input_node(m, P.MP_ROUGHNESS)
    metal = _MEL.get_material_property_input_node(m, P.MP_METALLIC)
    tex = inputs(inputs(base)[0])[0]
    uvm = inputs(tex)[0]
    if not isinstance(tex, unreal.MaterialExpressionTextureSampleParameter2D) or \
            str(rough.get_editor_property('parameter_name')) != 'Roughness':
        raise RuntimeError('unexpected M_OW_Kit graph; not touched')

    def node(cls, x, y, **props):
        n = _MEL.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def link(a, ao, b, bi):
        if not _MEL.connect_material_expressions(a, ao, b, bi):
            raise RuntimeError('link failed %s -> %s.%s' % (ao, b.get_name(), bi))

    def op(cls, x, y, a, b, **props):
        n = node(cls, x, y, **props)
        link(a[0], a[1], n, 'A')
        link(b[0], b[1], n, 'B')
        return n

    def scalar(name, v, x, y):
        return node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v,
                    group='PBR detail')

    def switch(name, x, y, on, off, prop):
        n = node(unreal.MaterialExpressionStaticSwitchParameter, x, y, parameter_name=name, default_value=False,
                 group='PBR detail')
        link(on[0], on[1], n, 'True')
        link(off[0], off[1], n, 'False')
        if not _MEL.connect_material_property(n, '', prop):
            raise RuntimeError('property link failed ' + name)

    def sample(name, asset, kind, y):
        n = node(unreal.MaterialExpressionTextureSampleParameter2D, -900, y, parameter_name=name,
                 texture=unreal.load_asset(asset), sampler_type=kind, group='PBR detail',
                 sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        link(uvm, '', n, 'UVs')
        return n

    Mul, Add, Sub, Lerp = (unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd,
                           unreal.MaterialExpressionSubtract, unreal.MaterialExpressionLinearInterpolate)
    d = sample('DetailMap', KIT + '/Textures/T_OW_RustSteel_Detail', unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, 700)
    half = node(unreal.MaterialExpressionConstant, -700, 640, r=0.5)
    one = node(unreal.MaterialExpressionConstant, -300, 1000, r=1.0)
    off = op(Sub, -600, 650, (d, 'R'), (half, ''))
    off = op(Mul, -500, 650, (off, ''), (scalar('DetailRoughness', 1.0, -700, 560), ''))
    total = op(Add, -400, 620, (rough, ''), (off, ''))
    sat = node(unreal.MaterialExpressionSaturate, -300, 620)
    link(total, '', sat, '')
    bare = op(Mul, -550, 800, (d, 'G'), (scalar('BareMetallic', 0.0, -700, 850), ''))
    colour = node(unreal.MaterialExpressionVectorParameter, -700, 950, parameter_name='BareColor',
                  default_value=unreal.LinearColor(0.22, 0.21, 0.19, 1.0), group='PBR detail')
    mixed = node(Lerp, -350, 850)
    link(base, '', mixed, 'A')
    link(colour, '', mixed, 'B')
    link(bare, '', mixed, 'Alpha')
    switch('UseDetail', -100, 500, (mixed, ''), (base, ''), P.MP_BASE_COLOR)
    switch('UseDetail', -100, 650, (sat, ''), (rough, ''), P.MP_ROUGHNESS)
    switch('UseDetail', -100, 800, (bare, ''), (metal, ''), P.MP_METALLIC)
    switch('UseDetail', -100, 950, (d, 'B'), (one, ''), P.MP_AMBIENT_OCCLUSION)

    nm = sample('NormalMap', KIT + '/Textures/T_OW_RustSteel_N', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 1150)
    flat = node(unreal.MaterialExpressionConstant3Vector, -600, 1350, constant=unreal.LinearColor(0, 0, 1, 1))
    bent = node(Lerp, -350, 1200)
    link(flat, '', bent, 'A')
    link(nm, 'RGB', bent, 'B')
    link(scalar('NormalStrength', 1.0, -700, 1420), '', bent, 'Alpha')
    switch('UseNormal', -100, 1200, (bent, ''), (flat, ''), P.MP_NORMAL)
    _MEL.recompile_material(m)
    save(m)
    log('master upgraded')
    return m


def ensure():
    """Textures and master switches present (for the import scripts, before apply())."""
    if not all(_EAL.does_asset_exist('%s/Textures/T_OW_%s_%s' % (KIT, b, s)) for b in BASES for s in ('Detail', 'N')):
        import_textures()
    return upgrade_master()


def apply(mi, name=None):
    """Set the PBR parameters of one instance; instances not in CONFIG are left alone."""
    name = name or mi.get_name()
    if name not in CONFIG:
        return False
    c = CONFIG[name][1]

    if c['detail']:
        _MEL.set_material_instance_texture_parameter_value(
            mi, 'DetailMap', unreal.load_asset('%s/Textures/T_OW_%s_Detail' % (KIT, c['map'])))
        _MEL.set_material_instance_scalar_parameter_value(mi, 'DetailRoughness', c['rough'])
        _MEL.set_material_instance_scalar_parameter_value(mi, 'BareMetallic', c['bare'])
    normal = c['normal_tex'] or '%s/Textures/T_OW_%s_N' % (KIT, c['map'])
    _MEL.set_material_instance_texture_parameter_value(mi, 'NormalMap', unreal.load_asset(normal))
    _MEL.set_material_instance_scalar_parameter_value(mi, 'NormalStrength', c['normal'])
    _MEL.set_material_instance_static_switch_parameter_value(mi, 'UseDetail', c['detail'])
    _MEL.set_material_instance_static_switch_parameter_value(mi, 'UseNormal', True)
    _MEL.update_material_instance(mi)
    save(mi)
    return True


def main():
    import_textures()
    upgrade_master()
    for name, (folder, _) in CONFIG.items():
        mi = unreal.load_asset(folder + name)
        if mi is None:
            log('WARN missing instance', name)
        elif apply(mi, name):
            log('instance', name)


if __name__ == '__main__':
    main()
