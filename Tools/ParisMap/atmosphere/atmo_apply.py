"""Editor side of apply_to_map.sh; ATMO_STEP: place (first request, before the first viewport tick), save, check (fresh load in a commandlet)."""
import json
import os
import sys

import unreal

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/atmosphere"]
import paris_common as pc      # noqa: E402
import atmo_place              # noqa: E402

TARGET = os.environ.get("ATMO_TARGET", "Coop_Paris")
pc.MAP_PATH = "/Game/RTS_Survival/Maps/COOP/" + TARGET
pc.UMAP = pc.ROOT + "Content/RTS_Survival/Maps/COOP/%s.umap" % TARGET
if TARGET != "Coop_Paris":                          # a rehearsal keeps its backups apart
    pc.BACKUPS = atmo_place.SAVED + "rehearsal_backups/"
NOTE = atmo_place.SAVED + "applied_%s.json" % TARGET


def say(*a):
    text = "PARATMO APPLY " + " ".join(str(x) for x in a)
    unreal.log_warning(text)
    print(text)


def census():
    """What lies in the open map: my actors per folder, tags of hosts and spots, everything else."""
    mine, other, hosts, spots, classes, solid, fires = 0, 0, set(), set(), {}, 0, {}
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if a.get_actor_label().startswith(atmo_place.PREFIX):
            mine += 1
            solid += sum(c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION or c.get_editor_property("can_ever_affect_navigation")
                         for c in a.get_components_by_class(unreal.PrimitiveComponent))
            for c in a.get_components_by_class(unreal.AudioComponent):          # what must survive the save: sound settings, flicker, the house it hangs on
                light, holder = a.get_component_by_class(unreal.PointLightComponent), a.get_attach_parent_actor()
                fires[a.get_actor_label()] = [c.get_editor_property("attenuation_settings").get_name(), round(c.get_editor_property("pitch_multiplier"), 2),
                                              [q.get_name() for q in c.get_editor_property("concurrency_set")], light.get_editor_property("light_function_material").get_name(),
                                              holder.get_actor_label() if holder else None]
            classes[a.get_class().get_name()] = classes.get(a.get_class().get_name(), 0) + 1
        else:
            other += 1
        for t in map(str, a.tags):
            if t.startswith("SpotHost_" + atmo_place.KEY):
                hosts.add(t[len("SpotHost_"):])
            if t.startswith("SpotOf_" + atmo_place.KEY):
                spots.add(t[len("SpotOf_"):])
    return dict(mine=mine, other=other, hosts=sorted(hosts), spots=sorted(spots), classes=classes, solid=solid, fires=fires)


def others():
    """Every actor that is not mine: name -> label, class, place, turn, size.  Must be the same before the placement and in the saved map."""
    out = {}
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if not a.get_actor_label().startswith(atmo_place.PREFIX):
            p, t, k = a.get_actor_location(), a.get_actor_rotation(), a.get_actor_scale3d()
            out[a.get_name()] = [a.get_actor_label(), a.get_class().get_name()] + [round(v, 1) + 0.0 for v in (p.x, p.y, p.z, t.roll, t.pitch, t.yaw)] + [round(v, 3) for v in (k.x, k.y, k.z)]
    return out


def place():
    pc.without_graphics()
    pc.open_map()
    before = census()
    sys.path.insert(0, pc.ROOT + "Source/Tools/ParisMap/light3")
    import light_apply                                       # "Violet dusk": the placement makes my fires new and removes the three shaft lights, so B is put on again
    dusk = light_apply.live()
    json.dump(others(), open(NOTE.replace("applied_", "others_"), "w"))
    r = atmo_place.run()
    now = census()
    if now["other"] != before["other"]:
        raise RuntimeError("other actors changed: %d -> %d" % (before["other"], now["other"]))
    if now["mine"] != sum(r["count"].values()) or now["hosts"] != now["spots"] or len(now["hosts"]) != len(r["fires"]) + sum(s["bound"] for s in r["smoke"]):
        raise RuntimeError("placement is not complete: %s" % now)
    if len(r["fires"]) != len(atmo_place.FIRES) or len(r["smoke"]) != atmo_place.smokes_wanted():
        raise RuntimeError("PARATMO STOP: %d fires and %d smokes instead of %d and %d" % (len(r["fires"]), len(r["smoke"]), len(atmo_place.FIRES), atmo_place.smokes_wanted()))
    if dusk:
        light_apply.apply()
        if light_apply.faults():
            raise RuntimeError("PARATMO STOP: the light B is not complete: %s" % light_apply.faults())
        now = census()
    json.dump(now, open(NOTE, "w"), indent=1)
    say("notes", r["report"] or "none")
    say("placed", now)


def save():
    pc.require_map()
    pc.rebuild_navigation()
    pc.save_map()


def check():
    pc.open_map()
    want, got = json.load(open(NOTE)), census()
    good = want == got and got["solid"] == 0 and all(v[4] for v in got["fires"].values())          # solid: my components that block anything or touch the navigation
    say("fresh load:", got)
    was, now = json.load(open(NOTE.replace("applied_", "others_"))), others()
    far = lambda a, b: a[:2] != b[:2] or any(abs(x - y) > 0.15 and abs(abs(x - y) - 360.0) > 0.15 for x, y in zip(a[2:], b[2:]))      # noqa: E731
    changed = [n for n in was.keys() | now.keys() if n not in was or n not in now or far(was[n], now[n])]
    say("actors of others: %d before, %d now, changed %d %s" % (len(was), len(now), len(changed), [(n, was.get(n), now.get(n)) for n in changed[:6]]))
    good = good and not changed
    say("PASS" if good else "FAIL, wanted %s" % want)


{"place": place, "save": save, "check": check}[globals().get("ATMO_STEP") or os.environ["ATMO_STEP"]]()
