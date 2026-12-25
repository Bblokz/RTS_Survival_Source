"""Reads from the Blueprints which sounds an object makes: one that never stops, one when it is destroyed, one when a vehicle
crushes it. wb_catalog_facts.py calls it for every object of the Objects palette and turns the answer into badges.

Where the game decides it:
  continuous  an audio component of the actor or of its child actors that starts by itself or in begin play, or a sound that
              begin play starts, when that sound loops.
  destroyed   what the Blueprint's death event reaches for any death but Scavenging, with the events that follow a collapse;
              the collapse sound of a wall damage component and the breach sound of a wall that crumbles when it dies; the
              crush effect of a crop field. A resource never dies: there it is the sound of its last harvest.
  crushed     the same death event with Scavenging, which is how the native class reports a crush; the sound given to
              ConfigureVerticalCollapse for objects that tip over; the breach sound of a wall.

A sound counts when a call that the event reaches gets one, directly, in a struct, from a variable or from the caller of the
function. Explosions count when they are asked to play theirs. Only the running game knows some choices (a random one, or a
macro): there every way counts, so an object that sometimes makes a sound is an object that makes a sound.
"""
import re
from collections import namedtuple

import unreal

SOUND_CLASSES = ("SoundCue", "SoundWave", "MetaSoundSource")
SOUND_IN_TEXT = re.compile(r"Sound(?:Cue|Wave|Source)'\"?([^'\"]+)")
# INDEFINITELY_LOOPING_DURATION of SoundNode.h is 10000 seconds.
LOOP_SECONDS = 9999.0
# Calls inside calls, and wires from node to node.
MAX_DEPTH = 24

CRUSH = "Scavenging"
DEATHS = ("Kinetic", "FireOrLaser", "Radiation")
# The native call that starts a collapse, and the event that follows it.
LATER_EVENTS = {"CollapseMesh": "BP_OnMeshCollapsed", "VerticalDestruction": "BP_OnVerticalDestructionComplete"}
TIMERS = ("K2_SetTimer", "K2_SetTimerForNextTick")
STARTS_COMPONENT = ("Play", "FadeIn", "Activate", "SetActive")
# Native calls that play a sound which they got before: from ConfigureVerticalCollapse, and from the wall damage component.
TIP_OVER, BREAK_UP = "VerticalCollapseInRandomDirection", "CollapseIntoPieces"
# Where a graph, a function or a macro takes what its caller gives.
ENTRANCES = ("K2Node_FunctionEntry", "K2Node_Event", "K2Node_Tunnel")

# The name of one sound for each kind, or "" when the object makes none.
Sounds = namedtuple("Sounds", "loop destroyed crushed")
# One call of a function: where its graph is, and the call with its own frame, to look up the arguments.
_Frame = namedtuple("_Frame", "level graph caller call trail")


def _simple(value):
    """@return The same text for FireOrLaser, ERTSDeathType::FireOrLaser and FIRE_OR_LASER."""
    return re.sub(r"[^a-z0-9]", "", str(value).split("::")[-1].lower())


def is_sound(path):
    """@return Whether the asset at this path is a sound, without loading it."""
    if not path.startswith("/Game"):
        return False
    data = unreal.EditorAssetLibrary.find_asset_data(path.split(":")[0])
    return data.is_valid() and str(data.asset_class_path.asset_name) in SOUND_CLASSES


def is_loop(sound):
    if isinstance(sound, unreal.SoundWave):
        return sound.get_editor_property("looping")
    return sound.get_editor_property("duration") >= LOOP_SECONDS


def _sound_in(value):
    """@return The path of a sound in the value of a property, also inside a struct or an array."""
    if isinstance(value, unreal.SoundBase):
        return value.get_path_name()
    if isinstance(value, unreal.StructBase):
        found = SOUND_IN_TEXT.search(value.export_text())
        return found[1] if found else ""
    if isinstance(value, unreal.Array):
        return next(filter(None, map(_sound_in, value)), "")
    return ""


class SoundWalk:
    """Follows one event through the graphs of the Blueprint, its functions and its parents, and keeps the sounds on the way."""

    def __init__(self, chain, read_default, own_sounds, death=""):
        """
        @param chain The graphs of the Blueprint and of its parents, the object itself first.
        @param read_default Gives the value of a variable of the object by its name, or None.
        @param own_sounds The sounds that TIP_OVER and BREAK_UP play; begin play fills in the first one.
        @param death The death type that the event gets.
        """
        self.chain, self.read_default, self.own_sounds, self.death = chain, read_default, own_sounds, death
        self.sounds, self.started, self.crush_ways, self.seen, self.later = [], set(), set(), set(), set()

    def run(self, name, level=0, caller=None, call=None):
        """@return Whether the Blueprint or a parent has an event, function or macro with this name."""
        for index in range(level, len(self.chain)):
            start = find_start(self.chain[index], name) or _find_macro(self.chain[index], name)
            if start:
                trail = caller.trail + (id(call),) if caller else ()
                if len(trail) < MAX_DEPTH:
                    self._follow(_Frame(index, start[0], caller, call, trail), start[1])
                return True
        return False

    def run_death(self):
        """The death event, and what comes after the collapses that it starts."""
        self.run("BP_OnUnitDies")
        self.run_later()

    def run_later(self):
        for event in sorted(self.later):
            self.run(event)

    def _follow(self, frame, first):
        nodes, waiting = self.chain[frame.level][frame.graph], [first]
        while waiting:
            node = waiting.pop(0)
            data = nodes.get(node)
            key = (frame.level, frame.graph, node, frame.trail)
            if data is None or key in self.seen:
                continue
            self.seen.add(key)
            if node.startswith("K2Node_CallParentFunction"):
                self.run(data["member"], frame.level + 1, frame, data)
            elif node.startswith("K2Node_MacroInstance"):
                self.run(data["member"], 0, frame, data)
            elif node.startswith("K2Node_CallFunction") and not data["disabled"]:
                if not self.run(data["member"], 0, frame, data):
                    self._call_native(frame, data)
            for pin in self._choose_ways(frame, node, data):
                waiting += pin["links"]

    def _call_native(self, frame, data):
        member, pins = data["member"], data["pins"]
        if member in LATER_EVENTS:
            self.later.add(LATER_EVENTS[member])
        if member in TIMERS and pins.get("FunctionName", {}).get("value"):
            self.run(pins["FunctionName"]["value"])
            return
        if member in STARTS_COMPONENT and "self" in pins:
            nodes = self.chain[frame.level][frame.graph]
            self.started.update(nodes[link]["member"] for link in pins["self"]["links"] if link in nodes)
            return
        if member == "SetupCrushDestructionOverlap":
            # A node from before this pin existed uses the first way, an impulse, which has no sound of its own.
            self.crush_ways.add(self._value(frame, pins["CrushDeathType"]) if "CrushDeathType" in pins else "")
            return
        sound = next(filter(None, (self._sound(frame, pin) for pin in pins.values() if not pin["output"])), "")
        if member == "ConfigureVerticalCollapse":
            self.own_sounds[TIP_OVER] = sound
            return
        # Pieces fall in silence when their wall stays.
        is_silent = member == BREAK_UP and self._value(frame, pins["bHideAndDestroyOwner"]) == "false"
        if member in self.own_sounds and not is_silent:
            sound = self.own_sounds[member]
        if "Explosion" in member and "bPlaySound" in pins:
            sound = "" if self._value(frame, pins["bPlaySound"]) in ("", "false") else "explosion"
        if sound:
            self.sounds.append(sound)

    def _choose_ways(self, frame, node, data):
        """@return The pins where the flow goes on; every way when only the running game knows which one."""
        ways = {name: pin for name, pin in data["pins"].items() if pin["exec_out"]}
        if node.startswith("K2Node_IfThenElse"):
            value = self._value(frame, data["pins"]["Condition"])
            if value is not None:
                return [ways["then" if value == "true" else "else"]]
        if node.startswith("K2Node_SwitchEnum"):
            value = self._value(frame, data["pins"]["Selection"])
            if value is not None:
                chosen = [pin for name, pin in ways.items() if _simple(name) == value]
                return chosen or [pin for name, pin in ways.items() if name == "Default"]
        return list(ways.values())

    def _value(self, frame, pin, depth=0):
        """@return The bool or enum on a pin as simple text; None when only the running game knows it."""
        if not pin["sources"]:
            return _simple(pin["value"] or "")
        node, source = pin["sources"][0]
        data = self.chain[frame.level][frame.graph].get(node)
        if data is None or depth > MAX_DEPTH:
            return None
        pins = data["pins"]
        if node.startswith("K2Node_VariableGet"):
            value = self.read_default(data["member"])
            return None if value is None or not data["member"] else _simple(getattr(value, "name", value))
        if node.startswith(ENTRANCES):
            return self._argument(frame, pins, source, depth)
        if node.startswith("K2Node_Knot"):
            return self._value(frame, pins["InputPin"], depth + 1)
        if data["member"] == "Not_PreBool":
            value = self._value(frame, pins["A"], depth + 1)
            return None if value is None else _simple(value != "true")
        if node.startswith("K2Node_EnumEquality") or data["member"] in ("EqualEqual_ByteByte", "BooleanAND", "BooleanOR"):
            return self._compare(frame, node, data, depth)
        return None

    def _argument(self, frame, pins, source, depth):
        name = next((name for name, pin in pins.items() if pin["id"] == source), None)
        if frame.caller is not None and name in frame.call["pins"]:
            return self._value(frame.caller, frame.call["pins"][name], depth + 1)
        return _simple(self.death) if name == "DeathType" and self.death else None

    def _compare(self, frame, node, data, depth):
        first, second = (self._value(frame, data["pins"][name], depth + 1) for name in ("A", "B"))
        if data["member"] in ("BooleanAND", "BooleanOR"):
            deciding = "false" if data["member"] == "BooleanAND" else "true"
            if deciding in (first, second):
                return deciding
            return None if None in (first, second) else first
        return None if None in (first, second) else _simple(first == second)

    def _sound(self, frame, pin, depth=0):
        """@return The path of a sound that reaches this pin, or ""."""
        if pin["object"] and is_sound(pin["object"]):
            return pin["object"]
        if depth > MAX_DEPTH:
            return ""
        for node, source in pin["sources"]:
            data = self.chain[frame.level][frame.graph].get(node)
            sound = self._sound_from(frame, node, data, source, depth) if data else ""
            if sound:
                return sound
        return ""

    def _sound_from(self, frame, node, data, source, depth):
        pins = data["pins"]
        if node.startswith("K2Node_VariableGet"):
            return _sound_in(self.read_default(data["member"]))
        if node.startswith(ENTRANCES):
            name = next((name for name, pin in pins.items() if pin["id"] == source), None)
            if frame.caller is None or name not in frame.call["pins"]:
                return ""
            return self._sound(frame.caller, frame.call["pins"][name], depth + 1)
        return next(filter(None, (self._sound(frame, pin, depth + 1) for pin in pins.values() if not pin["output"])), "")


def find_start(graphs, name):
    """@return (graph, node) where the event or function with this name begins, or None."""
    for graph, nodes in graphs.items():
        for node, data in nodes.items():
            if data["disabled"] or data["member"] != name:
                continue
            if node.startswith("K2Node_Event") or (graph == name and node.startswith("K2Node_FunctionEntry")):
                return graph, node
    return None


def _find_macro(graphs, name):
    """@return As find_start, for a macro of the Blueprint itself; the macros of the engine make no sounds."""
    for node, data in graphs.get(name, {}).items():
        if node.startswith("K2Node_Tunnel") and any(pin["exec_out"] for pin in data["pins"].values()):
            return name, node
    return None


# ------------------------------------------------------------------------------------------------------ Native components

def _get(owner, *names):
    """@return A property inside structs, such as settings.breach_sound of a component."""
    for name in names:
        owner = owner.get_editor_property(name)
    return owner


def _read_walls(actor):
    """@return (sound when destroyed, sound when a vehicle breaks through) of the wall components."""
    destroyed, crushed = "", ""
    for kind in (unreal.WallHoleDamageComponent, unreal.WallChunkDamageComponent):
        wall = actor.get_component_by_class(kind)
        if wall and _get(wall, "collapse_settings", "collapse_into_chunks_on_death"):
            destroyed = destroyed or _sound_in(_get(wall, "collapse_settings", "collapse_sound"))
    breach = actor.get_component_by_class(unreal.WallTankBreachComponent)
    if breach:
        crushed = _sound_in(_get(breach, "settings", "breach_sound"))
        if _get(breach, "settings", "crumble_in_place_on_death"):
            destroyed = destroyed or crushed
    # A crushed object without a breach component dies too, and its wall component falls with it.
    return destroyed, crushed or destroyed


def _read_last_harvest(actor, chain, read_default):
    depletion = actor.get_component_by_class(unreal.ResourceDepletionComponent)
    if depletion and _get(depletion, "settings", "handle_empty_instead_of_blueprint"):
        return _sound_in(_get(depletion, "settings", "empty_collapse_fx"))
    walk = SoundWalk(chain, read_default, {})
    walk.run("BP_OnResourceStorageEmpty")
    walk.run_later()
    return next(iter(walk.sounds), "")


def _read_loop(actor, setup):
    for owner in [actor] + list(actor.get_all_child_actors(True)):
        for component in owner.get_components_by_class(unreal.AudioComponent):
            sound = component.get_editor_property("sound")
            starts = component.get_editor_property("auto_activate") or component.get_name() in setup.started
            if sound and starts and is_loop(sound):
                return sound.get_path_name()
    for path in setup.sounds:
        sound = unreal.load_asset(path) if path.startswith("/Game") else None
        if sound and is_loop(sound):
            return path
    return ""


# --------------------------------------------------------------------------------------------------------------- Interface

def read(actor, chain, is_destructible, is_crushable):
    """
    @param actor The object on the map, after its construction script.
    @param chain The graphs of its Blueprint and of the parents, from wb_catalog_facts.
    @param is_destructible, is_crushable A sound that nothing can set off does not count.
    @return The Sounds.
    """
    def read_default(name):
        try:
            return actor.get_editor_property(name)
        except Exception:
            return None

    wall = actor.get_component_by_class(unreal.WallHoleDamageComponent)
    setup = SoundWalk(chain, read_default, {BREAK_UP: _sound_in(_get(wall, "collapse_settings", "collapse_sound")) if wall else ""})
    setup.run("UserConstructionScript")
    setup.run("ReceiveBeginPlay")
    if isinstance(actor, unreal.CrushableCropFieldActor):
        destroyed = crushed = _sound_in(_get(actor, "crush_fx", "collapse_sfx"))
    else:
        destroyed, crushed = _read_walls(actor)
        destroyed = destroyed or _read_death(chain, read_default, setup, DEATHS)
        crushed = crushed or _read_death(chain, read_default, setup, (CRUSH,))
        if not crushed and _simple("VerticalCollapse") in setup.crush_ways:
            crushed = setup.own_sounds.get(TIP_OVER, "")
    destroyed = (destroyed if is_destructible else "") or _read_last_harvest(actor, chain, read_default)
    crushed = crushed if is_crushable else ""
    return Sounds(*(path.split(".")[-1] for path in (_read_loop(actor, setup), destroyed, crushed)))


def _read_death(chain, read_default, setup, deaths):
    for death in deaths:
        walk = SoundWalk(chain, read_default, setup.own_sounds, death)
        walk.run_death()
        if walk.sounds:
            return walk.sounds[0]
    return ""
