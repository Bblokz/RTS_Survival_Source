"""Throwaway-editor test of the Warsaw vault package on RTS_ToCopySmall (never saved): run through vault_test.sh.
logic: states (played, instant, repeated, wrong number, before BeginPlay), health, blast damage, navigation, tanks crushing the stacks.
pics:  the vault, dump, junction, weigh station, grain and truck from the game camera at scalability 3 -> Saved/Warsaw/vault/pictures.
map:   the grain heap and the smoke of burnt silos, dump and junction whole and in their blasts on a private copy of the newest Ger_Warschau -> pictures/map (the copy is deleted by vault_test.sh)."""
import json
import math
import os

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/vault/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Vault/'
VEH = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
PZ4 = VEH + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G'
TRUCK = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/Convoys/BP_Ore_CargoTruck'
LOGIC = '-vaultlogic' in unreal.SystemLibrary.get_command_line().lower()
MAP = '-vaultmap' in unreal.SystemLibrary.get_command_line().lower()
COPY = '/Game/RTS_Survival/Maps/UnitTests/WAR_VLT_PicCopy'
VAULT, DUMP, WEIGH, JUNC, STACK, TRUCKS = (0, 0), (-7000, 0), (6000, -1500), (6500, 3500), (-3500, 3800), (-3500, -3500)
if MAP:
    VAULT, DUMP, JUNC = (16800, -18800), (27200, -31500), (-19000, 32800)
SILOS = [(720, 520, 90), (720, -520, -90), (-120, 520, 90), (-120, -520, -90)]
# in the pictures every piece stands turned as on Ger_Warschau, so the player's view (camera looks west) is the real one
TURN = dict(VAULT=0.0, DUMP=0.0, JUNC=0.0, WEIGH=0.0) if LOGIC else dict(VAULT=18.0, DUMP=-79.0, JUNC=21.7, WEIGH=6.0)
S = dict(phase='load', t=0.0, mark=0.0, busy=False, results=[], n=0, pics=[], step=0)
V, GS = unreal.Vector, unreal.GameplayStatics
PICS = OUT + ('pictures/map/' if MAP else 'pictures/')
os.makedirs(PICS, exist_ok=True)


def turned(at, x, y, yaw):
    c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return at[0] + x * c - y * s_, at[1] + x * s_ + y * c


# tanks beside the three fires: does the smoke hide units? (place, local x, local y)
WITNESS = [('VAULT', 720, 1950), ('VAULT', -500, 2050), ('VAULT', 200, -2300), ('DUMP', -1150, 0), ('DUMP', 300, 1350), ('DUMP', 1250, -300),
           ('JUNC', -300, 1250), ('JUNC', 500, -1350), ('JUNC', 1000, 1150)]


def log(m):
    unreal.log('VLTT ' + m)


def check(name, ok, info=''):
    S['results'].append((name, bool(ok), str(info)))
    log('%s %s %s' % ('PASS' if ok else 'FAIL', name, info))


def go(p):
    S['phase'], S['mark'], S['step'] = p, S['t'], 0


ues = lambda: unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = lambda: unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def ground(world, x, y):
    h = unreal.SystemLibrary.line_trace_single(world, V(x, y, 20000), V(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def put(path, x, y, yaw=0.0, label=None, z=None, up=0.0, **props):
    w = ues().get_editor_world()
    a = eas().spawn_actor_from_object(unreal.load_asset(path), V(x, y, (ground(w, x, y) if z is None else z) + up), unreal.Rotator(0, 0, yaw))
    assert a, path
    for k, v in props.items():
        a.set_editor_property(k, v)
    if label:
        a.set_actor_label(label)
        a.set_editor_property('tags', [label])
    return a


def place():
    w = ues().get_editor_world()
    zv = ground(w, *VAULT)
    put(HOME + 'BP_WAR_VaultBase', *VAULT, yaw=TURN['VAULT'], label='VaultBase', z=zv)
    for k, (x, y, yaw) in enumerate(SILOS):
        put(HOME + 'BP_WAR_Silo', *turned(VAULT, x, y, TURN['VAULT']), TURN['VAULT'] + yaw, 'WAR_Silo_%d' % (k + 1), z=zv, silo_number=k + 1)
    put(HOME + 'BP_WAR_AmmoDump', *DUMP, yaw=TURN['DUMP'], label='WAR_Dump')
    put(HOME + 'BP_WAR_WeighStation', *WEIGH, yaw=TURN['WEIGH'], label='WAR_Weigh')
    put(HOME + 'BP_WAR_RailJunction', *JUNC, yaw=TURN['JUNC'], label='WAR_Junction')
    names = ['SackPile', 'SackWall', 'SeedPallet', 'GrainCrate', 'GrainCrateOpen', 'GrainHeap_L', 'GrainHeap_M']
    for i, n in enumerate(names):
        put(HOME + 'BP_WAR_' + n, STACK[0] + (i % 3) * 620, STACK[1] + (i // 3) * 700, 0, 'ST_' + n)
    for i, n in enumerate(('Fan', 'Streak', 'Scatter', 'Scorch')):
        put(HOME + 'BP_WAR_Spill_' + n, STACK[0] - 900, STACK[1] + i * 600).set_actor_rotation(unreal.Rotator(roll=0, pitch=-90, yaw=0), False)
    put(HOME + 'BP_WAR_SackWall', -3500, 1500, 0, 'CRUSH_1')
    tanks = [(-3500, 2300, -90, 'TANK_Crush'), (DUMP[0], DUMP[1] + 1250, 90, 'TANK_Dump')]
    if not LOGIC:
        tanks = tanks[:1] + [turned(globals()[n], x, y, TURN[n]) + (35.0 * i, 'TANK_Seen_%d' % i) for i, (n, x, y) in enumerate(WITNESS)]
    for x, y, yaw, l in tanks:
        a = put(PZ4, x, y, yaw, l, up=60)
        r = a.get_component_by_class(unreal.RTSComponent)
        r.set_editor_property('owning_player', 1)
    for i in range(2):
        put(TRUCK, TRUCKS[0], TRUCKS[1] - i * 900, 0, 'TRUCK_%d' % i, up=40)
    if not LOGIC:
        eas().spawn_actor_from_class(unreal.CameraActor, V(0, 0, 3000), unreal.Rotator(0, 0, 0)).set_actor_label('VaultCam')
    log('placed')


def open_copy():
    """Loads a private copy of the newest saved map: only terrain touches the real file, and it stays free for the next save."""
    import shutil
    import time
    content = 'D:/UE5Projects/RTS_Survival/Content/'
    real, copy = content + 'RTS_Survival/Maps/GerMissions/Ger_Warschau.umap', content + COPY[6:] + '.umap'
    before = os.stat(real)
    if time.time() - before.st_mtime < 20:
        return False
    shutil.copyfile(real, copy)
    after = os.stat(real)
    if (before.st_size, before.st_mtime) != (after.st_size, after.st_mtime):
        return False
    unreal.EditorLoadingAndSavingUtils.load_map(COPY)
    assert ues().get_editor_world().get_path_name().startswith(COPY), 'wrong map'
    log('map of ' + time.strftime('%H:%M:%S', time.localtime(after.st_mtime)))
    return True


def dress_map():
    """Our actors as they are on the map (placed if missing), tanks beside the fires, a camera."""
    have, missing = {a.get_actor_label(): a for a in eas().get_all_level_actors()}, []
    for row in json.load(open(OUT + 'placement.json'))['actors']:
        a = have.get(row['label'])
        if a is None:
            missing.append(row['label'])
            a = put(row['class'].split('.')[0], row['at'][0], row['at'][1], row['yaw'], row['label'], z=row['at'][2], **row['props'])
        if row.get('pitch'):
            a.set_actor_rotation(unreal.Rotator(roll=0, pitch=row['pitch'], yaw=row['yaw']), False)
        if row['label'].endswith(('AmmoDump', 'RailJunction')):          # units of the mission shoot at them before their turn
            a.set_editor_property('health', 1.0e9)
            a.set_editor_property('can_be_damaged', False)
        if row['tags']:
            a.set_editor_property('tags', row['tags'])
            S.setdefault('floor', {})[row['tags'][0]] = a.get_actor_location()
    eas().spawn_actor_from_class(unreal.CameraActor, V(0, 0, 3000), unreal.Rotator(0, 0, 0)).set_actor_label('VaultCam')
    log('on the map, missing and placed for the pictures: %s' % missing)


def floor_at(at):
    return min(S['floor'].values(), key=lambda p: math.hypot(p.x - at[0], p.y - at[1])).z


def collect(world):
    A = S['a'] = {}
    for a in GS.get_all_actors_of_class(world, unreal.Actor):
        for t in a.get_editor_property('tags'):
            A[str(t)] = a
    for t in A:
        if t.startswith('TANK'):
            A[t].set_editor_property('can_be_damaged', t == 'TANK_Dump')
    cams = GS.get_all_actors_of_class(world, unreal.CameraActor)
    S['cam'] = cams[0] if cams else None
    if cams:
        S['cam'] = min(cams, key=lambda c: (c.get_actor_location() - V(0, 0, 3000)).length())
    log('found %s' % sorted(k for k in A if k.startswith(('WAR', 'ST_', 'TANK', 'TRUCK', 'CRUSH'))))


def part(a, name):
    return [c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == name][0]


vis = lambda a, n: part(a, n).is_visible()
state = lambda a: a.call_method('GetWarsawState')


def setst(a, s, inst):
    a.call_method('SetWarsawState', args=(s, inst))


def spawn_late(world, cls, where, before):
    """Spawns in the running game; before(actor) runs ahead of BeginPlay. Python does not list these two engine calls by name."""
    g = unreal.get_default_object(GS)
    a = g.call_method('BeginDeferredActorSpawnFromClass', args=(world, cls, where, unreal.SpawnActorCollisionHandlingMethod.ALWAYS_SPAWN, None))
    before(a)
    return g.call_method('FinishSpawningActor', args=(a, where)) or a


def health(tank):
    c = tank.get_component_by_class(unreal.HealthComponent)
    return c.get_current_health() if c else None


def on_nav(world, p, data=None, ext=V(20, 20, 80)):
    fn = getattr(unreal.NavigationSystemV1, 'k2_project_point_to_navigation', None) or unreal.NavigationSystemV1.project_point_to_navigation
    r = fn(world, p, data, None, ext)
    return bool(r[0]) if isinstance(r, tuple) else r is True or (r is not None and r is not False)


def logic(world, el):
    A, k = S['a'], S['step']
    s1, s2, s3, s4 = (A['WAR_Silo_%d' % i] for i in (1, 2, 3, 4))
    w, d, j = A['WAR_Weigh'], A['WAR_Dump'], A['WAR_Junction']

    def nxt():
        S['step'], S['mark'] = k + 1, S['t']
    if k == 0:
        for t in ('WAR_Silo_1', 'WAR_Silo_2', 'WAR_Silo_3', 'WAR_Silo_4', 'WAR_Weigh', 'WAR_Dump', 'WAR_Junction'):
            check('interface ' + t, unreal.SystemLibrary.does_implement_interface(A[t], unreal.WarsawStateful) and state(A[t]) == 0, 'state %s' % state(A[t]))
        check('silo whole look', vis(s1, 'WholeMesh') and vis(s1, 'RoofMesh') and not vis(s1, 'BurntMesh'))
        plates = [part(A['WAR_Silo_%d' % i], 'NumberMesh').static_mesh.get_name() for i in (1, 2, 3, 4)]
        check('silo numbers', plates == ['SM_WAR_Silo_Number_%d' % i for i in (1, 2, 3, 4)], plates)
        s1.set_burn_seconds(8.0)
        setst(s1, 1, False)
        setst(s2, 2, True)
        check('silo instant burnt', state(s2) == 2 and vis(s2, 'BurntMesh') and not vis(s2, 'WholeMesh') and not s2.get_is_roof_falling() and s2.get_burn_progress() == 1.0, 'loops %d' % s2.get_num_loops())
        setst(s3, 1, True)
        check('silo instant burning', state(s3) == 1 and s3.get_burn_progress() == 1.0 and vis(s3, 'WholeMesh'), 'loops %d' % s3.get_num_loops())
        setst(s4, 7, False)
        check('silo wrong state refused', state(s4) == 0)
        nxt()
    elif k == 1 and el > 4:
        S['p'] = s1.get_burn_progress()
        check('silo fire climbs', 0.3 < S['p'] < 0.75, 'progress %.2f after %.1f s of 8' % (S['p'], el))
        setst(s1, 1, False)
        check('silo repeated call does nothing', s1.get_burn_progress() == S['p'])
        setst(s3, 0, True)
        check('silo back to whole', state(s3) == 0 and s3.get_burn_progress() == 0.0 and s3.get_num_loops() == 0)
        nxt()
    elif k == 2 and el > 6:
        check('silo burnt through', s1.get_burn_progress() == 1.0 and state(s1) == 1)
        setst(s1, 2, False)
        check('silo roof falls first', s1.get_is_roof_falling() and vis(s1, 'WholeMesh') and state(s1) == 2)
        nxt()
    elif k == 3 and el > 2:
        check('silo collapsed', not s1.get_is_roof_falling() and vis(s1, 'BurntMesh') and not vis(s1, 'WholeMesh') and not vis(s1, 'RoofMesh') and not vis(s1, 'SpoutMesh'))
        check('silo tick off again', not s1.is_actor_tick_enabled())
        # weigh station
        check('weigh Harvest look', vis(w, 'HarvestMesh') and not vis(w, 'CapturedMesh') and not vis(w, 'SouthLampsMesh'))
        setst(w, 1, False)
        check('weigh captured moves', not w.get_is_at_rest() and vis(w, 'CapturedMesh') and not vis(w, 'HarvestMesh'))
        nxt()
    elif k == 4 and el > 2.5:
        tip = lambda c: unreal.MathLibrary.transform_location(part(w, c).get_world_transform(), V(0, 250, 0)).z - part(w, c).get_world_location().z
        S['tip'] = tip
        check('weigh barrier up', w.get_is_at_rest() and tip('BarrierMesh') > 200, 'tip %.0f cm' % tip('BarrierMesh'))
        check('weigh idle arms hang', tip('SouthArmMesh') < -150 and tip('RiverArmMesh') < -150, '%.0f %.0f' % (tip('SouthArmMesh'), tip('RiverArmMesh')))
        setst(w, 2, True)
        check('weigh south road, instant', w.get_is_at_rest() and abs(tip('SouthArmMesh')) < 5 and tip('RiverArmMesh') < -150 and vis(w, 'SouthLampsMesh') and not vis(w, 'RiverLampsMesh'))
        setst(w, 3, False)
        nxt()
    elif k == 5 and el > 2.5:
        tip = S['tip']
        check('weigh river road, played', w.get_is_at_rest() and abs(tip('RiverArmMesh')) < 5 and tip('SouthArmMesh') < -150 and vis(w, 'RiverLampsMesh') and not vis(w, 'SouthLampsMesh'))
        # dump
        h0 = d.get_editor_property('health')
        GS.apply_damage(d, 508.0, None, None, unreal.DamageType)
        h1 = d.get_editor_property('health')
        check('dump takes damage', abs(h0 - h1 - 500) < 1 and state(d) == 0, '%.0f -> %.0f' % (h0, h1))
        S['th'] = health(A['TANK_Dump'])
        GS.apply_damage(d, 99999.0, None, None, unreal.DamageType)
        check('dump destroyed by damage', state(d) == 1 and not d.get_is_wreck_shown(), 'chain runs before the swap')
        setst(j, 1, True)
        check('junction instant', state(j) == 1 and j.get_is_wreck_shown() and vis(j, 'WreckMesh') and not vis(j, 'WholeMesh'))
        nxt()
    elif k == 6 and el > 3:
        check('dump wreck shown', d.get_is_wreck_shown() and vis(d, 'WreckMesh') and not vis(d, 'WholeMesh'))
        h = health(A['TANK_Dump']) if unreal.SystemLibrary.is_valid(A['TANK_Dump']) else 0
        check('dump blast hurts a tank 12.5 m away', S['th'] is not None and h < S['th'], '%s -> %s' % (S['th'], h))
        GS.apply_damage(d, 5000.0, None, None, unreal.DamageType)
        setst(d, 1, False)
        check('dump stays destroyed', state(d) == 1 and d.get_is_wreck_shown())
        # navigation
        blocked = total = 0
        for a in (A['VaultBase'], w, d, j):
            for b in a.get_components_by_class(unreal.BoxComponent):
                if b.get_editor_property('can_ever_affect_navigation'):
                    c, total = b.get_world_location(), total + 1
                    off = not on_nav(world, V(c.x, c.y, ground(world, c.x, c.y) + 20))
                    blocked += off
                    if not off:
                        log('   still on the navmesh: %s %s' % (a.get_class().get_name(), b.get_name()))
        check('nav boxes cut the navmesh', blocked == total and total == 7, '%d of %d' % (blocked, total))
        free = V(VAULT[0] + 1417, VAULT[1] + 801, 0)
        free.z = ground(world, free.x, free.y) + 20
        check('capture point is on the navmesh', on_nav(world, free))
        a, b = V(-1900, 0, 0), V(1900, 0, 0)
        a.z, b.z = ground(world, a.x, a.y) + 20, ground(world, b.x, b.y) + 20
        p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, a, b)
        pts = list(p.get_editor_property('path_points')) if p else []
        ln = sum((q - r).length() for q, r in zip(pts, pts[1:]))
        check('path leads round the vault', len(pts) > 2 and not p.is_partial() and ln > 4000, 'length %.0f, straight 3800' % ln)
        deck = V(WEIGH[0], WEIGH[1] + 260, 0)
        deck.z = ground(world, deck.x, deck.y) + 20
        check('scale deck is open to vehicles', on_nav(world, deck))
        S['crush'] = A['CRUSH_1']
        r = A['TANK_Crush'].move_to_location(V(-3500, 600, ground(world, -3500, 600)), True, unreal.Rotator(0, 0, 0), False)
        log('crush order -> %s' % r)
        # before BeginPlay, as a checkpoint does it
        cls = unreal.load_class(None, HOME + 'BP_WAR_Silo.BP_WAR_Silo_C')      # the editor library loads nothing during play
        t = unreal.Transform(V(0, 9000, 200), unreal.Rotator(0, 0, 0), V(1, 1, 1))
        try:
            e = spawn_late(world, cls, t, lambda n: setst(n, 2, False))
            check('silo set before BeginPlay', state(e) == 2 and vis(e, 'BurntMesh') and not vis(e, 'WholeMesh') and not e.get_is_roof_falling(), 'loops %d' % e.get_num_loops())
        except Exception as x:  # noqa: BLE001
            check('silo set before BeginPlay', False, x)
        nxt()
    elif k == 7 and el > 12:
        c = S['crush']
        t = A['TANK_Crush'].get_actor_location()
        check('tank crushes the sack wall', state(c) == 1 and c.get_is_wreck_shown(), 'tank at (%.0f, %.0f)' % (t.x, t.y))
        go('end')


# ------------------------------------------------------------------ pictures
def shot(name, eye, look, wait=1.5):
    S['pics'].append((name, eye, look, wait))


def game(name, at, dist=4200, pitch=50, heading=20, h=300, wait=1.5):
    p, a = math.radians(pitch), math.radians(heading)
    z = (floor_at(at) if MAP else ground(ues().get_game_world(), at[0] + 2500, at[1] + 2500)) + h
    look = V(at[0], at[1], z)
    shot(name, look - V(math.cos(p) * math.cos(a), math.cos(p) * math.sin(a), -math.sin(p)) * dist, look, wait)


def player(name, at, wait=1.0):
    """The game camera: 58 degrees down, looking west, at the usual zoom (arm 30 m) and the widest (arm 52 m)."""
    game(name + '_usual', at, 3000, 58, -90, 0, wait)
    game(name + '_widest', at, 5200, 58, -90, 0, wait)


def attach(truck, names):
    hull = [c for c in truck.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'Hull'][0]
    for c in truck.get_components_by_class(unreal.StaticMeshComponent):
        if c.get_name().startswith('Cargo'):
            c.set_visibility(False)
    world = ues().get_game_world()
    for n in names:
        def dress(a):
            c = a.static_mesh_component
            c.set_mobility(unreal.ComponentMobility.MOVABLE)
            c.set_static_mesh(unreal.load_asset(HOME + 'Meshes/' + n))
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        a = spawn_late(world, unreal.StaticMeshActor, hull.get_world_transform(), dress)
        R = unreal.AttachmentRule.SNAP_TO_TARGET
        a.attach_to_component(hull, '', R, R, R, False)


def pics_plan(world):
    front = turned(VAULT, 500, 900, TURN['VAULT'])
    A = S['a']
    s = [A['WAR_Silo_%d' % i] for i in (1, 2, 3, 4)]
    attach(A['TRUCK_0'], ['SM_WAR_Truck_GrainLoad', 'SM_WAR_Truck_HarvestDress'])
    attach(A['TRUCK_1'], ['SM_WAR_Truck_SackLoad'])
    game('01_vault_whole', VAULT, 5000, 50, 0 + TURN['VAULT'], 700)
    game('02_vault_whole_side', VAULT, 5200, 38, 125 + TURN['VAULT'], 700)
    S['pics'].append(('do', lambda: [x.set_burn_seconds(24.0) or setst(x, 1, False) for x in s[:1]], None, 7))
    game('03_silo1_fire_starts', VAULT, 5000, 50, 0 + TURN['VAULT'], 700, 1)
    S['pics'].append(('do', lambda: None, None, 17))
    game('04_silo1_burning', VAULT, 5000, 50, 0 + TURN['VAULT'], 700, 1)
    player('P1_silo_burning', front)
    game('05_silo1_burning_close', turned(VAULT, 720, 900, 18.0), 3200, 38, -60 + TURN['VAULT'], 700, 1)
    S['pics'].append(('do', lambda: setst(s[0], 2, False), None, 0.6))
    game('06_silo1_roof_falls', turned(VAULT, 720, 700, 18.0), 4000, 42, -50 + TURN['VAULT'], 700, 0.2)
    S['pics'].append(('do', lambda: setst(s[1], 1, True), None, 6))
    game('07_one_burnt_one_burning', VAULT, 5000, 50, 0 + TURN['VAULT'], 700, 1)
    game('08_silo1_burnt_close', turned(VAULT, 720, 1000, 18.0), 3000, 45, -70 + TURN['VAULT'], 300, 1)
    S['pics'].append(('do', lambda: (setst(s[1], 2, True), setst(s[2], 1, True)), None, 6))
    game('09_two_burnt', VAULT, 6000, 55, 0 + TURN['VAULT'], 700, 1)
    player('P2_two_burnt_one_burning', VAULT)
    S['pics'].append(('do', lambda: (setst(s[2], 2, True), setst(s[3], 2, True)), None, 6))
    game('10_all_burnt', VAULT, 5200, 50, 180 + TURN['VAULT'], 600, 1)
    player('P3_all_burnt', VAULT)
    game('11_dump_whole', DUMP, 2800, 50, 0 + TURN['DUMP'])
    S['pics'].append(('do', lambda: setst(A['WAR_Dump'], 1, False), None, 1.3))
    game('12_dump_chain', DUMP, 3600, 45, 0 + TURN['DUMP'], 300, 0.3)
    S['pics'].append(('do', lambda: None, None, 9))
    game('13_dump_destroyed', DUMP, 2800, 50, 0 + TURN['DUMP'], 300, 1)
    player('P4_dump_fire', DUMP)
    game('14_weigh_harvest', WEIGH, 2900, 45, 0 + TURN['WEIGH'])
    S['pics'].append(('do', lambda: setst(A['WAR_Weigh'], 2, False), None, 3))
    game('15_weigh_south_road', WEIGH, 2900, 45, 0 + TURN['WEIGH'])
    S['pics'].append(('do', lambda: setst(A['WAR_Weigh'], 3, True), None, 1))
    game('16_weigh_river_road', WEIGH, 2900, 45, 0 + TURN['WEIGH'])
    game('17_junction_whole', JUNC, 3400, 48, 30 + TURN['JUNC'])
    S['pics'].append(('do', lambda: setst(A['WAR_Junction'], 1, False), None, 6))
    game('18_junction_destroyed', JUNC, 3000, 48, 30 + TURN['JUNC'])
    player('P5_junction_fire', JUNC)
    game('19_grain_set', (STACK[0] + 300, STACK[1] + 700), 2800, 50, 0, 50)
    t = A['TRUCK_0'].get_actor_location()
    game('20_trucks', (t.x, t.y - 450), 1700, 40, 40, 100)


def expect(what, test):
    """Right before a picture: is the prop in the state that the picture's name says? If not, the job stops."""
    def look():
        if not test():
            check('state before the picture: ' + what, False)
            S['pics'].clear()
        else:
            log('state ok: ' + what)
    S['pics'].append(('do', look, None, 0))


def map_plan(world):
    A, do = S['a'], lambda f, wait: S['pics'].append(('do', f, None, wait))
    s, deg = [A['WAR_Silo_%d' % i] for i in (1, 2, 3, 4)], TURN['VAULT']
    dump, junction = A['WAR_Dump'], A['WAR_Junction']
    whole = lambda t: lambda: state(t) == 0 and vis(t, 'WholeMesh') and not vis(t, 'WreckMesh')
    dying = lambda t: lambda: state(t) == 1
    wreck = lambda t: lambda: state(t) == 1 and vis(t, 'WreckMesh') and not vis(t, 'WholeMesh')
    silos = lambda *want: lambda: [state(x) for x in s] == list(want)
    for name, t, at, pics in (('dump', dump, DUMP, ('11', '12', '13')), ('junction', junction, JUNC, ('17', '18a', '18'))):
        near = lambda label, wait: game(label, at, 3400, 48, (0 if t is dump else 30) + TURN['DUMP' if t is dump else 'JUNC'], 300, wait)
        expect(name + ' whole', whole(t))
        player('%s_%s_whole' % (pics[0], name), at)
        near('%s_%s_whole_near' % (pics[0], name), 1)
        expect(name + ' whole', whole(t))
        do(lambda t=t: setst(t, 1, False), 0.1)
        expect(name + ' blows up', dying(t))
        for k in range(4 if t is dump else 2):
            near('%s_%s_blast_%d' % (pics[1], name, k), 0.05)
        do(lambda: None, 9)
        expect(name + ' wreck', wreck(t))
        player('%s_%s_wreck' % (pics[2], name), at, 0.5)
    do(lambda: (setst(s[0], 2, True), setst(s[2], 1, True)), 7)
    do(lambda: setst(s[1], 2, False), 4.5)
    expect('two burnt, one burning', silos(2, 2, 1, 0))
    game('P2_cloud_usual', VAULT, 3000, 58, -90, 0, 0.3)
    game('M02_cloud_widest', VAULT, 5200, 58, -90, 0, 0.3)
    do(lambda: None, 10)
    game('P2_after_cloud_usual', VAULT, 3000, 58, -90, 0, 0.5)
    game('M02_after_cloud_widest', VAULT, 5200, 58, -90, 0, 0.5)
    game('08_silo1_burnt_close', turned(VAULT, 720, 1000, deg), 3000, 45, -70 + deg, 300, 0.5)
    expect('two burnt, one burning', silos(2, 2, 1, 0))


def pictures(world, el):
    if S.get('wait', 0) > el:
        return
    if S.get('pending'):
        name = S.pop('pending')
        S['mark'], S['wait'] = S['t'], 1.2
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, PICS + name + '.png', camera=S['cam'])
        return
    if not S['pics']:
        go('end')
        return
    name, eye, look, wait = S['pics'].pop(0)
    S['mark'], S['wait'] = S['t'], wait
    if name == 'do':
        eye()
        return
    c = S['cam']
    c.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_actor_location(eye, False, True)
    c.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    GS.get_player_controller(world, 0).set_view_target_with_blend(c, 0.0)
    S['pending'] = name
    log('picture %s, fires on silos 1-4: %s' % (name, [S['a']['WAR_Silo_%d' % i].get_num_loops() for i in (1, 2, 3, 4)]))


# ------------------------------------------------------------------ run
def A_CLASS():
    return unreal.load_class(None, HOME + 'BP_WAR_Silo.BP_WAR_Silo_C')


def step():
    p, el = S['phase'], S['t'] - S['mark']
    world = ues().get_game_world()
    if p == 'load' and S['t'] > 15 and MAP:
        if el > S.get('again', 0):
            S['again'] = el + 5
            if open_copy():
                go('dress')
    elif p == 'dress' and el > 10:
        dress_map()
        go('nav')
    elif p == 'load' and S['t'] > 15:
        place()
        unreal.SystemLibrary.execute_console_command(ues().get_editor_world(), 'RebuildNavigation')
        go('nav')
    elif p == 'nav' and el > 20:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        go('pie')
    elif p == 'pie':
        if world is not None and el > 14:
            GS.set_game_paused(world, False)
            collect(world)
            if not LOGIC:
                cdo = unreal.get_default_object(A_CLASS())
                log('fires used: %s' % sorted({str(f.get_editor_property('system').get_name()) for k in ('fire_loops', 'smoulder_loops') for f in cdo.get_editor_property(k)}))
                for c in ('scalability 3', 'ShowFlag.PostProcessMaterial 0', 'r.Streaming.FullyLoadUsedTextures 1', 'DisableAllScreenMessages'):
                    unreal.SystemLibrary.execute_console_command(world, c)
                (map_plan if MAP else pics_plan)(world)
                S['wait'] = 40 if MAP else 12
            go('logic' if LOGIC else 'pictures')
        elif el > 240:
            check('PIE starts', False)
            go('end')
    elif p == 'logic':
        k = S['step']
        try:
            logic(world, el)
        except Exception as e:  # noqa: BLE001 - one broken step must not hide the others
            check('script error in step %d' % k, False, repr(e))
            S['step'], S['mark'] = k + 1, S['t']
            if k >= 7:
                go('end')
    elif p == 'pictures':
        pictures(world, el)
    elif p == 'end' and el > 3:
        bad = [r for r in S['results'] if not r[1]]
        log('RESULT %d checks, %d failed %s' % (len(S['results']), len(bad), [b[0] for b in bad]))
        json.dump(S['results'], open(OUT + ('test_result.json' if LOGIC else 'map_result.json' if MAP else 'pics_result.json'), 'w'), indent=1)
        S['phase'] = 'done'
        unreal.SystemLibrary.quit_editor()


def tick(delta):
    S['t'] += min(delta, 0.5)
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        step()
    except Exception as e:  # noqa: BLE001
        import traceback
        log('ERROR %s %s' % (S['phase'], traceback.format_exc().replace('\n', ' | ')))
        check('script error in ' + S['phase'], False, e)
        go('end')
    finally:
        S['busy'] = False


unreal.register_slate_post_tick_callback(tick)
