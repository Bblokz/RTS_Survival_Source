"""Builds every asset of the Paris living objects (headless, can be run again).

    sh Source/Tools/ParisMap/living/run_headless.sh D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living/living_build.py build

Before it: living_textures.py, living_sounds.py, and generate_paris_living.py in Blender.
Env LIV_ONLY = comma list of textures,materials,meshes,sounds,blueprints (default all). Only touches HOME below.
"""
import json
import os
import sys
import traceback

import unreal

TOOL = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living"
if TOOL not in sys.path:
    sys.path.insert(0, TOOL)
import living_motion as motion      # noqa: E402

ROOT = "D:/UE5Projects/RTS_Survival/"
SAVED = ROOT + "Saved/Paris/living/"
FBX = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisLiving/FBX/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living"
MESHES, MATERIALS, SOUNDS = HOME + "/Meshes", HOME + "/Materials", HOME + "/Sounds"
ATM = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/"
CLOCK = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/Motion/MF_BF_MotionClock"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
FIRE_WAVE = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_BusFire"
ONLY = [s for s in os.environ.get("LIV_ONLY", "textures,materials,meshes,sounds,blueprints").split(",") if s]

ASSETS, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
REPORT = {"errors": []}

# attenuation: distance from the ground ear (6-15 m above the camera's ground point), cm
ATT = {"Att_ParisLiving_Faint": (900.0, 1500.0), "Att_ParisLiving": (1200.0, 2400.0), "Att_ParisLiving_Large": (2200.0, 3600.0)}
# object: mesh, sound, attenuation, volume, sound height, shadow, max draw distance, bounds padding (x, y, z), voices of its kind
OBJECTS = {
    "TowerGirder": ("TowerGirder", "TowerGirder", "Att_ParisLiving_Large", 0.80, -300, False, 22000, (60, 60, 20), 1),
    "TowerCables": ("TowerCables", None, None, 0, 0, False, 16000, (130, 130, 20), 0),
    "Awning": ("Awning", "Awning", "Att_ParisLiving", 0.55, -60, False, 14000, (60, 30, 60), 2),
    "TerraceCanopy": ("TerraceCanopy", "Awning", "Att_ParisLiving", 0.55, 250, True, 14000, (30, 30, 30), 2),
    "Carousel": ("Carousel", "Carousel", "Att_ParisLiving_Large", 0.80, 150, True, 24000, (40, 40, 40), 1),
    "LampCluster": ("LampCluster", "Lamp", "Att_ParisLiving_Faint", 0.55, 380, True, 14000, (40, 40, 20), 2),
    "MetroSign": ("MetroSign", "MetroSign", "Att_ParisLiving", 0.65, 230, True, 14000, (20, 40, 40), 1),
    "QuarantineFlag": ("QuarantineFlag", "Flag", "Att_ParisLiving_Faint", 0.55, 430, False, 16000, (20, 60, 20), 2),
    "PennantLine": ("PennantLine", None, None, 0, 0, False, 12000, (40, 20, 20), 0),
    "VentFan": ("VentFan", "VentFan", "Att_ParisLiving", 0.70, 160, True, 14000, (20, 20, 20), 2),
    "SedativePump": ("SedativePump", "Pump", "Att_ParisLiving", 0.75, 110, True, 14000, (10, 10, 40), 2),
    "SludgeBubbles": ("SludgeBubbles", "Sludge", "Att_ParisLiving", 0.70, 60, False, 12000, (10, 10, 10), 2),
    "ShutterPair": ("ShutterPair", "Shutter", "Att_ParisLiving", 0.80, 110, False, 14000, (70, 70, 20), 2),
    "StopBell": ("StopBell", "StopBell", "Att_ParisLiving_Faint", 0.50, 270, True, 14000, (30, 40, 20), 1),
    "PigeonRow": ("PigeonRow", "Pigeons", "Att_ParisLiving", 0.55, 30, False, 9000, (12, 12, 12), 1),
    "FireBarrel": ("FireBarrel", "FIRE", "Att_ParisLiving", 0.60, 110, True, 14000, (0, 0, 0), 2),
}


def log(*a):
    unreal.log("PARLIV " + " ".join(str(x) for x in a))


def error(*a):
    REPORT["errors"].append(" ".join(str(x) for x in a))
    log("ERROR", *a)


def save(path):
    ok = ASSETS.save_asset(path, only_if_is_dirty=False)
    disk = os.path.exists(path.replace("/Game/", ROOT + "Content/") + ".uasset")
    if not (ok and disk):
        error("not saved", path, ok, disk)


def get_or_make(name, folder, cls, factory):
    path = folder + "/" + name
    if ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    return TOOLS.create_asset(name, folder, cls, factory)


def import_file(filename, folder, name, options=None):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = filename, folder, name
    task.automated, task.replace_existing, task.save = True, True, False
    if options:
        task.options = options
    TOOLS.import_asset_tasks([task])
    asset = unreal.load_asset(folder + "/" + name)
    if asset is None:
        raise RuntimeError("import made nothing: " + filename)
    return asset


# ---- materials --------------------------------------------------------------------------------------------------------
def build_textures():
    t = import_file(SAVED + "textures/T_ParisLiving_Atlas.png", MATERIALS, "T_ParisLiving_Atlas")
    t.set_editor_property("srgb", True)
    t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    save(MATERIALS + "/T_ParisLiving_Atlas")


def node(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("link failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def build_materials():
    m = get_or_make("M_ParisLiving", MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(20):
        if MEL.get_num_material_expressions(m) == 0:
            break
        MEL.delete_all_material_expressions(m)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    tex = node(m, "TextureSampleParameter2D", -1000, 0, parameter_name="Atlas", texture=unreal.load_asset(MATERIALS + "/T_ParisLiving_Atlas"))
    tint = node(m, "VectorParameter", -1000, -250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    colour = node(m, "Multiply", -650, -100)
    link(tex, "RGB", colour, "A")
    link(tint, "", colour, "B")
    MEL.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    for k, (name, value, prop) in enumerate((("Roughness", 0.85, unreal.MaterialProperty.MP_ROUGHNESS), ("Specular", 0.35, unreal.MaterialProperty.MP_SPECULAR),
                                             ("Metallic", 0.0, unreal.MaterialProperty.MP_METALLIC))):
        MEL.connect_material_property(node(m, "ScalarParameter", -650, 100 + 110 * k, parameter_name=name, default_value=value), "", prop)

    clock = node(m, "MaterialFunctionCall", -1400, 1300)
    clock.set_material_function(unreal.load_asset(CLOCK))
    phase = node(m, "ScalarParameter", -1400, 1150, parameter_name="PhaseSeconds", default_value=0.0)
    phase.set_editor_property("use_custom_primitive_data", True)
    phase.set_editor_property("primitive_data_index", motion.PHASE_SLOT)
    inputs = [(n, node(m, "TextureCoordinate", -1400, 550 + 90 * k, coordinate_index=2 + k), "") for k, n in enumerate("ABCDE")]
    inputs += [("L", node(m, "LocalPosition", -1400, 1000), ""), ("T", node(m, "Time", -1400, 1080), ""), ("Phase", phase, ""),
               ("Gate", clock, "Gate"), ("Run", clock, "Running")]
    c = node(m, "Custom", -950, 800, code=motion.HLSL, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description="Paris living motion (living_motion.py)")
    pins = []
    for name, _s, _o in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    c.set_editor_property("inputs", pins)
    for name, source, out in inputs:
        link(source, out, c, name)
    world = node(m, "Transform", -650, 800, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                 transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(c, "", world, "")
    lib = unreal.NomadicDeployEditorLibrary
    if not lib.connect_world_position_offset(world, ""):
        raise RuntimeError("World Position Offset not wired")
    lib.refresh_material(m)
    MEL.recompile_material(m)
    log("WPO", lib.describe_world_position_offset(m))
    save(MATERIALS + "/M_ParisLiving")
    for name, scalars, tint_value, opaque in (("MI_PAR_LIV_Solid", {"Roughness": 0.82}, (1, 1, 1, 1), True), ("MI_PAR_LIV_Cloth", {"Roughness": 0.95, "Specular": 0.15}, (1, 1, 1, 1), False),
                                              ("MI_PAR_LIV_Sludge", {"Roughness": 0.30, "Specular": 0.5}, (1.15, 0.80, 1.35, 1), True)):
        mi = get_or_make(name, MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, m)
        for k, v in scalars.items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, v)
            if abs(MEL.get_material_instance_scalar_parameter_value(mi, k) - v) > 1e-4:
                error("scalar not set", name, k)
        MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint_value))
        if opaque:
            o = mi.get_editor_property("base_property_overrides")
            for k, v in (("override_blend_mode", True), ("blend_mode", unreal.BlendMode.BLEND_OPAQUE), ("override_two_sided", True), ("two_sided", False)):
                o.set_editor_property(k, v)
            mi.set_editor_property("base_property_overrides", o)
        MEL.update_material_instance(mi)
        save(MATERIALS + "/" + name)


# ---- meshes -----------------------------------------------------------------------------------------------------------
def build_meshes():
    info = json.load(open(FBX + "../build_info.json"))
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False), ("import_animations", False),
                 ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
        ui.set_editor_property(k, v)
    data = ui.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False), ("remove_degenerates", False),
                 ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
        data.set_editor_property(k, v)
    pads = {o[0]: o[7] for o in OBJECTS.values()}
    REPORT["meshes"] = {}
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for name in info:
            import_file(FBX + name + ".FBX", MESHES, name, ui)
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name, want in info.items():
        mesh = unreal.load_asset(MESHES + "/" + name)
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            slot_name = str(slot.get_editor_property("imported_material_slot_name"))
            mesh.set_material(i, unreal.load_asset(MATERIALS + "/" + slot_name.replace("M_PAR_LIV_", "MI_PAR_LIV_")))
        settings = sms.get_lod_build_settings(mesh, 0)
        for k, v in (("use_full_precision_u_vs", True), ("generate_lightmap_u_vs", False), ("recompute_normals", False), ("remove_degenerates", False)):
            settings.set_editor_property(k, v)
        sms.set_lod_build_settings(mesh, 0, settings)
        if want["tris"] > 2000:
            options = unreal.StaticMeshReductionOptions()
            options.set_editor_property("auto_compute_lod_screen_size", False)
            options.set_editor_property("reduction_settings", [unreal.StaticMeshReductionSettings(1.0, 1.0), unreal.StaticMeshReductionSettings(0.5, 0.22), unreal.StaticMeshReductionSettings(0.25, 0.10)])
            sms.set_lods(mesh, options)
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
        sms.remove_collisions(mesh)
        body = mesh.get_editor_property("body_setup")
        if body is not None:
            inst = body.get_editor_property("default_instance")
            inst.set_editor_property("collision_profile_name", "NoCollision")
            body.set_editor_property("default_instance", inst)
        mesh.set_editor_property("light_map_coordinate_index", 1)
        pad = unreal.Vector(*[float(v) for v in pads[name.replace("SM_PAR_LIV_", "")]])
        mesh.set_editor_property("positive_bounds_extension", pad)
        mesh.set_editor_property("negative_bounds_extension", pad)
        mesh.modify()
        save(MESHES + "/" + name)
        box = mesh.get_bounding_box()
        REPORT["meshes"][name] = dict(tris=[mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())], uv=sms.get_num_uv_channels(mesh, 0),
                                      full_uv=sms.get_lod_build_settings(mesh, 0).get_editor_property("use_full_precision_u_vs"), collisions=sms.get_simple_collision_count(mesh),
                                      materials=[str(s.get_editor_property("material_interface").get_name()) for s in mesh.get_editor_property("static_materials")],
                                      box=[round(v) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)])
        r = REPORT["meshes"][name]
        if r["uv"] != 7 or r["tris"][0] != want["tris"]:
            error("mesh", name, r, "wanted", want["tris"])
        log(name, r)


# ---- sounds -----------------------------------------------------------------------------------------------------------
def build_sounds():
    for name, (inner, falloff) in ATT.items():
        a = get_or_make(name, SOUNDS, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
        s = a.get_editor_property("attenuation")
        for k, v in (("attenuate", True), ("spatialize", True), ("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND), ("attenuation_shape", unreal.AttenuationShape.SPHERE),
                     ("attenuation_shape_extents", unreal.Vector(inner, 0, 0)), ("falloff_distance", falloff), ("d_b_attenuation_at_max", -34.0),
                     ("falloff_mode", unreal.NaturalSoundFalloffMode.SILENT), ("attenuate_with_lpf", True), ("lpf_radius_min", inner), ("lpf_radius_max", inner + falloff),
                     ("lpf_frequency_at_min", 20000.0), ("lpf_frequency_at_max", 3500.0), ("enable_listener_focus", False), ("enable_occlusion", False), ("enable_reverb_send", False)):
            s.set_editor_property(k, v)
        a.set_editor_property("attenuation", s)
        save(SOUNDS + "/" + name)
    limits = {"SC_ParisLiving": 5}
    for o in OBJECTS.values():
        if o[1]:
            limits["SC_ParisLiving_" + o[1].title().replace("Fire", "Fire")] = max(o[8], limits.get("SC_ParisLiving_" + o[1].title(), 0))
    for name, count in limits.items():
        c = get_or_make(name, SOUNDS, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
        s = c.get_editor_property("concurrency")
        s.set_editor_property("max_count", count)
        s.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
        c.set_editor_property("concurrency", s)
        save(SOUNDS + "/" + name)
    REPORT["sounds"] = {}
    for key in {o[1] for o in OBJECTS.values() if o[1] and o[1] != "FIRE"}:
        name = "S_ParisLiving_" + key
        w = import_file(SAVED + "audio/" + name + ".wav", SOUNDS, name)
        for k, v in (("looping", True), ("sound_class_object", unreal.load_asset(CLASS_AMBIENCE)), ("virtualization_mode", unreal.VirtualizationMode.RESTART)):
            w.set_editor_property(k, v)
        save(SOUNDS + "/" + name)
        REPORT["sounds"][name] = round(w.get_editor_property("duration"), 3)
        if abs(w.get_editor_property("duration") - motion.LOOP) > 0.001:
            error("length", name, w.get_editor_property("duration"))
    log("sounds", REPORT["sounds"], "limits", limits)


# ---- blueprints ------------------------------------------------------------------------------------------------------
def d(cat, act, **args):
    raw = unreal.UECPScriptBridge.dispatch(cat, act, json.dumps(args))
    try:
        j = json.loads(raw)
    except Exception:  # noqa: BLE001
        j = {"ok": False, "raw": raw}
    if not j.get("ok", False) or j.get("error"):
        error(cat + "." + act, args.get("blueprint_path") or args.get("blueprint"), raw[:1200])
    return j


def templates(path):
    sds, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
    result = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(unreal.load_asset(path)):
        data = lib.get_data(h)
        obj = lib.get_object(data)
        if obj is not None:
            result[str(lib.get_variable_name(data))] = obj
    return result


def quiet(c, shadow):
    c.set_collision_profile_name("NoCollision")
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    for k, v in (("can_ever_affect_navigation", False), ("cast_shadow", shadow), ("generate_overlap_events", False)):
        c.set_editor_property(k, v)


def build_blueprint(key, spec):
    mesh, sound, att, volume, height, shadow, far, _pad, _n = spec
    name, path = "BP_PAR_LIV_" + key, HOME + "/BP_PAR_LIV_" + key
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", unreal.Actor)
    TOOLS.create_asset(name, HOME, unreal.Blueprint, f)
    parts = [("SceneComponent", "Root", None), ("StaticMeshComponent", "Mesh", "Root")]
    if sound:
        parts.append(("AudioComponent", "Sound", "Root"))
    if sound == "FIRE":
        parts += [("NiagaraComponent", "Fire", "Root"), ("PointLightComponent", "FireLight", "Root")]
    for cls, part, parent in parts:
        args = dict(blueprint_path=path, component_class=cls, component_name=part)
        if parent:
            args["attach_to"] = parent
        d("component", "add_component", **args)
    d("blueprint", "add_variable", blueprint_path=path, variable_name="PhaseSeconds", variable_type="float", default_value="-1.0", instance_editable=True,
      category="Paris living", tooltip="Offset of the motion and its sound in the 24 s loop. Below 0: random at BeginPlay")
    if sound:
        d("blueprint", "add_variable", blueprint_path=path, variable_name="SoundVolume", variable_type="float", default_value=str(volume), instance_editable=True,
          category="Paris living", tooltip="Volume of the loop; 0 = silent copy")
    start = []
    if sound == "FIRE":
        d("blueprint", "add_variable", blueprint_path=path, variable_name="FlameFunctions", variable_type="MaterialInterface", is_array=True, instance_editable=False,
          category="Paris living", tooltip="Flame light functions of the Berlin fires; one is picked at random")
        start = [{"op": "call", "func": "SetVolumeMultiplier", "target": "$Sound", "args": {"NewVolumeMultiplier": "$SoundVolume"}},
                 {"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "17.0"}, "as": "S"},
                 {"op": "call", "func": "Play", "target": "$Sound", "args": {"StartTime": "$S"}},
                 {"op": "call", "func": "KismetMathLibrary.RandomIntegerInRange", "args": {"Min": "0", "Max": "5"}, "as": "K"},
                 {"op": "array_get", "array": "$FlameFunctions", "index": "$K", "as": "F"},
                 {"op": "call", "func": "SetLightFunctionMaterial", "target": "$FireLight", "args": {"NewLightFunctionMaterial": "$F"}}]
        graph = [{"op": "event", "name": "ReceiveBeginPlay", "body": start}]
    else:
        start = [{"op": "branch", "condition": "=$PhaseSeconds < 0.0", "then": [
                     {"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "24.0"}, "as": "R"},
                     {"op": "set_var", "var": "PhaseSeconds", "value": "$R"}]},
                 {"op": "call", "func": "SetCustomPrimitiveDataFloat", "target": "$Mesh", "args": {"DataIndex": str(motion.PHASE_SLOT), "Value": "$PhaseSeconds"}}]
        graph = [{"op": "event", "name": "ReceiveBeginPlay", "body": start}]
        if sound:
            # The sound plays from the place in the loop where the mesh is now. A voice that was cut by distance comes back at its
            # old start time, so it is started again; it is at the edge of its range then, and nobody hears the step.
            # In two steps, outside the engine's own event: a new voice finds no free place while the old one still holds it.
            # Restarting: stopping a loop that is out of hearing also reports "back"; without the flag that would restart it for ever.
            d("blueprint", "add_variable", blueprint_path=path, variable_name="Restarting", variable_type="bool", default_value="false", instance_editable=False,
              category="Paris living", tooltip="True between the stop and the new start of the loop")
            d("blueprint", "synthesize_graph", blueprint=path, function="PlayInStep", body=[
                {"op": "call", "func": "GameplayStatics.GetTimeSeconds", "as": "Now"},
                {"op": "call", "func": "Play", "target": "$Sound", "args": {"StartTime": "=fmod($Now + $PhaseSeconds, 24.0)"}},
                {"op": "set_var", "var": "Restarting", "value": "false"}])
            d("blueprint", "synthesize_graph", blueprint=path, function="RestartInStep", body=[
                {"op": "set_var", "var": "Restarting", "value": "true"},
                {"op": "call", "func": "Stop", "target": "$Sound"},
                {"op": "timer", "function": "PlayInStep", "time": "0.1", "looping": False}])
            start += [{"op": "call", "func": "SetVolumeMultiplier", "target": "$Sound", "args": {"NewVolumeMultiplier": "$SoundVolume"}},
                      {"op": "branch", "condition": "=$SoundVolume > 0.0", "then": [{"op": "call", "func": "PlayInStep"}]}]
            graph.append({"op": "on_event", "component": "Sound", "dispatcher": "OnAudioVirtualizationChanged", "body": [
                {"op": "branch", "condition": "=!$bIsVirtualized && !$Restarting", "then": [{"op": "timer", "function": "RestartInStep", "time": "0.1", "looping": False}]}]})
    for k, part in enumerate(graph):
        d("blueprint", "synthesize_graph", blueprint=path, function="EventGraph", body=[part], **({"mode": "append"} if k else {}))

    t = templates(path)
    m = t["Mesh"]
    m.set_editor_property("static_mesh", unreal.load_asset(MESHES + "/SM_PAR_LIV_" + mesh))
    m.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    quiet(m, shadow)
    m.set_editor_property("ld_max_draw_distance", float(far))
    m.set_editor_property("receives_decals", False)
    m.set_editor_property("shadow_cache_invalidation_behavior", unreal.ShadowCacheInvalidationBehavior.RIGID)
    if sound:
        a = t["Sound"]
        a.set_editor_property("sound", unreal.load_asset(FIRE_WAVE if sound == "FIRE" else SOUNDS + "/S_ParisLiving_" + sound))
        a.set_editor_property("auto_activate", False)
        a.set_editor_property("attenuation_settings", unreal.load_asset(SOUNDS + "/" + att))
        a.set_editor_property("concurrency_set", [unreal.load_asset(SOUNDS + "/SC_ParisLiving"), unreal.load_asset(SOUNDS + "/SC_ParisLiving_" + sound.title())])
        a.set_editor_property("volume_multiplier", volume)
        a.set_editor_property("relative_location", unreal.Vector(0, 0, height))
    if sound == "FIRE":
        fire = t["Fire"]
        fire.set_editor_property("asset", unreal.load_asset(ATM + "NS_BerlinAtmo_Fire_Ruin"))
        fire.set_editor_property("relative_location", unreal.Vector(0, 0, 80))
        fire.set_editor_property("relative_scale3d", unreal.Vector(0.24, 0.24, 0.34))
        quiet(fire, False)
        fire.set_editor_property("ld_max_draw_distance", 9000.0)
        light = t["FireLight"]
        for k, v in (("intensity_units", unreal.LightUnits.UNITLESS), ("intensity", 5.0), ("attenuation_radius", 450.0), ("light_color", unreal.Color(r=255, g=128, b=43, a=255)),
                     ("cast_shadows", False), ("affect_translucent_lighting", False), ("indirect_lighting_intensity", 0.0), ("volumetric_scattering_intensity", 0.0),
                     ("mobility", unreal.ComponentMobility.MOVABLE), ("use_inverse_squared_falloff", False), ("light_falloff_exponent", 2.6), ("specular_scale", 0.3),
                     ("source_radius", 20.0), ("disabled_brightness", 0.5), ("max_draw_distance", 9000.0), ("max_distance_fade_range", 1500.0),
                     ("relative_location", unreal.Vector(0, 0, 150))):
            light.set_editor_property(k, v)
        light.set_editor_property("light_function_material", unreal.load_asset(ATM + "MI_LF_BerlinAtmo_Flame_0"))      # the editor shows it as the game does
    r = d("asset_management", "compile_blueprint", blueprint_path=path)
    log(name, "compile", json.dumps(r)[:220])
    save(path)
    if sound == "FIRE":
        cdo = unreal.get_default_object(unreal.load_object(None, path + "." + name + "_C"))
        cdo.set_editor_property("FlameFunctions", [unreal.load_asset(ATM + "MI_LF_BerlinAtmo_Flame_%d" % i) for i in range(6)])
        save(path)


def held():
    """Files of ours that another editor holds (it has the map open): replacing one would fail halfway."""
    result = []
    for folder, _dirs, files in os.walk(HOME.replace("/Game/", ROOT + "Content/")):
        for name in files:
            try:
                open(os.path.join(folder, name), "r+b").close()
            except OSError:
                result.append(name)
    return result


STEPS = {"textures": build_textures, "materials": build_materials, "meshes": build_meshes, "sounds": build_sounds,
         "blueprints": lambda: [build_blueprint(k, v) for k, v in OBJECTS.items()]}


def main():
    busy = held()
    if busy:
        error("nothing built, held by another editor:", busy)
        return log("DONE errors:", len(REPORT["errors"]))
    for folder in (HOME, MESHES, MATERIALS, SOUNDS):
        ASSETS.make_directory(folder)
    for step in STEPS:
        if step in ONLY:
            try:
                STEPS[step]()
            except Exception:  # noqa: BLE001
                error(step, traceback.format_exc())
                break
    json.dump(REPORT, open(SAVED + "build_report.json", "w"), indent=1)
    log("DONE errors:", len(REPORT["errors"]))


if __name__ == "__main__":
    main()
