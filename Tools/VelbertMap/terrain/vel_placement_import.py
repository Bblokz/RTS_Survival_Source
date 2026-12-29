"""Puts delivered packages into Ger_Velbert: V:/RR_Velbert/<package>/placement.json (contract: VelbertBuild.md section 3) and place.py.

    import vel_placement_import as imp; imp.run_all()          imp.run("bridges") for one

Each run removes all actors with the package's prefix, then the stand-ins STAND_<package>_*, then places. place.py's run(world) comes last.
"ground": true seats the pivot on the landscape and ignores the listed z; an optional "dz" is added. A package may keep stand-ins with
"keeps_standins": ["wall", ...] (start of the key after the package).
"""
import importlib.util
import json
import os
import traceback

import unreal

import vel_common as pc

DROP = "V:/RR_Velbert/"
SKIP = ("terrain", "cmd", "locks", "map_backups", "main", "blender")
SWITCHES, GATED = {}, {}
PARTIAL = ("heath",)                             # delivers in steps: what loads is placed, the rest is reported
LATE = ("living", "death", "mission")          # they look at what stands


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
    return os.path.exists(DROP + package + "/READY.txt")


def refused(package):
    every = prefixes()
    mine = every.get(package)
    if mine is None:
        return None
    if not mine.startswith("VEL_") or len(mine) < 7 or not mine.endswith("_"):
        return "prefix '%s' is not of the form VEL_XXX_" % mine
    clash = [p for p, other in every.items() if p != package and other and (other.startswith(mine) or mine.startswith(other))]
    return "prefix '%s' covers %s" % (mine, clash) if clash else None


def delivered(package):
    """A package counts from the moment all the classes its list names load; until then the stand-ins stay."""
    return _gate_open(package) and package in packages() and not refused(package) and (package in PARTIAL or not missing_classes(package))


def _value(value):
    """Asset paths become assets, other JSON values pass through."""
    if isinstance(value, str) and value.startswith("/Game/"):
        return unreal.load_asset(value.rsplit(".", 1)[0]) or value
    return value


# plants of heath that stand in the workshop's tank lane (V:/RR_Velbert/workshop/READY.txt)
LEFT_OUT = tuple("HeatherTall_%d" % n for n in (3287, 3288, 3290)) + ("Broom_3348", "Broom_3349", "Thorn_3350", "Broom_3351",
                                                                         "Boulder_b_3097",      # 1.9 m beside a field wall: a T-34 of the howitzers' escort got stuck there
                                                                         "Boulder_a_3106", "FieldWall_c_3107", "Boulder_b_3108", "Boulder_a_3110", "Boulder_d_0908")      # stand where the farmyard of the package camps stands now

# Two stones of heath with a gap between them that navigation calls passable and a T-34 does not fit through (mission, 29 December): one is pushed against the other (cm)
PUSHED = {"VEL_HEATH_FieldWall_c_3093": (-120.0, 90.0), "VEL_HEATH_Boulder_b_3092": (148.0, -36.0), "VEL_HEATH_Boulder_a_3103": (117.0, 97.0)}


def _spot_check(package, prefix):
    """Placed actors against a new one of the same class: meshes and materials of every component, first and last actor of each class. A map can be saved with empty actors
    when the Blueprint was made in the same process; then a new actor is empty as well, so a class without any mesh is named too."""
    picked, bad, bare, chance = {}, [], [], []
    for actor in pc.all_actors():
        if actor.get_actor_label().startswith(prefix):
            picked.setdefault(actor.get_class(), []).append(actor)
    look = lambda actor: sorted((c.get_name(), str(c.static_mesh and c.static_mesh.get_name()), str([m and m.get_name() for m in c.get_materials()])) for c in actor.get_components_by_class(unreal.StaticMeshComponent))
    for cls, actors in picked.items():
        looks = []
        for k in range(3):                                          # at three places: some Blueprints choose their plants at random or by place
            fresh = pc.actors_sub().spawn_actor_from_class(cls, unreal.Vector(3000.0 * k, 1700.0 * k, 60000.0))
            looks.append(look(fresh))
            pc.actors_sub().destroy_actor(fresh)
        want = looks[0]
        if any(l != want for l in looks):
            chance.append(cls.get_name())
            names = lambda l: {c for c, _, _ in l}
            meshes = {m for l in looks for _, m, _ in l}
            bad += ["%s: other parts or meshes than its Blueprint" % a.get_actor_label() for a in (actors[0], actors[-1])
                    if names(look(a)) != names(want) or any(m == "None" for _, m, _ in look(a) if "None" not in meshes)]
            continue
        if not any(m != "None" for _, m, _ in want):
            bare.append(cls.get_name())
        bad += ["%s differs from its Blueprint" % a.get_actor_label() for a in (actors[0], actors[-1]) if look(a) != want]
    pc.log("package %s spot check: %d classes, %d actors, %d differ, without a static mesh: %s, vary by chance: %s" % (package, len(picked), sum(len(a) for a in picked.values()), len(bad), bare, chance))
    return bad


def run(package):
    if package in os.environ.get("VELBERT_HOLD", "").split(","):                       # its new list is not checked yet: the actors in the map stay
        pc.log("package %s held: %d actors stay" % (package, sum(1 for a in pc.all_actors() if a.get_actor_label().startswith(prefixes()[package]))))
        return True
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
            if package == "heath" and entry["label"].endswith(LEFT_OUT):
                continue
            x, y, z = (list(entry["at"]) + [0.0])[:3]
            if entry["label"] in PUSHED:
                x, y = x + PUSHED[entry["label"]][0], y + PUSHED[entry["label"]][1]
                pc.log("%s pushed to (%.0f, %.0f)" % (entry["label"], x, y))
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
    problems += _spot_check(package, data["prefix"]) if data else []
    for line in sorted(set(problems)):
        pc.log("PROBLEM %s: %s" % (package, line))
    return not problems


def run_all():
    pc.require_map()
    names = sorted((p for p in packages() if delivered(p)), key=lambda p: (p in LATE, p))
    pc.log("packages ready: %s, not ready: %s" % (names, {p: refused(p) or missing_classes(p)[:4] or "no READY.txt" for p in packages() if p not in names}))
    for package, prefixes_ in GATED.items():
        if package not in names:
            pc.log("package %s waits for its READY.txt: left out, %d old actors removed" % (package, sum(pc.clear_prefix(prefix) or 0 for prefix in prefixes_)))
    return {name: run(name) for name in names}
