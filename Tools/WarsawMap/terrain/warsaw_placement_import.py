"""Puts delivered packages into Ger_Warschau: Saved/Warsaw/<package>/placement.json (contract: WarsawBuild.md) and place.py.

    import warsaw_placement_import as imp; imp.run_all()          imp.run("citadel") for one

Each run removes all actors with the package's prefix, then the stand-ins STAND_<package>_*, then places. place.py's run(world) comes last.
"ground": true seats the pivot on the landscape and ignores the listed z; an optional "dz" is added. A package may keep stand-ins with
"keeps_standins": ["wall", ...] (start of the key after the package).
"""
import importlib.util
import json
import os
import traceback

import unreal

import warsaw_common as pc

DROP = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/"
SKIP = ("terrain", "cmd", "locks", "map_backups", "layout")
SWITCHES = {"livingcity": {"FROZEN": True}, "tenements": {"STREET_PROPS": True, "TRAM_TRACKS": False}}    # set in a package's place.py before run()
GATED = {"livingcity": ("WAR_LCT_", "WAR_ATM_")}                                      # only with a READY.txt in its folder; without it the old actors go as well
LATE = ("defences", "livingcity", "living_river", "atmosphere", "mission")          # they look at what stands


def _json(package):
    path = DROP + package + "/placement.json"
    if not os.path.exists(path):
        return None
    with open(path, "r", encoding="utf-8-sig") as handle:
        return json.load(handle)


def packages():
    return sorted(d for d in os.listdir(DROP) if d not in SKIP and os.path.isdir(DROP + d)
                  and (os.path.exists(DROP + d + "/placement.json") or os.path.exists(DROP + d + "/place.py")))


def _class(path):
    if path.startswith("/Script/"):
        return unreal.load_class(None, path)
    base = path.rsplit(".", 1)[0]
    if not unreal.EditorAssetLibrary.does_asset_exist(base):
        return None
    try:
        return unreal.EditorAssetLibrary.load_blueprint_class(base)      # None as well when this editor's code does not know the parent class
    except Exception:
        return None


def missing_classes(package):
    data = _json(package) or {}
    return sorted({e["class"] for e in data.get("actors", []) if _class(e["class"]) is None})


def prefixes():
    """{package: prefix}. A prefix that is too wide or that covers another package's would delete foreign work."""
    out = {}
    for p in packages():
        data = _json(p)
        if data:
            out[p] = data.get("prefix") or ""
    return out


def _gate_open(package):
    """READY.txt, or its copy that run_build.sh takes when it asks for a slot: a package may repeat its dry run while a build waits in the queue."""
    return os.path.exists(DROP + package + "/READY.txt") or os.path.exists(DROP + "terrain/ready_" + package + ".txt")


def refused(package):
    every = prefixes()
    mine = every.get(package)
    if mine is None:
        return None
    if not mine.startswith("WAR_") or len(mine) < 7 or not mine.endswith("_"):
        return "prefix '%s' is not of the form WAR_XXX_" % mine
    clash = [p for p, other in every.items() if p != package and other and (other.startswith(mine) or mine.startswith(other))]
    return "prefix '%s' covers %s" % (mine, clash) if clash else None


def delivered(package):
    """A package counts from the moment all the classes its list names load; until then the stand-ins stay."""
    if package in GATED and not _gate_open(package):
        return False
    return package in packages() and not refused(package) and not missing_classes(package)


def _value(value):
    """Asset paths become assets, other JSON values pass through."""
    if isinstance(value, str) and value.startswith("/Game/"):
        return unreal.load_asset(value.rsplit(".", 1)[0]) or value
    return value


def run(package):
    why = refused(package)
    if why:
        pc.log("PROBLEM %s: %s, package skipped" % (package, why))
        return False
    data, problems, placed = _json(package), [], 0
    if data:
        prefix = data["prefix"]
        removed = pc.clear_prefix(prefix)
        classes = {}
        for entry in data.get("actors", []):
            path = entry["class"]
            if path not in classes:
                classes[path] = _class(path)
            if classes[path] is None:
                problems.append("missing class " + path)
                continue
            x, y, z = (list(entry["at"]) + [0.0])[:3]
            if entry.get("ground"):
                z = pc.ground_z(x, y) + float(entry.get("dz", 0.0))
            label = entry["label"] if entry["label"].startswith(prefix) else prefix + entry["label"]
            yaw = entry.get("yaw", 0.0)
            actor = pc.spawn(classes[path], x, y, z, yaw, label, pc.FOLDER + "Packages/" + package, entry.get("scale", 1.0))
            if entry.get("pitch") or entry.get("roll"):
                actor.set_actor_rotation(pc.rot(yaw, entry.get("pitch", 0.0), entry.get("roll", 0.0)), False)
            if entry.get("tags"):
                actor.set_editor_property("tags", [unreal.Name(t) for t in entry["tags"]])
            for key, value in (entry.get("props") or {}).items():
                try:
                    actor.set_editor_property(key, _value(value))
                except Exception as error:
                    problems.append("%s.%s: %s" % (label, key, error))
            placed += 1
        pc.log("package %s: removed %d, placed %d" % (package, removed, placed))
    keep = tuple("STAND_%s_%s" % (package, k) for k in (data or {}).get("keeps_standins", []))
    for actor in pc.all_actors():
        label = actor.get_actor_label()
        if label.startswith("STAND_%s_" % package) and not (keep and label.startswith(keep)):
            pc.actors_sub().destroy_actor(actor)
    script = DROP + package + "/place.py"
    if os.path.exists(script):
        try:
            spec = importlib.util.spec_from_file_location("place_" + package, script)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            for name, value in SWITCHES.get(package, {}).items():
                if not hasattr(module, name):
                    problems.append("place.py has no switch " + name)
                setattr(module, name, value)
            pc.log("package %s place.py: %s, switches %s" % (package, module.run(pc.world()), SWITCHES.get(package, {})))
        except Exception:
            problems.append("place.py failed:\n" + traceback.format_exc())
    for line in sorted(set(problems)):
        pc.log("PROBLEM %s: %s" % (package, line))
    return not problems


def run_all():
    pc.require_map()
    names = sorted((p for p in packages() if delivered(p)), key=lambda p: (p in LATE, p))
    pc.log("packages ready: %s, not ready: %s" % (names, {p: refused(p) or missing_classes(p)[:4] for p in packages() if p not in names}))
    for package, prefixes_ in GATED.items():
        if package not in names:
            pc.log("package %s waits for its READY.txt: left out, %d old actors removed" % (package, sum(pc.clear_prefix(prefix) or 0 for prefix in prefixes_)))
    return {name: run(name) for name in names}
