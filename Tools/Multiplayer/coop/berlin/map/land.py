"""Step 3: start 2, the Soviet home and their resource craters, from ../layout/layout.json. Run on the stripped map only
(strip.py), once: reload the stripped map before running it again."""
import array
import json
import math
import os

import unreal

BASE = "D:/UE5Projects/RTS_Survival/Source/Tools/Multiplayer/coop/berlin/"
TEMP = "D:/UE5Projects/RTS_Survival/Saved/Multiplayer/codex/berlin/land_"
A = unreal.CoopBerlinAuthoring
S = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
L = json.load(open(BASE + "layout/layout.json"))
FLAT_INNER, FLAT_OUTER = 2300.0, 3100.0


class Land(object):
    """Heights and paint of the whole landscape grid as plain arrays."""

    def __init__(self):
        self.actor = unreal.GameplayStatics.get_actor_of_class(W, unreal.LandscapeProxy)
        lib = unreal.RTSShortsLandscapeLibrary
        self.x0, self.y0, self.x1, self.y1, self.quads = [int(v) for v in lib.get_landscape_grid_info(self.actor).split()]
        self.wide = self.x1 - self.x0 + 1
        self.origin, self.scale = self.actor.get_actor_location(), self.actor.get_actor_scale3d()
        found = {}
        for path in unreal.AssetRegistryHelpers.get_asset_registry().get_dependencies(
                "/Game/RTS_Survival/Maps/COOP/Coop_Berlin", unreal.AssetRegistryDependencyOptions(True, True, True, True, True)):
            asset = unreal.load_asset(str(path)) if "LayerInfo" in str(path) or "/Landscape" in str(path) else None
            if isinstance(asset, unreal.LandscapeLayerInfoObject):
                found[str(path)] = asset
        self.layers = list(found.values())
        self.files = [TEMP + "w%d.raw" % i for i in range(len(self.layers))]
        ok = lib.export_landscape_region(self.actor, self.x0, self.y0, self.x1, self.y1, TEMP + "h.raw", self.layers, self.files)
        print("landscape", self.x0, self.y0, self.x1, self.y1, "scale", self.scale.x, self.scale.z, "layers",
              [l.get_name() for l in self.layers], "export", ok)
        self.h = array.array("H", open(TEMP + "h.raw", "rb").read())
        self.w = [bytearray(open(f, "rb").read()) for f in self.files]

    def grid(self, x, y):
        return (x - self.origin.x) / self.scale.x - self.x0, (y - self.origin.y) / self.scale.y - self.y0

    def height(self, x, y):
        gx, gy = self.grid(x, y)
        ix, iy = int(gx), int(gy)
        fx, fy = gx - ix, gy - iy
        row = iy * self.wide + ix
        a = self.h[row] * (1 - fx) + self.h[row + 1] * fx
        b = self.h[row + self.wide] * (1 - fx) + self.h[row + self.wide + 1] * fx
        return (a * (1 - fy) + b * fy - 32768.0) / 128.0 * self.scale.z + self.origin.z

    def rim(self, x, y, radius=FLAT_OUTER):
        values = sorted(self.height(x + radius * math.cos(t * 0.3927), y + radius * math.sin(t * 0.3927)) for t in range(16))
        return sum(values[4:12]) / 8.0

    def stamp(self, source, target, inner=FLAT_INNER, outer=FLAT_OUTER):
        """Copies the dip and the paint around source to target, blending out between the two radii."""
        base_a, base_b = self.rim(source[0], source[1]), self.rim(target[0], target[1])
        old_h, old_w = array.array("H", self.h), [bytearray(w) for w in self.w]
        reach = int(outer / self.scale.x) + 1
        sx, sy = [int(round(v)) for v in self.grid(*source)]
        tx, ty = [int(round(v)) for v in self.grid(*target)]
        unit = 128.0 / self.scale.z
        for dy in range(-reach, reach + 1):
            for dx in range(-reach, reach + 1):
                r = math.hypot(dx, dy) * self.scale.x
                if r >= outer:
                    continue
                t = 1.0 if r <= inner else (outer - r) / (outer - inner)
                t = t * t * (3 - 2 * t)
                a, b = (sy + dy) * self.wide + sx + dx, (ty + dy) * self.wide + tx + dx
                wanted = old_h[a] + (base_b - base_a) * unit
                self.h[b] = int(max(0, min(65535, round(old_h[b] + (wanted - old_h[b]) * t))))
                mixed = [old_w[i][b] + (old_w[i][a] - old_w[i][b]) * t for i in range(len(old_w))]
                total = sum(mixed)
                if total <= 0:
                    continue
                left = 255
                for i, value in enumerate(mixed):
                    amount = min(left, int(round(value * 255.0 / total))) if i < len(mixed) - 1 else left
                    self.w[i][b] = amount
                    left -= amount
        print("stamp", source, "->", target, "base", round(base_a), round(base_b))
        return base_b - base_a

    def write(self):
        open(TEMP + "h.raw", "wb").write(self.h.tobytes())
        for path, data in zip(self.files, self.w):
            open(path, "wb").write(bytes(data))
        print("landscape written", unreal.RTSShortsLandscapeLibrary.import_landscape_region(
            self.actor, self.x0, self.y0, self.x1, self.y1, TEMP + "h.raw", self.layers, self.files))


def by_name():
    return {a.get_name(): a for a in S.get_all_level_actors()}


def copy(actors, entry, land, shift=None):
    """Duplicates one actor; keeps its height above the ground, or moves it by shift with a stamped dip."""
    source = actors.get(entry["name"])
    if source is None:
        print("MISSING", entry["name"])
        return None
    place, (x, y) = source.get_actor_location(), entry["loc"][:2]
    z = place.z + shift if shift is not None else land.height(x, y) + place.z - land.height(place.x, place.y)
    clone = S.duplicate_actor(source, W, unreal.Vector(x - place.x, y - place.y, z - place.z))
    clone.set_actor_location(unreal.Vector(x, y, z), False, True)
    clone.set_actor_label("COOP_" + entry["new_name"])
    clone.tags = [t for t in source.tags if not str(t).startswith("SndHost")]
    return clone


def inside(area, x, y):
    if "rect" in area:
        x0, y0, x1, y1 = area["rect"]
        return x0 < x < x1 and y0 < y < y1
    cx, cy, radius = area["circle"]
    return math.hypot(x - cx, y - cy) < radius


def clear(areas):
    """Empties the cleared ground: loose props, cover, ruins and single instances of the merged rubble."""
    gone, instances = [], 0
    keep = ("Decal", "EnemyWave", "RecastNav", "SplineMesh", "RoadSpline", "Resource", "BP_CaptureGer", "Volume",
            "AmbientSound", "EnemyStrongpoint", "Landscape", "PlayerStart")
    for actor in S.get_all_level_actors():
        kind, place = actor.get_class().get_name(), actor.get_actor_location()
        parts = [c for c in actor.get_components_by_class(unreal.InstancedStaticMeshComponent) if c.get_instance_count()]
        if not parts and any(inside(a, place.x, place.y) for a in areas):
            if not any(word in kind for word in keep):
                gone.append(actor.get_actor_label())
                S.destroy_actor(actor)
            continue
        for part in parts:
            spots = [part.get_instance_transform(i, True).translation for i in range(part.get_instance_count())]
            hits = [i for i, p in enumerate(spots) if any(inside(a, p.x, p.y) for a in areas)]
            if hits:
                actor.modify()
                part.modify()
                part.remove_instances(hits)
                instances += len(hits)
    print("cleared", len(gone), gone, "instances", instances)


def run():
    clear(L["clear"])
    actors = by_name()
    land = Land()
    # crater groups: the dip under the solo crater is copied too, so its dish, rocks and crystals fit unchanged
    home = (17300.0, 47300.0)
    second = tuple(float(v) for v in L["start2"]["field"]["Resource"])
    raise_two = land.stamp(home, second)
    soviet_fields = L["soviet_home"]["fields"]
    soviet = [f for f in soviet_fields if any("Crater0" in a["name"] for a in f["actors"])][0]
    soviet_at = tuple(home[i] + soviet["offset"][i] for i in (0, 1))
    raise_ai = land.stamp(home, soviet_at, 1500.0, 2100.0)
    for entry in L["remove"] + L["soviet_home"]["remove"]:
        if entry["name"] in actors:
            S.destroy_actor(actors.pop(entry["name"]))
        else:
            print("already gone", entry["name"])
    made = {}
    for entry in L["crater2"]["actors"]:
        made[entry["new_name"]] = copy(actors, entry, land, raise_two)
    for entry in L["crater2"]["metal"]["actors"]:
        made[entry["new_name"]] = copy(actors, entry, land)
    for field in soviet_fields:
        for entry in field["actors"]:
            made[entry["new_name"]] = copy(actors, entry, land, raise_ai if field is soviet else None)
    for entry in L["move"]:
        actor = actors[entry["name"]]
        place, (x, y) = actor.get_actor_location(), entry["loc"]
        z = land.height(x, y) + place.z - land.height(place.x, place.y)
        actor.set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(0, 0, entry["yaw"]), False, True)
        print("moved", entry["label"], x, y, round(z))
    land.write()
    for key in ("start1", "start2"):
        for name, spot in L[key].items():
            if isinstance(spot, dict) and "yaw" in spot and "x" in spot:
                spot["z"] = land.height(spot["x"], spot["y"])
        print(key, {n: round(v["z"]) for n, v in L[key].items() if isinstance(v, dict) and "z" in v})
    for name in ("HQ", "Building", "Metal", "Radixite", "TrainerExit", "Defence"):
        L["soviet_home"][name]["z"] = land.height(L["soviet_home"][name]["x"], L["soviet_home"][name]["y"])
    json.dump({k: L[k] for k in ("start1", "start2", "soviet_home")}, open(TEMP + "placed.json", "w"), indent=1)
    print("made", len([m for m in made.values() if m]))


run()
