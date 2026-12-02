"""Ger_Berlin map part of the 2026-11-30 alarm rework (BerlinMissionScripting.md section 17). Runs inside my own editor
with Ger_Berlin open; send it with run_alarm_map.py <port> <step> (the file text plus a run_step call).

Steps:
  inspect     read-only: zones, the Reichstag megaphone's owner, pad ground, mesh sizes
  zones       delete the four DZ_* detection-zone markers (player units no longer raise the alarm)
  alarm       place the alarm megaphone RT_Alarm_Megaphone (Rus_Bxp_Megaphone, tag BerlinReichstagAlarm) at the
              forecourt rally point
  waves       place the RT_AttackWaves attack-wave spawner at the Reichstag factory exit
  flatten     level the landscape under each pad square to its median height (cosine blend round it)
  airpad      place the four AIRPAD_Pad_* landing pads and the AirPatrol_South base actor (pads + patrol points)
  plate       StayUndetected map instance: plate "Prevent alarm"
  points      re-apply the route points above to the placed spawner and air patrol base (keeps everything else)
  blockers    NAVFIX_* nav blocker boxes over solid props that collide but never cut the navmesh (cars, tank wrecks,
              cover logs, sandbag corners, crate/barrel stacks, the bus, power boxes): units pathed into them and
              jammed (PIE 2026-11-30). Dead trees and hedgehogs stay passable: tanks knock them down.
  pads_low    re-seat the AIRPAD_Pad_* slabs with their top 2 cm above the levelled ground: an air-landed T-34 set down
              at ground height ended up inside the 19 cm slab and never moved (PIE 2026-11-30)
  stragglers  90 s MaxStragglerWaitSeconds on the placed attack/patrol spawners' attack settings and on
              DA_Berlin_ResponseForce: a soldier stranded in a ruin no longer holds a whole wave
  save        RebuildNavigation, then save the map package only (size check against the backup)
"""
import math
import os
import struct

import unreal

MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'
DATA = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/'
MEGAPHONE_BP = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Rus_Bxp_Megaphone'
PAD_MESH = '/Game/RTS_Survival/Blueprints/Environment/IntroMission/LandingField/SM_LandingPad_Soviet'
PAD_MI = '/Game/RTS_Survival/Blueprints/Environment/IntroMission/LandingField/MI_LandingPad_Soviet_%d'
ALARM_TAG = 'BerlinReichstagAlarm'
# Forecourt rally point of the fallback watch (runners vanish there); the megaphone stands 7 m east of it.
RALLY = (2600.0, -15994.0)
ALARM_SPOT = (3300.0, -15400.0)
FACTORY_EXIT = (6412.0, -15995.0)
# Four clear, flat 24 m squares on the south edge (occupancy + slope scan 2026-11-30, the owner's screenshot area).
PADS = [(-23400.0, 18400.0), (-21200.0, 19200.0), (-18600.0, 16000.0), (-17000.0, 14400.0)]
# Patrol loop of the air-landed patrols (world); projected onto the navmesh when placed.
# find_open_points.py moved the first two off a rubble island / a ruin edge (2026-11-30).
AIR_PATROL_POINTS = [(-16043.0, 24628.0), (-11470.0, 14909.0), (-15500.0, 6500.0), (-21500.0, 9500.0)]
# The waves leave the Reichstag eastwards along the forecourt; FEnemyAttackRoute takes them on to the HQ.
# PIE 2026-11-30: waves spawned in the hall/forecourt either squeezed through the Brandenburg Gate ruin (exit
# (2800, -9500)) or, with an exit at (9000, -12800), drove through the ruin's inner courtyards; both jammed for minutes.
# They now appear on the open ground just east of the ruin's east facade (find_wave_exit.py / east_spawns: every point
# 15 m clear for every unit size, full legs on to the HQ) and leave north-east from there.
WAVE_ORIGIN = (6000.0, -7700.0)
WAVE_SPAWNS = [(5000.0, -8500.0), (6500.0, -8500.0), (5500.0, -7000.0), (6500.0, -7000.0)]
WAVE_EXIT = (6000.0, -5000.0)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def all_actors():
    return unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor)


def by_label(label):
    return [a for a in all_actors() if a.get_actor_label() == label]


def ground(x, y):
    hits = unreal.SystemLibrary.line_trace_multi(world(), unreal.Vector(x, y, 8000), unreal.Vector(x, y, -8000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    for hit in hits or []:
        t = hit.to_tuple()
        if t[9] and 'Landscape' in t[9].get_class().get_name():
            return t[4].z
    return 0.0


def project(x, y):
    nav = unreal.NavigationSystemV1.get_navigation_system(world())
    point = unreal.NavigationSystemV1.project_point_to_navigation(world(), unreal.Vector(x, y, ground(x, y)), None,
                                                                    None, unreal.Vector(1500, 1500, 1000))
    return point if point is not None else unreal.Vector(x, y, ground(x, y))


def remove_label(label):
    for a in by_label(label):
        actors_sub().destroy_actor(a)


def placement_unit(kind, subtype):
    unit = unreal.EnemyPlacementUnit()
    if kind == 'vehicle':
        unit.set_editor_property('kind', unreal.EnemyPlacementUnitKind.VEHICLE)
        unit.set_editor_property('vehicle_subtype', getattr(unreal.TankSubtype, subtype))
    else:
        unit.set_editor_property('kind', unreal.EnemyPlacementUnitKind.SQUAD)
        unit.set_editor_property('squad_subtype', getattr(unreal.SquadSubtype, subtype))
    return unit


def wave_entry(kind, subtype, count):
    entry = unreal.EnemyWaveSpawnerUnitEntry()
    entry.set_editor_property('unit_options', [placement_unit(kind, subtype)])
    entry.set_editor_property('count', count)
    return entry


# ------------------------------------------------------------------------------------------------------------------
def step_inspect():
    for a in all_actors():
        lab = a.get_actor_label()
        if lab.startswith(('DZ_', 'RT_Base_Rus_Bxp_Megaphone', 'RT_Base_Rus_Building_Factory', 'RT_Alarm', 'RT_Attack',
                           'AIRPAD_', 'AirPatrol_')):
            print(lab, a.get_class().get_name(), a.get_actor_location(), list(a.tags))
            for comp in a.get_components_by_class(unreal.ActorComponent):
                if comp.get_class().get_name() == 'RTSComponent':
                    for prop in ('owning_player', 'OwningPlayer'):
                        try:
                            print('   RTSComponent', prop, comp.get_editor_property(prop))
                            break
                        except Exception:
                            pass
    mesh = unreal.load_asset(PAD_MESH)
    bb = mesh.get_bounding_box()
    print('pad mesh bounds', bb.min, bb.max)
    for x, y in PADS:
        zs = [ground(x + dx, y + dy) for dx in range(-1100, 1101, 275) for dy in range(-1100, 1101, 275)]
        print('pad ground', (x, y), 'min %.0f max %.0f' % (min(zs), max(zs)))


def step_zones():
    removed = 0
    for a in all_actors():
        if a.get_class().get_name() == 'BP_BerlinDetectionZone_C':
            print('delete', a.get_actor_label())
            actors_sub().destroy_actor(a)
            removed += 1
    print('zones removed', removed)


def step_alarm():
    remove_label('RT_Alarm_Megaphone')
    cls = unreal.load_class(None, MEGAPHONE_BP + '.Rus_Bxp_Megaphone_C')
    x, y = ALARM_SPOT
    z = ground(x, y)
    # Faces the forecourt (west, -X), like the propaganda megaphone across the yard.
    actor = actors_sub().spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0, 180, 0))
    actor.set_actor_label('RT_Alarm_Megaphone')
    actor.set_folder_path('Mission/ReichstagBase')
    actor.tags = [unreal.Name(ALARM_TAG), unreal.Name('BerlinReichstagBase')]
    # Soviet-owned like the rest of the base (the propaganda megaphone's RTSComponent says 2), so the player can
    # shoot it.
    for comp in actor.get_components_by_class(unreal.ActorComponent):
        if comp.get_class().get_name() == 'RTSComponent':
            comp.set_editor_property('owning_player', 2)
            print('owner', comp.get_editor_property('owning_player'))
    print('alarm megaphone at', actor.get_actor_location(), list(actor.tags))


def step_waves():
    remove_label('RT_AttackWaves')
    factory = [a for a in all_actors() if a.get_actor_label() == 'RT_Base_Rus_Building_Factory_1']
    if not factory:
        raise RuntimeError('no RT_Base_Rus_Building_Factory_1')
    origin = unreal.Vector(WAVE_ORIGIN[0], WAVE_ORIGIN[1], ground(*WAVE_ORIGIN))
    spawner = actors_sub().spawn_actor_from_class(unreal.EnemyWaveSpawner, origin, unreal.Rotator(0, 0, 0))
    spawner.set_actor_label('RT_AttackWaves')
    spawner.set_folder_path('Mission/ReichstagBase')
    spawner.set_editor_property('spawner_id', 'RT_AttackWaves')
    spawner.set_editor_property('behaviour', unreal.EnemyWaveSpawnerBehaviour.ATTACK_WAVE)
    spawner.set_editor_property('spawn_points', [project(x, y) - origin for x, y in WAVE_SPAWNS])
    spawner.set_editor_property('waypoints', [project(*WAVE_EXIT) - origin])
    # Preview only (Normal list): DA_Berlin_ReichstagWaves replaces the units when Arrival starts the waves.
    units = unreal.EnemyWaveSpawnerUnits()
    units.set_editor_property('base_units', [wave_entry('squad', 'SQUAD_RUS_OKHOTNIK', 3),
                                             wave_entry('squad', 'SQUAD_RUS_HAZMAT_BAZOOKA', 2),
                                             wave_entry('vehicle', 'TANK_T34_76', 3),
                                             wave_entry('vehicle', 'TANK_SU_76', 2)])
    spawner.set_editor_property('units', units)
    timing = spawner.get_editor_property('timing')
    timing.set_editor_property('start_on_begin_play', False)
    timing.set_editor_property('first_wave_delay', 120.0)
    timing.set_editor_property('repeat', unreal.EnemyWaveSpawnerRepeat.INFINITE)
    timing.set_editor_property('wave_interval', 120.0)
    timing.set_editor_property('interval_variance_fraction', 0.1)
    timing.set_editor_property('adds_own_wave_supply', True)
    spawner.set_editor_property('timing', timing)
    ownership = spawner.get_editor_property('ownership')
    ownership.set_editor_property('wave_type', unreal.EnemyWaveType.WAVE_OWNING_BUILDING)
    ownership.set_editor_property('owning_building', factory[0])
    spawner.set_editor_property('ownership', ownership)
    attack = spawner.get_editor_property('attack_settings')
    attack.set_editor_property('end_at_player_hq', True)
    attack.set_editor_property('infantry_flees_when_vehicles_lost', True)
    formation = attack.get_editor_property('formation')
    formation.set_editor_property('max_formation_width', 3)
    attack.set_editor_property('formation', formation)
    spawner.set_editor_property('attack_settings', attack)
    minimap = spawner.get_editor_property('minimap')
    minimap.set_editor_property('show_on_minimap', True)
    spawner.set_editor_property('minimap', minimap)
    print('RT_AttackWaves', spawner.get_actor_location())


PAD_HALF = 1050.0      # SM_LandingPad_Soviet is 21 m square, 19 cm thick
FLAT_PAD = 250.0       # levelled margin round each pad
FLAT_BLEND = 600.0     # cosine blend back to the old ground
FLAT_OUT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinAlarm/flatten/'


def pad_yaw(x, y):
    centre = (sum(p[0] for p in PADS) / len(PADS), sum(p[1] for p in PADS) / len(PADS))
    return math.degrees(math.atan2(centre[1] - y, centre[0] - x))


def landscape_actor():
    return [a for a in all_actors() if a.get_class().get_name() == 'Landscape'][0]


def pad_ground_samples(x, y):
    return [ground(x + dx, y + dy) for dx in range(-1100, 1101, 220) for dy in range(-1100, 1101, 220)]


def flatten_pad(index, x, y):
    land = landscape_actor()
    info = [int(v) for v in unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land).split()]
    gx0, gy0, gx1, gy1 = info[:4]
    ltf = land.get_actor_transform()
    inv = ltf.inverse()
    scale = ltf.scale3d
    zs = sorted(pad_ground_samples(x, y))
    target_z = zs[len(zs) // 2]
    yaw = math.radians(pad_yaw(x, y))
    cos_yaw, sin_yaw = math.cos(yaw), math.sin(yaw)
    reach = (PAD_HALF + FLAT_PAD) * 1.42 + FLAT_BLEND
    lo = inv.transform_location(unreal.Vector(x - reach, y - reach, 0))
    hi = inv.transform_location(unreal.Vector(x + reach, y + reach, 0))
    i0 = max(gx0, int(math.floor(min(lo.x, hi.x)) - 1))
    i1 = min(gx1, int(math.ceil(max(lo.x, hi.x)) + 1))
    j0 = max(gy0, int(math.floor(min(lo.y, hi.y)) - 1))
    j1 = min(gy1, int(math.ceil(max(lo.y, hi.y)) + 1))
    os.makedirs(FLAT_OUT, exist_ok=True)
    hfile = FLAT_OUT + 'AIRPAD_Pad_%d_height.r16' % (index + 1)
    if not unreal.RTSShortsLandscapeLibrary.export_landscape_region(land, i0, j0, i1, j1, hfile, [], []):
        print('flatten pad', index + 1, 'export failed')
        return
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    heights = list(struct.unpack('<%dH' % (nx * ny), open(hfile, 'rb').read()))
    open(hfile.replace('.r16', '_before.r16'), 'wb').write(struct.pack('<%dH' % (nx * ny), *heights))
    target_h = int(round((target_z - ltf.translation.z) * 128.0 / scale.z + 32768))
    inner = PAD_HALF + FLAT_PAD
    changed = 0
    for j in range(ny):
        for i in range(nx):
            wp = ltf.transform_location(unreal.Vector(i0 + i, j0 + j, 0))
            # pad-local axes (the pad is turned to face the field's centre)
            dxw, dyw = wp.x - x, wp.y - y
            u = dxw * cos_yaw + dyw * sin_yaw
            v = -dxw * sin_yaw + dyw * cos_yaw
            dist = math.hypot(max(abs(u) - inner, 0.0), max(abs(v) - inner, 0.0))
            if dist >= FLAT_BLEND:
                continue
            t = 1.0 if dist <= 0 else 0.5 * (1 + math.cos(math.pi * dist / FLAT_BLEND))
            idx = j * nx + i
            new = int(round(heights[idx] + (target_h - heights[idx]) * t))
            if new != heights[idx]:
                heights[idx] = new
                changed += 1
    open(hfile, 'wb').write(struct.pack('<%dH' % (nx * ny), *heights))
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(land, i0, j0, i1, j1, hfile, [], [])
    after = pad_ground_samples(x, y)
    print('flatten pad %d: z %.0f (was %.0f..%.0f) %d vertices, import %s, now %.0f..%.0f' % (
        index + 1, target_z, zs[0], zs[-1], changed, ok, min(after), max(after)))


def step_flatten():
    for index, (x, y) in enumerate(PADS):
        flatten_pad(index, x, y)


def step_airpad():
    for a in all_actors():
        if a.get_actor_label().startswith(('AIRPAD_Pad_', 'AirPatrol_South')):
            actors_sub().destroy_actor(a)
    mesh = unreal.load_asset(PAD_MESH)
    bb = mesh.get_bounding_box()
    centre = (sum(p[0] for p in PADS) / len(PADS), sum(p[1] for p in PADS) / len(PADS))
    for index, (x, y) in enumerate(PADS):
        zs = pad_ground_samples(x, y)
        # The levelled ground (step flatten) varies a few cm; the 19 cm slab sits 3 cm into the lowest point.
        z = min(zs) - bb.min.z - 3.0
        yaw = pad_yaw(x, y)
        pad = actors_sub().spawn_actor_from_object(mesh, unreal.Vector(x, y, z), unreal.Rotator(0, yaw, 0))
        pad.set_actor_label('AIRPAD_Pad_%d' % (index + 1))
        # Visual slab only: no collision, so air-landed tanks sit on the ground (step pads_low seats it flush).
        pad.static_mesh_component.set_collision_profile_name('NoCollision')
        pad.static_mesh_component.set_editor_property('can_ever_affect_navigation', False)
        pad.set_folder_path('Mission/AirPatrolBase')
        mi = unreal.load_asset(PAD_MI % (index + 1))
        comp = pad.static_mesh_component
        if mi:
            for slot, material in enumerate(comp.get_materials()):
                name = material.get_name() if material else ''
                if 'LandingPad' in name and 'Glass' not in name and 'Lamp' not in name:
                    comp.set_material(slot, mi)
        print('pad', index + 1, pad.get_actor_location(), 'ground %.0f..%.0f' % (min(zs), max(zs)))
    origin = unreal.Vector(centre[0], centre[1], ground(*centre))
    base = actors_sub().spawn_actor_from_class(unreal.EnemyAirPatrolBase, origin, unreal.Rotator(0, 0, 0))
    base.set_actor_label('AirPatrol_South')
    base.set_folder_path('Mission/AirPatrolBase')
    base.set_editor_property('air_patrol_id', 'AirPatrol_South')
    base.set_editor_property('patrol_data', unreal.load_asset(DATA + 'DA_Berlin_AirPatrols'))
    base.set_editor_property('landing_points',
                             [unreal.Vector(x, y, ground(x, y)) - origin for x, y in PADS])
    base.set_editor_property('patrol_points', [project(x, y) - origin for x, y in AIR_PATROL_POINTS])
    print('AirPatrol_South', base.get_actor_location())


def step_plate():
    manager = [a for a in all_actors() if a.get_class().get_name() == 'BP_MissionManager_C'][0]
    missions = manager.get_editor_property('missions')
    stage = missions[4]
    assert stage.get_class().get_name() == 'Mission_Berlin_StayUndetected_C', stage.get_class().get_name()
    state = stage.get_editor_property('mission_widget_state')
    state.set_editor_property('mission_title', unreal.Text('Prevent alarm'))
    state.set_editor_property('mission_description',
                              unreal.Text('Prevent any Soviet unit from reaching the alarm at the Reichstag base.'))
    stage.set_editor_property('mission_widget_state', state)
    print('plate', stage.get_editor_property('mission_widget_state'))


def step_points():
    waves = by_label('RT_AttackWaves')[0]
    waves.set_actor_location(unreal.Vector(WAVE_ORIGIN[0], WAVE_ORIGIN[1], ground(*WAVE_ORIGIN)), False, False)
    origin = waves.get_actor_location()
    waves.set_editor_property('spawn_points', [project(x, y) - origin for x, y in WAVE_SPAWNS])
    waves.set_editor_property('waypoints', [project(*WAVE_EXIT) - origin])
    base = by_label('AirPatrol_South')[0]
    origin = base.get_actor_location()
    base.set_editor_property('patrol_points', [project(x, y) - origin for x, y in AIR_PATROL_POINTS])
    print('points applied')


NAVFIX_PREFIXES = ('BP_Cover_OldCar_', 'BP_Civilian_Dest_Bus', 'BP_Env_Destroyed', 'BP_Cover_DeadTreeLog_',
                   'BP_Cover_RusSandbags_Cornered', 'BP_Airport_Dest_CrateStack', 'BP_Airport_Dest_BarrelStack',
                   'BP_Dest_PostApo_')
NAVFIX_BP = '/Game/RTS_Survival/Blueprints/Nav/BlockingActors/BP_NavBlocker_Volume.BP_NavBlocker_Volume_C'
NAVFIX_PAD = 40.0          # cm round the prop's collision box
NAVFIX_BOX = 32.0          # the blocker's box extent at scale 1


def solid_box(actor):
    """The prop's colliding mesh as (centre, half extent, yaw), or None."""
    best = None
    for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
        if 'NO_COLLISION' in str(comp.get_collision_enabled()) or 'QUERY_ONLY' in str(comp.get_collision_enabled()):
            continue
        mesh = comp.static_mesh
        if mesh is None:
            continue
        bb = mesh.get_bounding_box()
        tf = comp.get_world_transform()
        scale = tf.scale3d
        ext = unreal.Vector((bb.max.x - bb.min.x) / 2 * abs(scale.x), (bb.max.y - bb.min.y) / 2 * abs(scale.y),
                            (bb.max.z - bb.min.z) / 2 * abs(scale.z))
        centre = tf.transform_location(unreal.Vector((bb.max.x + bb.min.x) / 2, (bb.max.y + bb.min.y) / 2,
                                                     (bb.max.z + bb.min.z) / 2))
        if best is None or ext.x * ext.y > best[1].x * best[1].y:
            best = (centre, ext, tf.rotation.rotator().yaw)
    return best


def step_blockers():
    for a in all_actors():
        if a.get_actor_label().startswith('NAVFIX_'):
            actors_sub().destroy_actor(a)
    cls = unreal.load_class(None, NAVFIX_BP)
    placed, skipped = 0, 0
    for a in all_actors():
        cn = a.get_class().get_name()
        if not cn.startswith(NAVFIX_PREFIXES):
            continue
        prims = [c for c in a.get_components_by_class(unreal.PrimitiveComponent)
                 if 'Billboard' not in c.get_class().get_name()]
        if any(c.get_editor_property('can_ever_affect_navigation') for c in prims):
            skipped += 1
            continue
        # Props with their own nav modifier (URTSNavCollision: wrecks and fences block infantry and light tanks
        # but let medium and heavy tanks crush through) keep that design.
        if a.get_components_by_class(unreal.NavModifierComponent):
            skipped += 1
            continue
        box = solid_box(a)
        if box is None:
            skipped += 1
            continue
        centre, ext, yaw = box
        blocker = actors_sub().spawn_actor_from_class(cls, centre, unreal.Rotator(0, yaw, 0))
        blocker.set_actor_scale3d(unreal.Vector((ext.x + NAVFIX_PAD) / NAVFIX_BOX, (ext.y + NAVFIX_PAD) / NAVFIX_BOX,
                                                max(ext.z, 100.0) / NAVFIX_BOX))
        blocker.set_actor_label('NAVFIX_' + a.get_actor_label())
        blocker.set_folder_path('Mission/NavFixes')
        placed += 1
    print('nav blockers placed %d, props skipped %d' % (placed, skipped))


def step_pads_low():
    mesh = unreal.load_asset(PAD_MESH)
    bb = mesh.get_bounding_box()
    for a in all_actors():
        if not a.get_actor_label().startswith('AIRPAD_Pad_'):
            continue
        p = a.get_actor_location()
        zs = pad_ground_samples(p.x, p.y)
        z = max(zs) + 2.0 - bb.max.z
        a.set_actor_location(unreal.Vector(p.x, p.y, z), False, False)
        print('%s top at %.0f (ground %.0f..%.0f)' % (a.get_actor_label(), z + bb.max.z, min(zs), max(zs)))


STRAGGLER_WAIT_SECONDS = 90.0


def step_stragglers():
    for a in all_actors():
        if a.get_class().get_name() != 'EnemyWaveSpawner':
            continue
        attack = a.get_editor_property('attack_settings')
        support = attack.get_editor_property('combat_support')
        support.set_editor_property('max_straggler_wait_seconds', STRAGGLER_WAIT_SECONDS)
        attack.set_editor_property('combat_support', support)
        a.set_editor_property('attack_settings', attack)
        print(a.get_actor_label(), 'straggler wait', STRAGGLER_WAIT_SECONDS)
    da = unreal.load_asset(DATA + 'DA_Berlin_ResponseForce')
    settings = da.get_editor_property('attack_move_settings')
    settings.set_editor_property('max_straggler_wait_seconds', STRAGGLER_WAIT_SECONDS)
    da.set_editor_property('attack_move_settings', settings)
    print('DA_Berlin_ResponseForce saved', unreal.EditorAssetLibrary.save_loaded_asset(da, False))
    for name in ('DA_Berlin_ReichstagTraining', 'DA_Berlin_AirPatrols'):
        asset = unreal.load_asset(DATA + name)
        print(name, asset.get_editor_property('attack_settings').get_editor_property('max_straggler_wait_seconds'))


def step_save():
    unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')
    navs = unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.RecastNavMesh)
    print('navmeshes', [n.get_actor_label() for n in navs])
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([unreal.find_package(MAP)], True)
    print('saved', ok)


def run_step(name):
    {'inspect': step_inspect, 'zones': step_zones, 'alarm': step_alarm, 'waves': step_waves, 'flatten': step_flatten,
     'airpad': step_airpad,
     'plate': step_plate, 'points': step_points, 'blockers': step_blockers, 'pads_low': step_pads_low,
     'stragglers': step_stragglers, 'save': step_save}[name]()
