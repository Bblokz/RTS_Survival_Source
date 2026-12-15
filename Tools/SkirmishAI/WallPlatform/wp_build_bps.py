"""Builds the wall gun platform Blueprints Rus_BXP_WallPlatform_A..E (type BTX_RusWallPlatform) as copies of the
53-K pit (Rus_BXP_53KPit: Howitzer turret child actor + SetupTurret graph, PitDefense death, wall-hole damage):
  * BuildingMeshComponent + BP_InitBuildingExp meshes = SM_RusWallPlatform_<X> (BXP space: wall footprint centre),
  * "Howitzer" = the 53-K turret at its deck spot; every other gun (DShKs, the 120 mm mortar) = its own child actor
    with a UPitAdditionalTurretComponent naming it (registered with the expansion, hidden while it is built),
  * no trench anchors; wall holes on concrete / atlas / sandbag slots with the platform's debris, NoGrid two-sided
    (the air control tower's hole settings); PitDefense sink deep enough for the whole platform,
  * selection box, progress bar and aim points on the deck.
DeployAnimationData is set afterwards by the NomadicDeploy "data" step (Saved/NomadicDeploy/BxpWallPlatform_<X>).

Headless with the UECP script bridge:  run_wp.sh wp_build_bps.py WP_DISABLE=Fab [WP_ONLY=A]
"""
import json
import os

import unreal

BXP = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/'
ROOT = BXP + 'RusWallPlatform'
TEMPLATE = BXP + 'Rus53KPit/Rus_BXP_53KPit'
ACT = BXP + 'RusBuildings/AirControlTower/Rus_Building_AirControlTower'
INFO = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/bxp/SM_RusWallPlatform_%s.json'
ONLY = [s for s in os.environ.get('WP_ONLY', '').split(',') if s]
DESIGNS = [d for d in 'ABCDE' if not ONLY or d in ONLY]
HOLES = ROOT + '/Holes/'
DAMAGED = [HOLES + 'MI_RusWallPlatform_SovietConcrete_WallHoles', HOLES + 'MI_RusWallPlatform_ZoneIndustryAtlas2_WallHoles',
           None, None, HOLES + 'MI_RusWallPlatform_RusSandBag01_WallHoles', None]
# Wall straight length: a platform longer than this along the wall (B: 1259 cm) is squashed along the wall to fit,
# or it overlaps the platform on the next straight. A few cm over (D: sandbags) is left alone.
SLOT_LENGTH = 1181.0
SQUASH_TOLERANCE = 20.0
GUN_NAMES = {'dshk': 'DShK', 'mortar': 'Mortar120', '53k': 'Gun53K'}
eal = unreal.EditorAssetLibrary
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
REPORT = {}


def log(*parts):
    unreal.log('WP_BP ' + ' '.join(str(p) for p in parts))


def act(action, **params):
    raw = unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(params))
    try:
        data = json.loads(raw)
    except ValueError:
        raise RuntimeError('%s not JSON: %s' % (action, raw[:500]))
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(params)[:300], raw[:800]))
    return data


def handles(bp):
    out = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = SDL.get_object(SDL.get_data(h))
        if obj is not None:
            out[obj.get_name().replace('_GEN_VARIABLE', '')] = (h, obj)
    return out


def component(bp, name):
    return handles(bp)[name][1]


def add_component(bp, cls, name):
    hs = handles(bp)
    if name in hs:
        return hs[name][1]
    root = sds.k2_gather_subobject_data_for_blueprint(bp)[0]  # the actor; scene components attach to its root
    params = unreal.AddNewSubobjectParams(parent_handle=root, new_class=cls, blueprint_context=bp)
    handle, fail = sds.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError('add %s failed: %s' % (name, fail))
    sds.rename_subobject(handle, unreal.Text(name))
    return SDL.get_object(SDL.get_data(handle))


def init_node(bp_path):
    g = act('get_blueprint_graph', blueprint_path=bp_path, graph_name='EventGraph', detail='full')
    nodes = g.get('nodes', g.get('result', {}).get('nodes', []))
    match = [n['id'] for n in nodes if n.get('title') == 'BP_InitBuildingExp']
    if len(match) != 1:
        raise RuntimeError('BP_InitBuildingExp nodes: %s' % match)
    return match[0]


def place(comp, loc, yaw=0.0):
    comp.set_editor_property('relative_location', unreal.Vector(*loc))
    comp.set_editor_property('relative_rotation', unreal.Rotator(0.0, 0.0, float(yaw)))


def build(design):
    info = json.load(open(INFO % design))
    bp_path = '%s/Rus_BXP_WallPlatform_%s' % (ROOT, design)
    mesh_path = '%s/Meshes/SM_RusWallPlatform_%s' % (ROOT, design)
    mesh_ref = '%s.SM_RusWallPlatform_%s' % (mesh_path, design)
    mesh = unreal.load_asset(mesh_path)
    if eal.does_asset_exist(bp_path):
        eal.delete_asset(bp_path)
    bp = eal.duplicate_asset(TEMPLATE, bp_path)
    if 'TrenchAnchors' in handles(bp):
        root = sds.k2_gather_subobject_data_for_blueprint(bp)[0]
        removed = sds.delete_subobject(root, handles(bp)['TrenchAnchors'][0], bp)
        if removed < 1 or 'TrenchAnchors' in handles(bp):
            raise RuntimeError('TrenchAnchors not removed')
    lo, hi = info['bounds_lo'], info['bounds_hi']
    span = hi[1] - lo[1]
    squash = SLOT_LENGTH / span if span > SLOT_LENGTH + SQUASH_TOLERANCE else 1.0
    lo, hi = [lo[0], lo[1] * squash, lo[2]], [hi[0], hi[1] * squash, hi[2]]
    building = component(bp, 'BuildingMeshComponent')
    building.set_editor_property('static_mesh', mesh)
    building.set_editor_property('relative_scale3d', unreal.Vector(1.0, squash, 1.0))
    guns = [dict(g, loc=[g['loc'][0], g['loc'][1] * squash, g['loc'][2]]) for g in info['guns']]
    main = [g for g in guns if g['kind'] == '53k'][0]
    place(component(bp, 'Howitzer'), main['loc'], main['yaw'])
    extra = []
    counts = {}
    for g in guns:
        if g is main:
            continue
        counts[g['kind']] = counts.get(g['kind'], 0) + 1
        name = '%s_%d' % (GUN_NAMES[g['kind']], counts[g['kind']])
        child = add_component(bp, unreal.ChildActorComponent, name)
        child.set_editor_property('child_actor_class', unreal.load_class(None, '%s.%s_C' % (g['bp'], g['bp'].split('/')[-1])))
        place(child, g['loc'], g['yaw'])
        setup = add_component(bp, unreal.PitAdditionalTurretComponent, name + '_Setup')
        setup.set_editor_property('M_ChildActorComponentName', name)
        extra.append(name)
    deck = 785.0
    place(component(bp, 'ProgressBarWidget'), [0.0, -100.0, hi[2] + 150.0])
    sel = component(bp, 'bpSelectionArea')
    place(sel, [(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (deck + hi[2]) / 2])
    sel.set_editor_property('box_extent', unreal.Vector((hi[0] - lo[0]) / 2, (hi[1] - lo[1]) / 2,
                                                        max((hi[2] - deck) / 2, 120.0)))
    # wall holes: concrete / atlas / sandbag slots, the air control tower's settings, the platform's debris
    holes = component(bp, 'WallHoleDamage')
    act_holes = component(unreal.load_asset(ACT), 'WallHoleDamage')
    holes.set_editor_property('DamagedMaterials', [unreal.load_asset(p) if p else None for p in DAMAGED])
    holes.set_editor_property('DebrisMeshes', [unreal.load_asset(HOLES + 'SM_RusWallPlatform_Debris_%d' % i)
                                               for i in range(8)])
    for prop in ('HoleSettings', 'GridSettings', 'CollapseSettings', 'MaskStorage'):
        holes.set_editor_property(prop, act_holes.get_editor_property(prop))
    # pit death: sink the whole platform (up to ~13 m), not the 53-K pit's 3.5 m
    pit = component(bp, 'PitDefense')
    destruction = pit.get_editor_property('M_DestructionSettings')
    collapse = destruction.get_editor_property('vertical_collapse_settings')
    collapse.set_editor_property('delta_z', round(hi[2] + 150.0))
    collapse.set_editor_property('collapse_time', 5.0)
    destruction.set_editor_property('vertical_collapse_settings', collapse)
    pit.set_editor_property('M_DestructionSettings', destruction)
    # graph: meshes and construction smoke on BP_InitBuildingExp; the type variable
    init = init_node(bp_path)
    for pin, value in (('NewBuildingMesh', mesh_ref), ('NewConstructionMesh', mesh_ref), ('NewSmokeRadius', '450.0')):
        act('set_pin_default', blueprint_path=bp_path, graph_name='EventGraph', node_id=init, pin_name=pin, value=value)
    act('set_blueprint_variable_default', blueprint_path=bp_path, variable_name='PitExpansionType',
        default_value='BTX_RusWallPlatform')
    compiled = act('compile_blueprint', blueprint_path=bp_path)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('AimOffsetPoints', [unreal.Vector(x, y, deck + 60.0) for x, y in
                                                ((main['loc'][0], main['loc'][1]), (0.0, -350.0), (0.0, 350.0))])
    saved = eal.save_asset(bp_path, only_if_is_dirty=False)
    # read back
    bp = unreal.load_asset(bp_path)
    cdo = unreal.get_default_object(bp.generated_class())
    REPORT[design] = {
        'bp': bp_path, 'squash': round(squash, 4), 'extra_turrets': extra, 'compile': str(compiled)[:400], 'saved': saved,
        'pit_type': str(cdo.get_editor_property('PitExpansionType')),
        'mesh': str(component(bp, 'BuildingMeshComponent').get_editor_property('static_mesh').get_name()),
        'collapse': str(component(bp, 'PitDefense').get_editor_property('M_DestructionSettings')
                        .get_editor_property('vertical_collapse_settings')),
        'components': sorted(handles(bp).keys()),
        'init_pins': [n.get('pins') for n in act('get_blueprint_graph', blueprint_path=bp_path, graph_name='EventGraph',
                                                 detail='full').get('nodes', []) if n.get('title') == 'BP_InitBuildingExp'],
    }
    log(design, json.dumps(REPORT[design], default=str)[:3000])


for d in DESIGNS:
    try:
        build(d)
    except Exception as error:
        import traceback
        REPORT[d] = 'FAILED ' + traceback.format_exc()
        unreal.log_error('WP_BP FAILED %s %s' % (d, traceback.format_exc()))
json.dump(REPORT, open('D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/build_bps.json', 'w'), indent=1,
          default=str)
log('done')
