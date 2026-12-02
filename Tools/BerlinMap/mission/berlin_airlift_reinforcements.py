"""2026-12-02 Berlin alarm reinforcements (owner): announcer line + glider heavy tank + AA tanks by cargo plane.

One-shot in a -nullrhi Development editor on Ger_Berlin (needs the DLL with the BaseReinforcements glider fields):
    UnrealEditor.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin -nullrhi -unattended
      -DisablePlugins=Fab,BpGeneratorUltimate "-ExecutePythonScript=<this file>"
Steps (MODE in the env var BERLIN_AIRLIFT_MODE: probe | apply | both, default both):
  probe  traces the glider's 70 m landing run for a few stop offsets / approach sides around the HQ build spot and
         lists what stands on it (the glider has no collision, so it would slide through ruins)
  apply  imports Berlin_Alarm_AirliftReinforcements.wav as a SoundWave (cinematic sound class) and sets
         DA_Berlin_ResponseForce.BaseReinforcements: Strike Division = glider E-50 + 2 Pz III AA (plain class),
         others = glider King Tiger 105 + 3 Flak Luchs; the voice line; saves the SoundWave and the data asset.
Report: Saved/BerlinAirlift/report.json. Quits the editor at the end.
"""
import json
import math
import os

import unreal

OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/BerlinAirlift'
MODE = os.environ.get('BERLIN_AIRLIFT_MODE', 'both')
DA = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_ResponseForce'
LINE_NAME = 'Berlin_Alarm_AirliftReinforcements'
LINE_SRC = ('D:/Blender/BlenderProjects/BlenderTanks/VoiceLines/Announcer/AAAGerMissions/Berlin/'
            + LINE_NAME + '.wav')
LINE_DEST = '/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Berlin'
SCLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_CinematicAndTransmissions'
PZIII_AA = ('/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/'
            'Ger_Vehicle_PanzerIII_AA.Ger_Vehicle_PanzerIII_AA_C')
FLAK_LUCHS = ('/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerII_Luchs/'
              'Ger_Vehicle_PanzerII_Luchs_FlakLuchs.Ger_Vehicle_PanzerII_Luchs_FlakLuchs_C')
HQ = (13900.0, 43300.0)  # HQGliderBuildLocation, where the player's HQ is set down
STRIP = 7000.0
CANDIDATES = [((-1200, 2500), 180), ((-1200, -2500), 180), ((-1200, 2500), 90), ((-1200, -2500), -90),
              ((0, 2500), 90), ((0, -2500), -90), ((-2500, 0), 180), ((2500, 0), 0)]

report = {'mode': MODE}


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def first_hit(w, x, y):
    hits = unreal.SystemLibrary.line_trace_multi(w, unreal.Vector(x, y, 8000), unreal.Vector(x, y, -8000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    ground, block = None, None
    for h in hits:
        t = h.to_tuple()
        actor, loc = t[9], t[4]
        if actor is None:
            continue
        if 'Landscape' in actor.get_class().get_name():
            ground = loc.z if ground is None else max(ground, loc.z)
        elif block is None:
            block = (actor.get_actor_label(), loc.z)
    return ground, block


def probe():
    global HQ
    w = world()
    arrival = unreal.load_asset('/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_ArrivalForce')
    hq_loc = arrival.get_editor_property('hq_location') if arrival else None
    report['arrival_hq'] = [hq_loc.x, hq_loc.y, hq_loc.z] if hq_loc else None
    if hq_loc and (hq_loc.x or hq_loc.y):
        HQ = (hq_loc.x, hq_loc.y)
    report['hq_used'] = list(HQ)
    rows = []
    for (ox, oy), yaw in CANDIDATES:
        sx, sy = HQ[0] + ox, HQ[1] + oy
        fx, fy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        blockers, misses, heights = {}, 0, []
        steps = int(STRIP / 250) + 1
        for i in range(steps):
            d = i * 250.0
            x, y = sx + fx * d, sy + fy * d
            for side in (-250.0, 0.0, 250.0):  # the glider is ~5 m wide
                px, py = x - fy * side, y + fx * side
                ground, block = first_hit(w, px, py)
                if ground is None:
                    misses += 1
                else:
                    heights.append(ground)
                if block and (ground is None or block[1] - ground > 120):
                    blockers.setdefault(block[0], []).append(round(d))
        rows.append({'stop_offset': [ox, oy], 'from_yaw': yaw, 'samples': steps * 3, 'ground_misses': misses,
                     'ground_z_range': [round(min(heights)), round(max(heights))] if heights else None,
                     'blockers': {k: [min(v), max(v), len(v)] for k, v in blockers.items()}})
    report['probe'] = rows


def import_line():
    path = f'{LINE_DEST}/{LINE_NAME}'
    sclass = unreal.load_asset(SCLASS)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', LINE_SRC)
        task.set_editor_property('destination_path', LINE_DEST)
        task.set_editor_property('destination_name', LINE_NAME)
        task.set_editor_property('automated', True)
        task.set_editor_property('save', False)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = unreal.load_asset(path)
    if wave is None:
        report['line_error'] = 'import failed'
        return None
    wave.set_editor_property('sound_class_object', sclass)
    report['line'] = {'saved': bool(unreal.EditorAssetLibrary.save_loaded_asset(wave, False)),
                      'duration': round(wave.get_editor_property('duration'), 2),
                      'sound_class': str(wave.get_editor_property('sound_class_object').get_path_name())}
    return wave


def apply_da(wave):
    da = unreal.load_asset(DA)
    br = da.get_editor_property('base_reinforcements')
    T = unreal.TankSubtype
    G = type(da.get_editor_property('base_reinforcements').get_editor_property('cargo_plane_ability'))
    br.set_editor_property('strike_division_vehicles', [T.TANK_PZ_III_AA, T.TANK_PZ_III_AA])
    br.set_editor_property('strike_division_vehicle_classes',
                           [unreal.load_class(None, PZIII_AA), unreal.load_class(None, PZIII_AA)])
    br.set_editor_property('breakthrough_vehicles', [T.TANK_PZ_II_LUCHS] * 3)
    br.set_editor_property('breakthrough_vehicle_classes', [unreal.load_class(None, FLAK_LUCHS)] * 3)
    br.set_editor_property('strike_division_glider_ability', G.GA_GER_E50_DROP)
    br.set_editor_property('breakthrough_glider_ability', G.GA_GER_KING_TIGER105_DROP)
    for key, value in json.loads(os.environ.get('BERLIN_AIRLIFT_GLIDER', '{}')).items():
        br.set_editor_property(key, unreal.Vector(*value) if isinstance(value, list) else value)
    if wave is not None:
        br.set_editor_property('voice_line', wave)
    da.set_editor_property('base_reinforcements', br)
    check = da.get_editor_property('base_reinforcements')
    report['da'] = {k: str(check.get_editor_property(k)) for k in (
        'enabled', 'cargo_plane_ability', 'strike_division_vehicles', 'strike_division_vehicle_classes',
        'breakthrough_vehicles', 'breakthrough_vehicle_classes', 'strike_division_glider_ability',
        'breakthrough_glider_ability', 'glider_stop_offset_from_hq', 'glider_building_clearance_radius',
        'glider_uses_fixed_approach', 'glider_approach_from_yaw', 'voice_line', 'landing_offset_from_hq')}
    report['da']['saved'] = bool(unreal.EditorAssetLibrary.save_loaded_asset(da, False))


try:
    if MODE in ('probe', 'both'):
        probe()
    if MODE in ('apply', 'both'):
        apply_da(import_line())
except Exception as exc:  # noqa: BLE001 - the report must be written either way
    import traceback
    report['error'] = traceback.format_exc()
os.makedirs(OUT_DIR, exist_ok=True)
with open(OUT_DIR + '/report.json', 'w', encoding='utf-8') as fh:
    json.dump(report, fh, indent=1)
unreal.SystemLibrary.quit_editor()
