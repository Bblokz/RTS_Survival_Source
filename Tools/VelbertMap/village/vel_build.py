"""Velbert village in Unreal: textures, material, meshes, Blueprints. Idempotent; writes only under Environment/Velbert/Village.

  python ../run_locked.py ue vel-village --debuggame -- sh cmd.sh vel_build.py build -nullrhi [STEPS=tex,mat,mesh,remnants,base,houses,props,check] [ONLY=Slate_A+Barn_B]
Source: V:/RR_Velbert/village/tex, V:/RR_Velbert/blender/village/FBX (pieces.json). Report: V:/RR_Velbert/village/build_report.json.
Houses: children of BP_VEL_House_Base_<remnant>, copies of BP_BerlinRuin_Base whose two spawn classes are changed (method of WarsawMap/tenements/war_kit_build.py):
the house sinks completely, dust hides the lower half, the remnant (cover) stands on the plot. Props: children of BP_BerlinFurniture_Base (vehicles crush them).
Stone walls: children of BP_BerlinCover_Base (infantry cover, crushed by medium and heavy tanks). Poles, wires and the mast: plain actors without damage.
"""
import json
import math
import os
import sys

import unreal

T = 'D:/UE5Projects/RTS_Survival/Source/Tools/'
sys.path[:0] = [T + 'BerlinMap/ruinkit', T + 'WallChunks', T + 'VelbertMap/village']
import cover_build as cb  # noqa: E402
import held  # noqa: E402
import heap_cover_build as hb  # noqa: E402
import make_wall_holes_material as WH  # noqa: E402
import ruin_blueprints_build as B  # noqa: E402

EAL, MEL, PROP = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/'
TEX, MAT, MESH, BPS = ROOT + 'Textures', ROOT + 'Materials', ROOT + 'Meshes', ROOT + 'Blueprints'
TRIAL = os.environ.get('TRIAL')                                                     # name of a trial folder: new meshes and Blueprints go there, materials stay the live ones (read only)
if TRIAL:
    MESH, BPS = ROOT + TRIAL + '/Meshes', ROOT + TRIAL + '/Blueprints'
HOME = {'Wood': ROOT + TRIAL + '/'} if TRIAL else {}                                   # sets of this round: in a trial also their textures and instances go to the trial folder
BERLIN = '/Game/RTS_Survival/Blueprints/Environment/Berlin/'
CRUSH_BASE = BERLIN + 'Furniture/Blueprints/BP_BerlinFurniture_Base'
INFANTRY_ONLY = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Terrain/BP_NavArea_WAR_InfantryOnly.BP_NavArea_WAR_InfantryOnly_C'      # read only
DUSTY = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Dusty'
WOOD_CUE = '/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/Sounds/Cue_FarmCrush_Wood'
STONE_CUE = '/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapseSmallStoneObj/Cue_SmallStoneObj_Collapse'
FBX, SRC, OUT = os.environ.get('FBXDIR', 'V:/RR_Velbert/blender/village/FBX/'), 'V:/RR_Velbert/village/tex/', 'V:/RR_Velbert/village/'
INFO = json.load(open(FBX + 'pieces.json'))
for _s in INFO.values():
    b = _s['bounds']
    _s['ue'] = [b[0], -b[4], b[2], b[3], -b[1], b[5]]
KINDS = ('House', 'Props', 'Rubble', 'Camp', 'Wood')
REPORT = dict(meshes={}, blueprints={}, errors=[])
ONLY = [k for k in os.environ.get('ONLY', '').split('+') if k]
STEPS = os.environ.get('STEPS', 'tex,mat,mesh,remnants,base,houses,props,check').split(',')
REMNANTS = [k for k, s in INFO.items() if s['kind'] == 'remnant']
HOUSES = [k for k, s in INFO.items() if s['kind'] in ('shell', 'ruin') and s.get('remnant')]
WALLS = [k for k, s in INFO.items() if s.get('cover')]
PLAIN = [k for k, s in INFO.items() if s['kind'] in ('mast', 'hut', 'lamp', 'wires', 'ground') or k.startswith('Pole')]
DEBRIS = [k for k, s in INFO.items() if s['kind'] in ('debris', 'part')]
CRUSH = [k for k, s in INFO.items() if k not in REMNANTS + HOUSES + WALLS + PLAIN + DEBRIS]
# rule, health, reduction, aim height, tip (1 = falls flat), sink cm, seconds, sound
LIGHT, MEDIUM, HEAVY = 'ANY_TANK', 'MEDIUM_OR_HEAVY_TANK', 'HEAVY_TANK'
AREA = {LIGHT: 'RTS_NavArea_BlockChar', MEDIUM: 'RTS_NavArea_BlockCharLight', HEAVY: 'RTS_NavArea_BlockCharLightMedium'}
TRAITS = {'CampDugout': (MEDIUM, 650, 6, 110, .2, 360, 1.8, WOOD_CUE), 'CampTent': (LIGHT, 180, 0, 90, .35, 330, 1.4, WOOD_CUE), 'CampFuel': (LIGHT, 260, 0, 60, .3, 300, 1.5, WOOD_CUE), 'CampStores': (LIGHT, 220, 0, 70, .4, 180, 1.3, WOOD_CUE),
          'CampWash': (LIGHT, 90, 0, 130, .85, 60, 1.1, WOOD_CUE), 'LineRepair': (LIGHT, 180, 0, 60, .4, 180, 1.3, WOOD_CUE), 'StoveCart': (LIGHT, 240, 0, 80, .5, 240, 1.4, WOOD_CUE), 'Shrine': (HEAVY, 900, 10, 120, .3, 520, 1.8, STONE_CUE), 'HayWaggon': (LIGHT, 260, 0, 80, .5, 230, 1.4, WOOD_CUE), 'HayBarn': (MEDIUM, 600, 3, 150, .35, 700, 1.9, WOOD_CUE), 'Trough': (MEDIUM, 600, 8, 50, .2, 220, 1.5, STONE_CUE),
          'ShepherdHut': (LIGHT, 320, 0, 130, .8, 400, 1.6, WOOD_CUE), 'LogPile': (HEAVY, 700, 8, 80, .15, 200, 1.6, WOOD_CUE), 'SawPlace': (LIGHT, 200, 0, 60, .5, 160, 1.3, WOOD_CUE), 'LorryLoad': (LIGHT, 220, 0, 60, .4, 150, 1.3, WOOD_CUE),
          'BurntLorry': (HEAVY, 650, 6, 90, .1, 250, 1.7, STONE_CUE), 'Fence': (LIGHT, 130, 0, 60, .85, 30, 1.1, WOOD_CUE), 'FieldGate': (LIGHT, 160, 0, 60, .85, 40, 1.1, WOOD_CUE), 'Well': (HEAVY, 700, 8, 50, .15, 290, 1.6, STONE_CUE), 'Privy': (LIGHT, 220, 0, 90, .9, 90, 1.2, WOOD_CUE),
          'Handcart': (LIGHT, 150, 0, 50, .5, 90, 1.1, WOOD_CUE), 'HayRack': (LIGHT, 160, 0, 80, .6, 160, 1.3, WOOD_CUE), 'Apple': (MEDIUM, 450, 4, 90, .85, 90, 1.4, WOOD_CUE), 'Milestone': (MEDIUM, 350, 8, 50, .7, 50, 1.1, STONE_CUE),
          'WaysideCross': (MEDIUM, 800, 8, 90, .5, 230, 1.6, STONE_CUE), 'Signpost': (LIGHT, 120, 0, 90, .9, 25, 1.0, WOOD_CUE), 'BusStop': (MEDIUM, 500, 3, 120, .35, 300, 1.6, WOOD_CUE), 'CartShed': (MEDIUM, 700, 4, 120, .25, 400, 1.8, WOOD_CUE)}
HOUSE_STATS = {'Slate': ('filler', 2400, 10), 'Frame': ('filler', 2200, 8), 'Farm': ('filler', 2900, 10), 'Inn': ('filler', 2700, 10), 'Kotten': ('stub', 1500, 8), 'Barn': ('stub', 1500, 5), 'Trafo': ('stub', 1500, 10)}
DUST = (0.15, 0.15, 0.155, 1.0)                 # night: the smoke is hardly lit by the moon, the tint of the day maps would shine


def log(t):
    unreal.log_warning('VEL_VIL ' + t)


READS = {'check', 'verify'}


def gate():
    """Nothing in a live folder outside main's window (decoy, 29 December: TRIAL moves meshes and Blueprints only, the default steps tex and mat stayed live)."""
    if set(STEPS) <= READS:
        return
    if TRIAL:
        if not set(STEPS) <= READS | {'wood', 'mesh', 'props', 'droptrial'} or not ONLY or 'HandLamp' in ONLY or set(ONLY) & set(LAMPS):
            raise RuntimeError('TRIAL covers only the steps wood, mesh and props of named pieces, not %s %s' % (STEPS, ONLY))
    elif not held.window():
        raise RuntimeError('live folder, and install_window.txt does not name vel-village: nothing done')


def save(asset):
    if TRIAL and not asset.get_path_name().startswith(ROOT + TRIAL + '/'):
        raise RuntimeError('trial run would save the live asset ' + asset.get_path_name())
    if not TRIAL and not held.window():
        raise RuntimeError('no window, not saved: ' + asset.get_path_name())
    if not EAL.save_loaded_asset(asset, False):
        REPORT['errors'].append(asset.get_name() + ': not saved (file held?)')


def want(key):
    return not ONLY or key in ONLY


def home(kind, what):
    return HOME.get(kind, ROOT) + what


def mi(kind, holes=False):
    return unreal.load_asset(home(kind, 'Materials') + '/MI_VEL_' + kind + ('_WallHoles' if holes else ''))


LAMPS = {'StoveCart': ('HandLamp', None, 7.0, 750), 'Shrine': ('Mast_Lamp', (34.0, 0.0, 96.0), 0.0, 0)}      # glowing part, place (None: from pieces.json), candela, reach. Child of the mesh: it sinks and goes with its object


def hand_lamp_material():
    """Warm glass: the ochre of the hay band as light."""
    if EAL.does_asset_exist(MAT + '/MI_VEL_HandLamp'):
        return
    i = unreal.AssetToolsHelpers.get_asset_tools().create_asset('MI_VEL_HandLamp', MAT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(i, unreal.load_asset(MAT + '/M_VEL_Village'))
    for par_, k in (('BaseColor', 'BC'), ('Normal', 'N'), ('ORM', 'ORM')):
        MEL.set_material_instance_texture_parameter_value(i, par_, unreal.load_asset('%s/T_VEL_Props_%s' % (TEX, k)))
    MEL.set_material_instance_scalar_parameter_value(i, 'Glow', 90.0)
    MEL.update_material_instance(i)
    save(i)


def lamp(bp, key):
    """Glowing glass and, for the cart, one small warm light without shadow, both children of the mesh."""
    part, at, candela, reach = LAMPS[key]
    if at is None:
        x, y, z = INFO[key]['lamp']
        at = (x, -y, z)
    for name, cls in (('LampGlass', unreal.StaticMeshComponent),) + ((('LampLight', unreal.PointLightComponent),) if candela else ()):
        named = cb._named(bp)
        if name not in named:
            cb._add_component(bp, named['MainMesh'][0], cls, name)
        c = SDL.get_object(cb._named(bp)[name][1])
        c.set_editor_property('relative_location', unreal.Vector(*at))
        c.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
        c.set_editor_property('cast_shadow' if name == 'LampGlass' else 'cast_shadows', False)
        if name == 'LampGlass':
            c.set_editor_property('static_mesh', mesh(part))
            c.set_editor_property('relative_scale3d', unreal.Vector(.8, .8, .8) if key == 'Shrine' else unreal.Vector(1, 1, 1))
            c.set_editor_property('can_ever_affect_navigation', False)
            c.set_editor_property('generate_overlap_events', False)
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        else:
            for k, v in dict(intensity_units=unreal.LightUnits.CANDELAS, intensity=candela, attenuation_radius=float(reach), light_color=unreal.Color(r=255, g=184, b=104, a=255), max_draw_distance=11000.0,
                             max_distance_fade_range=2000.0, affect_reflection=False).items():
                c.set_editor_property(k, v)


def slots(key):
    return [s[6:] for s in INFO[key]['slots']]


def holes_of(key):
    """Damaged materials by slot; rubble is always the last slot and never holed."""
    return [mi(k, True) for k in slots(key) if k != 'Rubble']


def mesh(key):
    m = unreal.load_asset((ROOT + 'Meshes' if TRIAL and key not in ONLY else MESH) + '/' + INFO[key]['mesh'])            # a trial reads all other pieces from the live folder
    if m is None:
        raise RuntimeError('mesh missing: ' + key)
    return m


def debris():
    return [mesh(k) for k in sorted(DEBRIS)]


# ---------------------------------------------------------------------------------------------------------------- textures, material
def textures(kinds=KINDS):
    C = unreal.TextureCompressionSettings
    for kind in kinds:
        for key, srgb, comp in (('BC', True, C.TC_DEFAULT), ('N', False, C.TC_NORMALMAP), ('ORM', False, C.TC_MASKS)):
            name = 'T_VEL_%s_%s' % (kind, key)
            task = unreal.AssetImportTask()
            task.filename, task.destination_path, task.destination_name = SRC + name + '.png', home(kind, 'Textures'), name
            task.automated, task.replace_existing, task.save = True, True, False
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
            t = unreal.load_asset(home(kind, 'Textures') + '/' + name)
            t.set_editor_property('compression_settings', comp)
            t.set_editor_property('srgb', srgb)
            t.set_editor_property('flip_green_channel', False)
            t.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
            save(t)


def material():
    # rebuilds the holed twins of House, Props and Camp with the master; afterwards run the step wood again with MI_VEL_Wood_WallHoles deleted
    """M_VEL_Village: BC, N, ORM; vertex colour R soot, G moss, B dust, each broken up by a noise in the object's own space; brightness per actor."""
    path = MAT + '/M_VEL_Village'
    if EAL.does_asset_exist(path):
        m = unreal.load_asset(path)
        for _ in range(40):
            if MEL.get_num_material_expressions(m) == 0:
                break
            MEL.delete_all_material_expressions(m)
    else:
        m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_VEL_Village', MAT, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('used_with_static_lighting', True)
    m.set_editor_property('used_with_niagara_mesh_particles', True)
    m.set_editor_property('used_with_instanced_static_meshes', True)
    links, row = [], [0]
    E = lambda n: getattr(unreal, 'MaterialExpression' + n)  # noqa: E731

    def node(cls, x=0, **kw):
        row[0] += 1
        n = MEL.create_material_expression(m, E(cls), -2200 + x * 260, -900 + (row[0] * 137) % 2200)
        for k, v in kw.items():
            n.set_editor_property(k, v)
        return n

    def con(a, b, pin):
        a, out = a if isinstance(a, tuple) else (a, '')
        links.append((MEL.connect_material_expressions(a, out, b, pin), '%s.%s -> %s.%s' % (a.get_class().get_name()[18:], out, b.get_class().get_name()[18:], pin)))

    def op(cls, a, b, x):
        n = node(cls, x)
        for v, pin, const in ((a, 'A', 'const_a'), (b, 'B', 'const_b')):
            if isinstance(v, (int, float)):
                n.set_editor_property(const, float(v))
            else:
                con(v, n, pin)
        return n
    mul, add, sub = (lambda a, b, x=3: op('Multiply', a, b, x)), (lambda a, b, x=3: op('Add', a, b, x)), (lambda a, b, x=3: op('Subtract', a, b, x))

    def sat(a, x=4):
        n = node('Saturate', x)
        con(a, n, '')
        return n

    def lerp(a, b, k, x=5):
        n = node('LinearInterpolate', x)
        for v, pin, const in ((a, 'A', 'const_a'), (b, 'B', 'const_b')):
            if isinstance(v, (int, float)):
                n.set_editor_property(const, float(v))
            else:
                con(v, n, pin)
        con(k, n, 'Alpha')
        return n
    par = lambda name, v: node('ScalarParameter', 1, parameter_name=name, default_value=v)  # noqa: E731
    S = unreal.MaterialSamplerType
    tx = lambda name, tex, st: node('TextureSampleParameter2D', 1, parameter_name=name, texture=unreal.load_asset(TEX + '/T_VEL_House_' + tex), sampler_type=st)  # noqa: E731
    bc, nm, orm = tx('BaseColor', 'BC', S.SAMPLERTYPE_COLOR), tx('Normal', 'N', S.SAMPLERTYPE_NORMAL), tx('ORM', 'ORM', S.SAMPLERTYPE_MASKS)
    world = node('WorldPosition')
    local = node('TransformPosition', 0, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD, transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    con(world, local, '')

    def mask(a, ch, x=1):
        n = node('ComponentMask', x, **{c: c in ch for c in 'rgba'})
        con(a, n, '')
        return n
    lz = mask(local, 'b')
    two = node('AppendVector', 2)
    con(mul(lz, .63), two, 'A'), con(mul(lz, .81), two, 'B')
    plane = add(mask(local, 'rg'), two, 2)

    def noise(size):
        n = node('TextureSample', 2, texture=unreal.load_asset(WH.NOISE), sampler_type=S.SAMPLERTYPE_LINEAR_GRAYSCALE)
        con(mul(plane, 1.0 / size, 2), n, 'UVs')
        return (n, 'R')
    n = sub(mul(add(mul(noise(610.0), .62), mul(noise(143.0), .38)), 1.30), .235)       # the engine's noise has mean .56 and little spread: brought to that of the previews
    vc = node('VertexColor', 1)
    k = sat(mul(mul((vc, 'R'), par('Soot', 1.3)), add(n, .35)))
    g = sat(mul(sub(add(mul((vc, 'G'), par('Moss', .95)), n), 1.0), 3.0))
    d = sat(mul(mul((vc, 'B'), par('Dust', .75)), add(n, .40)))
    ao = add(mul((orm, 'R'), .55), .45)
    act = node('ActorPositionWS', 0)                                                  # per house: brightness 0.88 to 1.10; only x and y, so it does not flicker while a house sinks
    dot = node('DotProduct', 1)
    con(mask(act, 'rg'), dot, 'A'), con(node('Constant2Vector', 0, r=.00137, g=.00211), dot, 'B')
    fr = node('Frac', 2)
    con(dot, fr, '')
    tint = node('VectorParameter', 1, parameter_name='Tint', default_value=unreal.LinearColor(1, 1, 1, 1))
    c = mul(mul((bc, 'RGB'), mask(tint, 'rgb')), mul(mul(sub(1.0, mul(k, .70)), ao), add(mul(fr, .22), .88)))
    moss = node('Constant3Vector', 3, constant=unreal.LinearColor(.050, .062, .024, 1))
    c = lerp(c, mul(moss, add(mul((bc, 'G'), 3.0), .50)), mul(g, .66))                 # the stone or board below still shows its pattern
    mud = node('Constant3Vector', 3, constant=unreal.LinearColor(.150, .125, .092, 1))
    c = lerp(c, mul(mud, add(mul((bc, 'G'), 4.5), .45)), mul(d, .85))                  # mud too lets the pieces below show, or the foot of a heap is one grey sheet
    cover = node('Max', 4)
    kk = node('Max', 4)
    con(g, kk, 'A'), con(d, kk, 'B'), con(kk, cover, 'A'), con(mul(k, .6), cover, 'B')
    out = [(c, '', PROP.MP_BASE_COLOR), (lerp((orm, 'G'), .92, cover), '', PROP.MP_ROUGHNESS), (mul((orm, 'B'), sub(1.0, cover)), '', PROP.MP_METALLIC), (nm, 'RGB', PROP.MP_NORMAL), (orm, 'R', PROP.MP_AMBIENT_OCCLUSION),
           (mul((bc, 'RGB'), par('Glow', 0.0)), '', PROP.MP_EMISSIVE_COLOR)]
    for a, pin, prop in out:
        links.append((MEL.connect_material_property(a, pin, prop), str(prop)))
    lost = [t for ok, t in links if not ok]
    if lost:
        raise RuntimeError('M_VEL_Village: links failed ' + str(lost))
    MEL.recompile_material(m)
    save(m)
    for name in KINDS + ('Lamp',):
        p = MAT + '/MI_VEL_' + name
        i = unreal.load_asset(p) if EAL.does_asset_exist(p) else unreal.AssetToolsHelpers.get_asset_tools().create_asset('MI_VEL_' + name, MAT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(i, m)
        kind = 'Props' if name == 'Lamp' else name
        for par_, key in (('BaseColor', 'BC'), ('Normal', 'N'), ('ORM', 'ORM')):
            MEL.set_material_instance_texture_parameter_value(i, par_, unreal.load_asset('%s/T_VEL_%s_%s' % (TEX, kind, key)))
        if name == 'Rubble':                                                         # lime, clay and wood warm the slate: grey-blue under the moon otherwise
            MEL.set_material_instance_vector_parameter_value(i, 'Tint', unreal.LinearColor(.98, .83, .68, 1))
        if name == 'Lamp':
            MEL.set_material_instance_scalar_parameter_value(i, 'Glow', 60.0)
        MEL.update_material_instance(i)
        save(i)
    if REPORT['errors']:
        raise RuntimeError('materials not saved: the _WallHoles copies stay as they are')
    holes_master = path + WH.SUFFIX
    if EAL.does_asset_exist(holes_master):                                            # ours, stale after a rebuild
        for name in ('House', 'Props', 'Camp'):
            EAL.delete_asset(MAT + '/MI_VEL_%s_WallHoles' % name)
        EAL.delete_asset(holes_master)
    for name in ('House', 'Props', 'Camp'):
        h = WH.make_holes_instance(MAT + '/MI_VEL_' + name, MAT, unreal.load_asset('/Engine/BasicShapes/Cube'), grid_axis=None, two_sided=True, name='MI_VEL_%s_WallHoles' % name, inner_tint=True, inner_darken=.55,
                                   inner_color=(.17, .15, .125))
        save(h)


def small_set(kind):
    """Camp (cloth, sods, painted cans) or Wood (crates, battens): own texture set, instance and holed twin. Leaves the master and the sets that stand on the map alone."""
    textures((kind,))
    mat, name = home(kind, 'Materials'), 'MI_VEL_' + kind
    p = mat + '/' + name
    i = unreal.load_asset(p) if EAL.does_asset_exist(p) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, mat, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(i, unreal.load_asset(MAT + '/M_VEL_Village'))
    for par_, key in (('BaseColor', 'BC'), ('Normal', 'N'), ('ORM', 'ORM')):
        MEL.set_material_instance_texture_parameter_value(i, par_, unreal.load_asset('%s/T_VEL_%s_%s' % (home(kind, 'Textures'), kind, key)))
    MEL.update_material_instance(i)
    save(i)
    if not EAL.does_asset_exist(p + WH.SUFFIX):
        save(WH.make_holes_instance(p, mat, unreal.load_asset('/Engine/BasicShapes/Cube'), grid_axis=None, two_sided=True, name=name + '_WallHoles', inner_tint=True, inner_darken=.55, inner_color=(.17, .15, .125)))


# ---------------------------------------------------------------------------------------------------------------- meshes
def lods(key):
    s = INFO[key]
    if s['kind'] == 'debris' or s['tris'] < 700:
        return None
    if key.startswith(('Fence', 'Pole', 'Apple', 'Mast', 'Wires', 'Handcart', 'Privy', 'HeadFrame', 'HayWaggon', 'StoveCart', 'SawPlace', 'Flags', 'Tall_Strut', 'Tall_PowerMast')):                       # thin parts: heavy reduction shreds them
        return [(1.0, 1.0), (.55, .12)]
    if key == 'CampFuel':                                                         # the net is made of single strips: they may not melt together
        return [(1.0, 1.0), (.60, .35), (.30, .16)]
    if s['tris'] > 6000:
        return [(1.0, 1.0), (.50, .55), (.24, .28), (.10, .12)]
    return [(1.0, 1.0), (.45, .30), (.20, .12)] if s['tris'] > 2000 else [(1.0, 1.0), (.45, .20)]


def fbx(name):
    """cb.import_mesh with one switch more: over a mesh that is there already, the engine keeps the old list of slots (found in the trial of round 8) unless reset_to_fbx_on_material_conflict is set."""
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH,
                     reset_to_fbx_on_material_conflict=True).items():
        ui.set_editor_property(k, v)
    data = ui.get_editor_property('static_mesh_import_data')
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE, reorder_material_to_fbx_order=True).items():
        data.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = FBX + name + '.fbx', MESH, name
    t.automated, t.save, t.replace_existing, t.options = True, False, True, ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])


def import_meshes(keys):
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    try:
        cb.MODEL, cb.MESHES = FBX[:-4], MESH
        for key in keys:
            s = INFO[key]
            fbx(s['mesh'])
            m = mesh(key)
            got = [str(x.get_editor_property('material_slot_name')) for x in m.get_editor_property('static_materials')]
            if got != s['slots']:
                raise RuntimeError('%s: slots %s, not %s' % (key, got, s['slots']))
            for i, k in enumerate(slots(key)):
                m.set_material(i, mi({'Mast_Lamp': 'Lamp', 'HandLamp': 'HandLamp'}.get(key, k)))
            nan = m.get_editor_property('nanite_settings')
            nan.enabled = False
            m.set_editor_property('nanite_settings', nan)
            if not s['hulls']:
                sms.remove_collisions(m)
            steps = lods(key)
            if steps:
                o = unreal.StaticMeshReductionOptions()
                o.set_editor_property('auto_compute_lod_screen_size', False)
                o.set_editor_property('reduction_settings', [unreal.StaticMeshReductionSettings(percent_triangles=a, screen_size=b) for a, b in steps])
                sms.set_lods(m, o)
            m.set_editor_property('light_map_coordinate_index', 0)
            m.modify()
            save(m)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')


def check_mesh(key):
    s, m = INFO[key], mesh(key)
    box = m.get_bounding_box()
    got = [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]
    tris = [m.get_num_triangles(i) for i in range(m.get_num_lods())]
    hulls = len(B.hull_boxes(m))
    bad = []
    if max(abs(a - b) for a, b in zip(got, s['ue'])) > 2:
        bad.append('bounds %s, Blender %s' % ([round(v) for v in got], [round(v) for v in s['ue']]))
    if tris[0] < s['tris'] * .97 or min(tris) < 10 or len(tris) != len(lods(key) or [1]):
        bad.append('triangles %s of %d' % (tris, s['tris']))
    if hulls != s['hulls']:
        bad.append('%d hulls of %d' % (hulls, s['hulls']))
    if any(m.get_material(i) is None or not m.get_material(i).get_name().startswith('MI_VEL_') for i in range(len(s['slots']))):
        bad.append('material')
    REPORT['meshes'][key] = dict(tris=tris, hulls=hulls)
    REPORT['errors'] += ['mesh %s: %s' % (key, b) for b in bad]


# ---------------------------------------------------------------------------------------------------------------- Blueprints
def blueprint(name, parent, folder=BPS):
    path = folder + '/' + name
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
        if not unreal.MathLibrary.class_is_child_of(bp.generated_class(), parent):
            raise RuntimeError(name + ' exists with another parent')
        return bp
    f = unreal.BlueprintFactory()
    f.set_editor_property('parent_class', parent)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Blueprint, f)


def finish(bp, key):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    REPORT['blueprints'][key] = bp.get_name()


def cover(key, health, reduction, plot=None, rule=None):
    """Child of BP_BerlinCover_Base: heap, remnant or wall with prone sockets all round."""
    m, base = mesh(key), unreal.load_asset(BERLIN + 'RuinKit/Cover/BP_BerlinCover_Base')
    hulls = cb.hull_points(m)
    boxes = cb.nav_boxes(hulls)
    clear = boxes
    if plot:                                                                          # vehicles keep off the plot; infantry only off the stumps
        hx, hy = plot
        p = dict(cx=0.0, cy=0.0, hu=hx, hv=hy, yaw=0.0, z0=0.0, z1=cb.NAV_BOX_TOP, rect=(0.0, 0.0, hx, hy, 0.0), area=unreal.load_class(None, INFANTRY_ONLY))
        clear, boxes = [dict(p)], [p] + [b for b in boxes if 2 * min(b['hu'], b['hv']) <= cb.WALL_MAX_THICKNESS and b['z1'] > 60]
    sockets = hb.make_sockets(hulls, clear, 15.0)
    hb.apply_sockets(m, sockets)
    hb.HEAPS[key] = (None, None, health, reduction, 15.0)
    make, box = cb.get_or_create_blueprint, cb.setup_nav_box
    area = cb.nav_area_class(AREA[rule]) if rule else None
    hb.cb.get_or_create_blueprint = lambda _n, _b: (blueprint('BP_VEL_' + key, base.generated_class()), False)
    cb.setup_nav_box = lambda c, b, a=None: box(c, b, a or b.get('area') or area)
    try:
        hb.build_blueprint(key, m, hulls, boxes, debris(), base)
    finally:
        hb.cb.get_or_create_blueprint, cb.setup_nav_box = make, box
    bp = unreal.load_asset(BPS + '/BP_VEL_' + key)
    if rule:
        named = cb._named(bp)
        h = cb._own(bp, named, 'WallHoleDamage')
        cb.setup_holes_template(h, debris(), collapse_on_death=False)
        h.set_editor_property('DamagedMaterials', holes_of(key))
        cb.setup_crush_defaults(unreal.get_default_object(bp.generated_class()), rule, m)
    finish(bp, key)
    if len(sockets) < 3:
        REPORT['errors'].append('%s: only %d cover sockets' % (key, len(sockets)))
    REPORT['blueprints'][key] += ', %d sockets, %d nav boxes' % (len(sockets), len(boxes))


def dust_spot():
    bp = blueprint('BP_VEL_DustSpot', unreal.Actor.static_class())
    unreal.get_default_object(bp.generated_class()).set_editor_property('initial_life_span', .1)
    finish(bp, 'DustSpot')


def bases():
    """One copy of the Berlin death base per remnant; its graph names the two classes it spawns as literals, so they are changed there."""
    dust_spot()
    edits = []
    for key in REMNANTS:
        name = 'BP_VEL_House_Base_' + key[8:]
        path = BPS + '/' + name
        if not EAL.does_asset_exist(path) and EAL.duplicate_asset(BERLIN + 'RuinKit/Blueprints/BP_BerlinRuin_Base', path) is None:
            raise RuntimeError('duplicate failed: ' + name)
        if not B.base_death_ready(unreal.load_asset(path)):
            raise RuntimeError(name + ' has no death graph')
        nodes = [n for n in ('K2Node_SpawnActorFromClass_%d' % i for i in range(3000)) if unreal.find_object(None, '%s.%s:SpawnDeathHeaps.%s' % (path, name, n)) is not None]
        if len(nodes) != 2:
            raise RuntimeError('%s: expected two spawn nodes, found %s' % (name, nodes))
        edits.append({'blueprint': path, 'edits': [{'graph': 'SpawnDeathHeaps', 'node': n, 'pin': 'Class', 'value': '%s/BP_VEL_%s.BP_VEL_%s_C' % (BPS, c, c)} for n, c in zip(nodes, ('DustSpot', key))]})
    json.dump(edits, open(OUT + 'pin_edits.json', 'w'), indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'RTS.Blueprint.SetPinDefaults ' + OUT + 'pin_edits.json')


def death(key):
    """Numbers of the fall, from this house's own size (rule of Warsaw: 480 cm/s, everything under the ground, dust round the walls up to half the height)."""
    s = INFO[key]
    top, hx, hy = s['ue'][5], s['d'] * 50.0, s['w'] * 50.0
    lift = math.hypot(hx, hy) * math.sin(math.radians(6))
    sink = round((top + lift) * 1.07 + 60)
    time = round(max(2.4, sink / 480.0), 1)
    points = []
    for n, z in enumerate([0.0] + [z for z in (380.0, 760.0) if z <= top * .5]):
        a, b = hx + 60, hy + 60
        count = max(6, round(4 * (a + b) / (520 * (1 + .25 * n))))
        for k in range(count):
            q = (k + .5 * (n % 2)) / count * 4 * (a + b)
            for ln, st, d in ((2 * b, (a, -b), (0, 1)), (2 * a, (a, b), (-1, 0)), (2 * b, (-a, b), (0, -1)), (2 * a, (-a, -b), (1, 0))):
                if q <= ln:
                    points.append((round(st[0] + d[0] * q), round(st[1] + d[1] * q), round(z)))
                    break
                q -= ln
    return dict(sink=sink, time=time, points=points, top=top, spread=(round(hx * .6), round(hy * .6)), left=round((top + lift) * 1.07 - sink))


def house(key):
    s, m = INFO[key], mesh(key)
    base = unreal.load_asset(BPS + '/BP_VEL_House_Base_' + s['remnant'])
    bp = blueprint('BP_VEL_' + key, base.generated_class())
    kind, health, red = HOUSE_STATS[s['remnant']]
    if s['kind'] == 'ruin':
        health = round(health * .7)
    named = B.ensure_components(bp, 1)
    B.setup_mesh_template(named['StaticMesh'][1], m)
    B.DEATH_CLASS_OF[key.split('_')[0]] = 'stub' if kind == 'stub' else 'two_storey' if 'two_storey' in B.DEATH else 'tall'
    B.setup_holes_template(named['WallHoleDamage'][1], kind, False, debris(), True, key)
    named['WallHoleDamage'][1].set_editor_property('DamagedMaterials', holes_of(key))
    hx, hy = s['d'] * 50.0 - 10, s['w'] * 50.0 - 10
    B.setup_nav_box(named['NavBlock_00'][1], (-hx, -hy, 0.0, hx, hy, 400.0), True)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo, d = unreal.get_default_object(bp.generated_class()), death(key)
    x = lambda v: unreal.Vector(v, v, v)  # noqa: E731
    spot = lambda p: unreal.Transform(unreal.Vector(*p), unreal.Rotator(), unreal.Vector(1, 1, 1))  # noqa: E731
    for k, v in dict(health=float(health), damage_reduction=float(red), aim_offset_points=B.aim_points(B.hull_boxes(m), B.CLASSES[kind]['aims']), SinkOnDeath=True, LeaveRemnant=False, SinkDeltaZ=float(d['sink']), SinkTime=d['time'],
                     SinkMinTilt=3.0, SinkMaxTilt=6.0, SinkMinYaw=1.0, SinkMaxYaw=3.0, HeapDustDelay=.10, HeapDustLead=.25, DustPulseInterval=round(max(.7, d['time'] / 5), 2), DustSpreadX=float(d['spread'][0]),
                     DustSpreadY=float(d['spread'][1]), DeathVfxOffset=unreal.Vector(0, 0, round(min(700.0, d['top'] * .30))), DeathDustScale=x(1.25), DeathHeapDustScale=x(1.0), DeathDustSpeed=1.0,
                     DeathDustColor=unreal.LinearColor(*DUST), DeathDustVfx=unreal.load_asset(DUSTY), DeathSound=unreal.load_asset(B.COLLAPSE_CUE), DeathHeapsLarge=[spot((0, 0, 0))],
                     DeathHeapsSmall=[spot(p) for p in d['points']]).items():
        cdo.set_editor_property(k, v)
    finish(bp, key)
    if d['left'] >= 0:
        REPORT['errors'].append('%s: %d cm stay above the ground' % (key, d['left']))


def crush_mesh(comp, m):
    """MainMesh of the crush base: blocks shots, vehicles overlap (furniture_blueprints_build.setup_mesh_template)."""
    cb.setup_mesh_template(comp, m)
    comp.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    comp.set_editor_property('generate_overlap_events', True)
    ch = unreal.CollisionChannel
    for c in (ch.ECC_BUILDING_PLACEMENT, ch.ECC_PLAYER_OBJ, ch.ECC_ENEMY_OBJ):
        comp.set_collision_response_to_channel(c, unreal.CollisionResponseType.ECR_OVERLAP)


def prop(key):
    rule, health, red, aim, tip, sink, time, cue = next(v for k, v in TRAITS.items() if key.startswith(k))
    m, base = mesh(key), unreal.load_asset(CRUSH_BASE)
    bp = blueprint('BP_VEL_' + key, base.generated_class())
    named = cb._named(bp)
    crush_mesh(cb._own(bp, named, 'MainMesh'), m)
    if key in LAMPS:
        lamp(bp, key)
    pts = [p for h in cb.hull_points(m) for p in h]
    lo, hi = [min(p[i] for p in pts) for i in (0, 1)], [max(p[i] for p in pts) for i in (0, 1)]
    cb.setup_nav_box(cb._own(bp, named, 'NavBlock'), dict(cx=(lo[0] + hi[0]) / 2, cy=(lo[1] + hi[1]) / 2, hu=(hi[0] - lo[0]) / 2, hv=(hi[1] - lo[1]) / 2, yaw=0.0, z0=0.0, z1=125.0), cb.nav_area_class(AREA[rule]))
    if key == 'CampWash':                                                          # a line between two poles stops nobody
        cb._own(bp, named, 'NavBlock').set_editor_property('can_ever_affect_navigation', False)
    h = cb._own(bp, named, 'WallHoleDamage')
    cb.setup_holes_template(h, debris(), collapse_on_death=False)
    grid = h.get_editor_property('GridSettings')
    grid.set_editor_property('max_collapse_pieces', 26 if health > 300 else 14)
    h.set_editor_property('GridSettings', grid)
    h.set_editor_property('DamagedMaterials', holes_of(key))
    col = h.get_editor_property('CollapseSettings')
    col.set_editor_property('collapse_sound', unreal.load_asset(cue))
    h.set_editor_property('CollapseSettings', col)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for k, v in dict(health=float(health), damage_reduction=float(red), aim_offset_points=[unreal.Vector(0, 0, aim)], CrushDestructionType=getattr(unreal.CrushDestructionType, rule), CrushTipSpeedScale=tip,
                     CrushSinkDeltaZ=float(sink), CrushSinkTime=time, CrushSound=unreal.load_asset(cue)).items():
        cdo.set_editor_property(k, v)
    finish(bp, key)


def plain(key):
    """Actor with one mesh: poles, wires, mast. No health; poles and the mast's foot keep vehicles off."""
    m = mesh(key)
    bp = blueprint('BP_VEL_' + key, unreal.Actor.static_class())
    named = cb._named(bp)
    root = named.get('__root__', named['__actor__'])[0]
    if 'StaticMesh' not in named:
        cb._add_component(bp, root, unreal.StaticMeshComponent, 'StaticMesh')
    solid = INFO[key]['hulls'] > 0
    if solid and 'NavBlock' not in named:
        cb._add_component(bp, root, unreal.BoxComponent, 'NavBlock')
    named = cb._named(bp)
    c = SDL.get_object(named['StaticMesh'][1])
    cb.setup_mesh_template(c, m)
    c.set_editor_property('mobility', unreal.ComponentMobility.STATIC)
    c.set_editor_property('cast_shadow', key != 'Mast_Lamp')
    if not solid or key.startswith('Pole') or key in ('Mast_Stump', 'Mast_Guys', 'Mast_Fallen'):          # lattice, ropes and poles stop no shell
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    if solid:
        pts = [p for h in cb.hull_points(m) for p in h if p[2] < 200 or not key.startswith(('Mast_Guys', 'Tall'))]
        lo, hi = [min(p[i] for p in pts) for i in (0, 1)], [max(p[i] for p in pts) for i in (0, 1)]
        if key == 'Mast_Guys':
            lo, hi = [-100, -100], [100, 100]
        cb.setup_nav_box(SDL.get_object(named['NavBlock'][1]), dict(cx=(lo[0] + hi[0]) / 2, cy=(lo[1] + hi[1]) / 2, hu=(hi[0] - lo[0]) / 2, hv=(hi[1] - lo[1]) / 2, yaw=0.0, z0=0.0, z1=200.0))
    finish(bp, key)


def snapshot():
    out = {}
    for path in (CRUSH_BASE, BERLIN + 'RuinKit/Blueprints/BP_BerlinRuin_Base', BERLIN + 'RuinKit/Cover/BP_BerlinCover_Base'):
        bp = unreal.load_asset(path)
        for name, (_, data) in cb._named(bp).items():
            t = SDL.get_object(data) if not name.startswith('__') else None
            if isinstance(t, unreal.StaticMeshComponent):
                out[path + name] = str(t.get_editor_property('static_mesh'))
            elif isinstance(t, unreal.WallHoleDamageComponent):
                out[path + name] = str(list(t.get_editor_property('DamagedMaterials')))
            elif isinstance(t, unreal.BoxComponent):
                out[path + name] = str(t.get_editor_property('box_extent'))
    return out


def check():
    for key in INFO:
        check_mesh(key)
    reg, opts = unreal.AssetRegistryHelpers.get_asset_registry(), unreal.AssetRegistryDependencyOptions(include_hard_package_references=True, include_soft_package_references=False)
    for key in REMNANTS:
        found = sorted(str(d).rsplit('/', 1)[1] for d in (reg.get_dependencies(BPS + '/BP_VEL_House_Base_' + key[8:], opts) or []) if any(q in str(d) for q in ('BP_VEL_', 'CoverHeap')))
        if found != sorted(['BP_VEL_DustSpot', 'BP_VEL_' + key]):
            REPORT['errors'].append('base %s spawns %s' % (key, found))
    for a in json.load(open(OUT + 'placement.json'))['actors']:
        if not EAL.does_asset_exist(a['class'].split('.')[0]):
            REPORT['errors'].append('placement names a missing class: ' + a['class'])
    for f in ('placement.json', 'draft_placement.json'):
        for a in json.load(open('V:/RR_Velbert/camps/' + f))['actors'] if os.path.exists('V:/RR_Velbert/camps/' + f) else []:
            if not EAL.does_asset_exist(a['class'].split('.')[0]):
                REPORT['errors'].append('camps names a missing class: ' + a['class'])
    for n in ('House', 'Props', 'Camp') + (('Wood',) if mi('Wood') else ()):
        i, h = mi(n), mi(n, True)
        REPORT['holes ' + n] = dict(two_sided=h.get_editor_property('base_property_overrides').get_editor_property('two_sided'), textures=[MEL.get_material_instance_texture_parameter_value(x, 'BaseColor').get_name() for x in (i, h)])


def verify():
    """In a new process: every piece of ONLY against Blender (check_mesh), slots by name and material, and the mesh its Blueprint shows. TRIAL set: also writes the facts down; not set: compares with them."""
    out = {}
    for key in ONLY:
        check_mesh(key)
        m = mesh(key)
        out[key] = dict(REPORT['meshes'][key], slots=[[str(x.get_editor_property('material_slot_name')), x.material_interface.get_path_name()] for x in m.get_editor_property('static_materials')], nanite=m.get_editor_property('nanite_settings').enabled)
        if [x[0] for x in out[key]['slots']] != INFO[key]['slots']:
            REPORT['errors'].append('%s: slots %s' % (key, out[key]['slots']))
        opts = unreal.AssetRegistryDependencyOptions(include_hard_package_references=True, include_soft_package_references=False)
        names = [str(d) for d in unreal.AssetRegistryHelpers.get_asset_registry().get_dependencies(BPS + '/BP_VEL_' + key, opts) or []]      # an inherited component read from the Blueprint shows the values of the base class
        shown = [d for d in names if '/SM_VEL_' + key in d]
        if shown != [m.get_path_name().split('.')[0]]:
            REPORT['errors'].append('%s: its Blueprint names %s' % (key, names))
        holed = sorted(d for d in names if '/MI_VEL_' in d and d.endswith(WH.SUFFIX))
        if key in CRUSH and holed != sorted(x.get_path_name().split('.')[0] for x in holes_of(key)):
            REPORT['errors'].append('%s: damage materials %s' % (key, holed))
        sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        used = [[sms.get_lod_material_slot(m, lod, i) for i in range(m.get_num_sections(lod))] for lod in range(m.get_num_lods())]
        if sorted(used[0]) != list(range(len(slots(key)))):
            REPORT['errors'].append('%s: sections use the slots %s' % (key, used))
        counts = []                                                                    # per LOD: triangles of each slot. The player sees LOD 1 and 2 from the usual height, so they are asked as well
        for lod, row in enumerate(used):
            count = {}
            for i, at in enumerate(row):
                count[slots(key)[at]] = count.get(slots(key)[at], 0) + len(unreal.ProceduralMeshLibrary.get_section_from_static_mesh(m, lod, i)[1]) // 3
            counts.append(count)
        if any(set(c) != set(counts[0]) or any(0 in (c[a],) or c[a] > counts[0][a] for a in c) for c in counts[1:]) or any(sorted(r) != sorted(used[0]) for r in used[1:]):
            REPORT['errors'].append('%s: slots of the LODs %s, triangles %s' % (key, used, counts))
        count = counts[0]
        want_ = {a[6:]: b for a, b in json.load(open(OUT + 'test/r8_per_slot.json'))[key].items()}
        if set(count) != set(want_) or any(abs(count[a] - want_[a]) > .03 * want_[a] + 2 for a in want_):
            REPORT['errors'].append('%s: triangles per slot %s, Blender %s' % (key, count, want_))
        out[key].update(used=used, holed=holed, per_slot=counts)
    if any('Wood' in slots(k) for k in ONLY):
        for h in (False, True):
            i = mi('Wood', h)
            out['MI_VEL_Wood' + '_WallHoles' * h] = dict(parent=i.get_editor_property('parent').get_path_name(), tex=[MEL.get_material_instance_texture_parameter_value(i, q).get_path_name() for q in ('BaseColor', 'Normal', 'ORM')])
        for q in ('BC', 'N', 'ORM'):
            t = unreal.load_asset(home('Wood', 'Textures') + '/T_VEL_Wood_' + q)
            out['T_VEL_Wood_' + q] = [t.blueprint_get_size_x(), t.blueprint_get_size_y(), str(t.get_editor_property('compression_settings')), t.get_editor_property('srgb'), t.get_editor_property('flip_green_channel')]
    out = json.loads(json.dumps(out).replace('/%s/' % TRIAL, '/')) if TRIAL else out
    f = OUT + 'test/r8_trial.json'
    if TRIAL and REPORT['errors']:                                                     # no facts from a faulty trial: the installation asks for this file
        if os.path.exists(f):
            os.remove(f)
    elif TRIAL:
        json.dump(out, open(f, 'w'), indent=1)
    elif json.load(open(f)) != json.loads(json.dumps(out)):
        REPORT['errors'].append('not the same as in the trial')
    log('verify %s: %d pieces' % ('trial' if TRIAL else 'live', len(out)))


def drop_trial():
    """The trial folder goes (all of it is ours), when nothing outside names it."""
    folder = ROOT + 'TrialR8'
    for a in EAL.list_assets(folder, True, False) if EAL.does_directory_exist(folder) else []:
        for r in EAL.find_package_referencers_for_asset(a.split('.')[0], False):
            if '/TrialR8/' not in str(r):
                raise RuntimeError('%s is named by %s' % (a, r))
    if EAL.does_directory_exist(folder):
        EAL.delete_directory(folder)
    log('trial folder gone: %s' % (not EAL.does_directory_exist(folder)))


def run():
    gate()
    before = snapshot()
    dirty0 = {p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    if STEPS != ['check'] and held.pids(ONLY):                                           # asked right before the first save; nothing is changed when an editor has our files open
        unreal.log_warning('VEL_VIL HELD by %s, nothing built' % held.pids(ONLY))
        return
    if 'tex' in STEPS:
        textures()
    if 'mat' in STEPS:
        material()
    if 'camp' in STEPS:
        small_set('Camp')
    if 'wood' in STEPS:
        small_set('Wood')
    if 'mesh' in STEPS:
        if want('HandLamp'):
            hand_lamp_material()
        import_meshes([k for k in INFO if want(k)])
    if 'remnants' in STEPS:
        for k in REMNANTS:
            if want(k):
                s = INFO[k]
                cover(k, 2000 + 20 * round(s['w'] * s['d']), 12, (s['d'] * 50.0 - 10, s['w'] * 50.0 - 10))
        for k in WALLS:
            if want(k):
                cover(k, 700, 8, None, MEDIUM)
    if 'base' in STEPS:
        bases()
    if 'houses' in STEPS:
        for k in HOUSES:
            if want(k):
                house(k)
    if 'props' in STEPS:
        for k in CRUSH:
            if want(k):
                prop(k)
        for k in PLAIN:
            if want(k):
                plain(k)
    if 'verify' in STEPS:
        verify()
    if 'droptrial' in STEPS:
        drop_trial()
    if 'check' in STEPS:
        check()
    if snapshot() != before:
        REPORT['errors'].append('A BERLIN BASE CHANGED IN MEMORY')
    left = sorted(p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages() if p.get_name() not in dirty0)
    if left:
        REPORT['errors'].append('left unsaved: ' + ', '.join(left))


try:
    run()
except Exception as error:  # noqa: BLE001
    REPORT['errors'].append(repr(error))
    log('FAILED %r' % error)
    raise
finally:
    json.dump(REPORT, open(OUT + 'build_report.json', 'w'), indent=1)
    log('done: %d meshes, %d Blueprints, %d errors: %s' % (len(REPORT['meshes']), len(REPORT['blueprints']), len(REPORT['errors']), REPORT['errors'][:12]))
