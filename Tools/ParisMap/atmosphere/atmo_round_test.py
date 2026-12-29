"""Rehearsal of a new terrain round in memory; saves nothing.   bash run_cmdlet.sh <this file> round_test
Opens my old private copy (TMP_ParisAtmo: round 6 houses, my 139 actors), then
1. the old houses must stop run() before it changes anything,  2. the terrain team's own steps build the new houses, run() must place everything,
3. a house moved by 60 cm and a house taken away must stop run() again, with my actors untouched."""
import os
import sys

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/atmosphere"]
os.environ["PARIS_GEN"] = GEN = "gen_r8"
import unreal                        # noqa: E402
import paris_common as pc            # noqa: E402
import atmo_place                    # noqa: E402

pc.MAP_PATH = "/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmo"
pc.save_map = pc.rebuild_navigation = None                      # nothing may be saved here
atmo_place.SAVED += "round_test/"
os.makedirs(atmo_place.SAVED, exist_ok=True)
say = lambda *a: unreal.log_warning("PARATMO TEST " + " ".join(str(x) for x in a))      # noqa: E731


def mine():
    return sorted((a.get_actor_label(), [round(v, 1) for v in a.get_actor_location().to_tuple()], [str(t) for t in a.tags]) for a in pc.all_actors() if a.get_actor_label().startswith("PAR_ATMO_"))


def must_stop(name):
    before = mine()
    try:
        atmo_place.run()
        say(name, "FAIL: it did not stop")
    except RuntimeError as e:
        text = str(e).splitlines()
        say(name, "ok" if "PARATMO STOP" in text[0] and mine() == before else "FAIL", "stopped, %d actors untouched:" % len(before), text[0])
        for t in text[1:]:
            say("   ", t)


pc.without_graphics()
pc.open_map()
if GEN != "gen_r8":                                              # round 8 has the same houses as the map: nothing to stop at
    must_stop("old houses")
import paris_dress_place as dress    # noqa: E402
dress.step_city()
dress.step_backs()                                               # with the small things in the courts and the fallen roofs (YARD_)
dress.step_feet_and_belt()
r = atmo_place.run()
tags = [(str(t), a.get_actor_label()) for a in pc.all_actors() for t in a.tags if "PARATMO_" in str(t)]
hosts, spots = {t[9:] for t, _ in tags if t.startswith("SpotHost_")}, {t[7:] for t, _ in tags if t.startswith("SpotOf_")}
fires = [a for a in pc.all_actors() if a.get_actor_label().startswith("PAR_ATMO_Fire_")]
want = {"PARATMO_" + f["key"] for f in r["fires"]} | {"PARATMO_" + s["name"] for s in r["smoke"] if s["bound"]}
say("new houses", "ok" if len(mine()) == sum(r["count"].values()) and hosts == spots == want and len(r["fires"]) == 14 and len(r["smoke"]) == atmo_place.smokes_wanted() and all(a.get_attach_parent_actor() for a in fires) else "FAIL",
    "actors", len(mine()), r["count"], "removed", r["removed"], "hosts", len(hosts), "bound", sorted(h for h in hosts if "Smoke" in h))
say("notes", r["report"] or "none")
for s in r["smoke"] + [dict(name=f["key"], by=f["host"], x=f["flames"][0][0], y=f["flames"][0][1], z=f["flames"][0][2]) for f in r["fires"]]:
    start = unreal.Vector(s["x"], s["y"], s["z"] + 120.0)
    hit = unreal.SystemLibrary.line_trace_single(pc.world(), start, start - unreal.Vector(0, 0, 1500), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    say("under", s["name"], "on", s["by"], "%.0f cm" % (s["z"] - hit.to_tuple()[4].z) if hit else "nothing", hit.to_tuple()[9].get_actor_label() if hit and hit.to_tuple()[9] else "")
# the small things without collision (YARD_, BELT_): atmo_new_things.py, rays do not find them here
house = next(a for a in pc.all_actors() if a.get_actor_label() == next(f["host"] for f in r["fires"] if f["key"] == "SouthCorner"))
at = house.get_actor_location()
house.set_actor_location(at + unreal.Vector(60, 0, 0), False, True)
must_stop("house moved 60 cm")
pc.actors_sub().destroy_actor(house)
must_stop("house gone")
say("DONE, nothing saved")
