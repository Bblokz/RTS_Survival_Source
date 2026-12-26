"""Moves a copy of a Blueprint under another parent without losing its component settings.

A reparent drops what a Blueprint changed on inherited components, because those changes are stored under the old parent's name. The
helpers copy them back from the original and compare. Same way as OreMountainsMission/build_convoy_assets.py, which runs on import.
"""
import re
import warnings

import unreal

SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
ADDRESS = re.compile(r"\(0x[0-9A-Fa-f]+\)")
# Different as text although they mean the same, or worked out by the engine.
IGNORED = {"body_instance", "lighting_channels", "relative_translation", "skeletal_mesh", "skinned_asset", "animation_data", "shape_color"}


def templates(blueprint):
    """{component name: its template in this Blueprint}"""
    out = {}
    for handle in SDS.k2_gather_subobject_data_for_blueprint(blueprint):
        data = SDL.get_data(handle)
        name = str(SDL.get_variable_name(data))
        if name != "None" and name not in out:
            out[name] = SDL.get_object_for_blueprint(data, blueprint)
    return out


def root(blueprint):
    """@return The template of the root component, for a vehicle its physics body."""
    for handle in SDS.k2_gather_subobject_data_for_blueprint(blueprint):
        data = SDL.get_data(handle)
        if SDL.is_root_component(data):
            return SDL.get_object_for_blueprint(data, blueprint)
    raise RuntimeError(blueprint.get_name() + " has no root")


def _names(obj):
    names = []
    for name in dir(obj):
        if name.startswith(("_", "on_")) or "guid" in name:
            continue
        with warnings.catch_warnings():
            warnings.simplefilter("error", DeprecationWarning)
            try:
                obj.get_editor_property(name)
            except Exception:
                continue
        names.append(name)
    return names


def _same(a, b):
    try:
        if a == b:
            return True
    except Exception:
        pass
    return ADDRESS.sub("", str(a)) == ADDRESS.sub("", str(b))


def _belongs_to(value, package):
    if isinstance(value, unreal.ActorComponent):
        return True
    try:
        return isinstance(value, unreal.Object) and value.get_outermost() == package
    except Exception:
        return True


def _copy(source, target, package):
    for name in _names(source):
        try:
            value = source.get_editor_property(name)
            if not _same(value, target.get_editor_property(name)) and not _belongs_to(value, package):
                target.set_editor_property(name, value)
        except Exception:
            continue                                    # read-only; differences() names what is left


def _pairs(source, target):
    ours = templates(target)
    pairs = [(name, theirs, ours.get(name)) for name, theirs in templates(source).items() if theirs is not None]
    defaults = [unreal.get_default_object(bp.generated_class()) for bp in (source, target)]
    return pairs + [("class defaults", defaults[0], defaults[1])]


def copy_settings(source, target):
    for _name, theirs, ours in _pairs(source, target):
        if ours is not None:
            _copy(theirs, ours, source.get_outermost())


def differences(source, target):
    out = []
    for name, theirs, ours in _pairs(source, target):
        if ours is None:
            out.append(name + " is missing")
            continue
        for key in _names(theirs):
            try:
                a, b = theirs.get_editor_property(key), ours.get_editor_property(key)
            except Exception:
                continue
            if key not in IGNORED and not _same(a, b) and not _belongs_to(a, source.get_outermost()):
                out.append("%s.%s" % (name, key))
    return out


def _handle(blueprint, name):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(blueprint):
        if str(SDL.get_variable_name(SDL.get_data(handle))) == name:
            return handle
    raise RuntimeError("%s has no %s" % (blueprint.get_name(), name))


def add_component(blueprint, native, name, below=None):
    """@return The template of this component, added below the root (or the component <below>) when the Blueprint does not have it."""
    found = templates(blueprint).get(name)
    if found is not None:
        return found
    parent = _handle(blueprint, below) if below else SDS.k2_gather_subobject_data_for_blueprint(blueprint)[0]
    handle, failure = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent, new_class=native, blueprint_context=blueprint))
    if not failure.is_empty():
        raise RuntimeError("%s: %s" % (name, failure))
    SDS.rename_subobject(handle, unreal.Text(name))
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    return templates(blueprint)[name]
