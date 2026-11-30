"""Long-range weapon audio demo, step 5 (WRITES Content): UT_SoundRange test map.

Run in a throwaway FULL editor (landscape map save), from PowerShell:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -ExecutePythonScript=<this> -unattended -nosplash
      -DisablePlugins=Fab -NoLiveCoding
Copies RTS_ToCopySmall -> UT_SoundRange, strips its test units/pits, then places (positions from the landscape bounds):
  * ring of 6 BP_SoundRangeEmitter stations, 110 m around the camera start (Kar98 x3, MP40 x2, tank MG, Pz II 20 mm,
    T-34/76, Tiger 88): from the start every station is ~110 m away = "zoomed out / off-screen" sound; pan onto one
    to hear it close while the others stay distant
  * "Battle" cluster ~270 m away (one emitter per weapon) = an off-screen fight
  * real units: Tiger E, Pz II F, Jager squad (Kar98), LMG squad (MP40) and 2 enemy T-34/76 ~130 m apart, idle until
    ordered (they use the repointed weapon BPs, so this is the real game path)
Report: Saved/LongRangeAudio/map.json
"""
import json
import math

import unreal

SRC_MAP = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall'
MAP = '/Game/RTS_Survival/Maps/UnitTests/UT_SoundRange'
EMITTER = '/Game/RTS_Survival/Maps/UnitTests/UT_SoundRange_Helpers/BP_SoundRangeEmitter.BP_SoundRangeEmitter_C'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/map.json'
LR = '/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/'
WS = '/Game/RTS_Survival/Sounds/WeaponSounds/'
ST = '/Game/RTS_Survival/Sounds/Settings/'
BPV = '/Game/RTS_Survival/Blueprints/'
report = {'steps': [], 'errors': [], 'placed': []}


def log(msg):
    report['steps'].append(msg)
    unreal.log_warning('LR_MAP ' + msg)


def ref(path):
    return unreal.load_asset(path)


# weapon: new cue, new att, old cue, old att, concurrency, shots, interval, pause, label
WEAPONS = {
    'Kar98': (LR + 'S_LR_Kar98', LR + 'Att_LR_SmallArms_Launch', WS + 'SmallArms/Rifles/German/Kar/S_FireWeapon_Kar',
              ST + 'SmallArms/Att_SmallArms_Launch', ST + 'SmallArms/SC_SmallArms_Launch', 1, 0.1, 2.6),
    'MP40': (LR + 'S_LR_MP40', LR + 'Att_LR_SmallArms_Launch', WS + 'SmallArms/Rifles/German/MP40/S_FireWeapon_MP40_Single',
             ST + 'SmallArms/Att_SmallArms_Launch', ST + 'SmallArms/SC_SmallArms_Launch', 6, 0.11, 3.0),
    'TankMG': (LR + 'S_LR_TankMG', LR + 'Att_LR_SmallArms_Launch',
               BPV + 'Turrets/German/Light/PumaTurrets/50mmPuma/VFX/S_FireWeapon_PumaMG',
               ST + 'SmallArms/Att_SmallArms_Launch', ST + 'SmallArms/SC_SmallArms_Launch', 12, 0.065, 3.5),
    'PzII20mm': (LR + 'S_LR_PzII_20mm', LR + 'Att_LR_SmallCaliber_Launch', WS + 'SmallCaliber/20MMAuto/S_FireWeapon_20MM_Auto',
                 ST + 'SmallCaliber/Att_SmallCaliber_Launch', ST + 'SmallCaliber/SC_SmallCaliber_Launch', 5, 0.24, 4.0),
    'T34': (LR + 'S_LR_T34_76', LR + 'Att_LR_MediumCaliber_Launch',
            WS + 'MediumCaliber/76MM_Medium_General/S_FireWeapon_MediumGeneral',
            ST + 'MediumCaliber/Att_MediumCaliber_Launch', ST + 'MediumCaliber/SC_MediumCaliber_Launch', 1, 0.1, 6.5),
    'Tiger88': (LR + 'S_LR_Tiger88', LR + 'Att_LR_HeavyCaliber_Launch', WS + 'HeavyCaliber/Flak88/S_FireWeapon_Flak88',
                ST + 'HeavyCaliber/Att_HeavyCaliber_Launch', ST + 'HeavyCaliber/SC_HeavyCaliber_Launch', 1, 0.1, 7.5),
}
RING = [('Kar98', 3, 'KAR 98 (3 rifles)'), ('MP40', 2, 'MP 40 (2)'), ('TankMG', 1, 'TANK MG'),
        ('PzII20mm', 1, 'PZ II 20 MM'), ('T34', 1, 'T-34/76'), ('Tiger88', 1, 'TIGER 88')]
DELETE_KEYS = ('Squad', 'BXP', 'EmbTurret', 'WeaponPickup', 'Aircraft', 'Resource_', 'Cover_', 'StandAlone')


def ground(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return 150.0
    t = hit.to_tuple()
    # HitResult tuple: (blocking_hit, initial_overlap, time, distance, location, impact_point, ...)
    return float(t[4].z) if t[0] else 150.0


def place_emitter(world, weapon, x, y, label, delay, name_override=None, announce=False):
    new, new_att, old, old_att, conc, shots, interval, pause = WEAPONS[weapon]
    z = ground(world, x, y)
    cls = unreal.load_class(None, EMITTER)
    a = unreal.EditorLevelLibrary.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0))
    a.set_actor_label('SoundRange_%s' % label.replace(' ', '_').replace('(', '').replace(')', ''))
    for key, value in (('WeaponName', name_override or weapon), ('NewSound', ref(new)), ('NewAttenuation', ref(new_att)),
                       ('OldSound', ref(old)), ('OldAttenuation', ref(old_att)), ('Concurrency', ref(conc)),
                       ('ShotsPerBurst', shots), ('ShotInterval', interval), ('BurstPause', pause),
                       ('StartDelay', delay), ('bEnabled', True), ('bUseOld', False), ('bAnnounce', announce)):
        a.set_editor_property(key, value)
    for comp in a.get_components_by_class(unreal.TextRenderComponent):
        comp.set_editor_property('text', label)
    a.set_folder_path('SoundRange')
    report['placed'].append(dict(label=a.get_actor_label(), weapon=weapon, x=round(x), y=round(y), z=round(z)))
    return a


def spawn_unit(world, path, x, y, yaw, folder):
    cls = unreal.load_class(None, path + '.' + path.rsplit('/', 1)[1] + '_C')
    if cls is None:
        report['errors'].append('no class ' + path)
        return None
    z = ground(world, x, y)
    a = unreal.EditorLevelLibrary.spawn_actor_from_class(cls, unreal.Vector(x, y, z + 50), unreal.Rotator(0, 0, yaw))
    if a is None:
        report['errors'].append('spawn failed ' + path)
        return None
    a.set_folder_path(folder)
    owner = None
    for comp in a.get_components_by_class(unreal.ActorComponent):
        try:
            owner = comp.get_editor_property('owning_player')
            break
        except Exception:  # noqa: BLE001
            continue
    report['placed'].append(dict(label=a.get_actor_label(), unit=path.rsplit('/', 1)[1], x=round(x), y=round(y),
                                 owner=owner))
    return a


def run():
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(MAP):
            raise RuntimeError('UT_SoundRange already exists; delete it first to rebuild')
        if not unreal.EditorAssetLibrary.duplicate_asset(SRC_MAP, MAP):
            raise RuntimeError('duplicate map failed')
        unreal.EditorLoadingAndSavingUtils.load_map(MAP)
        world = unreal.EditorLevelLibrary.get_editor_world()
        actors = unreal.EditorLevelLibrary.get_all_level_actors()
        land = [a for a in actors if a.get_class().get_name() == 'Landscape']
        if not land:
            raise RuntimeError('no landscape')
        try:
            bake = land[0].get_editor_property('bake_material_position_offset_into_collision')
        except Exception:  # noqa: BLE001
            bake = 'unknown'
        report['landscape_bake_wpo'] = bake
        if bake is True:
            # test-map copy only: WPO baked into collision needs a renderer at save time (crashes -nullrhi saves);
            # the sound range does not need it. RTS_ToCopySmall itself keeps the flag.
            land[0].set_editor_property('bake_material_position_offset_into_collision', False)
            report['landscape_bake_wpo_after'] = land[0].get_editor_property('bake_material_position_offset_into_collision')
            log('turned off bake WPO into collision on the UT_SoundRange copy')
        origin, extent = land[0].get_actor_bounds(False)
        report['landscape'] = dict(origin=[origin.x, origin.y, origin.z], extent=[extent.x, extent.y, extent.z])
        removed = 0
        for a in actors:
            if any(k in a.get_class().get_name() for k in DELETE_KEYS):
                unreal.EditorLevelLibrary.destroy_actor(a)
                removed += 1
        log('removed %d test actors' % removed)
        cx, cy = origin.x - 2000, origin.y - 2000  # just off-centre so the battle corner has room
        span = min(extent.x, extent.y)
        report['center'] = [cx, cy]
        # camera start + player start onto the centre (keep their height above ground)
        for a in unreal.EditorLevelLibrary.get_all_level_actors():
            cname = a.get_class().get_name()
            if cname in ('PlayerStart', 'RTS_PLayerStart_C'):
                loc = a.get_actor_location()
                gz = ground(world, loc.x, loc.y)
                nz = ground(world, cx, cy)
                off = unreal.Vector(0, -3000, 0) if cname == 'RTS_PLayerStart_C' else unreal.Vector(0, 0, 0)
                a.set_actor_location(unreal.Vector(cx + off.x, cy + off.y, nz + (loc.z - gz)), False, False)
                log('moved %s to centre' % a.get_actor_label())
        # ring of stations
        radius = 11000.0
        for i, (weapon, count, label) in enumerate(RING):
            ang = math.radians(90 + i * 60)
            sx, sy = cx + radius * math.cos(ang), cy + radius * math.sin(ang)
            for k in range(count):
                dx = (k - (count - 1) / 2.0) * 600.0
                place_emitter(world, weapon, sx + dx, sy, label if k == 0 else label + ' %d' % (k + 1),
                              0.4 + i * 0.7 + k * 0.9, announce=(i == 0 and k == 0))
        # distant battle cluster
        bd = min(19000.0, span * 0.75)
        bx, by = cx + bd, cy + bd
        for j, weapon in enumerate(['Kar98', 'Kar98', 'MP40', 'TankMG', 'PzII20mm', 'T34', 'Tiger88']):
            ang = j * 2 * math.pi / 7
            place_emitter(world, weapon, bx + 1500 * math.cos(ang), by + 1500 * math.sin(ang),
                          'BATTLE %s' % weapon if j else 'DISTANT BATTLE', 1.0 + j * 0.8, name_override='Battle')
        report['battle_distance_m'] = round(math.hypot(bd, bd) / 100)
        # real units (idle until ordered): Germans west of the ring, Soviets 130 m south of them
        gx, gy = cx - 16000, cy - 4000
        spawn_unit(world, BPV + 'GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Ger_Vehicle_TigerE', gx, gy, 270, 'Skirmish')
        spawn_unit(world, BPV + 'GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F', gx + 1500, gy, 270,
                   'Skirmish')
        spawn_unit(world, BPV + 'Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp', gx - 1500, gy + 800, 270,
                   'Skirmish')
        spawn_unit(world, BPV + 'Squads/Ger/Barracks_Infantry/LMGSquad/Squad_Ger_LMG', gx + 3000, gy + 800, 270, 'Skirmish')
        for k in range(2):
            spawn_unit(world, BPV + 'GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476_Soviet',
                       gx + k * 2500, gy - 13000, 90, 'Skirmish')
        for a in unreal.EditorLevelLibrary.get_all_level_actors():
            if a.get_class().get_name() == 'NavMeshBoundsVolume':
                a.set_actor_location(unreal.Vector(origin.x, origin.y, a.get_actor_location().z), False, False)
                log('nav bounds centred on landscape, extent %s' % a.get_actor_bounds(False)[1])
        unreal.SystemLibrary.execute_console_command(world, 'RebuildNavigation')
        saved = unreal.EditorLoadingAndSavingUtils.save_map(world, MAP)
        report['map_saved'] = saved
        log('map saved=%s' % saved)
    except Exception as error:  # noqa: BLE001
        report['errors'].append('exception ' + str(error))
        unreal.log_error('LR_MAP FAIL ' + str(error))
    # retry the Pz II F pin save from lr_build.py (it was locked by another editor)
    try:
        bp = '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZII_Turret/Ger_Turret_PZ_II_F'
        raw = unreal.UECPScriptBridge.dispatch('blueprint', 'get_blueprint_graph', json.dumps(
            dict(blueprint_path=bp, graph_name='EventGraph', search='Make Weapon VFX', detail='full',
                 include_unconnected_pins=True)))
        g = json.loads(raw, strict=False)
        hits = [n['id'] for n in g['nodes'] for p in n['pins'] if p['name'] == 'LaunchSound'
                and ('20MM_Auto' in str(p.get('default')) or 'S_LR_PzII_20mm' in str(p.get('default')))]
        for pin, value in (('LaunchSound', LR + 'S_LR_PzII_20mm.S_LR_PzII_20mm'),
                           ('LaunchAttenuation', LR + 'Att_LR_SmallCaliber_Launch.Att_LR_SmallCaliber_Launch')):
            unreal.UECPScriptBridge.dispatch('blueprint', 'set_pin_default', json.dumps(
                dict(blueprint_path=bp, graph_name='EventGraph', node_id=hits[0], pin_name=pin, value=value)))
        c = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', 'compile_blueprint',
                                                        json.dumps({'blueprint_path': bp})), strict=False)
        report['pz2_compile_errors'] = c.get('error_count')
        report['pz2_saved'] = unreal.EditorAssetLibrary.save_asset(bp, only_if_is_dirty=False)
    except Exception as error:  # noqa: BLE001
        report['pz2_saved'] = 'exception ' + str(error)
    with open(OUT, 'w') as h:
        json.dump(report, h, indent=1, default=str)
    unreal.log_warning('LR_MAP done errors=%d' % len(report['errors']))


run()
