"""Materials of the Breakthrough Airbase (headless: ue_locked.sh; no GPU), 2026-12-23. Creates only assets in BreakthroughAirbase/.

M_BF_Airbase_Steel        light field-grey tiled steel for the dome's shells: M_BF_TeamPaint's grime and scuff maths without the team
                          colour, a second read of the same texture at 0.17 scale for broad weathering, vertex colour as the plates' tone.
MI_BF_Airbase_Ochre       the same in Dunkelgelb for the fuel tank and the crane (stores never take the team colour).
M_BF_Airbase_Glass        dark armoured glass of the control cab, dust and smudges from FieldSteel; opaque.
M_BF_TeamPaint_Skeletal   copy of BreakthroughShared/M_BF_TeamPaint with the skeletal mesh usage flag, made only if the shared one lacks it.
MI_BF_Airbase_Concrete    child of the faction's MI_BF_SootedFortress_UVTile.
Safe to rerun: existing materials are left alone unless REBUILD is set.
"""
import unreal

SHARED = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared'
HOME = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughAirbase'
MESH, DOME = HOME + '/Mesh', HOME + '/Dome'
REBUILD = globals().get('REBUILD', False)
MEL, MP, EAL = unreal.MaterialEditingLibrary, unreal.MaterialProperty, unreal.EditorAssetLibrary
F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
SKELETAL = unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH

GRIME = """float3 S = pow(max(Steel, 0.0), 1.0 / 2.2);
float G = clamp(0.92 + 1.6 * (dot(S, float3(0.30, 0.59, 0.11)) - 0.246), 0.80, 1.0);
float3 B = pow(max(Broad, 0.0), 1.0 / 2.2);
float W = clamp(0.92 + 1.6 * (dot(B, float3(0.30, 0.59, 0.11)) - 0.246), 0.80, 1.0);
return lerp(1.0, G, Dirt) * (W * Macro + 1.0 - 0.9 * Macro);"""
PAINT = """float3 Coat = pow(saturate(Base), 1.0 / 2.2);
return lerp(pow(max(Coat * Grime, 0.0), 2.2) * Tone, Steel * SteelGain, Worn);"""
WORN = 'return smoothstep(0.15, 0.55, Metal) * WearAmount;'
GLASS = """float D = saturate((pow(max(Steel.g, 0.0), 1.0 / 2.2) - 0.18) * 3.2);
return D;"""


def log(*parts):
    unreal.log('RESULT ' + ' '.join(str(p) for p in parts))


def save(obj):
    obj.modify()
    path = obj.get_path_name().split('.')[0]
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([obj.get_outermost()], False)
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + path[len('/Game/'):] + '.uasset'
    if not ok or not unreal.Paths.file_exists(disk):
        raise RuntimeError('save failed ' + path)


class Graph:
    def __init__(self, folder, name):
        self.path = f'{folder}/{name}'
        self.mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
        self.y = -900

    def node(self, cls, **props):
        e = MEL.create_material_expression(self.mat, cls, -900, self.y)
        self.y += 220
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def scalar(self, name, value):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, group='AirbaseSteel', default_value=value), ''

    def colour(self, name, rgb):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, group='AirbaseSteel', default_value=unreal.LinearColor(*rgb, 1)), ''

    def tex(self, suffix, kind, uv=None):
        e = self.node(unreal.MaterialExpressionTextureSample, texture=unreal.load_asset(f'{SHARED}/Textures/T_BF_Radar_FieldSteel_{suffix}'),
                      sampler_type=getattr(unreal.MaterialSamplerType, 'SAMPLERTYPE_' + kind))
        if uv is not None:
            self.link(uv, e, 'UVs')
        return e

    def link(self, source, target, pin):
        node, out = source if isinstance(source, tuple) else (source, '')
        if not MEL.connect_material_expressions(node, out, target, pin):
            raise RuntimeError(f'link failed: {pin} in {self.path}')

    def custom(self, code, out, **pins):
        inputs = []
        for name in pins:
            pin = unreal.CustomInput()
            pin.set_editor_property('input_name', name)
            inputs.append(pin)
        e = self.node(unreal.MaterialExpressionCustom, code=code, output_type=out, inputs=inputs)
        for name, source in pins.items():
            self.link(source, e, name)
        return e

    def out(self, **outputs):
        for prop, source in outputs.items():
            node, pin = source if isinstance(source, tuple) else (source, '')
            if not MEL.connect_material_property(node, pin, getattr(MP, 'MP_' + prop)):
                raise RuntimeError('output failed ' + prop)

    def done(self, skeletal=False):
        if skeletal:
            MEL.set_material_usage(self.mat, SKELETAL)
        MEL.recompile_material(self.mat)
        save(self.mat)
        log('built', self.path, 'skeletal', self.mat.get_editor_property('used_with_skeletal_mesh'))
        return self.mat


def wanted(path):
    if EAL.does_asset_exist(path):
        if not REBUILD:
            log('exists, left alone', path)
            return False
        EAL.delete_asset(path)
    return True


def steel():
    if not wanted(f'{DOME}/M_BF_Airbase_Steel'):
        return
    g = Graph(DOME, 'M_BF_Airbase_Steel')
    base = g.tex('BaseColor', 'COLOR')
    broad = g.tex('BaseColor', 'COLOR', uv=g.node(unreal.MaterialExpressionTextureCoordinate, u_tiling=0.17, v_tiling=0.17))
    orm, normal = g.tex('ORM', 'MASKS'), g.tex('NormalDX', 'NORMAL')
    worn = g.custom(WORN, F1, Metal=(orm, 'B'), WearAmount=g.scalar('WearAmount', 0.6))
    grime = g.custom(GRIME, F1, Steel=(base, 'RGB'), Broad=(broad, 'RGB'), Dirt=g.scalar('Dirt', 1.0), Macro=g.scalar('Macro', 0.25))
    paint = g.custom(PAINT, F3, Base=g.colour('BaseCoat', (0.215, 0.23, 0.175)), Grime=grime, Steel=(base, 'RGB'), Worn=worn,
                     SteelGain=g.scalar('SteelGain', 3.0), Tone=(g.node(unreal.MaterialExpressionVertexColor), 'R'))
    g.out(BASE_COLOR=paint, METALLIC=worn, ROUGHNESS=(orm, 'G'), NORMAL=(normal, 'RGB'))
    g.done(skeletal=True)


def ochre():
    path = f'{MESH}/MI_BF_Airbase_Ochre'
    if not wanted(path):
        return
    mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset('MI_BF_Airbase_Ochre', MESH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(f'{DOME}/M_BF_Airbase_Steel'))
    MEL.set_material_instance_vector_parameter_value(mi, 'BaseCoat', unreal.LinearColor(0.34, 0.25, 0.105, 1))
    MEL.set_material_instance_scalar_parameter_value(mi, 'Dirt', 1.0)
    MEL.update_material_instance(mi)
    save(mi)
    log('built', path)


def glass():
    if not wanted(f'{MESH}/M_BF_Airbase_Glass'):
        return
    g = Graph(MESH, 'M_BF_Airbase_Glass')
    base, normal = g.tex('BaseColor', 'COLOR'), g.tex('NormalDX', 'NORMAL')
    dirt = g.custom(GLASS, F1, Steel=(base, 'RGB'))
    colour = g.custom('return lerp(Clean, Dusty, D);', F3, Clean=g.colour('Clean', (0.055, 0.135, 0.14)), Dusty=g.colour('Dusty', (0.115, 0.20, 0.20)), D=dirt)
    rough = g.custom('return 0.07 + 0.28 * D;', F1, D=dirt)
    flat = g.custom('return normalize(float3(N.xy * 0.12, 1.0));', F3, N=(normal, 'RGB'))
    g.out(BASE_COLOR=colour, ROUGHNESS=rough, NORMAL=flat)
    g.done()


def team():
    shared = unreal.load_asset(f'{SHARED}/M_BF_TeamPaint')
    if shared.get_editor_property('used_with_skeletal_mesh'):
        log('M_BF_TeamPaint already has the skeletal flag: no copy needed')
        return
    path = f'{DOME}/M_BF_TeamPaint_Skeletal'
    if not wanted(path):
        return
    if EAL.duplicate_asset(f'{SHARED}/M_BF_TeamPaint', path) is None:
        raise RuntimeError('copy failed ' + path)
    mat = unreal.load_asset(path)
    MEL.set_material_usage(mat, SKELETAL)
    MEL.recompile_material(mat)
    save(mat)
    log('built', path, 'skeletal', mat.get_editor_property('used_with_skeletal_mesh'), 'shared still', shared.get_editor_property('used_with_skeletal_mesh'))


def concrete():
    path = f'{MESH}/MI_BF_Airbase_Concrete'
    if not wanted(path):
        return
    mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset('MI_BF_Airbase_Concrete', MESH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(f'{SHARED}/MI_BF_SootedFortress_UVTile'))
    MEL.update_material_instance(mi)
    save(mi)
    log('built', path)


steel()
ochre()
glass()
team()
concrete()
log('MATERIALS_DONE')
