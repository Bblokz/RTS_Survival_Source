"""Sets the other packages' placement lists on the open Ger_Velbert, for tests and pictures only: their Blueprints as far as they load, their place.py is not run, nothing is saved."""
import collections

import unreal as u

import vel_common as pc


def others(report):
    import vel_placement_import as imp
    for package in ("decoy", "workshop", "guns", "village", "bridges", "death"):
        data, done, missing = imp._json(package), 0, collections.Counter()
        there = sum(1 for a in pc.all_actors() if data and a.get_actor_label().startswith(data["prefix"]))
        if there:                                                                       # terrain has them in the saved map already
            report.setdefault("others", {})[package] = dict(in_map=there)
            u.log("VELLIV others %s in the map already: %d" % (package, there))
            continue
        for e in (data or {}).get("actors", []):
            cls = imp._class(e["class"])
            if cls is None:
                missing[e["class"].split(".")[-1]] += 1
                continue
            x, y, z = (list(e["at"]) + [0.0])[:3]
            if e.get("ground"):
                z = pc.ground_z(x, y) + float(e.get("dz", 0.0))
            label = e["label"] if e["label"].startswith(data["prefix"]) else data["prefix"] + e["label"]
            actor = pc.spawn(cls, x, y, z, e.get("yaw", 0.0), label, "test", e.get("scale", 1.0))
            actor.set_editor_property("tags", [u.Name(t) for t in e.get("tags", [])])
            done += 1
        if done and not missing:
            for actor in pc.all_actors():
                if actor.get_actor_label().startswith("STAND_%s_" % package):
                    pc.actors_sub().destroy_actor(actor)
        report.setdefault("others", {})[package] = dict(placed=done, missing=dict(missing))
        u.log("VELLIV others %s %s" % (package, report["others"][package]))
