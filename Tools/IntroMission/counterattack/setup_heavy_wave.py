"""2026-11-26: the intro counterattack's heavy wave (re-runnable). Needs the C++ with USovietCounterattackHeavyWaveSettings.

    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script="D:/UE5Projects/RTS_Survival/Source/Tools/IntroMission/counterattack/setup_heavy_wave.py"
      -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate

- Imports IntroMission_IS1Priority (BlenderTanks Announcer/AAAGerMissions/IntroMission, made by make_mission_lines.py
  from ElevenLabs take 3 of 3) as a SoundWave with the cinematic/transmission sound class.
- LS_Intro_HeavyWave: an empty level sequence that only clocks the 4 s shot (no audio track).
- DA_Intro_SovietCounterattackHeavyWave: classes (regular KV-1 L-11 and IS-1), sequence and line; the per-difficulty
  counts are the C++ defaults (1/2/3/4/4 KV-1 + 1 IS-1 + 4 Mosin squads).
- DA_Intro_SovietCounterattack.HeavyWave = that asset.
- DT_VehicleInfoTakeovers: rows KV1_L11 (new text) and IS1 from Source/Tools/InfoTakeover/author_info_takeovers.py
  (only those two rows are written; the widget is not touched).
Writes Saved/IntroMission/heavy_wave_setup.json with the composition and the heavy-wave time per difficulty.
"""
import ast
import json
import os

import unreal

DIR = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission"
LINE = "IntroMission_IS1Priority"
SOURCE_DIR = "D:/Blender/BlenderProjects/BlenderTanks/VoiceLines/Announcer/AAAGerMissions/IntroMission/"
WAVE_DIR = "/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/IntroMission"
SCLASS = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_CinematicAndTransmissions"
SEQUENCE = "LS_Intro_HeavyWave"
HEAVY_DA = "DA_Intro_SovietCounterattackHeavyWave"
COUNTER_DA = "DA_Intro_SovietCounterattack"
KV = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/KV1/Rus_Vehicle_KV-1_L11.Rus_Vehicle_KV-1_L11_C"
IS1 = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2/Rus_Vehicle_IS-1.Rus_Vehicle_IS-1_C"
LIBRARY = "/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/DT_VehicleInfoTakeovers"
AUTHOR = "D:/UE5Projects/RTS_Survival/Source/Tools/InfoTakeover/author_info_takeovers.py"
ICON_FOLDER = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Rus"
MINIMAP_ICONS = "/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons/DA_MinimapIcon"
OUT = unreal.Paths.project_saved_dir() + "IntroMission/heavy_wave_setup.json"
REPORT = {"log": []}
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets = unreal.EditorAssetLibrary


def log(msg):
    REPORT["log"].append(str(msg))
    unreal.log("HEAVY_WAVE " + str(msg))


def import_line():
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", SOURCE_DIR + LINE + ".wav")
    task.set_editor_property("destination_path", WAVE_DIR)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    tools.import_asset_tasks([task])
    wave = unreal.load_asset(WAVE_DIR + "/" + LINE)
    if wave is None:
        raise RuntimeError("line not imported")
    wave.set_editor_property("sound_class_object", unreal.load_asset(SCLASS))
    log("line %.2f s saved=%s" % (wave.get_editor_property("duration"), assets.save_loaded_asset(wave, False)))
    return wave


def ensure_sequence():
    path = DIR + "/" + SEQUENCE
    if assets.does_asset_exist(path):
        return unreal.load_asset(path)
    sequence = tools.create_asset(SEQUENCE, DIR, unreal.LevelSequence, unreal.LevelSequenceFactoryNew())
    log("created %s saved=%s" % (path, assets.save_loaded_asset(sequence, False)))
    return sequence


def ensure_heavy_da(sequence, wave):
    path = DIR + "/" + HEAVY_DA
    if assets.does_asset_exist(path):
        heavy = unreal.load_asset(path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.SovietCounterattackHeavyWaveSettings)
        heavy = tools.create_asset(HEAVY_DA, DIR, unreal.SovietCounterattackHeavyWaveSettings, factory)
        log("created " + path)
    heavy.set_editor_property("heavy_tank_class", unreal.load_class(None, KV))
    heavy.set_editor_property("priority_tank_class", unreal.load_class(None, IS1))
    heavy.set_editor_property("sequence", sequence)
    # User 2026-11-27: from the middle of the east (+X) edge, on REAR_Road_EastFade between the depot and station
    # ridges, 3.2 km inside the edge blocker (inner face x 24175) so the group can turn and path; navmesh checked.
    heavy.set_editor_property("use_own_spawn_location", True)
    heavy.set_editor_property("spawn_location", unreal.Vector(21000.0, -1000.0, 0.0))
    heavy.set_editor_property("voice_line", wave)
    log("heavy DA saved=%s" % assets.save_loaded_asset(heavy, False))
    return heavy


def link_counterattack(heavy):
    counter = unreal.load_asset(DIR + "/" + COUNTER_DA)
    counter.set_editor_property("heavy_wave", heavy)
    log("counterattack DA saved=%s heavy_wave=%s" % (assets.save_loaded_asset(counter, False),
                                                      counter.get_editor_property("heavy_wave")))
    timing = {}
    for name in ("NewToRTS", "Normal", "Hard", "Brutal", "Ironman"):
        prop = "new_to_rts" if name == "NewToRTS" else name.lower()
        block = counter.get_editor_property(prop)
        waves = block.get_editor_property("wave_count")
        between = block.get_editor_property("seconds_between_waves")
        # Python's RTSGameDifficulty is the struct (it shares the enum's name): read the block, not GetComposition.
        comp = heavy.get_editor_property(prop)
        timing[name] = {
            "waves": waves, "seconds_between": between, "survive_s": waves * between,
            "heavy_wave_at_s": waves * between * heavy.get_editor_property("survive_time_fraction"),
            "kv": comp.get_editor_property("heavy_tank_count"), "is1": comp.get_editor_property("priority_tank_count"),
            "escorts": comp.get_editor_property("escort_squad_count")}
    REPORT["timing"] = timing


def vehicle_rows():
    tree = ast.parse(open(AUTHOR, encoding="utf-8").read())
    namespace = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and node.targets and getattr(node.targets[0], "id", "") in (
                "VEHICLE_ROOT", "VEHICLES"):
            exec(compile(ast.Module([node], []), AUTHOR, "exec"), namespace)
    return [v for v in namespace["VEHICLES"] if v["Name"] in ("KV1_L11", "IS1")]


def write_takeover_rows():
    library = unreal.load_asset(LIBRARY)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(library) or "[]")
    mine = vehicle_rows()
    old = {row.get("Name"): row for row in rows}
    names = {v["Name"] for v in mine}
    rows = [row for row in rows if row.get("Name") not in names]
    for vehicle in mine:
        image = old.get(vehicle["Name"], {}).get("Image", "None")
        icon = ICON_FOLDER + "/" + vehicle["Portrait"]
        if assets.does_asset_exist(icon):
            image = icon + "." + vehicle["Portrait"]
        rows.append({"Name": vehicle["Name"], "DisplayName": vehicle["DisplayName"],
                     "Description": vehicle["Description"], "ProductionYear": vehicle["ProductionYear"],
                     "Image": image, "ReferenceVehicleClass": vehicle["Class"]})
    ok = unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(library, json.dumps(rows))
    names_after = [str(n) for n in unreal.DataTableFunctionLibrary.get_data_table_row_names(library)]
    log("takeover rows filled=%s rows=%s saved=%s" % (ok, names_after, assets.save_loaded_asset(library, False)))
    REPORT["takeover_rows"] = names_after


def check_icon():
    icons = unreal.load_asset(MINIMAP_ICONS)
    mapping = icons.get_editor_property("m_minimap_icons")
    entry = mapping.get(unreal.MinimapIconType.ENEMY_BOSS) if mapping else None
    texture = entry.get_editor_property("m_texture") if entry else None
    REPORT["enemy_boss_icon"] = str(texture.get_name() if texture else None)
    log("EnemyBoss icon texture: %s" % REPORT["enemy_boss_icon"])


def main():
    wave = import_line()
    sequence = ensure_sequence()
    heavy = ensure_heavy_da(sequence, wave)
    link_counterattack(heavy)
    write_takeover_rows()
    check_icon()


try:
    main()
except Exception as error:  # noqa: BLE001 - headless: the json report is the only output
    import traceback
    log("FAILED: %s\n%s" % (error, traceback.format_exc()))
finally:
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as handle:
        json.dump(REPORT, handle, indent=1)
