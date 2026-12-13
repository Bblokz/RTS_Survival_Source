"""Blueprints of the Soviet airstrike aircraft (owner picks 2026-12-12), run headless after rs_import.py on a DLL with
EAircraftSubtype::Aircraft_MiG21/Su2/Su2Attack and the EWeaponName entries ShVAK_20MM_Yak3, UBS_12_7MM_Yak3,
GSh_23MM_MiG21, ShKAS_7_62MM_Su2, NS37_37MM_Su2:

  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi

Each Blueprint is a copy of Rus_Aircraft_Sturmovic (the Il-2: flight, strafe and carpet-bomb functions, Setup4xMG gun
macro, bomb bay), with its own frame + prop, unit subtype, guns and bombs:
  Yastreb/Rus_Yak3_Aircraft        Aircraft_Yak        ShVAK 20mm hub cannon (W1) + 2x UBS 12.7mm (W2, W3), no bombs
  Molniya/Rus_MiG21_Aircraft       Aircraft_MiG21      GSh-23 twin barrels (W1, W2) + 2 heavy rockets (B_1, B_2)
  Ivanov/Rus_Su2_Aircraft          Aircraft_Su2        4x ShKAS 7.62mm (W1-W4) + 4 bombs 250 (B_1-B_4)
  Ivanov/Rus_Su2_Aircraft_Attack   Aircraft_Su2Attack  4x ShKAS + 2 NS-37 cannon pods (UAircraftCannonPodsComponent)
Idempotent: an existing Blueprint is reused and every value re-applied. The Il-2 Blueprint is only read.
"""
import json

import unreal

ROOT = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft'
IL2_BP = ROOT + '/Sturmovic/Rus_Aircraft_Sturmovic'
IL2_FRAME = ROOT + '/Sturmovic/Mesh/SM_Sturmovic_Frame'
IL2_ROTOR = ROOT + '/Sturmovic/Mesh/SK_Sturmovic_Rotor'
BOMBS = '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/BombMeshes/'
EAL = unreal.EditorAssetLibrary
REPORT = []

PLANES = [
    dict(bp=ROOT + '/Yastreb/Rus_Yak3_Aircraft', frame=ROOT + '/Yastreb/Mesh/SM_Yak3_Frame',
         prop=ROOT + '/Yastreb/Mesh/SK_Yak3_Prop', subtype='Aircraft_Yak',
         cannon=dict(weapon='ShVAK_20MM_Yak3', sockets=['W1'], burst=(8, 4)),
         mg=dict(weapon='UBS_12_7MM_Yak3', sockets=['W2', 'W3'], burst=(16, 10)),
         bombs=None),
    dict(bp=ROOT + '/Molniya/Rus_MiG21_Aircraft', frame=ROOT + '/Molniya/Mesh/SM_MiG21_Frame',
         prop=None, subtype='Aircraft_MiG21',
         cannon=dict(weapon='GSh_23MM_MiG21', sockets=['W1', 'W2'], burst=(12, 6)),
         mg=None,
         bombs=dict(weapon='BombRocket_700Gr', mesh=ROOT + '/Molniya/Mesh/SM_MiG21_Rocket', sockets=['B_1', 'B_2'],
                    interval=0.35)),
    dict(bp=ROOT + '/Ivanov/Rus_Su2_Aircraft', frame=ROOT + '/Ivanov/Mesh/SM_Su2_Frame',
         prop=ROOT + '/Ivanov/Mesh/SK_Su2_Prop', subtype='Aircraft_Su2',
         cannon=dict(weapon='ShKAS_7_62MM_Su2', sockets=['W1', 'W2'], burst=(24, 16)),
         mg=dict(weapon='ShKAS_7_62MM_Su2', sockets=['W3', 'W4'], burst=(24, 16)),
         bombs=dict(weapon='Bomb_250Gr', mesh=BOMBS + 'SM_Bomb_250', sockets=['B_1', 'B_2', 'B_3', 'B_4'],
                    interval=0.45)),
    dict(bp=ROOT + '/Ivanov/Rus_Su2_Aircraft_Attack', frame=ROOT + '/Ivanov/Mesh/SM_Su2_Frame',
         prop=ROOT + '/Ivanov/Mesh/SK_Su2Attack_Prop', subtype='Aircraft_Su2Attack',
         cannon=dict(weapon='ShKAS_7_62MM_Su2', sockets=['W1', 'W2'], burst=(24, 16)),
         mg=dict(weapon='ShKAS_7_62MM_Su2', sockets=['W3', 'W4'], burst=(24, 16)),
         bombs=None, pods=True),
]

# Su-2 attack variant pods: sockets on a copy of SK_Su2_Prop, on the non-rotating B_Frame bone (Il-2 rotor rig).
POD_PROP_SOURCE = ROOT + '/Ivanov/Mesh/SK_Su2_Prop'
POD_MESH = ROOT + '/Ivanov/Mesh/SM_Su2_NS37Pod_Frame'
POD_SOCKET_BONE = 'B_Frame'
POD_SOCKETS_JSON = 'D:/Blender/BlenderProjects/BlenderTanks/Planes/RusStrike/Model/Su2/sockets.json'
PODS = (('NS37_Pod_L', 'NS37_Muzzle_L'), ('NS37_Pod_R', 'NS37_Muzzle_R'))
# range 0 = the NS-37 weapon data's own aircraft gun range (AircraftSmallArmsRange).
POD_CANNON = dict(weapon='NS37_37MM_Su2', fired_shell='SHELL_APCR', range=0.0, burst_mode='SingleBurst',
                  burst_rounds=3, burst_cooldown=0.3)
MEDIUM = '/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre/'
POD_VFX = {
    'launch_sound': '/Game/RTS_Survival/Sounds/WeaponSounds/MediumCaliber/37mmFlak_Recorded/S_FireWeapon_Flak37_Recorded',
    'launch_sound_fallback': '/Game/RTS_Survival/Sounds/WeaponSounds/MediumCaliber/50mmBk3xBurst/Bk50mm3xBurst_Cue',
    'bounce_sound': '/Game/RTS_Survival/ImpactSfxVfx/1SmallCalibre/Bounce/Cue_SmallCalibre_Bounce',
    'bounce_effect': MEDIUM + 'Bounce/NS_MediumCalibreBounce',
    'launch_effect': '/Game/RTS_Survival/Blueprints/ProjectilesAndShells/FireWeaponVfxBase/NS_MuzzleFlash_APC_1',
    'impact_attenuation': '/Game/RTS_Survival/Sounds/Settings/MediumCaliber/Att_MediumCaliber_WeaponImpact',
    'impact_concurrency': '/Game/RTS_Survival/Sounds/Settings/MediumCaliber/SC_MediumCaliber_Impact',
    'launch_attenuation': '/Game/RTS_Survival/Sounds/Settings/MediumCaliber/Att_MediumCaliber_Launch',
    'launch_concurrency': '/Game/RTS_Survival/Sounds/Settings/MediumCaliber/SC_MediumCaliber_Launch',
}
POD_IMPACTS = {
    'Sand': (MEDIUM + 'Sand/NS_MediumCaliber_SandImpact', MEDIUM + 'Sand/Cue_MediumCaliber_SandImpact'),
    'Metal': (MEDIUM + 'Air_Default/NS_MediumCaliber_ImpactDefault', MEDIUM + 'Metal/Cue_MediumCaliber_MetalImapact'),
    'Flesh': (MEDIUM + 'Flesh/NS_MediumCaliber_ImpactFlesh', MEDIUM + 'Sand/Cue_MediumCaliber_SandImpact'),
    'Air': (MEDIUM + 'Air_Default/NS_MediumCaliber_ImpactDefault', MEDIUM + 'Sand/Cue_MediumCaliber_SandImpact'),
    'Stone': (MEDIUM + 'Stone/NS_MediumCaliber_StoneHit', MEDIUM + 'Stone/Cue_MediumCaliber_StoneImpact'),
}


def log(line):
    REPORT.append(str(line))
    unreal.log('[RSBP] ' + str(line))


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing asset ' + path)
    return asset


def enum_member(enum_cls, name):
    wanted = name.replace('_', '').lower()
    for member in dir(enum_cls):
        if member.replace('_', '').lower() == wanted:
            return getattr(enum_cls, member)
    raise KeyError('%s has no %s' % (enum_cls.__name__, name))


def uecp(action, **params):
    raw = unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw}


def nodes(bp, graph):
    return uecp('get_blueprint_graph', blueprint_path=bp, graph_name=graph, detail='full',
                include_unconnected_pins=True).get('nodes', [])


def pin(node, name):
    for p in node.get('pins', []):
        if p['name'] == name:
            return p
    return None


def set_default(bp, graph, node_id, pin_name, value):
    r = uecp('set_pin_default', blueprint_path=bp, graph_name=graph, node_id=node_id, pin_name=pin_name, value=value)
    if not r.get('success', True) or 'error' in json.dumps(r).lower()[:200]:
        log('  set_pin_default %s.%s=%s -> %s' % (node_id[:6], pin_name, value, json.dumps(r)[:300]))
    return r


# ---------------------------------------------------------------------------------------------------- components
def subobjects(bp):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    out = []
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = lib.get_data(h)
        out.append((h, str(lib.get_variable_name(d)), lib.get_object_for_blueprint(d, bp)))
    return sds, out


def template(bp, var_name, cls):
    for _, name, obj in subobjects(bp)[1]:
        if obj is not None and isinstance(obj, cls) and (not var_name or name == var_name):
            return obj
    return None


def ensure_blueprint(path):
    if EAL.does_asset_exist(path):
        return load(path)
    bp = EAL.duplicate_asset(IL2_BP, path)
    if bp is None:
        raise RuntimeError('could not duplicate the Il-2 Blueprint to ' + path)
    log('duplicated %s -> %s' % (IL2_BP, path))
    return bp


def set_meshes(bp, plane):
    frame_mesh = load(plane['frame'])
    frame = template(bp, 'Frame', unreal.StaticMeshComponent)
    frame.set_editor_property('static_mesh', frame_mesh)
    frame.set_editor_property('override_materials', [])
    aircraft = template(bp, 'AircraftMesh', unreal.SkeletalMeshComponent)
    if plane['prop']:
        aircraft.set_editor_property('skeletal_mesh_asset', load(plane['prop']))
        aircraft.set_editor_property('visible', True)
    else:
        aircraft.set_editor_property('skeletal_mesh_asset', load(IL2_ROTOR))
        # Jet: no propeller. Keep the Il-2 rotor rig as the (animated, invisible) flight mesh; the frame is its own
        # component, so hiding this one hides nothing else.
        aircraft.set_editor_property('visible', False)
    log('  meshes frame=%s aircraft=%s visible=%s' % (frame.get_editor_property('static_mesh').get_name(),
                                                     aircraft.get_editor_property('skeletal_mesh_asset').get_name(),
                                                     aircraft.get_editor_property('visible')))
    # Selection box + decal scale with the frame against the Il-2's frame (span x length).
    il2 = load(IL2_FRAME).get_bounds().box_extent
    new = frame_mesh.get_bounds().box_extent
    sx, sy = new.x / il2.x, new.y / il2.y
    for _, name, obj in subobjects(bp)[1]:
        if isinstance(obj, unreal.BoxComponent):
            ext = obj.get_editor_property('box_extent')
            obj.set_editor_property('box_extent', unreal.Vector(ext.x * sx, ext.y * sy, ext.z))
        elif isinstance(obj, unreal.DecalComponent):
            size = obj.get_editor_property('decal_size')
            k = max(sx, sy)
            obj.set_editor_property('decal_size', unreal.Vector(size.x, size.y * k, size.z * k))
    log('  selection scaled x%.2f y%.2f' % (sx, sy))


def set_bombs(bp, plane):
    """BombBayData through its text form: TBombEntries' SocketName is not editable on struct instances from python."""
    import re
    bomb = template(bp, 'Bomb', unreal.BombComponent)
    data = bomb.get_editor_property('bomb_bay_data')
    text = data.export_text()
    spec = plane['bombs']
    entries = ','.join('(SocketName="%s")' % sock for sock in spec['sockets']) if spec else ''
    text = re.sub(r'TBombEntries=\((?:\([^()]*\),?)*\)', 'TBombEntries=(%s)' % entries, text)
    if spec:
        mesh = load(spec['mesh'])
        text = re.sub(r'WeaponName=[A-Za-z0-9_]+', 'WeaponName=' + spec['weapon'], text)
        text = re.sub(r'BombInterval=[0-9.]+', 'BombInterval=%f' % spec['interval'], text)
        text = re.sub(r'BombMesh="[^"]*"', 'BombMesh="/Script/Engine.StaticMesh\'%s\'"' % mesh.get_path_name(), text)
    fresh = type(data)()
    fresh.import_text(text)
    bomb.set_editor_property('bomb_bay_data', fresh)
    check = bomb.get_editor_property('bomb_bay_data')
    log('  bombs %d x %s mesh %s interval %s' % (len(check.get_editor_property('t_bomb_entries')),
                                                check.get_editor_property('weapon_name'),
                                                check.get_editor_property('bomb_mesh').get_name()
                                                if check.get_editor_property('bomb_mesh') else None,
                                                check.get_editor_property('bomb_interval')))


# ---------------------------------------------------------------------------------------------------- graphs
def set_subtype(bp, subtype):
    for n in nodes(bp, 'EventGraph'):
        if n['handle'] == 'fn.RTSComponent.SetUnitSubtype':
            set_default(bp, 'EventGraph', n['id'], 'NewAircraftSubtype', subtype)
            got = pin([m for m in nodes(bp, 'EventGraph') if m['id'] == n['id']][0], 'NewAircraftSubtype')
            log('  subtype %s' % got.get('default'))
            return
    raise RuntimeError('no SetUnitSubtype node')


def macro_nodes(bp):
    """The two gun setups of Setup4xMG: the one fed W1/W2 (the Il-2's VYa cannons) and the one fed W3/W4 (MGs)."""
    ns = nodes(bp, 'Setup4xMG')
    by_id = {n['id']: n for n in ns}
    setups = {}
    for n in ns:
        if n['handle'] != 'k2.Make InitWeaponStateMultiTrace':
            continue
        src = pin(n, 'FireSocketNames')['connected_to'][0]['node_id']
        arr = by_id[src]
        defaults = [p.get('default') for p in arr['pins'] if p['name'].startswith('[')]
        kind = 'cannon' if n['id'].startswith('vya') or 'VYa' in str(pin(n, 'WeaponName').get('default')) else 'mg'
        setups[kind] = dict(make=n, array=arr, defaults=defaults)
    calls = [n for n in ns if n['handle'] == 'fn.AircraftWeapon.SetupMultiTraceWeapon']
    return ns, setups, calls


def configure_gun(bp, setup, spec):
    make, array = setup['make'], setup['array']
    set_default(bp, 'Setup4xMG', make['id'], 'WeaponName', spec['weapon'])
    set_default(bp, 'Setup4xMG', make['id'], 'SingleBurstAmountMaxBurstAmount', str(spec['burst'][0]))
    set_default(bp, 'Setup4xMG', make['id'], 'MinBurstAmount', str(spec['burst'][1]))
    sockets = spec['sockets']
    if len(sockets) == 2:
        set_default(bp, 'Setup4xMG', array['id'], '[0]', sockets[0])
        set_default(bp, 'Setup4xMG', array['id'], '[1]', sockets[1])
        return
    # One socket: a new one-entry Make Array replaces the two-entry one.
    tag = 'one_' + make['id'][:6]
    if not any(n['id'] == tag for n in nodes(bp, 'Setup4xMG')):
        pos = array.get('position', {'x': 0, 'y': 0})
        r = uecp('place_node', blueprint_path=bp, graph_name='Setup4xMG', handle='k2.MakeArray', id=tag,
                 x=pos['x'], y=pos['y'] + 140)
        log('  place one-socket array -> %s' % json.dumps(r)[:200])
    uecp('disconnect_pins', blueprint_path=bp, graph_name='Setup4xMG', node_id=make['id'], pin_name='FireSocketNames',
         disconnect_all=True)
    r = uecp('connect_pins', blueprint_path=bp, graph_name='Setup4xMG',
             connections=[{'from_node': tag, 'from_pin': 'Array', 'to_node': make['id'], 'to_pin': 'FireSocketNames'}])
    log('  connect one-socket array -> %s' % json.dumps(r)[:200])
    set_default(bp, 'Setup4xMG', tag, '[0]', sockets[0])


def bypass_gun(bp, setup, calls):
    """MiG-21: no machine guns. Take the MG SetupMultiTraceWeapon call out of the macro's exec chain."""
    call = [c for c in calls if any(cc['node_id'] == setup['make']['id']
                                    for cc in (pin(c, 'MultiTraceWeaponParameters') or {}).get('connected_to', []))]
    if not call:
        log('  MG call already bypassed')
        return
    call = call[0]
    before = (pin(call, 'execute') or {}).get('connected_to', [])
    after = (pin(call, 'then') or {}).get('connected_to', [])
    uecp('disconnect_pins', blueprint_path=bp, graph_name='Setup4xMG', node_id=call['id'], pin_name='execute',
         disconnect_all=True)
    uecp('disconnect_pins', blueprint_path=bp, graph_name='Setup4xMG', node_id=call['id'], pin_name='then',
         disconnect_all=True)
    # Also unhook its parameters so the orphan has no live inputs.
    uecp('disconnect_pins', blueprint_path=bp, graph_name='Setup4xMG', node_id=call['id'],
         pin_name='MultiTraceWeaponParameters', disconnect_all=True)
    conns = [{'from_node': b['node_id'], 'from_pin': b['pin'], 'to_node': a['node_id'], 'to_pin': a['pin']}
             for b in before for a in after]
    r = uecp('connect_pins', blueprint_path=bp, graph_name='Setup4xMG', connections=conns) if conns else {}
    log('  MG call %s bypassed: %s -> %s %s' % (call['id'][:6], [b['node_id'][:6] for b in before],
                                                [a['node_id'][:6] for a in after], json.dumps(r)[:160]))


def configure_guns(bp, plane):
    _, setups, calls = macro_nodes(bp)
    log('  macro setups %s' % {k: (pin(v['make'], 'WeaponName').get('default'), v['defaults']) for k, v in setups.items()})
    configure_gun(bp, setups['cannon'], plane['cannon'])
    if plane['mg']:
        configure_gun(bp, setups['mg'], plane['mg'])
    else:
        bypass_gun(bp, setups['mg'], calls)
    _, setups, _ = macro_nodes(bp)
    for k, v in setups.items():
        log('  gun %s = %s sockets %s burst %s/%s' % (k, pin(v['make'], 'WeaponName').get('default'), v['defaults'],
                                                       pin(v['make'], 'SingleBurstAmountMaxBurstAmount').get('default'),
                                                       pin(v['make'], 'MinBurstAmount').get('default')))


# ---------------------------------------------------------------------------------------------------- Su-2 pods
def pod_prop():
    path = ROOT + '/Ivanov/Mesh/SK_Su2Attack_Prop'
    sk = unreal.load_asset(path) or EAL.duplicate_asset(POD_PROP_SOURCE, path)
    with open(POD_SOCKETS_JSON) as fh:
        wanted = json.load(fh)['pod_sockets']
    # Component-space targets -> B_Frame bone space through the reference pose.
    bone_tf = None
    try:
        pose = unreal.AnimPoseExtensions.get_reference_pose(sk.get_editor_property('skeleton'))
        bone_tf = unreal.AnimPoseExtensions.get_bone_pose(pose, POD_SOCKET_BONE, unreal.AnimPoseSpaces.WORLD)
        log('  B_Frame ref transform %s' % bone_tf)
    except Exception as error:  # noqa: BLE001
        log('  ref pose lookup failed (%s): sockets placed as component space' % error)
    for name, loc in wanted.items():
        p = unreal.Vector(*loc)
        local = bone_tf.inverse_transform_location(p) if bone_tf is not None else p
        ok = unreal.AircraftCannonPodsEditorLibrary.set_skeletal_mesh_socket(sk, name, POD_SOCKET_BONE, local,
                                                                             unreal.Rotator(0, 0, 0))
        log('  pod socket %s %s -> local %s ok=%s' % (name, loc, local, ok))
    EAL.save_loaded_asset(sk, False)
    return sk


def pod_vfx():
    vfx = unreal.WeaponVFX()
    sound = unreal.load_asset(POD_VFX['launch_sound'])
    if not isinstance(sound, unreal.SoundCue):
        sound = load(POD_VFX['launch_sound_fallback'])
    vfx.set_editor_property('launch_sound', sound)
    vfx.set_editor_property('bounce_sound', load(POD_VFX['bounce_sound']))
    vfx.set_editor_property('bounce_effect', load(POD_VFX['bounce_effect']))
    launch = unreal.LaunchEffectSettings()
    launch.set_editor_property('launch_effect', load(POD_VFX['launch_effect']))
    launch.set_editor_property('use_muzzle_launch_smoke', True)
    launch.set_editor_property('use_ground_launch_smoke', False)
    vfx.set_editor_property('launch_effect_settings', launch)
    impacts = {}
    for surface, (effect, cue) in POD_IMPACTS.items():
        d = unreal.RTSSurfaceImpactData()
        d.set_editor_property('impact_effect', load(effect))
        d.set_editor_property('impact_sound', load(cue))
        impacts[enum_member(unreal.RTSSurfaceType, surface)] = d
    vfx.set_editor_property('surface_impact_effects', impacts)
    vfx.set_editor_property('launch_scale', unreal.Vector(0.5, 0.5, 0.5))
    for key in ('impact_attenuation', 'impact_concurrency', 'launch_attenuation', 'launch_concurrency'):
        vfx.set_editor_property(key, load(POD_VFX[key]))
    return vfx


def configure_pods(bp):
    comp = template(bp, '', unreal.AircraftCannonPodsComponent)
    if comp is None:
        sds, found = subobjects(bp)
        params = unreal.AddNewSubobjectParams(parent_handle=found[0][0], new_class=unreal.AircraftCannonPodsComponent,
                                              blueprint_context=bp)
        handle, reason = sds.add_new_subobject(params)
        if not unreal.SubobjectDataBlueprintFunctionLibrary.is_handle_valid(handle):
            raise RuntimeError('add CannonPods failed: %s' % reason)
        sds.rename_subobject(handle, unreal.Text('CannonPods'))
        comp = template(bp, '', unreal.AircraftCannonPodsComponent)
    pod_mesh = load(POD_MESH)
    pods = []
    for attach, muzzle in PODS:
        p = unreal.AircraftCannonPod()
        p.set_editor_property('pod_mesh', pod_mesh)
        p.set_editor_property('attach_socket_name', attach)
        p.set_editor_property('muzzle_socket_name', muzzle)
        pods.append(p)
    comp.set_editor_property('pods', pods)
    w = unreal.InitWeaponStateProjectile()
    w.set_editor_property('weapon_name', POD_CANNON['weapon'])
    w.set_editor_property('weapon_burst_mode', enum_member(unreal.WeaponFireMode, POD_CANNON['burst_mode']))
    w.set_editor_property('projectile_system', enum_member(unreal.ProjectileNiagaraSystem, 'TankShell'))
    w.set_editor_property('weapon_vfx', pod_vfx())
    w.set_editor_property('burst_cooldown', POD_CANNON['burst_cooldown'])
    w.set_editor_property('single_burst_amount_max_burst_amount', POD_CANNON['burst_rounds'])
    w.set_editor_property('min_burst_amount', 1)
    comp.set_editor_property('cannon_weapon', w)
    comp.set_editor_property('fired_shell_type', enum_member(unreal.WeaponShellType, POD_CANNON['fired_shell']))
    comp.set_editor_property('cannon_range', POD_CANNON['range'])
    comp.set_editor_property('cannon_accuracy', 0)        # 0 = keep the NS37_37MM_Su2 weapon data
    comp.set_editor_property('cannon_magazine', 0)
    # Owner decision 2026-12-13: the fired APCR goes through 120 mm over the whole range, as the Ju 87 G's pods.
    comp.set_editor_property('cannon_armor_pen', 120.0)
    comp.set_editor_property('remove_bomb_bay', True)
    comp.set_editor_property('target_preference', enum_member(unreal.TargetPreference, 'Tank'))
    log('  pods %d weapon %s shell %s' % (len(comp.get_editor_property('pods')),
                                         comp.get_editor_property('cannon_weapon').get_editor_property('weapon_name'),
                                         comp.get_editor_property('fired_shell_type')))


# ---------------------------------------------------------------------------------------------------- run
def build(plane):
    log('== ' + plane['bp'])
    if plane.get('pods'):
        pod_prop()
    bp = ensure_blueprint(plane['bp'])
    set_meshes(bp, plane)
    set_bombs(bp, plane)
    path = plane['bp']
    set_subtype(path, plane['subtype'])
    configure_guns(path, plane)
    if plane.get('pods'):
        configure_pods(bp)
    r = uecp('compile_blueprint', blueprint_path=plane['bp'])
    log('  compile %s' % json.dumps(r)[:300])
    log('  saved %s' % EAL.save_loaded_asset(bp, False))


def run():
    for plane in PLANES:
        try:
            build(plane)
        except Exception as error:  # noqa: BLE001
            import traceback
            log('ERROR %s %s' % (error, traceback.format_exc().replace('\n', ' | ')))


run()
open('D:/UE5Projects/RTS_Survival/Saved/RusStrike/rs_blueprints_report.txt', 'w').write('\n'.join(REPORT))
