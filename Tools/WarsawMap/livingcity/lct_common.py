"""Small helpers of the Warsaw living city scripts (editor side): paths, materials, imports, Blueprint templates. Only writes below HOME."""
import json
import os
import sys
import time

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
TOOL = ROOT + "Source/Tools/WarsawMap/livingcity"
if TOOL not in sys.path:
    sys.path.insert(0, TOOL)
import motion      # noqa: E402

SAVED = ROOT + "Saved/Warsaw/livingcity/"
MODELS = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawLivingCity/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity"
MESHES, MATERIALS, SOUNDS, VAT, ATMO = (HOME + "/" + f for f in ("Meshes", "Materials", "Sounds", "Vat", "Atmosphere"))
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
ASSETS, MEL, TOOLS = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
ERRORS = []


def log(*a): unreal.log_warning("WARLCT " + " ".join(str(x) for x in a))


def error(*a):
    ERRORS.append(" ".join(str(x) for x in a)); log("ERROR", ERRORS[-1][:1500])


def setp(o, **values):
    for k, v in values.items(): o.set_editor_property(k, v)
    return o


def save(path):
    assert path.startswith(HOME + "/"), path
    ok = ASSETS.save_asset(path, only_if_is_dirty=False)
    if not (ok and os.path.exists(path.replace("/Game/", ROOT + "Content/") + ".uasset")): error("not saved", path, ok)


def held(paths, minutes=float(os.environ.get("WAR_LCT_HELD_MIN", 8))):
    """Waits until no program holds these files, then goes on; ends the script if they stay held. Call it before anything is loaded: a package that this editor has loaded keeps its own file open and looks held."""
    files = [p.replace("/Game/", ROOT + "Content/") + ".uasset" for p in paths]; end = time.time() + 60 * minutes
    while True:
        busy = []
        for f in files:
            try: open(f, "r+b").close()
            except FileNotFoundError: pass
            except OSError: busy.append(os.path.basename(f))
        if not busy: log("FREE", len(files), "files", time.strftime("%H:%M:%S")); return
        if time.time() > end: error("held", busy[:5]); log("DONE held errors: 1"); raise SystemExit
        time.sleep(2)


def get_or_make(name, folder, cls, factory):
    path = folder + "/" + name
    return unreal.load_asset(path) if ASSETS.does_asset_exist(path) else TOOLS.create_asset(name, folder, cls, factory)


def own_copy(source, path):
    if not ASSETS.does_asset_exist(path): ASSETS.duplicate_asset(source, path)
    return unreal.load_asset(path)


def import_file(filename, folder, name, options=None):
    task = unreal.AssetImportTask(); task.filename, task.destination_path, task.destination_name = filename, folder, name
    task.automated, task.replace_existing, task.save = True, True, False
    if options: task.options = options
    TOOLS.import_asset_tasks([task]); asset = unreal.load_asset(folder + "/" + name)
    if asset is None: raise RuntimeError("import made nothing: " + filename)
    return asset


# ---- material graphs ----------------------------------------------------------------------------------------------------
def fresh_material(name):
    m = get_or_make(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(20):
        if MEL.get_num_material_expressions(m) == 0: break
        MEL.delete_all_material_expressions(m)
    return m


def node(m, cls, x, y, **props): return setp(MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y), **props)


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in): raise RuntimeError("link failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def primitive_data(m, name, slot, x, y): return node(m, "ScalarParameter", x, y, parameter_name=name, default_value=0.0, use_custom_primitive_data=True, primitive_data_index=slot)


def custom(m, x, y, code, out, inputs, text):
    c, pins = node(m, "Custom", x, y, code=code, output_type=out, description=text), []
    for name, _s, _o in inputs: pins.append(setp(unreal.CustomInput(), input_name=name))
    c.set_editor_property("inputs", pins)
    for name, source, o in inputs: link(source, o, c, name)
    return c


def wire_wpo(m, vector):
    world = node(m, "Transform", -650, 800, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(vector, "", world, ""); lib = unreal.NomadicDeployEditorLibrary
    if not lib.connect_world_position_offset(world, ""): raise RuntimeError("World Position Offset not wired")
    lib.refresh_material(m); MEL.recompile_material(m); log(m.get_name(), "WPO", lib.describe_world_position_offset(m))


def instance(name, parent, scalars=None, textures=None, vectors=None, opaque=None, two_sided=None):
    mi = get_or_make(name, MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); MEL.set_material_instance_parent(mi, parent)
    for k, v in (scalars or {}).items(): MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items(): MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
        if v is None or MEL.get_material_instance_texture_parameter_value(mi, k) != v: error("texture not set", name, k)
    o = mi.get_editor_property("base_property_overrides")
    if opaque: setp(o, override_blend_mode=True, blend_mode=unreal.BlendMode.BLEND_OPAQUE)
    if two_sided is not None: setp(o, override_two_sided=True, two_sided=two_sided)
    mi.set_editor_property("base_property_overrides", o); MEL.update_material_instance(mi); save(MATERIALS + "/" + name)
    return mi


# ---- Blueprints -----------------------------------------------------------------------------------------------------------
def d(cat, act, **args):
    raw = unreal.UECPScriptBridge.dispatch(cat, act, json.dumps(args))
    try: j = json.loads(raw)
    except Exception: j = {"ok": False, "raw": raw}      # noqa: BLE001
    if not j.get("ok", False) or j.get("error"): error(cat + "." + act, args.get("blueprint_path") or args.get("blueprint"), args.get("function", ""), raw[:1100])
    return j


def templates(path):
    sds, lib, result = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary, {}; bp = unreal.load_asset(path)
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        data = lib.get_data(h); obj = lib.get_object_for_blueprint(data, bp)      # the child's own copy, not the parent's
        if obj is not None: result[str(lib.get_variable_name(data))] = obj
    return result


def make_bp(name, parent, folder=HOME):
    """New, or the one that is there: a placed Blueprint must keep its class."""
    path = folder + "/" + name
    if not ASSETS.does_asset_exist(path): TOOLS.create_asset(name, folder, unreal.Blueprint, setp(unreal.BlueprintFactory(), parent_class=parent))
    return path


def generated(path): return unreal.load_object(None, path + "." + path.rsplit("/", 1)[1] + "_C")


def compile_bp(path):
    r = d("asset_management", "compile_blueprint", blueprint_path=path); return r


def quiet(c, shadow=False):
    c.set_collision_profile_name("NoCollision"); c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    setp(c, can_ever_affect_navigation=False, cast_shadow=shadow, generate_overlap_events=False)
