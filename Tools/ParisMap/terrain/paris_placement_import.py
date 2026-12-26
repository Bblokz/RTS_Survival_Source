"""Puts delivered packages into Coop_Paris: Saved/Paris/<package>/placement.json (contract section 3) and place.py.

    import paris_placement_import as imp; imp.run_all()

Each run removes all actors with the package's prefix, then the grey stand-ins GREY_<package>_*, then places. A package may
keep stand-ins with "keeps_grey": ["stairs", ...] (first word of the key after the package). place.py's run(world) comes last.
"""
import importlib.util
import json
import os
import traceback

import unreal

import paris_common as pc

DROP = "D:/UE5Projects/RTS_Survival/Saved/Paris/"
# The mission manager built before 14:47 on 24 December stops the map save (it shares its class default's mission objects).
# Saved/Paris/mission/manager_ready.txt says that the rebuilt one is safe.
LEAVE_OUT = () if os.path.exists(DROP + "mission/manager_ready.txt") else ("PAR_MISSION_Manager",)
SKIP = ("terrain", "cmd", "locks", "map_backups", "atmo", "atmosphere", "living2")      # the last three place their own work in the saved map


def _json(package):
    path = DROP + package + "/placement.json"
    if not os.path.exists(path):
        return None
    with open(path, "r", encoding="utf-8-sig") as handle:
        return json.load(handle)


def packages():
    return sorted(d for d in os.listdir(DROP) if d not in SKIP and os.path.isdir(DROP + d)
                  and (os.path.exists(DROP + d + "/placement.json") or os.path.exists(DROP + d + "/place.py")))


def missing_classes(package):
    data = _json(package) or {}
    return sorted({e["class"] for e in data.get("actors", []) if _class(e["class"]) is None})


def delivered(package):
    """A package counts from the moment all the Blueprints its list names exist; until then the grey stand-ins stay."""
    return package in packages() and not missing_classes(package)


def _class(path):
    if path.startswith("/Script/"):
        return unreal.load_class(None, path)
    base = path.rsplit(".", 1)[0]
    return unreal.EditorAssetLibrary.load_blueprint_class(base) if unreal.EditorAssetLibrary.does_asset_exist(base) else None


def _value(value):
    """Asset paths become assets, other JSON values pass through."""
    if isinstance(value, str) and value.startswith("/Game/"):
        return unreal.load_asset(value.rsplit(".", 1)[0]) or value
    return value


def run(package):
    data, problems, placed = _json(package), [], 0
    if data:
        prefix = data.get("prefix") or "PAR_%s_" % package.upper()
        if not prefix.startswith("PAR_"):
            pc.log("PROBLEM %s: prefix %s does not start with PAR_, package skipped" % (package, prefix))
            return False
        if prefix.startswith(pc.OTHERS):
            pc.log("package %s left alone: it places its own work" % package)
            return True
        removed = pc.clear_prefix(prefix)
        keep = tuple("GREY_%s_%s" % (package, k) for k in data.get("keeps_grey", []))
        for actor in pc.all_actors():
            label = actor.get_actor_label()
            if label.startswith("GREY_%s_" % package) and not (keep and label.startswith(keep)):
                pc.actors_sub().destroy_actor(actor)
        classes = {}
        for entry in data.get("actors", []):
            if entry["label"] in LEAVE_OUT:
                pc.log("left out: " + entry["label"])
                continue
            path = entry["class"]
            if path not in classes:
                classes[path] = _class(path)
            if classes[path] is None:
                problems.append("missing class " + path)
                continue
            x, y, z = entry["at"]
            if entry.get("ground"):
                z = pc.ground_z(x, y) + (z if z > -100.0 else 0.0)      # some lists already give the river bed's own height
            label = entry["label"] if entry["label"].startswith(prefix) else prefix + entry["label"]
            actor = pc.spawn(classes[path], x, y, z, entry.get("yaw", 0.0), label, pc.FOLDER + "Packages/" + package, entry.get("scale", 1.0))
            for key, value in (entry.get("props") or {}).items():
                try:
                    actor.set_editor_property(key, _value(value))
                except Exception as error:
                    problems.append("%s.%s: %s" % (label, key, error))
            placed += 1
        pc.log("package %s: removed %d, placed %d" % (package, removed, placed))
    script = DROP + package + "/place.py"
    if os.path.exists(script):
        if not data:
            pc.clear_prefix("GREY_%s_" % package)
        try:
            spec = importlib.util.spec_from_file_location("place_" + package, script)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            pc.log("package %s place.py: %s" % (package, module.run(pc.world())))
        except Exception:
            problems.append("place.py failed:\n" + traceback.format_exc())
    for line in sorted(set(problems)):
        pc.log("PROBLEM %s: %s" % (package, line))
    return not problems


def run_all(skip=()):
    pc.require_map()
    names = sorted((p for p in packages() if delivered(p)), key=lambda p: (p == "living", p))     # living looks at what stands
    pc.log("packages ready: %s, not ready: %s" % (names, {p: len(missing_classes(p)) for p in packages() if p not in names}))
    return {name: run(name) for name in names if name not in skip}
