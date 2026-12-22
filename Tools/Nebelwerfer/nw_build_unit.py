"""Builds the Nebelwerfer unit from imported art (nw_import_art.py) and the launch cue (nw_build_sound.py):
  DestroyedTW_Nebelwerfer   copy of the ML-20 wreck with the launcher's burnt wreck mesh
  BP_TW_Nebelwerfer         copy of BP_TW_ML20: launcher mesh and AnimBP, crew posts, the sFH 18's German gun config with
                            this launcher's arc, and the BM-13's rail rocket setup instead of the arcing shell
  Ger_SquadTW_Nebelwerfer   copy of the sFH 18 squad
  RTS_BP_RTSAsyncSpawner    SetupGerSquads row (appended)
Idempotent. Run: ue.sh nw_build_unit.py; NW_STEPS=wreck,gun,squad,spawner,report picks steps.
"""
import json
import os
import re
import sys

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
import unreal
from nw_common import *  # noqa: E402,F403

SPAWNER = '/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner'
SFH_GUN = TW + '/LFH18/BP_TW_Sfh18'
SFH_SQUAD = TW + '/LFH18/Ger_SquadTW_Sfh18'
PIT = '/Game/RTS_Survival/Meshes/Props/TeamWeaponDigIn/SM_TWDigIn_BP_TW_Morser'
BM13_DUMP = PROJECT + 'Saved/Nebelwerfer/dump/Rus_EmbTurret_BM13_EventGraph.json'
# Loaders stand clear of the exhaust behind the trail ends and walk in between the trails to load (Unreal: +Y right).
CREW = {n: ((x, y, 0), yaw) for n, (x, y, yaw) in json.load(open(PROJECT + 'Source/Tools/Nebelwerfer/crew_posts.json')).items()}
CONFIG = {'M_MinYaw': -12.0, 'M_MaxYaw': 12.0, 'M_MinPitch': -3.0, 'M_MaxPitch': 45.0, 'TurretHeight': 131.0,
          'ArtilleryDistanceUseMaxPitch': 800.0, 'TeamWeaponHp': 550.0, 'M_DeploymentTime': 4.5, 'M_OperatorCount': 3,
          'M_TurnSpeedYaw': 10.0, 'M_PushedMoveSpeedCmPerSec': 165.0}
DECAL_HALF_SIZE = 480.0
# Struct nodes of the rail rocket weapon: (tag, struct, literal pins). Values are the BM-13's unless noted.
RAIL = {'RailLength': '100.0',  # tube mouth at x 96 from the rocket middle at x 4, plus its own tail
        'RailExitSpeedMultiplier': '0.4', 'MinArcElevationDegrees': '15.0', 'MaxArcElevationDegrees': '60.0', 'ArcGravityScale': '1.25',
        'MaxArcSpeedMultiplier': '3.0', 'ElevationJitterDegrees': '1.5', 'TargetScatterRadius': '200.0', 'RailExitWobbleDegrees': '0.75'}
ROCKETS = {'RocketMesh': ROCKET + '.SM_Nebelwerfer_Rocket', 'RandomSwingYawDeviationMin': '0.0', 'RandomSwingYawDeviationMax': '0.0',
           'RandomSwingStrength': '50.0', 'bSetupWithAttachedRocketsMesh': 'true', 'AttachedRocketsSocketNameFilter': 'RKT_'}
WEAPON = {'ProjectileSystem': 'AttachedRocket', 'WeaponBurstMode': 'Single', 'FireSocketName': 'RKT_0', 'BurstCooldown': '0.0',
          'SingleBurstAmountMaxBurstAmount': '1', 'MinBurstAmount': '1'}
LAUNCH_FX = {'UseLaunchSettings': 'DirectLifeTimeSizeScale',
             'LaunchEffect': '/Game/RTS_Survival/SpecialEffects/ArmyVFX/Niagara/Projectiles/NS_Rocket_Start.NS_Rocket_Start',
             'LifeTimeMlt': '0.25', 'SizeMlt': '0.67', 'bUseMuzzleLaunchSmoke': 'true', 'bUseGroundLaunchSmoke': 'false'}
G = 'EventGraph'


def set_pins(node, values):
    for pin, value in values.items():
        uecp('blueprint', 'set_pin_default', blueprint_path=GUN, graph_name=G, node_id=node, pin_name=pin, value=value)


def link(a, a_pin, b, b_pin):
    uecp('blueprint', 'connect_pins', blueprint_path=GUN, graph_name=G, from_node=a, from_pin=a_pin, to_node=b, to_pin=b_pin)


def one(nodes, test, what):
    found = [n for n in nodes if test(n)]
    if len(found) != 1:
        raise RuntimeError('%d nodes for %s' % (len(found), what))
    return found[0]


def titled(nodes, title):
    return one(nodes, lambda n: n['title'] == title, title)


def place(handle, tag, x, y):
    reply = uecp('blueprint', 'place_node', blueprint_path=GUN, graph_name=G, handle=handle, id=tag, x=x, y=y)
    return reply.get('node_id') or reply.get('id') or tag


def wreck():
    duplicate(ML20 + '/DestroyedTW_ML20', WRECK)
    bp = unreal.load_asset(WRECK)

    def apply():
        comp = components(bp)['Weapon']
        comp.set_editor_property('static_mesh', unreal.load_asset(WRECK_MESH))
        comp.set_editor_property('override_materials', [])
    bp.modify()
    apply()
    compile_bp(WRECK)
    apply()
    save(WRECK)
    log('wreck mesh', components(bp)['Weapon'].get_editor_property('static_mesh').get_name())


def rail_graph():
    nodes = graph(GUN)
    if any(n['handle'].endswith('SetupRailRocketWeapon') for n in nodes):
        log('rail rocket graph already built')
        return
    begin = titled(nodes, 'Parent: BeginPlay')
    old_state, vfx = titled(nodes, 'Make Init Weapon State Arch Projectile'), titled(nodes, 'Make Weapon VFX')
    state = place('k2.Make InitWeaponStateRailRocket', 'nw_state', 1100, 500)
    rail = place('k2.Make RailRocketWeaponSettings', 'nw_rail', 700, 900)
    rockets = place('k2.Make RocketWeaponSettings', 'nw_rockets', 300, 900)
    fx = place('k2.Make LaunchEffectSettings', 'nw_fx', -300, 900)
    setup = place('fn.Self.SetupRailRocketWeapon', 'nw_setup', 1500, 300)
    set_pins(rail, RAIL)
    set_pins(rockets, ROCKETS)
    set_pins(fx, LAUNCH_FX)
    set_pins(state, WEAPON)
    link(rockets, 'RocketWeaponSettings', rail, 'RocketSettings')
    link(rail, 'RailRocketWeaponSettings', state, 'RailRocketSettings')
    link(state, 'InitWeaponStateRailRocket', setup, 'RailRocketParameters')
    # Everything the old weapon state was fed (owner, weapon name, mesh, player, vfx, shell case) feeds the new one.
    for pin in old_state['pins']:
        if pin['direction'] == 'input' and pin['name'] in ('OwningPlayer', 'WeaponName', 'WeaponOwner', 'MeshComponent', 'WeaponVFX', 'WeaponShellCase'):
            source = pin['connected_to'][0]
            link(source['node_id'], source['pin'], state, pin['name'])
    uecp('blueprint', 'disconnect_pins', blueprint_path=GUN, graph_name=G, node_id=vfx['id'], pin_name='LaunchEffectSettings')
    link(fx, 'LaunchEffectSettings', vfx['id'], 'LaunchEffectSettings')
    uecp('blueprint', 'disconnect_pins', blueprint_path=GUN, graph_name=G, node_id=begin['id'], pin_name='then')
    link(begin['id'], 'then', setup, 'execute')
    # The arcing shell's nodes stay in the graph unconnected to the run path; the editor bridge does not delete nodes.
    log('rail rocket graph built')


def pins():
    """Launch and impact effects: the BM-13's, with this launcher's own howl."""
    nodes = graph(GUN)
    vfx, shell = titled(nodes, 'Make Weapon VFX'), titled(nodes, 'Make Weapon Shell Case')
    set_pins(vfx['id'], {'LaunchSound': LAUNCH_CUE + '.' + LAUNCH_CUE.split('/')[-1], 'LaunchScale': '1.2,1.2,1.2',
                         'ImpactScale': '1.25,1.25,1.25', 'BounceScale': '2.0,2.0,2.0'})
    set_pins(shell['id'], {'ShellCaseSocketName': 'None', 'ShellCaseVfx': ''})
    set_pins(titled(nodes, 'Make Destroy Spawn Actor')['id'], {'ActorToSpawn': WRECK + '.DestroyedTW_Nebelwerfer_C'})

    def impacts(all_nodes):
        key_map = titled(all_nodes, 'Make Map')
        by_id = {n['id']: n for n in all_nodes}
        pins_by_name = {p['name']: p for p in key_map['pins']}
        return {str(pins_by_name['Key %d' % i]['default']): by_id[pins_by_name['Value %d' % i]['connected_to'][0]['node_id']] for i in range(5)}
    source = impacts(json.load(open(BM13_DUMP, encoding='utf-8'))['nodes'])
    for surface, node in impacts(nodes).items():
        values = {p['name']: p['default'] for p in source[surface]['pins'] if p['name'] in ('ImpactEffect', 'ImpactSound')}
        set_pins(node['id'], values)


def gun_config():
    text = cdo_of(unreal.load_asset(SFH_GUN)).get_editor_property('m_team_weapon_config').export_text()
    for key, value in CONFIG.items():
        text, count = re.subn(r'\b%s=[-0-9.]+' % key, '%s=%s' % (key, value), text)
        if count != 1:
            raise RuntimeError('config key %s matched %d times' % (key, count))
    config = unreal.TeamWeaponConfig()
    config.import_text(text)
    return config


def gun():
    bp = duplicate(ML20 + '/BP_TW_ML20', GUN)
    rail_graph()
    pins()

    def apply():
        cdo = cdo_of(bp)
        cdo.set_editor_property('m_team_weapon_config', gun_config())
        cdo.set_editor_property('Squad Subtype', enum_member(unreal.SquadSubtype, SUBTYPE))
        cdo.set_editor_property('Weapon Name', 'Nebelwerfer_150MM_TW')
        decal = cdo.get_editor_property('m_team_weapon_decal_manager').export_text()
        decal = re.sub(r'Y=[0-9.]+,Z=[0-9.]+\),M_DecalOffset', 'Y=%s,Z=%s),M_DecalOffset' % (DECAL_HALF_SIZE, DECAL_HALF_SIZE), decal, count=1)
        manager = type(cdo.get_editor_property('m_team_weapon_decal_manager'))()
        manager.import_text(decal)
        cdo.set_editor_property('m_team_weapon_decal_manager', manager)
        parts = components(bp)
        mesh = parts['WeaponMesh']
        mesh.set_skeletal_mesh_asset(unreal.load_asset(MESH))
        mesh.set_editor_property('anim_class', unreal.load_asset(ANIM_BP).generated_class())
        mesh.set_editor_property('override_materials', [])
        for name, (location, yaw) in CREW.items():
            parts[name].set_editor_property('relative_location', unreal.Vector(*location))
            parts[name].set_editor_property('relative_rotation', unreal.Rotator(0, 0, yaw))
        parts['TeamWeaponDigIn'].set_editor_property('wall_mesh_override', unreal.load_asset(PIT))
    bp.modify()
    apply()
    compile_bp(GUN)
    apply()
    save(GUN)


def squad():
    bp = duplicate(SFH_SQUAD, SQUAD)
    nodes = graph(SQUAD, 'UserConstructionScript')
    hits = [n for n in nodes if any(p['name'] == 'Squad Subtype' and p['direction'] == 'input' for p in n['pins'])]
    if len(hits) != 1:
        raise RuntimeError('construction script subtype nodes %d' % len(hits))
    uecp('blueprint', 'set_pin_default', blueprint_path=SQUAD, graph_name='UserConstructionScript', node_id=hits[0]['id'],
         pin_name='Squad Subtype', value=SUBTYPE)

    def apply():
        cdo = cdo_of(bp)
        cdo.set_editor_property('TeamWeaponClass', unreal.load_asset(GUN).generated_class())
        cdo.set_editor_property('Squad Subtype', enum_member(unreal.SquadSubtype, SUBTYPE))
    bp.modify()
    apply()
    compile_bp(SQUAD)
    apply()
    save(SQUAD)


def spawner():
    bp = unreal.load_asset(SPAWNER)
    cdo = cdo_of(bp)
    before = [r.export_text() for r in cdo.get_editor_property('SetupGerSquads')]
    if any(SUBTYPE in r for r in before):
        log('spawner row exists')
        return
    bp.modify()
    rows = list(cdo.get_editor_property('SetupGerSquads'))
    row = unreal.SquadTrainingOptionSetup()
    row.set_editor_property('squad_subtype', enum_member(unreal.SquadSubtype, SUBTYPE))
    row.set_editor_property('unit_class', unreal.load_asset(SQUAD).generated_class())
    rows.append(row)
    cdo.set_editor_property('SetupGerSquads', rows)
    after = [r.export_text() for r in cdo_of(bp).get_editor_property('SetupGerSquads')]
    if after[:-1] != before or SUBTYPE not in after[-1]:
        fail('spawner rows changed beyond the new one')
        return
    save(SPAWNER)
    log('spawner rows', len(before), '->', len(after))


def report():
    bp = unreal.load_asset(GUN)
    cdo = cdo_of(bp)
    log('config', cdo.get_editor_property('m_team_weapon_config').export_text())
    log('names', cdo.get_editor_property('Squad Subtype'), cdo.get_editor_property('Weapon Name'),
        cdo.get_editor_property('m_team_weapon_decal_manager').export_text())
    parts = components(bp)
    log('mesh', parts['WeaponMesh'].get_editor_property('skeletal_mesh_asset').get_name(), parts['WeaponMesh'].get_editor_property('anim_class').get_name(),
        {n: (parts[n].get_editor_property('relative_location').to_tuple(), parts[n].get_editor_property('relative_rotation').to_tuple()) for n in CREW})
    for path in (GUN, SQUAD, WRECK):
        data = open(disk_path(path), 'rb').read()
        left = sorted(set(re.findall(rb'(?:Squad_Rus_\w+|Squad_Ger_SFH18\w*|Squad_Ger_LefH18|[\w/]*ML20[\w/]*|S_BrummbarFire)', data)))
        log('leftovers', path.split('/')[-1], left)
    with open(PROJECT + 'Saved/Nebelwerfer/dump/BP_TW_Nebelwerfer_EventGraph.json', 'w', encoding='utf-8') as out:
        json.dump({'nodes': graph(GUN)}, out, indent=1)
    cdo = cdo_of(unreal.load_asset(SQUAD))
    log('squad', cdo.get_editor_property('Squad Subtype'), cdo.get_editor_property('TeamWeaponClass').get_name(),
        [c.get_name() for c in cdo.get_editor_property('SquadUnitClasses')])


only = os.environ.get('NW_STEPS')
for step in (wreck, gun, squad, spawner, report):
    if only and step.__name__ not in only.split(','):
        continue
    try:
        step()
    except Exception as error:
        import traceback
        fail(step.__name__, error, traceback.format_exc()[-500:].replace('\n', ' / '))
        break
finish('UNIT')
