"""Paris ruin materials: the M_BerlinRuin graph again, on its own master, with textures as parameters.

  python ../run_locked.py gpu paris-haussmann --debuggame -- sh haussmann_cmd.sh haussmann_material_build.py mat    (stats need a renderer)
M_BerlinRuin reads its textures from plain sample nodes, so an instance of it cannot show other textures. This script
borrows its builder (ruin_material_build.py, imported and pointed at the Paris folder; no Berlin asset is loaded for
writing) and builds in .../Environment/Paris/Haussmann/Materials/:
  M_ParisRuin (same graph, same cost), MI_ParisRuin_Wall, _Rubble, _Rubble_Foot, M_ParisRuin_WallHoles, MI_ParisRuin_Wall_Holes
"""
import json
import os
import sys

import unreal

HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/haussmann'
KIT = 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit'
sys.path.insert(0, KIT)
import ruin_material_build as B  # noqa: E402

EAL, MEL, RP = B.EAL, B.MEL, B.RP
FOLDER = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Materials'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Paris/haussmann/'
B.FOLDER, B.MASTER, B.HOLES_MASTER, B.TEX_DIR = FOLDER, FOLDER + '/M_ParisRuin', FOLDER + '/M_ParisRuin_WallHoles', OUT + 'textures'
OFF, RUB = {RP.STATIC_SWITCH: False, RP.CLOSE_UP_SWITCH: False}, {RP.STATIC_SWITCH: True, RP.CLOSE_UP_SWITCH: False}
DUST = (0.255, 0.225, 0.175)
RP.SCALARS = dict(RP.SCALARS, RuinWallTile=0.5, RuinRubbleDesaturation=0.05, RuinRubbleContrast=1.0)
RP.VECTORS = dict(RP.VECTORS, RuinDustColor=DUST)
RP.TEXTURES = {n: {'srgb': True} for n in ('T_ParisRuin_Face_D', 'T_ParisRuin_Core_D', 'T_ParisRuin_Rubble_D')}
PARAMETER = {'T_ParisRuin_Face_D': 'RuinFaceTexture', 'T_ParisRuin_Core_D': 'RuinCoreTexture', 'T_ParisRuin_Rubble_D': 'RuinRubbleTexture'}
INSTANCES = {'MI_ParisRuin_Wall': ('M_ParisRuin', {}, {}, OFF), 'MI_ParisRuin_Rubble': ('M_ParisRuin', {}, {}, RUB),
             'MI_ParisRuin_Rubble_Foot': ('MI_ParisRuin_Rubble', {'RuinDustOpacity': 0.6}, {'RuinDustColor': (0.135, 0.118, 0.092)}, {})}


def texture(self, tex, uv, linear=False):
    kind = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR if linear else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    name = PARAMETER.get(tex.get_name())
    if name:
        n = self.node(unreal.MaterialExpressionTextureSampleParameter2D, texture=tex, sampler_type=kind, parameter_name=name, group='ParisRuin')
    else:
        n = self.node(unreal.MaterialExpressionTextureSample, texture=tex, sampler_type=kind)
    self.link(uv, '', n, 'UVs')
    self.samples[tex.get_name()] = n
    return n


def master(textures):
    if EAL.does_asset_exist(B.MASTER):
        material = unreal.load_asset(B.MASTER)
        B.clear_graph(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_ParisRuin', FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    for key, value in dict(B.MASTER_FLAGS, blend_mode=unreal.BlendMode.BLEND_OPAQUE, two_sided=False).items():
        material.set_editor_property(key, value)
    g = B.Graph(material)
    # the builder asks for the Berlin names; the normal map only exists behind the close-up switch, which stays off
    base, _rough, normal = B.build_graph(g, {'T_BerlinRuin_Plaster_D': textures['T_ParisRuin_Face_D'],
                                             'T_BerlinRuin_Brick_D': textures['T_ParisRuin_Core_D'],
                                             'T_BerlinRuin_Rubble_D': textures['T_ParisRuin_Rubble_D'],
                                             'T_BerlinRuin_N': unreal.load_asset('/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/T_BerlinRuin_N')})
    for node, prop in ((base, B.PROP.MP_BASE_COLOR), (normal, B.PROP.MP_NORMAL)):
        if not MEL.connect_material_property(node, '', prop):
            g.failed += 1
    MEL.recompile_material(material)
    B._save(material)
    if g.failed:
        raise RuntimeError('%d failed links' % g.failed)


def instances():
    for name, (parent, scalars, vectors, switches) in INSTANCES.items():
        path = FOLDER + '/' + name
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, unreal.load_asset(FOLDER + '/' + parent))
        B._apply(mi, scalars, vectors, switches)
        B._save(mi)


def holes():
    if EAL.does_asset_exist(B.HOLES_MASTER) and not EAL.delete_asset(B.HOLES_MASTER):
        raise RuntimeError('could not delete the stale ' + B.HOLES_MASTER)
    mi = B.WH.make_holes_instance(FOLDER + '/MI_ParisRuin_Wall', FOLDER, unreal.load_asset(B.PLACEHOLDER_MESH), grid_axis=None,
                                  two_sided=True, name='MI_ParisRuin_Wall_Holes', inner_tint=True, inner_darken=0.6, inner_color=(0.080, 0.066, 0.050))
    B._apply(mi, {}, {}, OFF)
    B._save(mi)
    if mi.get_editor_property('parent').get_path_name().split('.')[0] != B.HOLES_MASTER:
        raise RuntimeError('hole instance has the wrong parent')


def stats():
    berlin = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_'
    rows = {}
    for path in [FOLDER + '/MI_ParisRuin_' + n for n in ('Wall', 'Wall_Holes', 'Rubble', 'Rubble_Foot')] + [berlin + n for n in ('Wall', 'Wall_Holes', 'Rubble')]:
        s = MEL.get_statistics(unreal.load_asset(path))
        rows[path.rsplit('/', 1)[1]] = dict(ps=s.num_pixel_shader_instructions, vs=s.num_vertex_shader_instructions, tex=s.num_pixel_texture_samples)
    json.dump(rows, open(OUT + 'material_stats.json', 'w'), indent=1)
    unreal.log_warning('PARIS_HAUS STATS ' + json.dumps(rows))


B.Graph.texture = texture
if os.environ.get('MAT_MODE') == 'textures':          # new pictures only, the materials stay as they are
    B.import_textures()
elif os.environ.get('MAT_MODE', 'all') != 'stats':
    # M_ParisRuin is the parent of the Warsaw house materials, and MI_ParisRuin_* on the map belong to M_ParisRuinRelief (ruinlook/look_material_build.py)
    if os.environ.get('MAT_OLD') != '1':
        raise RuntimeError('this rebuilds the old flat look and Warsaw\'s parent material: use ruinlook/look_material_build.py, or MAT_OLD=1')
    master(B.import_textures())
    instances()
    holes()
if os.environ.get('MAT_MODE') != 'textures':
    stats()
unreal.log_warning('PARIS_HAUS MATERIALS DONE')
