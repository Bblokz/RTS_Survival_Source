"""In-editor landscape-shader bake-off for SK_Leitungsbruch (run inside lb_editor_server, never saved).

Spawns one swatch landscape per candidate (lb_shader_bench_gen.py raws) high above the open template map, gives the
level Ger_FirstMission's desert daylight, and captures each swatch top-down and from an RTS camera angle with ONE
fixed manual exposure, so brightness/colour differences between the shaders survive into the PNGs.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import lb_shader_bench as b; importlib.reload(b); b.build(); b.shots(bias=0.0)
"""
import json
import math

import unreal

RAW = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/bench/raw/manifest.json"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/bench/shots/"
PROBE = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/probe_firstmission.json"
Z = 30000.0
ROW_STEP = 20000.0
LABEL = "LBBENCH_"


def sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def manifest():
    return json.load(open(RAW))


def lighting():
    p = json.load(open(PROBE))
    for actor in sub().get_all_level_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight":
            s = p["sun"]
            comp = actor.light_component
            comp.set_intensity(s["intensity"])
            comp.set_light_color(unreal.LinearColor(s["color"][0] / 255.0, s["color"][1] / 255.0, s["color"][2] / 255.0, 1.0))
            comp.set_editor_property("use_temperature", True)
            comp.set_editor_property("temperature", s["temp"])
            actor.set_actor_rotation(unreal.Rotator(*s["rot"]), False)
        elif name == "SkyLight":
            s = p["sky"]
            comp = actor.light_component
            comp.set_editor_property("cubemap", unreal.load_asset(s["cubemap"].split(".")[0]))
            comp.set_intensity(s["intensity"])
            comp.set_light_color(unreal.LinearColor(s["color"][0] / 255.0, s["color"][1] / 255.0, s["color"][2] / 255.0, 1.0))
            comp.recapture_sky()
        elif name == "ExponentialHeightFog":
            actor.set_is_temporarily_hidden_in_editor(True)
            actor.component.set_visibility(False)


def build():
    for actor in sub().get_all_level_actors():
        if actor.get_actor_label().startswith(LABEL):
            sub().destroy_actor(actor)
    lighting()
    out = {}
    for row, (name, m) in enumerate(manifest().items()):
        infos = [unreal.load_asset(m["files"]["infos"][l]) for l in m["layers"]]
        missing = [l for l, i in zip(m["layers"], infos) if i is None]
        material = unreal.load_asset(m["material"])
        y0 = row * ROW_STEP
        ls = unreal.RTSShortsLandscapeLibrary.create_painted_landscape(
            world(), unreal.Vector(0.0, y0, Z), unreal.Vector(100.0, 100.0, 100.0), m["components_x"],
            m["components_y"], m["quads"], material, m["files"]["height"], [i for i in infos if i],
            [m["files"]["layers"][l] for l, i in zip(m["layers"], infos) if i], LABEL + name)
        out[name] = {"missing_infos": missing, "ok": ls is not None,
                     "material_layers": [str(n) for n in ls.get_target_layer_names()] if ls else []}
    print(json.dumps(out, indent=1))
    return out


def _capture(name, eye, rot, size, bias, ortho_width=None, fov=50.0):
    rt = unreal.RenderingLibrary.create_render_target2d(world(), size[0], size[1], unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    cap = sub().spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*eye), rot)
    comp = cap.capture_component2d
    if ortho_width:
        comp.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
        comp.set_editor_property("ortho_width", ortho_width)
    else:
        comp.set_editor_property("fov_angle", fov)
    comp.set_editor_property("texture_target", rt)
    comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_HDR)
    comp.set_editor_property("capture_every_frame", False)
    pp = comp.get_editor_property("post_process_settings")
    pp.set_editor_property("override_auto_exposure_method", True)
    pp.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    pp.set_editor_property("override_auto_exposure_apply_physical_camera_exposure", True)
    pp.set_editor_property("auto_exposure_apply_physical_camera_exposure", False)
    pp.set_editor_property("override_auto_exposure_bias", True)
    pp.set_editor_property("auto_exposure_bias", float(bias))
    comp.set_editor_property("post_process_settings", pp)
    comp.set_editor_property("post_process_blend_weight", 1.0)
    try:
        for _ in range(3):
            comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world(), rt, OUT, name + ".exr")
    finally:
        sub().destroy_actor(cap)
    return OUT + name + ".exr"


def shots(bias=0.0, tag=""):
    files = []
    for row, (name, m) in enumerate(manifest().items()):
        cx, cy = m["size_x"] / 2.0, row * ROW_STEP + m["size_y"] / 2.0
        files.append(_capture("%stop_%s" % (tag, name), (cx, cy, Z + 20000.0), unreal.Rotator(0.0, -90.0, 90.0),
                              (2400, int(2400 * m["size_y"] / m["size_x"])), bias, ortho_width=m["size_x"]))
        # RTS camera: ~55 deg down, 45 m out, looking north over the stripes' left half and right half
        for li, layer in enumerate(m["layers"]):
            half = "%02d_%s" % (li, layer)
            tx, ty = (li + 0.5) * m["size_x"] / len(m["layers"]), row * ROW_STEP + m["size_y"] * 0.62
            pitch = -55.0
            dist = 3200.0
            eye = (tx, ty - dist * math.cos(math.radians(-pitch)), Z + dist * math.sin(math.radians(-pitch)))
            files.append(_capture("%srts_%s_%s" % (tag, name, half), eye, unreal.Rotator(0.0, pitch, 90.0),
                                  (960, 540), bias))
    print("\n".join(files))
    return files


def compiling():
    """Remaining shader jobs (0 = idle)."""
    try:
        return unreal.ShaderCompilerLibrary.get_num_remaining_jobs() if hasattr(unreal, "ShaderCompilerLibrary") else -1
    except Exception:
        return -1


def wait_shaders(min_seconds=20.0):
    """_defer helper: True once the asset compiler queue is empty for a while."""
    import time
    state = {"t0": time.time(), "idle_since": None}

    def tick():
        busy = unreal.ShaderCompilationScreenBPLibrary.are_shaders_compiling()
        now = time.time()
        if busy:
            state["idle_since"] = None
        elif state["idle_since"] is None:
            state["idle_since"] = now
        return state["idle_since"] is not None and now - state["idle_since"] > min_seconds and now - state["t0"] > min_seconds
    return tick
