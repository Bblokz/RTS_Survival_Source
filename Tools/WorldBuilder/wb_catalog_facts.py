"""Reads from the Blueprints what the badges of the Objects palette say: can it be destroyed, which vehicles crush it, does it
give infantry cover, which sounds does it make. Runs in the nullrhi editor; wb_catalog_build.py calls it for every object
without an owner.

Where the game decides it:
  destroyed  TakeDamage of the native class with its health, a mesh that weapons can hit, and something that lets it fall:
             the Blueprint's death event, or its wall damage or breach component.
  crushed    SetupCrushDestructionOverlap, called by the Blueprint graph with the lightest vehicle class; a
             WallTankBreachComponent replaces it with its own settings; crop fields have a property.
  cover      cover sockets of the classes in the cover settings, and the scan of CoverFinderWorldSubsystem, which looks at the
             real collision. The scan is repeated here on flat ground, with a navmesh taken for granted.
  sounds     see wb_catalog_sounds.py.

    import wb_catalog_facts; wb_catalog_facts.write_table()   writes facts.txt with every object
"""
import math
import os
import re
from collections import namedtuple

import unreal

import wb_catalog_sounds

ROOT = "D:/UE5Projects/RTS_WorldBuilder"
SCRATCH = ROOT + "/Saved/WorldBuilder/facts"
TABLE = ROOT + "/Saved/WorldBuilder/agents/l2_badges/facts.txt"

# The bits of EWorldBuilderObjectFact (Catalog/WorldBuilderObjectFacts.h).
DESTRUCTIBLE, LIGHT, MEDIUM, HEAVY, COVER = 1, 2, 4, 8, 16
SOUND_LOOP, SOUND_DESTROYED, SOUND_CRUSHED = 32, 64, 128
CRUSH_BITS = {"": 0, "any": LIGHT | MEDIUM | HEAVY, "medium": MEDIUM | HEAVY, "heavy": HEAVY}
CRUSH_NAMES = {"AnyTank": "any", "MediumOrHeavyTank": "medium", "HeavyTank": "heavy"}

# Health that nobody shoots away, such as the 10 million of the lookout tower.
ENDLESS_HEALTH = 1000000.0
# In the names of the functions and macros that take a dead object away, such as VerticalDestruction and CollapseMesh.
FALL_WORDS = ("Dest", "Collapse", "LifeSpan")

# Lightest first.
CRUSH_ORDER = ("any", "medium", "heavy", "?", "")

Facts = namedtuple("Facts", "bits destroyed crush cover sounds")

# Collision channels (RTSCollisionTraceChannels.h): the traces of weapons, and the vehicles themselves.
CH = unreal.CollisionChannel
TRACE_LANDSCAPE = CH.ECC_LANDSCAPE
WEAPON_CHANNELS = (CH.ECC_ENEMY, CH.ECC_PLAYER)
VEHICLE_CHANNELS = (CH.ECC_PLAYER_OBJ, CH.ECC_ENEMY_OBJ)
RESPONSE = unreal.CollisionResponseType
BLOCK, OVERLAP, IGNORE = RESPONSE.ECR_BLOCK, RESPONSE.ECR_OVERLAP, RESPONSE.ECR_IGNORE
NO_COLLISION = unreal.CollisionEnabled.NO_COLLISION

# ------------------------------------------------------------------------------------------------- Blueprint graphs

_graphs = {}
# (id, category name, Facts) of the build that is running.
_found = []
# One bool, once it is known.
_property = []


def _export(path):
    """@return The Blueprint as text, the only way for Python to see the pins of its graphs."""
    os.makedirs(SCRATCH, exist_ok=True)
    task = unreal.AssetExportTask()
    task.object = unreal.load_asset(path)
    task.filename = f"{SCRATCH}/graph.copy"
    task.automated, task.prompt, task.replace_identical = True, False, True
    task.exporter = unreal.ObjectExporterT3D()
    if not unreal.Exporter.run_asset_export_task(task):
        raise RuntimeError(f"cannot export {path}")
    with open(task.filename, encoding="utf-8", errors="replace") as file:
        return file.read()


def _parse(text):
    """@return {graph: {node: {member, disabled, pins: {name: {id, value, object, links, sources, output, exec_out}}}}} without
    the compiled copies. The links are the nodes at the other end; the sources name the pin there as well."""
    graphs = {}
    blocks = re.finditer(r'^( *)Begin Object Name="(K2Node_\w+)"[^\n]*:([^\n:]*?)\.K2Node_\w+\'"[^\n]*\n(.*?)^\1End Object',
                         text, re.S | re.M)
    for block in blocks:
        node, graph, body = block[2], block[3], block[4]
        if "NodeGuid" not in body or graph.endswith("_MERGED") or graph.startswith("ExecuteUbergraph"):
            continue
        pins = {}
        for line in re.findall(r"CustomProperties Pin \((.*)\)\s*$", body, re.M):
            name = re.search(r'PinName="([^"]*)"', line)
            value = re.search(r'[ ,]DefaultValue="([^"]*)"', line)
            asset = re.search(r'[ ,]DefaultObject="([^"]*)"', line)
            pin_id = re.search(r"PinId=(\w+)", line)
            links = re.search(r"LinkedTo=\(([^)]*)\)", line)
            sources = [tuple(link.split()[:2]) for link in links[1].split(",") if link.strip()] if links else []
            is_output = 'Direction="EGPD_Output"' in line
            if name:
                pins[name[1]] = {
                    "id": pin_id[1] if pin_id else "",
                    "value": value[1] if value else None,
                    "object": asset[1] if asset else None,
                    "links": [source[0] for source in sources],
                    "sources": sources,
                    "output": is_output,
                    "exec_out": 'PinCategory="exec"' in line and is_output,
                }
        member = re.search(r'(?:FunctionReference|EventReference|VariableReference)=\(.*?MemberName="([^"]+)"', body) \
            or re.search(r"MacroGraph=\"[^\"]*:([^\"':]+)'\"", body)
        graphs.setdefault(graph, {})[node] = {
            "member": member[1] if member else "", "pins": pins, "disabled": "EnabledState=Disabled" in body}
    return graphs


def _chain(path):
    """@return The graphs of the Blueprint and of its Blueprint parents, the object itself first."""
    chain = []
    while path.startswith("/Game"):
        if path not in _graphs:
            parent = str(unreal.EditorAssetLibrary.find_asset_data(path).get_tag_value("ParentClass"))
            _graphs[path] = (_parse(_export(path)), (parent.split("'")[1] if "'" in parent else parent).split(".")[0])
        graphs, path = _graphs[path]
        chain.append(graphs)
    return chain


class _Walk:
    """The calls that an event reaches, in order, through functions and calls of the parent. A branch on a variable takes the
    way that the defaults of the Blueprint choose; behind any other choice the calls are marked as conditional."""

    def __init__(self, chain, defaults):
        self.chain, self.defaults, self.calls, self.seen, self.names = chain, defaults, [], set(), set()

    def run(self, name, level=0, conditional=False):
        for index in range(level, len(self.chain)):
            start = wb_catalog_sounds.find_start(self.chain[index], name)
            if start:
                self._follow(index, start[0], start[1], conditional)
                return True
        return False

    def _follow(self, level, graph, first, conditional):
        nodes, waiting = self.chain[level][graph], [(first, conditional)]
        while waiting:
            node, is_conditional = waiting.pop(0)
            data = nodes.get(node)
            if data is None or (level, graph, node) in self.seen:
                continue
            self.seen.add((level, graph, node))
            if not data["disabled"]:
                self.names.add(data["member"])
            if node.startswith("K2Node_CallParentFunction"):
                self.run(data["member"], level + 1, is_conditional)
            elif node.startswith("K2Node_CallFunction") and not data["disabled"]:
                self.calls.append((data["member"], nodes, data, is_conditional))
                self.run(data["member"], 0, is_conditional)
            ways, is_choice = self._choose_ways(nodes, node, data)
            for pin in ways:
                waiting += [(link, is_conditional or is_choice) for link in pin["links"]]

    def _choose_ways(self, nodes, node, data):
        """@return The pins where the flow goes on, and whether only the running game knows which one."""
        ways = {name: pin for name, pin in data["pins"].items() if pin["exec_out"]}
        if node.startswith("K2Node_IfThenElse"):
            condition = data["pins"]["Condition"]
            names = _pin_variables(nodes, condition)
            value = _read_default(self.defaults, names[0]) if names else None
            if not condition["links"]:
                value = condition["value"] == "true"
            if value is not None:
                return [ways["then" if value else "else"]], False
        linked = [pin for pin in ways.values() if pin["links"]]
        return linked, len(ways) > 1 and not node.startswith("K2Node_ExecutionSequence")


def _pin_variables(nodes, pin):
    """@return The names of the variables that feed a pin, through Make Array; None when something else feeds it."""
    names = []
    for link in pin["links"]:
        data = nodes.get(link, {"pins": {}, "member": ""})
        if link.startswith("K2Node_VariableGet"):
            names.append(data["member"])
        elif link.startswith("K2Node_MakeArray"):
            for name, item in data["pins"].items():
                if name.startswith("["):
                    found = _pin_variables(nodes, item)
                    if found is None:
                        return None
                    names += found
        else:
            return None
    return names


def _read_default(defaults, name):
    try:
        return defaults.get_editor_property(name)
    except Exception:
        return None


def _begin_play_calls(path):
    defaults = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(path))
    walk = _Walk(_chain(path), defaults)
    walk.run("UserConstructionScript")
    walk.run("ReceiveBeginPlay")
    return walk.calls


# --------------------------------------------------------------------------------------------- Collision after begin play

def _component(actor, name):
    try:
        component = actor.get_editor_property(name)
        if isinstance(component, unreal.PrimitiveComponent):
            return component
    except Exception:
        pass
    for component in actor.get_components_by_class(unreal.PrimitiveComponent):
        if component.get_name() == name:
            return component
    return None


def _make_destructible(component, overlaps_tanks):
    """The parts of FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision that matter here."""
    component.set_collision_enabled(unreal.CollisionEnabled.QUERY_ONLY)
    component.set_collision_object_type(CH.ECC_DESTRUCTIBLE)
    component.set_collision_response_to_all_channels(IGNORE)
    for channel in WEAPON_CHANNELS:
        component.set_collision_response_to_channel(channel, BLOCK)
    if overlaps_tanks:
        for channel in VEHICLE_CHANNELS:
            component.set_collision_response_to_channel(channel, OVERLAP)


def _apply_begin_play(actor, calls):
    """The editor runs construction scripts but no begin play, and most collision is set there."""
    meshes = [mesh for mesh in actor.get_components_by_class(unreal.MeshComponent)
              if not isinstance(mesh, (unreal.GeometryCollectionComponent, unreal.WidgetComponent))]
    for collection in actor.get_components_by_class(unreal.GeometryCollectionComponent):
        collection.set_collision_enabled(NO_COLLISION)
    if isinstance(actor, unreal.GarrisonableBuilding):
        for mesh in meshes:
            _make_destructible(mesh, False)
    if isinstance(actor, unreal.LookoutTowerCaptureActor):
        for channel in WEAPON_CHANNELS:
            _component(actor, "TowerMesh").set_collision_response_to_channel(channel, BLOCK)
    for member, nodes, data, _ in calls:
        pins = data["pins"]
        if member == "SetCollisionEnabled" and pins["self"]["links"]:
            for name in _pin_variables(nodes, pins["self"]) or []:
                component = _component(actor, name)
                if component and pins["NewType"]["value"] == "NoCollision":
                    component.set_collision_enabled(NO_COLLISION)
        pin = {"SetScavengeMesh": "NewMeshComp", "SetupComponentCollisions": "MeshComponents",
               "SetupResourceCollisions": "ResourceMeshComponents", "SetupCollision": "Components"}.get(member)
        if not pin or pin not in pins:
            continue
        names = _pin_variables(nodes, pins[pin])
        components = meshes if names is None else [_component(actor, name) for name in names]
        overlaps = pins.get("bOverlapTanks", {"value": "false"})
        for component in components:
            if component:
                _make_destructible(component, overlaps["value"] == "true" or bool(overlaps.get("links")))
                if member == "SetupCollision" and pins["bBlockWeapons"]["value"] != "true":
                    for channel in WEAPON_CHANNELS:
                        component.set_collision_response_to_channel(channel, IGNORE)


def _is_solid(component):
    return component.get_collision_enabled() in (unreal.CollisionEnabled.QUERY_ONLY, unreal.CollisionEnabled.QUERY_AND_PHYSICS)


def _responds(component, channels):
    return _is_solid(component) and any(component.get_collision_response_to_channel(channel) != IGNORE for channel in channels)


# ----------------------------------------------------------------------------------------------------- Destroyed, crushed

def _has_death(actor, path):
    """Without health the native classes only tell others: it falls when its Blueprint or its wall component lets it fall."""
    for kind in (unreal.WallHoleDamageComponent, unreal.WallChunkDamageComponent):
        wall = actor.get_component_by_class(kind)
        if wall and wall.get_editor_property("collapse_settings").get_editor_property("collapse_into_chunks_on_death"):
            return True
    breach = actor.get_component_by_class(unreal.WallTankBreachComponent)
    if breach and breach.get_editor_property("settings").get_editor_property("crumble_in_place_on_death"):
        return True
    walk = _Walk(_chain(path), actor)
    walk.run("BP_OnUnitDies")
    return any(word in name for name in walk.names for word in FALL_WORDS)


def _read_destroyed(actor, path):
    """@return (can it, why)."""
    if isinstance(actor, unreal.CrushableCropFieldActor):
        share = actor.get_editor_property("explosion_crush_radius_fraction")
        return share > 0.0, f"explosions x{share:.2f}"
    if not isinstance(actor, unreal.DestructableEnvActor):
        return False, "no health"
    if isinstance(actor, unreal.BuriedVehicleSite) and not actor.get_editor_property("can_be_destroyed_by_damage"):
        return False, "ignores damage"
    health = actor.get_editor_property("health")
    if isinstance(actor, (unreal.DestructableActorHealth, unreal.GarrisonableBuilding)):
        component = actor.get_component_by_class(unreal.HealthComponent)
        health = component.get_editor_property("max_health") if component else 0.0
    parts = actor.get_components_by_class(unreal.PrimitiveComponent)
    if not any(_is_solid(part) and any(part.get_collision_response_to_channel(channel) == BLOCK for channel in WEAPON_CHANNELS)
               for part in parts):
        return False, f"health {health:.0f}, weapons pass"
    if not _has_death(actor, path):
        return False, f"health {health:.0f}, death does nothing"
    return 0.0 < health < ENDLESS_HEALTH, f"health {health:.0f}"


def _read_breach(component):
    settings = component.get_editor_property("settings")
    if settings.get_editor_property("any_vehicle_breaks"):
        return "any", "breach"
    if settings.get_editor_property("any_side_breaks"):
        return "medium", "breach"
    if settings.get_editor_property("any_side_heavy_breaks"):
        return "heavy", "breach"
    if not settings.get_editor_property("breach_unowned_wall"):
        return "", "breach only of an enemy's wall"
    return "heavy" if settings.get_editor_property("heavy_tanks_only") else "medium", "breach by players"


def _read_crush(actor, calls):
    """@return (lightest class, why); the class is "?" when the graph cannot be read."""
    if isinstance(actor, unreal.CrushableCropFieldActor):
        value = actor.get_editor_property("crush_destruction_type")
        return _crush_name(value), "crop field"
    breach = actor.get_component_by_class(unreal.WallTankBreachComponent)
    if breach:
        return _read_breach(breach)
    found = []
    for member, nodes, data, is_conditional in calls:
        if member != "SetupCrushDestructionOverlap":
            continue
        pin, source = data["pins"]["DestructionType"], "graph"
        level = CRUSH_NAMES.get(pin["value"], "?")
        if pin["links"]:
            names = _pin_variables(nodes, pin)
            level = _crush_name(_read_default(actor, names[0])) if names else "?"
            source = names[0] if names else "computed"
        parts = [_component(actor, name) for name in _pin_variables(nodes, data["pins"]["OverlapComponent"]) or []]
        if not any(part and _responds(part, VEHICLE_CHANNELS) for part in parts):
            level, source = "", source + ", but vehicles do not touch it"
        found.append((is_conditional, CRUSH_ORDER.index(level), level, source))
    if not found:
        return "", ""
    # Every call counts, so the lightest class decides; a call behind a choice only when there is no other.
    is_conditional, _, level, source = min(found)
    return level, source + (" (UNKNOWN: behind a choice)" if is_conditional else "")


def _crush_name(value):
    return {unreal.CrushDestructionType.ANY_TANK: "any", unreal.CrushDestructionType.MEDIUM_OR_HEAVY_TANK: "medium",
            unreal.CrushDestructionType.HEAVY_TANK: "heavy"}.get(value, "?")


# ------------------------------------------------------------------------------------------------------------------ Cover

# Heights and distances of CoverFinderTypes.h, CoverFinderDeveloperSettings.h and CoverFinderWorldSubsystem.cpp.
KNEE, STANDING, FIRE_OVER = 30.0, 144.0, 150.0
FRAME_HEIGHTS = (30.0, 50.0, 70.0, 90.0)
STAND_OFF, SAME_NORMAL, PRONE_DEPTH, TRUNK_WIDTH = 57.0, 0.75, 120.0, 300.0
WIDEST_CROWN, MIN_TRUNK_HITS = 2000.0, 4
# Less than half a place on average: more often than not a soldier finds nothing.
MIN_PLACES = 0.5
FEW_PLACES, MORE_LOOKS = 3.0, 5
# Far from the block in the middle of the empty map.
PLACE = unreal.Vector(100000.0, 0.0, 0.0)
GAME_GRID = 200.0
MAX_GRID_STEPS = 36
# WorldStatic, WorldDynamic, PhysicsBody, Vehicle, Destructible.
OBJECT_TYPES = [getattr(unreal.ObjectTypeQuery, f"OBJECT_TYPE_QUERY{number}") for number in (1, 2, 4, 5, 6)]


def _cover_setting(name):
    # Python has no type for this settings class.
    return unreal.load_object(None, "/Script/RTS_Survival.Default__RTSCoverFinderDeveloperSettings").get_editor_property(name)


class _Scan:
    def __init__(self, actor):
        self.world = unreal.EditorLevelLibrary.get_editor_world()
        self.ground = PLACE.z
        self.reach = _cover_setting("M_MaximumCoverSearchDistance")
        self.crouch = _cover_setting("M_MinimumCrouchCoverHeight")
        self.prone = _cover_setting("M_ProneCoverMaximumHeight")
        self.prone_normal = math.cos(math.radians(_cover_setting("M_ProneCoverMinimumSlopeDegrees")))
        self.gap = _cover_setting("M_StandingPeekGapWidth")
        # The scan takes everything that blocks the landscape trace for ground.
        self.parts = [part for part in actor.get_components_by_class(unreal.PrimitiveComponent)
                      if _is_solid(part) and part.get_collision_response_to_channel(TRACE_LANDSCAPE) != BLOCK]
        self.ignored = [part for part in actor.get_components_by_class(unreal.PrimitiveComponent) if part not in self.parts]
        for part in self.ignored:
            part.set_collision_enabled(NO_COLLISION)

    def trace(self, x, y, height, dx, dy, reach=None):
        start = unreal.Vector(x, y, self.ground + height)
        reach = reach or self.reach
        hit = unreal.SystemLibrary.line_trace_single_for_objects(
            self.world, start, unreal.Vector(x + dx * reach, y + dy * reach, self.ground + height), OBJECT_TYPES, True, [],
            unreal.DrawDebugTrace.NONE, False)
        if hit is None:
            return None
        values = hit.to_tuple()
        return (0.0 if values[1] else values[3]), values[7]

    def has_room(self, x, y):
        found = unreal.SystemLibrary.capsule_overlap_components(
            self.world, unreal.Vector(x, y, self.ground + 105.0), 25.0, 45.0, OBJECT_TYPES, unreal.PrimitiveComponent, [])
        return not found

    def same(self, first, second):
        if not first or not second or abs(first[0] - second[0]) > max(40.0, self.reach * 0.65):
            return False
        a, b = (math.hypot(hit[1].x, hit[1].y) for hit in (first, second))
        return min(a, b) < 1e-4 or (first[1].x * second[1].x + first[1].y * second[1].y) / (a * b) >= SAME_NORMAL

    def standing_side(self, x, y, dx, dy, side):
        sx, sy = -dy * side, dx * side
        offset = 42.0
        while offset <= GAME_GRID * 1.25:
            if not self.trace(x + sx * offset, y + sy * offset, STANDING, dx, dy):
                break
            offset += 42.0
        else:
            return False
        steps = int(self.gap / 10.0) + 1
        if any(self.trace(x + sx * (offset + step * 10.0), y + sy * (offset + step * 10.0), self.crouch, dx, dy)
               for step in range(steps)):
            return False
        middle = offset + self.gap * 0.5
        return self.has_room(x + sx * middle, y + sy * middle)

    def look(self, x, y, dx, dy, is_ring):
        """@return The kind of cover that a soldier at this place has in this direction."""
        low = self.trace(x, y, KNEE, dx, dy)
        crouch = self.trace(x, y, self.crouch, dx, dy) if low or is_ring else None
        if self.same(low, crouch):
            if not self.same(crouch, self.trace(x, y, STANDING, dx, dy)):
                return "crouch"
            normal = crouch[1]
            length = math.hypot(normal.x, normal.y)
            if length < 1e-4 or -(normal.x * dx + normal.y * dy) / length < 0.8:
                return None
            return "standing" if any(self.standing_side(x, y, dx, dy, side) for side in (-1, 1)) else None
        if is_ring:
            reach = is_ring * 2.0
            beams = sum(1 for height in FRAME_HEIGHTS if self.trace(x, y, height, dx, dy, reach))
            if beams >= 2 and not self.trace(x, y, FIRE_OVER, dx, dy, reach):
                return "frame"
        if low and low[1].z <= self.prone_normal:
            behind = low[0] + PRONE_DEPTH
            over = self.trace(x, y, self.prone, dx, dy)
            if (not over or over[0] >= behind) and (not crouch or crouch[0] >= behind):
                return "prone"
        return None

    def run(self):
        """@return {kind: how many places the game's own grid would find, one for each place of a ring}."""
        found = {}
        if not self.parts:
            return found
        boxes = [unreal.SystemLibrary.get_component_bounds(part) for part in self.parts]
        low = [min(getattr(center, axis) - getattr(extent, axis) for center, extent, _ in boxes) for axis in "xyz"]
        high = [max(getattr(center, axis) + getattr(extent, axis) for center, extent, _ in boxes) for axis in "xyz"]
        if high[2] < self.ground + KNEE:
            return found
        width, depth = high[0] - low[0], high[1] - low[1]
        step = max(100.0, max(width, depth) / MAX_GRID_STEPS)
        share = (step / GAME_GRID) ** 2
        for column in range(int((width + 2 * self.reach) / step) + 1):
            for row in range(int((depth + 2 * self.reach) / step) + 1):
                x, y = low[0] - self.reach + column * step, low[1] - self.reach + row * step
                kinds = {self.look(x, y, math.cos(turn * math.pi / 4), math.sin(turn * math.pi / 4), 0.0) for turn in range(8)}
                kinds.discard(None)
                if kinds and self.has_room(x, y):
                    for kind in kinds:
                        found[kind] = found.get(kind, 0.0) + share
        for part in self.parts:
            self.ring(part, found)
        return found

    def measure_trunk(self, part, center, extent):
        """@return (center x, center y, half diagonal) of something thin, or None. A tree is measured at its trunk."""
        if max(extent.x, extent.y) * 2.0 <= TRUNK_WIDTH and extent.z * 2.0 >= KNEE:
            return center.x, center.y, math.hypot(extent.x, extent.y)
        pivot = part.get_world_location()
        if max(extent.x, extent.y) * 2.0 > WIDEST_CROWN or extent.z * 2.0 < self.crouch:
            return None
        if abs(pivot.x - center.x) > extent.x or abs(pivot.y - center.y) > extent.y:
            return None
        length, points = math.hypot(extent.x, extent.y) * 2.0, []
        for turn in range(8):
            dx, dy = math.cos(turn * math.pi / 4), math.sin(turn * math.pi / 4)
            hit = self.trace(pivot.x + dx * length, pivot.y + dy * length, self.crouch, -dx, -dy, length)
            if hit:
                points.append((pivot.x + dx * (length - hit[0]), pivot.y + dy * (length - hit[0])))
        if len(points) < MIN_TRUNK_HITS:
            return None
        low, high = (tuple(choose(point[axis] for point in points) for axis in (0, 1)) for choose in (min, max))
        if max(high[0] - low[0], high[1] - low[1]) > TRUNK_WIDTH:
            return None
        return (low[0] + high[0]) * 0.5, (low[1] + high[1]) * 0.5, math.hypot(high[0] - low[0], high[1] - low[1]) * 0.5

    def ring(self, part, found):
        """The game looks at thin things, such as trunks and hedgehogs, from eight sides instead of from its grid."""
        center, extent, _ = unreal.SystemLibrary.get_component_bounds(part)
        trunk = self.measure_trunk(part, center, extent)
        if trunk is None or center.z + extent.z < self.ground + KNEE:
            return
        distance = trunk[2] + STAND_OFF
        for turn in range(8):
            dx, dy = -math.cos(turn * math.pi / 4), -math.sin(turn * math.pi / 4)
            x, y = trunk[0] - dx * distance, trunk[1] - dy * distance
            kind = self.look(x, y, dx, dy, distance)
            if kind and self.has_room(x, y):
                found[kind] = found.get(kind, 0.0) + 1.0


def _socket_classes():
    parts = [str(_cover_setting(f"M_{name}CoverSocketNamePart")).casefold()
             for name in ("Trench", "Crouch", "StandingLeft", "StandingRight", "Prone")]
    text = " ".join(entry.export_text() for entry in _cover_setting("M_SocketCoverActorClasses"))
    return [unreal.load_class(None, path) for path in re.findall(r'"?(/Game/[^"\',)]+_C)', text)], parts


def _count_sockets(actor):
    """As FindFirstMeshWithSockets: only the first mesh that has any."""
    classes, parts = _socket_classes()
    if not any(unreal.MathLibrary.class_is_child_of(actor.get_class(), cover_class) for cover_class in classes):
        return 0
    for mesh in actor.get_components_by_class(unreal.MeshComponent):
        names = [str(name).casefold() for name in mesh.get_all_socket_names()]
        if names:
            return sum(1 for name in names if any(part and part in name for part in parts))
    return 0


def _read_cover(actor):
    """@return ({kind: places}, True when the Blueprint itself names places)."""
    sockets = _count_sockets(actor)
    provider = actor.get_component_by_class(unreal.RTSCoverProviderComponent)
    points = len(provider.get_editor_property("m_local_cover_points")) if provider else 0
    found = {kind: count for kind, count in (("sockets", sockets), ("points", points)) if count}
    return {**found, **_Scan(actor).run()}, bool(found)


# --------------------------------------------------------------------------------------------------------------- Interface

def _with_actor(path, actor_class, calls, function):
    """Puts the object on the empty map of the editor for a moment, as it is after begin play; nothing is saved."""
    # Not the spawn functions of the editor: they ask the viewport for a place, and it has no size without a graphics card.
    actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(
        unreal.EditorLevelLibrary.get_editor_world(), actor_class, PLACE, unreal.Rotator())
    if actor is None:
        raise RuntimeError(f"cannot place {path}")
    try:
        _apply_begin_play(actor, calls)
        return function(actor)
    finally:
        unreal.EditorLevelLibrary.destroy_actor(actor)


def _finish_meshes(actor):
    """A mesh that the editor has just loaded may still compile, and has no collision until then; asking for its size waits."""
    for component in actor.get_components_by_class(unreal.StaticMeshComponent):
        mesh = component.get_editor_property("static_mesh")
        if mesh:
            mesh.get_num_triangles(0)


def _read_sounds(actor, path, is_destructible, is_crushable):
    """An object whose sounds cannot be read keeps its other badges."""
    try:
        return wb_catalog_sounds.read(actor, _chain(path), is_destructible, is_crushable)
    except Exception as error:
        unreal.log_warning(f"{path}: no sound badges, its sounds cannot be read ({error})")
        return wb_catalog_sounds.Sounds("", "", "")


def _get_sound_bits(sounds):
    return (SOUND_LOOP if sounds.loop else 0) | (SOUND_DESTROYED if sounds.destroyed else 0) \
        | (SOUND_CRUSHED if sounds.crushed else 0)


def read(path, actor_class):
    """@return The Facts of one Blueprint."""
    calls = _begin_play_calls(path)
    world = unreal.EditorLevelLibrary.get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncStaticMeshCompilation 0")
    _with_actor(path, actor_class, calls, _finish_meshes)
    destroyed, crush, (places, is_named) = _with_actor(
        path, actor_class, calls, lambda actor: (_read_destroyed(actor, path), _read_crush(actor, calls), _read_cover(actor)))
    if not is_named and sum(places.values()) < FEW_PLACES:
        # Many objects get a random size or turn, so one look says too little.
        looks = [places] + [_with_actor(path, actor_class, calls, _read_cover)[0] for _ in range(MORE_LOOKS)]
        places = {kind: sum(look.get(kind, 0.0) for look in looks) / len(looks) for kind in set().union(*looks)}
    has_cover = is_named or sum(places.values()) >= MIN_PLACES
    crush_bits = CRUSH_BITS.get(crush[0], 0)
    sounds = _with_actor(path, actor_class, calls, lambda actor: _read_sounds(actor, path, destroyed[0], crush_bits != 0))
    bits = (DESTRUCTIBLE if destroyed[0] else 0) | crush_bits | (COVER if has_cover else 0) | _get_sound_bits(sounds)
    cover = ", ".join(f"{kind} {count:.1f}" for kind, count in sorted(places.items())) or "none"
    heard = ", ".join(f"{kind} {sound}" for kind, sound in zip(sounds._fields, sounds) if sound) or "none"
    return Facts(bits, destroyed[1], f"{crush[0] or 'none'}: {crush[1]}" if crush[1] else "none", cover, heard)


def has_badges(category):
    """Only the Objects palette shows badges: every category before the first one with an owner."""
    return category.value < unreal.WorldBuilderCategory.ENEMY_BUILDINGS.value


def finish_entry(entry, row, actor_class):
    """Called by wb_catalog_build.py for every entry; entries of the other palettes stay without facts. An object that cannot
    be read gets no badges and a warning, so that it does not stop the whole catalog."""
    entry_id, _, category, path, _ = row
    if actor_class is None or not has_badges(category) or not _has_property():
        return
    try:
        facts = read(path, actor_class)
    except Exception as error:
        unreal.log_warning(f"{entry_id}: no badges, its Blueprint cannot be read ({error})")
        return
    if facts.crush.startswith("?") or "UNKNOWN" in facts.crush:
        unreal.log_warning(f"{entry_id}: cannot tell which vehicles crush it ({facts.crush})")
    _found.append((entry_id, category.name, facts))
    entry.set_editor_property("object_facts", facts.bits)


def _has_property():
    """An editor from before the badges can still build the catalog."""
    if not _property:
        try:
            unreal.WorldBuilderCatalogEntry().get_editor_property("object_facts")
            _property.append(True)
        except Exception:
            _property.append(False)
            unreal.log_warning("This editor has no FWorldBuilderCatalogEntry::ObjectFacts: the catalog gets no badges")
    return _property[0]


def write_found():
    """Writes the table of the entries that a build of the catalog has just made."""
    if not _found:
        return []
    rows = list(_found)
    _found.clear()
    return write_table(rows)


def format_row(entry_id, category, facts):
    marks = "".join(letter if facts.bits & bit else "-"
                    for letter, bit in (("D", DESTRUCTIBLE), ("L", LIGHT), ("M", MEDIUM), ("H", HEAVY), ("C", COVER),
                                        ("o", SOUND_LOOP), ("d", SOUND_DESTROYED), ("c", SOUND_CRUSHED)))
    return f"{entry_id:28} {category:15} {marks}  {facts.destroyed:28} {facts.crush:44} {facts.cover:44} {facts.sounds}"


def write_table(rows=None, table=TABLE):
    """Lists all objects of the Objects palette, or the given (id, category name, facts) rows."""
    if rows is None:
        import wb_catalog_build
        rows = [(row[0], row[2].name, read(row[3], unreal.EditorAssetLibrary.load_blueprint_class(row[3])))
                for row in wb_catalog_build.ENTRIES if has_badges(row[2])]
    os.makedirs(os.path.dirname(table), exist_ok=True)
    with open(table, "w", encoding="utf-8") as file:
        file.write("D destructible, L M H crushed by light, medium and heavy vehicles, C gives cover, o continuous sound, d sound\n"
                   "when destroyed, c sound when crushed. Then: health; lightest vehicle and where that is set; places for cover:\n"
                   "sockets and points of the Blueprint, places of the scan; the sounds\n")
        file.writelines(format_row(*row).rstrip() + "\n" for row in rows)
    print(f"{len(rows)} objects in {table}")
    return rows
