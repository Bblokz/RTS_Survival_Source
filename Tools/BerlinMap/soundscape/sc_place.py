"""Places the Ger_Berlin soundscape spots (run in the throwaway editor's loop with Ger_Berlin open:
python sc_cmd.py sc_place.py). Re-runnable: removes its own ten SND_ spots first (not round 2's). Does NOT save; sc_save.py does.
Call place(dry=True) through `-c` to print the plan only.

Per spot: SND_<Name> (AmbientSound, S_BerlinSpot_<Name>, auto-activates; attenuation and the Ambience class come from
the wave) and, where the spot has an effect, SND_<Name>_FX (NiagaraActor). Folder Soundscape, tags BerlinSoundscape
and SndHost_<host label>. Three hosts can die (power bay, church tower, the bus under the fire): run sc_link_hosts.py
after this script, so those spots end with their host. Docs: Source/Docs/Audio/BerlinSoundscape.md.
"""
import math

import unreal

SOUNDS = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_"
FX = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape/"
PREFIX = "SND_"
FOLDER = "Soundscape"
TAG = "BerlinSoundscape"

EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def by_label():
    return {a.get_actor_label(): a for a in EAS.get_all_level_actors()}


def bounds_of(actor):
    origin, extent = actor.get_actor_bounds(False)
    return origin, extent


def trace(start, end, ignore=()):
    hit = unreal.SystemLibrary.line_trace_single(WORLD, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True,
                                                  list(ignore), unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None
    t = hit.to_tuple()
    blocking, location, actor = t[0], t[4], t[9]
    if not blocking:
        return None
    return location, actor


def ground_z(x, y, default=0.0):
    hit = trace(unreal.Vector(x, y, 6000.0), unreal.Vector(x, y, -3000.0))
    return hit[0].z if hit else default


def plan(labels):
    """[name, host label, sound location, fx asset or None, fx location, fx yaw]."""
    spots = []

    # 1. Power station near the start: a shorting cable at the west foot of transformer bay 1 (the side the camera sees).
    bay = labels["BER_Power_Bay_1"]
    origin, extent = bounds_of(bay)
    y = origin.y
    z = ground_z(origin.x - extent.x - 300.0, y, 0.0)
    hit = trace(unreal.Vector(origin.x - extent.x - 1500.0, y, z + 60.0), unreal.Vector(origin.x + extent.x, y, z + 60.0))
    face_x = hit[0].x if hit and hit[1] == bay else origin.x - extent.x
    print("bay 1 west face x %.0f (%s)" % (face_x, "trace" if hit and hit[1] == bay else "bounds"))
    x = face_x - 60.0
    spots.append(["PowerArc", "BER_Power_Bay_1", unreal.Vector(x, y, z + 60.0), "NS_BerlinSnd_PowerArc", unreal.Vector(x, y, z + 2.0), 90.0])

    # 2. The burning bus on Alexanderplatz: its atmosphere fire (ATM_Fire_1) already burns; the crackle stands in it.
    fire = labels["ATM_Fire_1"].get_actor_location()
    spots.append(["BusFire", "ATM_Fire_1", unreal.Vector(fire.x, fire.y, fire.z + 80.0), None, None, 0.0])

    # 3. Friedrichshain flak tower: grit and dust trickling down its west face (the camera looks north along +X, so a
    #    west face is the one in view) from a breach about 9 m up, south of the middle.
    tower = labels["POI_FlakTower_Friedrichshain"]
    origin, extent = bounds_of(tower)
    y = origin.y - extent.y * 0.35
    foot = ground_z(origin.x - extent.x - 300.0, y, 0.0)
    hit = trace(unreal.Vector(origin.x - extent.x - 2000.0, y, foot + 900.0), unreal.Vector(origin.x + extent.x, y, foot + 900.0))
    face_x = hit[0].x if hit and hit[1] == tower else origin.x - extent.x
    print("flak tower west face x %.0f (%s), foot z %.0f" % (face_x, "trace" if hit and hit[1] == tower else "bounds", foot))
    spots.append(["RubbleTrickle", tower.get_actor_label(), unreal.Vector(face_x - 150.0, y, foot + 500.0),
                  "NS_BerlinSnd_RubbleTrickle", unreal.Vector(face_x - 15.0, y, foot), 180.0])

    # 4. Reichstag ruin: the dome's steel frame groaning, high up in the middle of the ruin.
    origin, extent = bounds_of(labels["POI_ReichstagRuin"])
    spots.append(["GirderGroan", "POI_ReichstagRuin", unreal.Vector(origin.x, origin.y, origin.z + extent.z * 0.6), None, None, 0.0])

    # 5. Harbour: water lapping at the south quay beside the moored barge.
    barge = labels["HBR_Barge_Moored"].get_actor_location()
    water = labels["HBR_Basin_Water"].get_actor_location()
    spots.append(["HarbourLap", "HBR_Basin_Water", unreal.Vector(barge.x + 500.0, barge.y + 600.0, water.z + 40.0), None, None, 0.0])

    # 6. Church: the cracked bell in the tower's belfry, about three quarters up.
    origin, extent = bounds_of(labels["CHU_Tower"])
    spots.append(["BellSway", "CHU_Tower", unreal.Vector(origin.x, origin.y, origin.z + extent.z * 0.55), None, None, 0.0])

    # 7. Zoo radio bunker beside the Leitturm relay: a field radio left on inside.
    origin, extent = bounds_of(labels["POI_ZooRadioBunker"])
    spots.append(["RadioStatic", "POI_ZooRadioBunker", unreal.Vector(origin.x, origin.y, origin.z - extent.z * 0.6), None, None, 0.0])

    # 8. Glasherz: the crystal hums, motes drift up off it.
    crystal = labels["GZC_Glasherz_Crystal"]
    pivot = crystal.get_actor_location()
    spots.append(["CrystalHum", crystal.get_actor_label(), unreal.Vector(pivot.x, pivot.y, pivot.z + 450.0),
                  "NS_BerlinSnd_CrystalMotes", unreal.Vector(pivot.x, pivot.y, pivot.z), 0.0])

    # 9. Crows: at the crow flock whose birds circle furthest from the other spots (sound in the middle of its circle).
    best = None
    for flock_label in ("AMB_CrowFlock_0", "AMB_CrowFlock_1", "AMB_CrowFlock_2"):
        origin, _extent = bounds_of(labels[flock_label])
        nearest = min(math.hypot(origin.x - s[2].x, origin.y - s[2].y) for s in spots)
        print("%s circles at (%.0f, %.0f, %.0f), nearest other spot %.0f m" % (flock_label, origin.x, origin.y, origin.z, nearest / 100.0))
        if best is None or nearest > best[0]:
            best = (nearest, flock_label, origin)
    spots.append(["Crows", best[1], unreal.Vector(best[2].x, best[2].y, best[2].z), None, None, 0.0])

    # 10. The crashed "Ju 52": wind rattling its torn skin.
    #     The hull lies sunk in its crash furrow, so the sound stands 1.5 m over the ground there.
    origin, extent = bounds_of(labels["SPOI_Ju52_Hull"])
    hull_ground = ground_z(origin.x, origin.y, origin.z + extent.z)
    spots.append(["FuselageRattle", "SPOI_Ju52_Hull", unreal.Vector(origin.x, origin.y, hull_ground + 150.0), None, None, 0.0])
    return spots


# Round 1 spot names: clear() removes only these (round 2, sc2_place.py, and other SND_ actors stay).
ROUND1 = ("PowerArc", "BusFire", "RubbleTrickle", "GirderGroan", "HarbourLap", "BellSway", "RadioStatic", "CrystalHum",
          "Crows", "FuselageRattle")


def clear():
    removed = 0
    mine = set(PREFIX + n for n in ROUND1) | set(PREFIX + n + "_FX" for n in ROUND1)
    for actor in EAS.get_all_level_actors():
        if actor.get_actor_label() in mine:
            EAS.destroy_actor(actor)
            removed += 1
    return removed


def spawn(actor_class, location, yaw=0.0):
    """EditorActorSubsystem spawns crash a -nullrhi editor; set the transform again after spawning (AdjustIfPossible)."""
    rotation = unreal.Rotator(0.0, 0.0, yaw)
    actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(WORLD, actor_class, location, rotation)
    actor.set_actor_location_and_rotation(location, rotation, False, False)
    return actor


def finish(actor, label, host):
    actor.set_actor_label(label)
    actor.set_folder_path(FOLDER)
    actor.tags = [unreal.Name(TAG), unreal.Name("SndHost_" + host)]


def place(dry=False):
    labels = by_label()
    spots = plan(labels)
    for name, host, sound_at, fx, fx_at, yaw in spots:
        print("%-15s host %-30s sound (%.0f, %.0f, %.0f) fx %s" % (name, host, sound_at.x, sound_at.y, sound_at.z, fx))
    names = [s[0] for s in spots]
    for i, a in enumerate(spots):
        others = [math.hypot(a[2].x - b[2].x, a[2].y - b[2].y) / 100.0 for j, b in enumerate(spots) if j != i]
        print("  %-15s nearest other spot %.0f m" % (a[0], min(others)))
    if dry:
        return
    print("removed %d old SND_ actors" % clear())
    for name, host, sound_at, fx, fx_at, yaw in spots:
        wave = unreal.load_asset(SOUNDS + name)
        sound = spawn(unreal.AmbientSound, sound_at)
        sound.audio_component.set_editor_property("sound", wave)
        sound.audio_component.set_editor_property("auto_activate", True)
        finish(sound, PREFIX + name, host)
        if fx:
            effect = spawn(unreal.NiagaraActor, fx_at, yaw)
            effect.niagara_component.set_asset(unreal.load_asset(FX + fx))
            effect.niagara_component.set_editor_property("auto_activate", True)
            finish(effect, PREFIX + name + "_FX", host)
    print("placed %d spots: %s" % (len(spots), ", ".join(names)))
    check()


def check():
    """Prints every SND_ actor with its sound / system; FAIL lines for anything missing."""
    ok = 0
    for actor in EAS.get_all_level_actors():
        label = actor.get_actor_label()
        if not label.startswith(PREFIX):
            continue
        loc = actor.get_actor_location()
        if isinstance(actor, unreal.AmbientSound):
            wave = actor.audio_component.get_editor_property("sound")
            att = wave.get_editor_property("attenuation_settings") if wave else None
            good = wave is not None and wave.get_editor_property("looping") and att is not None
            print("%s %-22s (%.0f, %.0f, %.0f) %s loop=%s att=%s class=%s" % (
                "OK  " if good else "FAIL", label, loc.x, loc.y, loc.z, wave.get_name() if wave else None,
                wave.get_editor_property("looping") if wave else None, att.get_name() if att else None,
                wave.get_editor_property("sound_class_object").get_name() if wave and wave.get_editor_property("sound_class_object") else None))
        else:
            system = actor.niagara_component.get_asset()
            good = system is not None
            print("%s %-22s (%.0f, %.0f, %.0f) yaw %.0f %s" % ("OK  " if good else "FAIL", label, loc.x, loc.y, loc.z,
                                                           actor.get_actor_rotation().yaw, system.get_name() if system else None))
        ok += 1 if good else 0
    print("SND actors OK: %d" % ok)


place()
