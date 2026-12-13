"""Places the Berlin soundscape round 2 (owner picks 2026-12-12) on Ger_Berlin and links each spot to its host.
Run in the throwaway editor's loop with Ger_Berlin open: python sc_cmd.py sc2_place.py. Re-runnable: removes only its
own actors first (SND_SwitchTower, SND_GateWind, SND_TowerChatter, SND_RadTree_*, SND_Garden_*). Does NOT save;
sc_save.py does. Assets: sc2_build_assets.py. Doc: Source/Docs/Audio/BerlinSoundscape.md.

  SND_SwitchTower   AmbientSound in the rail yard switch tower's cabin        ends with RY_Target_SwitchTower
  SND_GateWind      AmbientSound between the Brandenburg Gate's columns        ends with POI_BrandenburgGateRuin
  SND_TowerChatter  AmbientSound inside the Soviet air control tower           ends with ACT_Rus_Building_AirControlTower
  SND_RadTree_<n>   BP_BerlinSnd_RadTree on each RADTREE_ tree (sinks while units are near)   ends with its tree
  SND_Garden_G<nn>  BP_BerlinSnd_Garden in the middle of each garden yard (BGD_G<nn>_* walls)
Links are tags for URTSHostBoundSpotSubsystem: SpotHost_<host label> on the host, SpotOf_<host label> on the spot.
All actors: folder Soundscape, tags BerlinSoundscape + SndHost_<host>.
"""
import math
import re

import unreal

SOUNDS = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_"
BPS = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape/"
FOLDER = "Soundscape"
TAG = "BerlinSoundscape"
MINE = re.compile(r"^SND_(SwitchTower|GateWind|TowerChatter|RadTree_\d+|Garden_G\d+)$")

EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def ground_z(x, y, default):
    hit = unreal.SystemLibrary.line_trace_single(WORLD, unreal.Vector(x, y, 6000.0), unreal.Vector(x, y, -3000.0),
                                                  unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [],
                                                  unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return default
    t = hit.to_tuple()
    return t[4].z if t[0] else default


def mesh_bounds(actor):
    best = None
    for c in actor.get_components_by_class(unreal.StaticMeshComponent):
        o, e, _r = unreal.SystemLibrary.get_component_bounds(c)
        if best is None or e.x * e.y * e.z > best[1].x * best[1].y * best[1].z:
            best = (o, e)
    return best


def spawn(actor_class, location):
    """A -nullrhi editor crashes on EditorActorSubsystem spawns; set the transform again after spawning."""
    actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(WORLD, actor_class, location, unreal.Rotator(0, 0, 0))
    actor.set_actor_location(location, False, False)
    return actor


def retag(actor, prefix, tag):
    tags = [t for t in actor.tags if not str(t).startswith(prefix)]
    tags.append(unreal.Name(tag))
    actor.tags = tags


def finish(actor, label, host_label, host=None):
    actor.set_actor_label(label)
    actor.set_folder_path(FOLDER)
    actor.tags = [unreal.Name(TAG), unreal.Name("SndHost_" + host_label)]
    if host is not None:
        host.modify()
        retag(host, "SpotHost_", "SpotHost_" + host_label)
        retag(actor, "SpotOf_", "SpotOf_" + host_label)


def ambient(name, location, host):
    sound = spawn(unreal.AmbientSound, location)
    sound.audio_component.set_editor_property("sound", unreal.load_asset(SOUNDS + name))
    sound.audio_component.set_editor_property("auto_activate", True)
    finish(sound, "SND_" + name, host.get_actor_label(), host)
    return sound


def bp(bp_name, label, location, host_label, host=None, volume=1.0):
    actor = spawn(unreal.EditorAssetLibrary.load_blueprint_class(BPS + bp_name), location)
    actor.set_editor_property("SoundVolume", volume)
    finish(actor, label, host_label, host)
    return actor


def main():
    labels = {a.get_actor_label(): a for a in EAS.get_all_level_actors()}
    removed = 0
    for label, actor in labels.items():
        if MINE.match(label):
            EAS.destroy_actor(actor)
            removed += 1
    placed = []

    # Rail yard switch tower: in the cabin, two thirds up the tower.
    host = labels["RY_Target_SwitchTower"]
    o, e = mesh_bounds(host)
    placed.append(ambient("SwitchTower", unreal.Vector(o.x, o.y, o.z + e.z * 0.35), host))

    # Brandenburg Gate: between the columns at about a third of the gate's height.
    host = labels["POI_BrandenburgGateRuin"]
    o, e = mesh_bounds(host)
    placed.append(ambient("GateWind", unreal.Vector(o.x, o.y, o.z - e.z * 0.3), host))

    # Air control tower: inside the lower floors.
    host = labels["ACT_Rus_Building_AirControlTower"]
    o, e = mesh_bounds(host)
    placed.append(ambient("TowerChatter", unreal.Vector(o.x, o.y, o.z - e.z * 0.7), host))

    # Radixite trees: one whisper per tree at the trunk foot (the sound sits 2.5 m up in the BP).
    trees = sorted(l for l in labels if l.startswith("RADTREE_"))
    for i, label in enumerate(trees):
        host = labels[label]
        p = host.get_actor_location()
        placed.append(bp("BP_BerlinSnd_RadTree", "SND_RadTree_%02d" % i, unreal.Vector(p.x, p.y, p.z), label, host, 0.7))

    # Gardens: in the middle of each yard's walls, on the ground (the sound sits 1.2 m up in the BP).
    yards = {}
    for label, actor in labels.items():
        m = re.match(r"^BGD_(G\d+)_", label)
        if m:
            yards.setdefault(m.group(1), []).append(actor.get_actor_location())
    for yard in sorted(yards):
        pts = yards[yard]
        x = sum(p.x for p in pts) / len(pts)
        y = sum(p.y for p in pts) / len(pts)
        foot = min(p.z for p in pts)
        z = ground_z(x, y, foot)
        if z > foot + 150.0:      # the trace hit something over the yard (a tree, a roof): stay at the wall feet
            z = foot
        placed.append(bp("BP_BerlinSnd_Garden", "SND_Garden_" + yard, unreal.Vector(x, y, z), "BGD_" + yard, None, 0.9))

    print("removed %d, placed %d" % (removed, len(placed)))
    spots = [(a.get_actor_label(), a.get_actor_location()) for a in EAS.get_all_level_actors()
             if a.get_actor_label().startswith("SND_") and not a.get_actor_label().endswith("_FX")]
    for a in placed:
        p = a.get_actor_location()
        near = min(((math.hypot(p.x - q.x, p.y - q.y) / 100.0, l) for l, q in spots if l != a.get_actor_label()))
        print("%-18s (%.0f, %.0f, %.0f) tags %s  nearest %s %.0f m" % (a.get_actor_label(), p.x, p.y, p.z,
                                                                       [str(t) for t in a.tags][1:], near[1], near[0]))


main()
