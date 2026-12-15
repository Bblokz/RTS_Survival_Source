"""Builds the MG tower blueprints through the editor bridge (UECP), replacing the Twin MG 42 pit (BTX_GerTwinMG42Pit).

Turret Ger_BP_EmbTurret_MGTower = a copy of the twin pit's right turret (DShK pit rig, scavenger gunner on PitOrigin,
PitCrew fire/reload montages), with:
  * the triple MG 42 mesh SK_GerMGTower_TripleMG42 on the DShK skeleton (no PitMG42VisualComponent swap),
  * no loader (Crew2, LoaderCrew, LoaderBox and the loader graph nodes go),
  * three Ger_PitMG42_7_92MM trace weapons on Muzzle / Muzzle_L / Muzzle_R, each in the same 42-round bursts,
  * bUseBulletStreamForFieldMG42: the C&C bullet stream of the HQ truck's MG 42 on all three,
  * pitch -45..20 so it can fire down from the 8 m deck.
BXP Ger_BXP_GerMGTower = a copy of Ger_BXP_GerPit_TwinMG42 with:
  * SM_GerMGTower as construction and building mesh, the turret child actor ("Howitzer", the one SetupTurret and the
    construction visibility events use) on the deck at (0, 0, 802),
  * no right-hand turret / AdditionalTurretSetup, no trench anchors, no wall-hole damage (pit-mesh specific),
  * BehavioursWhenBuilt = UBehaviourWeaponMGTowerRange (3x MG range once built),
  * progress bar and selection box raised to the tower.
DeployAnimationData is set afterwards by the NomadicDeploy "data" step (config Saved/NomadicDeploy/BxpMGTower).

Run (editor with the bridge up; Git Bash needs MSYS_NO_PATHCONV=1): python build_mgtower_blueprints.py [turret|bxp]
"""
import json
import sys

from mgt_uecp import act, run_python

PITS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits'
ROOT = PITS + '/MGTower'
BASE_TURRET = PITS + '/TwinMG42Pit/Turrets/Ger_BP_EmbTurret_TwinMG42'
BASE_BXP = PITS + '/TwinMG42Pit/Ger_BXP_GerPit_TwinMG42'
TURRET = ROOT + '/Turrets/Ger_BP_EmbTurret_MGTower'
BXP = ROOT + '/Ger_BXP_GerMGTower'
GUN_MESH = ROOT + '/Meshes/SK_GerMGTower_TripleMG42'
TOWER_MESH = ROOT + '/Meshes/SM_GerMGTower'
ANIM_BP = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Anims/AnimBp_DShKPit'
RANGE_BEHAVIOUR = '/Script/RTS_Survival.BehaviourWeaponMGTowerRange'
TURRET_REMOVED = ['Crew2', 'LoaderCrew', 'LoaderBox', 'MG42VisualSetup']
BXP_REMOVED = ['MG42Right', 'AdditionalTurretSetup', 'TrenchAnchors', 'WallHoleDamage']
DECK = [0.0, 0.0, 802.0]
# Fires down from the 8 m deck: a target 10 m out is ~39 deg below the bore.
MIN_PITCH = -45.0
MAX_PITCH = 20.0
SIDE_MUZZLES = ['Muzzle_L', 'Muzzle_R']


def duplicate(source, target):
    print(run_python(f"""
import unreal
eal = unreal.EditorAssetLibrary
if eal.does_asset_exist('{target}'):
    eal.delete_asset('{target}')
print('DUP', eal.duplicate_asset('{source}', '{target}') is not None)
eal.save_asset('{target}', only_if_is_dirty=False)
""", 'mgtower duplicate'))


def delete_components(bp, names):
    for name in names:
        act('delete_component', blueprint_path=bp, component_name=name)


def snapshot(bp):
    return act('get_graph_snapshot', blueprint_path=bp, graph_name='EventGraph', view='full')['nodes']


def node_id(nodes, prefix=None, function=None):
    matches = [n['id'] for n in nodes if (prefix and n['id'].startswith(prefix)) or
               (function and n.get('op') == 'call' and n.get('detail', {}).get('function') == function)]
    if len(matches) != 1:
        print('FAILED node lookup', prefix, function, matches)
        sys.exit(1)
    return matches[0]


def pin_defaults(nodes, nid):
    node = [n for n in nodes if n['id'] == nid][0]
    return {p['name']: p['default'] for p in node.get('pins', []) if 'default' in p and not p.get('connected_to')}


def turret_graph():
    nodes = snapshot(TURRET)
    loader = [n['id'] for n in nodes if n['id'].startswith('ld_')]
    act('delete_nodes', blueprint_path=TURRET, graph_name='EventGraph', node_ids=loader)
    nodes = snapshot(TURRET)
    ids = {key: node_id(nodes, prefix=key) for key in
           ('dk_setup', 'dk_trace', 'dk_vfx', 'dk_shell', 'dk_launch', 'dk_impacts', 'dk_self', 'dk_turret', 'dk_owner',
            'gp_init')}
    ids['init_child'] = node_id(nodes, function='InitChildTurret')
    for pin, value in (('NewMinPitch', MIN_PITCH), ('NewMaxPitch', MAX_PITCH)):
        act('set_pin_default', blueprint_path=TURRET, graph_name='EventGraph', node_id=ids['init_child'], pin_name=pin,
            value=f'{value:.1f}')
    trace_defaults = pin_defaults(nodes, ids['dk_trace'])
    vfx_defaults = pin_defaults(nodes, ids['dk_vfx'])
    shell_defaults = pin_defaults(nodes, ids['dk_shell'])
    print('base trace', {k: trace_defaults[k] for k in ('WeaponName', 'WeaponBurstMode', 'BurstCooldown',
                                                       'SingleBurstAmountMaxBurstAmount', 'MinBurstAmount')})
    new_nodes, connections, defaults = [], [], []
    previous = ids['dk_setup']
    for k, socket in enumerate(SIDE_MUZZLES):
        tag = f'mg{k + 2}_'
        new_nodes += [{'id': tag + 'setup', 'handle': 'fn.Self.SetupTraceWeapon'},
                      {'id': tag + 'trace', 'handle': 'k2.Make InitWeaponStatTrace'},
                      {'id': tag + 'vfx', 'handle': 'k2.Make WeaponVFX'},
                      {'id': tag + 'shell', 'handle': 'k2.Make WeaponShellCase'}]
        connections += [
            {'from': previous, 'from_pin': 'then', 'to': tag + 'setup', 'to_pin': 'execute'},
            {'from': tag + 'trace', 'from_pin': 'InitWeaponStatTrace', 'to': tag + 'setup', 'to_pin': 'TraceWeaponParameters'},
            {'from': tag + 'vfx', 'from_pin': 'WeaponVFX', 'to': tag + 'trace', 'to_pin': 'WeaponVFX'},
            {'from': tag + 'shell', 'from_pin': 'WeaponShellCase', 'to': tag + 'trace', 'to_pin': 'WeaponShellCase'},
            {'from': ids['dk_launch'], 'from_pin': 'MgLaunch', 'to': tag + 'vfx', 'to_pin': 'LaunchEffectSettings'},
            {'from': ids['dk_impacts'], 'from_pin': 'SmallArmsImpactsPerSurface', 'to': tag + 'vfx',
             'to_pin': 'SurfaceImpactEffects'},
            {'from': ids['dk_self'], 'from_pin': 'self', 'to': tag + 'trace', 'to_pin': 'WeaponOwner'},
            {'from': ids['dk_turret'], 'from_pin': 'Turret', 'to': tag + 'trace', 'to_pin': 'MeshComponent'},
            {'from': ids['dk_owner'], 'from_pin': 'ReturnValue', 'to': tag + 'trace', 'to_pin': 'OwningPlayer'},
        ]
        for pin in ('WeaponName', 'TraceProjectileType', 'WeaponBurstMode', 'BurstCooldown',
                    'SingleBurstAmountMaxBurstAmount', 'MinBurstAmount', 'CreateShellCasingOnEveryRandomBurst'):
            if pin in trace_defaults:
                defaults.append({'node_id': tag + 'trace', 'pin_name': pin, 'value': trace_defaults[pin]})
        defaults.append({'node_id': tag + 'trace', 'pin_name': 'FireSocketName', 'value': socket})
        for pin in ('LaunchSound', 'BounceSound', 'BounceEffect', 'ImpactAttenuation', 'ImpactConcurrency',
                    'LaunchAttenuation', 'LaunchConcurrency'):
            if pin in vfx_defaults:
                defaults.append({'node_id': tag + 'vfx', 'pin_name': pin, 'value': vfx_defaults[pin]})
        for pin in ('ShellCaseVfx', 'MeshSizeMlt', 'SpriteSizeMlt'):
            if pin in shell_defaults:
                defaults.append({'node_id': tag + 'shell', 'pin_name': pin, 'value': shell_defaults[pin]})
        defaults.append({'node_id': tag + 'shell', 'pin_name': 'ShellCaseSocketName', 'value': socket})
        previous = tag + 'setup'
    connections.append({'from': previous, 'from_pin': 'then', 'to': ids['gp_init'], 'to_pin': 'execute'})
    act('build_blueprint_graph', blueprint_path=TURRET, graph_name='EventGraph', nodes=new_nodes,
        connections=connections, defaults=defaults)
    # the original first weapon must now lead to weapon 2 only (an exec output keeps one link)
    nodes = snapshot(TURRET)
    setup = [n for n in nodes if n['id'] == ids['dk_setup']][0]
    then = [p for p in setup['pins'] if p['name'] == 'then'][0]
    print('dk_setup.then ->', [c['node_id'] for c in then.get('connected_to', [])])


def build_turret():
    duplicate(BASE_TURRET, TURRET)
    delete_components(TURRET, TURRET_REMOVED)
    act('set_skeletal_mesh_component', blueprint_path=TURRET, component_name='Turret', mesh_path=GUN_MESH,
        anim_bp_path=ANIM_BP)
    turret_graph()
    act('compile_blueprint', blueprint_path=TURRET)
    print(run_python(f"""
import unreal
bp = unreal.load_asset('{TURRET}')
cdo = unreal.get_default_object(bp.generated_class())
cdo.set_editor_property('bUseBulletStreamForFieldMG42', True)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
print('stream', unreal.get_default_object(bp.generated_class()).get_editor_property('bUseBulletStreamForFieldMG42'))
""", 'mgtower turret cdo'))
    compiled = act('compile_blueprint', blueprint_path=TURRET)
    print('turret compile errors', compiled.get('error_count'), compiled.get('errors'), 'warnings',
          compiled.get('warning_count'))
    act('save_asset', asset_path=TURRET)


def build_bxp():
    duplicate(BASE_BXP, BXP)
    delete_components(BXP, BXP_REMOVED)
    act('edit_component_property', blueprint_path=BXP, component_name='Howitzer', property_name='ChildActorClass',
        value=f'{TURRET}.Ger_BP_EmbTurret_MGTower_C')
    act('set_component_transform', blueprint_path=BXP, component_name='Howitzer', location=DECK, rotation=[0.0, 0.0, 0.0])
    act('set_component_transform', blueprint_path=BXP, component_name='ProgressBarWidget', location=[-40.0, 0.0, 960.0],
        rotation=[0.0, 0.0, 0.0])
    act('set_component_transform', blueprint_path=BXP, component_name='bpSelectionArea', location=[-60.0, 0.0, 440.0],
        rotation=[0.0, 0.0, 0.0])
    act('edit_component_property', blueprint_path=BXP, component_name='bpSelectionArea', property_name='BoxExtent',
        value='(X=200.000000,Y=180.000000,Z=440.000000)')
    act('set_static_mesh_component', blueprint_path=BXP, component_name='BuildingMeshComponent', mesh_path=TOWER_MESH)
    nodes = snapshot(BXP)
    init = node_id(nodes, function='BP_InitBuildingExp')
    for pin in ('NewBuildingMesh', 'NewConstructionMesh'):
        act('set_pin_default', blueprint_path=BXP, graph_name='EventGraph', node_id=init, pin_name=pin,
            value=f'{TOWER_MESH}.SM_GerMGTower')
    act('set_pin_default', blueprint_path=BXP, graph_name='EventGraph', node_id=init, pin_name='NewSmokeRadius',
        value='200.0')
    act('compile_blueprint', blueprint_path=BXP)
    print(run_python(f"""
import unreal
bp = unreal.load_asset('{BXP}')
cdo = unreal.get_default_object(bp.generated_class())
cdo.set_editor_property('BehavioursWhenBuilt', [unreal.load_class(None, '{RANGE_BEHAVIOUR}')])
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
print('behaviours', [c.get_name() for c in unreal.get_default_object(bp.generated_class()).get_editor_property('BehavioursWhenBuilt')])
""", 'mgtower bxp cdo'))
    compiled = act('compile_blueprint', blueprint_path=BXP)
    print('bxp compile errors', compiled.get('error_count'), compiled.get('errors'), 'warnings',
          compiled.get('warning_count'))
    act('save_asset', asset_path=BXP)


if __name__ == '__main__':
    steps = sys.argv[1:] or ['turret', 'bxp']
    if 'turret' in steps:
        build_turret()
    if 'bxp' in steps:
        build_bxp()
