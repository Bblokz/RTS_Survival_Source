"""Imports the sounds of spines, cords, eaten ruins, vehicles and the living cover, and fills DA_PurpleDeathDangerSounds (headless, can be run again).

    sh Source/Tools/PurpleDeathGrowth/sounds/run.sh danger         (after python pd_danger.py) imports, saves
    sh Source/Tools/PurpleDeathGrowth/sounds/run.sh danger NestClench   only the entries that begin so (of a spine: Tusk_WindUp); the rest stays untouched
    sh Source/Tools/PurpleDeathGrowth/sounds/run.sh danger link    only names the set in DA_PurpleDeathSounds; tries again while a running game holds that file
    sh Source/Tools/PurpleDeathGrowth/sounds/run.sh danger check   reads everything back in a new process, changes nothing
"""
import glob
import os
import sys
import time

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
WAVES = ROOT + "Saved/Paris/death2/sound/audio/"
HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Sounds"
CLASSES = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/"
AMBIENCE, EFFECTS = CLASSES + "RTS_SClass_Ambience", CLASSES + "RTS_SClass_Weapons"       # the Ambience and the SFX slider
ASSETS, TOOLS = unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()
DATA, PLAIN = "DA_PurpleDeathDangerSounds", "DA_PurpleDeathSounds"
ERRORS = []

# new ranges only: full volume within, then falling to silence over (cm). Att_PD_Single and Att_PD_Nest exist (pd_sound_assets.py)
ATT = {"Att_PD_Call": (4000, 14000)}
SINGLE, NEAR, FAR = "Att_PD_Single", "Att_PD_Nest", "Att_PD_Call"
# the speaker never asks for more; the limit only guards against mistakes
VOICES = {"SC_PurpleDeath_Danger": 9}
MOMENTS = ("Warning", "BreakOut", "WindUp", "Strike", "Hurt", "Death")
# entry: waves (first and other takes), range, height above the street, priority, loop
HEIGHT = {"Warning": 20, "BreakOut": 100, "WindUp": 350, "Strike": 200, "Hurt": 250, "Death": 200}
HEIGHTS = {("Tusk", "WindUp"): 20}                                       # the quiet lead of its warning, under the ground too
PRIORITY = {"Warning": 8, "WindUp": 8, "BreakOut": 4, "Strike": 4, "Hurt": 1, "Death": 1.5}
PLAIN_CUES = {"NestShielded": (170, 1), "NestWound": (170, 1.5), "NestClench": (170, 5), "NestClenchDeep": (170, 5), "CordSnap": (100, 3), "RuinWrapped": (300, 1.5), "RuinStrains": (500, 5), "VehicleCaught": (150, 3), "VehicleGroan": (150, 6), "VehicleTaken": (120, 6), "VehicleFreed": (150, 1.5)}
LOOPS = {"Cord": 80, "RuinGnaw": 300, "VehicleClimb": 150, "Breath": 40}
SPINES = ("Lancet", "Tusk", "Scythe", "Quill")
CALLS = (1, 2, 3)


def snake(name):
    return "".join(("_" if n and c.isupper() else "") + c.lower() for n, c in enumerate(name))


def log(*a):
    unreal.log("PDSND " + " ".join(str(x) for x in a))


def check(ok, what):
    if not ok:
        ERRORS.append(what)
        log("ERROR", what)
    return ok


def save(name):
    ok = ASSETS.save_asset(HOME + "/" + name, only_if_is_dirty=False)
    check(ok and os.path.exists((HOME + "/" + name).replace("/Game/", ROOT + "Content/") + ".uasset"), "save " + name)


def make(name, cls, factory):
    path = HOME + "/" + name
    return unreal.load_asset(path) if ASSETS.does_asset_exist(path) else TOOLS.create_asset(name, HOME, cls, factory)


def takes(stem):
    """The files of one sound: S_PD_x, S_PD_x_T2, ..."""
    first = WAVES + "S_PD_%s.wav" % stem
    return [os.path.basename(f)[:-4] for f in ([first] if os.path.exists(first) else []) + sorted(glob.glob(WAVES + "S_PD_%s_T?.wav" % stem))]


def plan():
    """(spine or None, property, waves, range, height, priority, loop) of every entry."""
    rows = []
    for spine in SPINES:
        for moment in MOMENTS:
            names = takes("%s_%s" % (spine, moment))
            if names:
                rows.append((spine, moment, names, SINGLE, HEIGHTS.get((spine, moment), HEIGHT[moment] * (0.3 if spine == "Lancet" else 1)), PRIORITY[moment], False))
    for cue, (height, priority) in PLAIN_CUES.items():
        rows.append((None, cue, takes(cue), SINGLE, height, priority, False))
    for cue, height in LOOPS.items():
        rows.append((None, cue, takes(cue), NEAR, height, 1, True))
    return rows


def import_wave(name, attenuation, priority, loop, classes, voices):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = WAVES + name + ".wav", HOME, name
    task.automated, task.replace_existing, task.save = True, True, False
    TOOLS.import_asset_tasks([task])
    sound = unreal.load_asset(HOME + "/" + name)
    if not check(sound, "import " + name):
        return None
    for k, v in dict(looping=loop, attenuation_settings=unreal.load_asset(HOME + "/" + attenuation), sound_class_object=unreal.load_asset(classes), override_concurrency=False, priority=float(priority),
                     virtualization_mode=unreal.VirtualizationMode.PLAY_WHEN_SILENT if loop else unreal.VirtualizationMode.DISABLED).items():
        sound.set_editor_property(k, v)
    if not loop:                                                         # a warning may not wait for the disk
        sound.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD)
    sound.set_editor_property("concurrency_set", {unreal.load_asset(HOME + "/" + v) for v in voices})
    save(name)
    return sound


def fill(entry, sounds, height):
    entry.set_editor_property("sound", sounds[0])
    entry.set_editor_property("volume", 1.0)
    entry.set_editor_property("height_cm", float(height))
    if len(sounds) > 1:
        entry.set_editor_property("other_takes", sounds[1:])


def make_settings():
    for name, (inner, falloff) in ATT.items():
        asset = make(name, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
        s = asset.get_editor_property("attenuation")
        for k, v in dict(attenuate=True, spatialize=True, distance_algorithm=unreal.AttenuationDistanceModel.NATURAL_SOUND, attenuation_shape=unreal.AttenuationShape.SPHERE,
                         attenuation_shape_extents=unreal.Vector(inner, 0, 0), falloff_distance=float(falloff), d_b_attenuation_at_max=-40.0, falloff_mode=unreal.NaturalSoundFalloffMode.SILENT,
                         attenuate_with_lpf=True, lpf_radius_min=float(inner), lpf_radius_max=float(inner + falloff), lpf_frequency_at_min=12000.0, lpf_frequency_at_max=1200.0,
                         enable_listener_focus=False, enable_occlusion=False, enable_reverb_send=False).items():
            s.set_editor_property(k, v)
        asset.set_editor_property("attenuation", s)
        save(name)
    for name, count in VOICES.items():
        asset = make(name, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
        s = asset.get_editor_property("concurrency")
        s.set_editor_property("max_count", count)
        s.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_LOWEST_PRIORITY)
        asset.set_editor_property("concurrency", s)
        save(name)


def build():
    make_settings()
    cls = unreal.load_class(None, "/Script/RTS_Survival.PurpleDeathDangerSoundSet")
    if not check(cls, "class PurpleDeathDangerSoundSet is not in this build"):
        return
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    data = make(DATA, cls, factory)
    for spine, prop, names, attenuation, height, priority, loop in plan():
        if not check(names, "no wave for %s %s" % (spine, prop)):
            continue
        sounds = [import_wave(n, attenuation, priority, loop, AMBIENCE if loop else EFFECTS, ("SC_PurpleDeath_Danger",)) for n in names]
        owner = data.get_editor_property(snake(spine)) if spine else data
        entry = owner.get_editor_property(snake(prop))
        fill(entry, sounds, height)
        if prop == "Cord":
            entry.set_editor_property("beats", 7)
        owner.set_editor_property(snake(prop), entry)
        if spine:
            data.set_editor_property(snake(spine), owner)
    calls = []
    for n in CALLS:
        sound = import_wave("S_PD_Call_%d" % n, FAR, 1, False, AMBIENCE, ("SC_PurpleDeath", "SC_PurpleDeath_Single"))
        entry = unreal.PurpleDeathSound()
        fill(entry, [sound], 300)
        calls.append(entry)
    data.set_editor_property("calls", calls)
    save_held(DATA)
    link()


def save_held(name):
    """A game that runs keeps a set open, so this tries for a few minutes."""
    for _ in range(40):
        if ASSETS.save_asset(HOME + "/" + name, only_if_is_dirty=False):
            return
        time.sleep(2)
    check(False, "save " + name)


def fill_only(prefix):
    data = unreal.load_asset(HOME + "/" + DATA)
    rows = [row for row in plan() if ("%s_%s" % row[:2] if row[0] else row[1]).startswith(prefix)]
    check(rows, "no entry begins with " + prefix)
    for spine, prop, names, attenuation, height, priority, loop in rows:
        if not check(names, "no wave for " + prop):
            continue
        owner = data.get_editor_property(snake(spine)) if spine else data
        entry = owner.get_editor_property(snake(prop))
        fill(entry, [import_wave(n, attenuation, priority, loop, AMBIENCE if loop else EFFECTS, ("SC_PurpleDeath_Danger",)) for n in names], height)
        owner.set_editor_property(snake(prop), entry)
        if spine:
            data.set_editor_property(snake(spine), owner)
    save_held(DATA)


def link():
    """Names the danger set in the plain one."""
    data = unreal.load_asset(HOME + "/" + DATA)
    plain = unreal.load_asset(HOME + "/" + PLAIN)
    plain.set_editor_property("danger", data)
    save_held(PLAIN)


def read_back():
    plain = unreal.load_asset(HOME + "/" + PLAIN)
    data = plain.get_editor_property("danger")
    if not check(data and data.get_name() == DATA, "the plain set does not name the danger set"):
        return
    for entry in ("nest_beat", "heart_beat", "warning", "crawl", "nest_burst", "heart_burst", "surge", "weak_spot_burst", "nest_death", "heart_death"):
        check(plain.get_editor_property(entry).get_editor_property("sound"), "plain set lost " + entry)
    count = 0
    for spine, prop, names, attenuation, height, priority, loop in plan():
        entry = (data.get_editor_property(snake(spine)) if spine else data).get_editor_property(snake(prop))
        sounds = [entry.get_editor_property("sound")] + (list(entry.get_editor_property("other_takes")) if len(names) > 1 else [])
        what = "%s %s" % (spine or "", prop)
        if not check([s.get_name() if s else None for s in sounds] == names, "takes of " + what):
            continue
        for s in sounds:
            count += 1
            check(s.get_editor_property("looping") == loop, "loop " + s.get_name())
            check(s.get_editor_property("attenuation_settings").get_name() == attenuation, "range " + s.get_name())
            check(abs(s.get_editor_property("priority") - priority) < 1e-3, "priority " + s.get_name())
            check(len(s.get_editor_property("concurrency_set")) == 1, "voices " + s.get_name())
            check(s.get_editor_property("num_channels") == 1, "mono " + s.get_name())
        log(what, len(sounds), "takes, seconds", round(sounds[0].get_editor_property("duration"), 4), "height", entry.get_editor_property("height_cm"), attenuation, "priority", priority)
    calls = data.get_editor_property("calls")
    check(len(calls) == len(CALLS) and all(c.get_editor_property("sound") for c in calls), "calls")
    check(data.get_editor_property("cord").get_editor_property("beats") == 7, "beats of the cord")
    log("waves", count + len(calls))


MODE = sys.argv[1] if len(sys.argv) > 1 else ""
if MODE == "link":
    link()
elif MODE == "":
    build()
elif MODE != "check":
    fill_only(MODE)
read_back()
log("DONE errors:", len(ERRORS), ERRORS)
