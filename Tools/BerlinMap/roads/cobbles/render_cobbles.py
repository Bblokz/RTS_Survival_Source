"""Capture live Berlin road chunks with old and test materials in a blank Unreal map."""

import math
import os
import os
from pathlib import Path
import struct
import sys
import time
import traceback

import unreal as ue

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from cobble_material import EDIT, LIVE_MASTER, ROAD_DIR, TMP_DIR, TOOLS, build, build_instances, need
from gpu_timing import Bench, GPU_RESOLUTION, GPU_PATHS, GPU_VIEWS, import_plane
from pack_paths import REFERENCE
import r3_material
from r3_settings import VARIANTS, VIEWS as VIEW_NAMES

TAG = os.environ.get("COBBLE_RUN_TAG", "r3")
OUT = HERE / "shots" / TAG
RUN_LOG = HERE / (TAG + ".log")
V = ue.Vector
ROT = ue.Rotator
RESOLUTION = (1600, 1000)
# Name in the live content, yaw to align the road, and target in mesh-local cm.
# These pivots/orientations were measured from the matching plan_Ger mesh UV0.
ROAD_POSES = {
    "D_A": ("SM_BerlinRoad_D_A_north_lane_011", 182.990, (-104.3, -1997.7, -0.2)),
    "M_A": ("SM_BerlinRoad_M_A_road_east_004", 171.614, (291.6, -1978.4, -1.0)),
    "S_A": ("SM_BerlinRoad_S_A_flank_spur_001", 92.905, (1051.0, -404.3, -2.9)),
}
# The beauty views use camera arm lengths. The straight-down timing views use altitude.
VIEWS = {"game": (50.0, 45.0, -24.0), "max": (55.0, 52.0, -24.0),
         "mid": (50.0, 20.0, -24.0), "close": (30.0, 12.0, -27.0)}


def log(message):
    ue.log_warning("RENDER " + str(message))


def editor_actors():
    return ue.get_editor_subsystem(ue.EditorActorSubsystem)


def spawn(cls, loc=None, rotation=None):
    return need(editor_actors().spawn_actor_from_class(cls, loc or V(0, 0, 0), rotation or ROT(0, 0, 0)),
                cls.__name__)


def light_scene():
    sun = spawn(ue.DirectionalLight, V(0, 0, 3000), ROT(0, -18, -38)).light_component
    sun.set_mobility(ue.ComponentMobility.MOVABLE)
    sun.set_intensity(5.2)
    sun.set_light_color(ue.LinearColor(1.0, 0.93, 0.82, 1.0))
    sun.set_editor_property("atmosphere_sun_light", True)
    sun.set_editor_property("dynamic_shadow_distance_movable_light", 40000)
    sky = spawn(ue.SkyLight, V(0, 0, 500)).light_component
    sky.set_mobility(ue.ComponentMobility.MOVABLE)
    sky.set_editor_property("source_type", ue.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    cubemap = need(ue.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"), "daylight cubemap")
    sky.set_editor_property("cubemap", cubemap)
    sky.set_intensity(1.0)


def ground_material():
    ground = need(TOOLS.create_asset("M_CobbleTestGround", TMP_DIR, ue.Material, ue.MaterialFactoryNew()),
                  "ground material")
    base = EDIT.create_material_expression(ground, ue.MaterialExpressionConstant3Vector, -320, 0)
    base.set_editor_property("constant", ue.LinearColor(0.071, 0.065, 0.056, 1.0))
    rough = EDIT.create_material_expression(ground, ue.MaterialExpressionConstant, -320, 150)
    rough.set_editor_property("r", 0.94)
    if not EDIT.connect_material_property(base, "", ue.MaterialProperty.MP_BASE_COLOR):
        raise RuntimeError("Cannot connect ground colour")
    if not EDIT.connect_material_property(rough, "", ue.MaterialProperty.MP_ROUGHNESS):
        raise RuntimeError("Cannot connect ground roughness")
    EDIT.recompile_material(ground)
    return ground


def road_actor(mesh, pos, yaw, tier, material):
    actor = spawn(ue.StaticMeshActor, pos, ROT(0, 0, yaw))
    actor.set_actor_label(f"{tier} {material.get_name()}")
    comp = actor.static_mesh_component
    comp.set_mobility(ue.ComponentMobility.MOVABLE)
    comp.set_static_mesh(mesh)
    slot_name = "MI_BerlinRoad_" + tier
    slots = [str(slot.get_editor_property("material_slot_name"))
             for slot in mesh.get_editor_property("static_materials")]
    if slot_name not in slots:
        raise RuntimeError(f"{mesh.get_name()} has no {slot_name} slot: {slots}")
    comp.set_material(slots.index(slot_name), material)
    return actor, slots.index(slot_name)


def stage_roads(instances):
    ground = ground_material()
    plane = need(ue.load_asset("/Engine/BasicShapes/Plane"), "ground plane")
    stages = {}
    for i, (tier, (mesh_name, yaw, centre)) in enumerate(ROAD_POSES.items()):
        mesh = need(ue.load_asset(f"{ROAD_DIR}/Meshes/{mesh_name}"), mesh_name)
        uv_count = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem).get_num_uv_channels(mesh, 0)
        if uv_count < 1:
            raise RuntimeError(mesh_name + " has no UV0")
        radians = math.radians(yaw)
        c, s = math.cos(radians), math.sin(radians)
        tx, ty, tz = centre
        focus = V(i * 20000.0, 0, 0)
        active = focus - V(c * tx - s * ty, s * tx + c * ty, tz)
        road, slot = road_actor(mesh, active, yaw, tier, instances[tier]["live"])
        pad_altitude = active.z + mesh.get_bounding_box().min.z - 15
        pad = spawn(ue.StaticMeshActor, V(focus.x + 3000, 0, pad_altitude))
        pad.static_mesh_component.set_static_mesh(plane)
        pad.static_mesh_component.set_material(0, ground)
        pad.set_actor_scale3d(V(150, 110, 1))
        stages[tier] = (road, slot, focus)
        log(f"{tier} {mesh_name} UV channels={uv_count}, carriageway slot tested")
    return stages


def camera_setup(world):
    cam = spawn(ue.SceneCapture2D)
    capture = cam.capture_component2d
    width, height = RESOLUTION
    target = ue.RenderingLibrary.create_render_target2d(world, width, height, ue.TextureRenderTargetFormat.RTF_RGBA8)
    target.set_editor_property("target_gamma", 2.2)
    for key, value in (("texture_target", target),
                       ("capture_source", ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR),
                       ("capture_every_frame", False), ("capture_on_movement", False),
                       ("always_persist_rendering_state", True), ("fov_angle", 35.0)):
        capture.set_editor_property(key, value)
    settings = capture.get_editor_property("post_process_settings")
    for key, value in (("dynamic_global_illumination_method", ue.DynamicGlobalIlluminationMethod.LUMEN),
                       ("reflection_method", ue.ReflectionMethod.LUMEN),
                       ("auto_exposure_min_brightness", 0.7), ("auto_exposure_max_brightness", 1.0)):
        settings.set_editor_property("override_" + key, True)
        settings.set_editor_property(key, value)
    capture.set_editor_property("post_process_settings", settings)
    return cam, capture, target


def shader_stats(label, material):
    stats = EDIT.get_statistics(material)
    log(f"SHADER {label} {material.get_name()} pixel={stats.num_pixel_shader_instructions} "
        f"vertex={stats.num_vertex_shader_instructions} samplers={stats.num_samplers} "
        f"estimated_pixel_samples={stats.num_pixel_texture_samples}")
    if stats.num_pixel_shader_instructions <= 0 or stats.num_samplers <= 0:
        log(f"SHADER {label} counters unavailable. Check the compile and RHI log.")


def shot_pose(focus, view):
    angle, metres, azimuth = VIEWS[view]
    a, az = math.radians(angle), math.radians(azimuth)
    d = metres * 100
    camera = focus + V(d * math.cos(a) * math.sin(az), -d * math.cos(a) * math.cos(az), d * math.sin(a))
    return camera, ue.MathLibrary.find_look_at_rotation(camera, focus)


def check_png(path):
    with path.open("rb") as file:
        header = file.read(24)
    if (header[:8] != b"\x89PNG\r\n\x1a\n" or len(header) != 24
            or struct.unpack(">II", header[16:24]) != RESOLUTION):
        raise RuntimeError(f"Unexpected screenshot format: {path}")


def report_unavailable(reason):
    for path in GPU_PATHS:
        for view in GPU_VIEWS:
            for variant in VARIANTS:
                log(f"GPU {variant} {view}-{path} UNAVAILABLE ({reason})")
    log("GPU DONE 0/20 usable")


def start_bench(world, cam, capture, instances):
    mesh = import_plane(ue, TMP_DIR + "/Timing")
    # This map was created for the test. Remove the beauty roads, ground
    # and lights before adding the single timing primitive.
    for actor in editor_actors().get_all_level_actors():
        if actor != cam and not isinstance(actor, ue.WorldSettings):
            editor_actors().destroy_actor(actor)
    plane = spawn(ue.StaticMeshActor, V(0, 0, 0))
    plane.static_mesh_component.set_mobility(ue.ComponentMobility.MOVABLE)
    plane.static_mesh_component.set_static_mesh(mesh)
    editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
    editor.set_level_viewport_camera_info(V(0, 0, 100000), ROT(0, 90, 0))
    target = ue.RenderingLibrary.create_render_target2d(world, *GPU_RESOLUTION, ue.TextureRenderTargetFormat.RTF_RGBA16F)
    ue.AutomationLibrary.finish_loading_before_screenshot()
    return Bench(ue, world, cam, capture, target, plane, instances["D_A"], RUN_LOG, log)


def run_capture(world, stages, instances, deadline):
    cam, capture, target = camera_setup(world)
    queue = [(tier, view, variant) for view in VIEW_NAMES for tier in ROAD_POSES for variant in VARIANTS]
    state = {"frame": 0, "shot": 0, "busy": False, "handle": None, "bench": None}

    def stop():
        ue.unregister_slate_post_tick_callback(state["handle"])
        ue.SystemLibrary.quit_editor()

    def done():
        log(f"DONE {len(queue)} images")
        stop()

    def tick(_delta):
        if state["busy"]:
            return
        state["busy"] = True
        try:
            if state["bench"]:
                bench = state["bench"]
                if time.monotonic() > deadline:
                    bench.report("run time budget expired")
                    done()
                elif bench.tick():
                    bench.report()
                    done()
                return
            if time.monotonic() > deadline:
                raise TimeoutError("Beauty captures exceeded the run time budget")
            if os.environ.get("BENCH_ONLY") == "1":
                state["frame"] += 1
                if state["frame"] < 60:
                    return
                state["bench"] = start_bench(world, cam, capture, instances)
                return
            tier, view, variant = queue[state["shot"]]
            name = f"{tier}_{view}_{variant}"
            if state["frame"] == 0:
                actor, slot, focus = stages[tier]
                actor.static_mesh_component.set_material(slot, instances[tier][variant])
                location, rotation = shot_pose(focus, view)
                cam.set_actor_location_and_rotation(location, rotation, False, True)
            capture.capture_scene()
            state["frame"] += 1
            if state["frame"] < (16 if variant == "live" else 10):
                return
            path = OUT / (name + ".png")
            path.unlink(missing_ok=True)
            ue.RenderingLibrary.export_render_target(world, target, str(OUT), path.name)
            check_png(path)
            log("SHOT " + path.name)
            state["frame"] = 0
            state["shot"] += 1
            if state["shot"] == len(queue):
                try:
                    state["bench"] = start_bench(world, cam, capture, instances)
                except Exception:
                    ue.log_error("RENDER GPU setup failed\n" + traceback.format_exc())
                    report_unavailable("timing setup failed")
                    done()
        except Exception:
            if state["bench"]:
                ue.log_error("RENDER GPU capture failed\n" + traceback.format_exc())
                state["bench"].report("timing capture failed")
                done()
            else:
                ue.log_error("RENDER FAILED\n" + traceback.format_exc())
                stop()
        finally:
            state["busy"] = False

    state["handle"] = ue.register_slate_post_tick_callback(tick)
    log(f"queued {len(queue)} cameras at {RESOLUTION[0]} x {RESOLUTION[1]}")


def main():
    deadline = time.monotonic() + 1500
    OUT.mkdir(parents=True, exist_ok=True)
    ue.EditorLoadingAndSavingUtils.new_blank_map(False)
    world = need(ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world(), "blank map")
    for command in ("r.TextureStreaming 0", "r.ForceLOD 0", "r.ScreenPercentage 100"):
        ue.SystemLibrary.execute_console_command(world, command)
    light_scene()
    live = need(ue.load_asset(LIVE_MASTER), LIVE_MASTER)
    r2 = build(TMP_DIR + "/R2", "M_BerlinRoadCobbleTest_R2", REFERENCE / "out")
    pairs = build_instances(r2, REFERENCE / "out" / "color_metrics.json")
    instances = {tier: {"live": old, "R2": enhanced} for tier, (old, enhanced) in pairs.items()}
    masters = {"R2": r2}
    tiles = r3_material.import_packed(TMP_DIR + "/Tiles")
    for variant in ("A", "B", "C"):
        master = r3_material.build(variant, tiles)
        masters[variant] = master
        for tier, material in r3_material.instances(variant, master, tiles).items():
            instances[tier][variant] = material
    stages = stage_roads(instances)
    shader_stats("live master", live)
    for variant, master in masters.items():
        shader_stats(f"{variant} CobbleOn=0", master)
        for tier, variants in instances.items():
            shader_stats(f"{variant} CobbleOn=1 {tier}", variants[variant])
    ue.AutomationLibrary.finish_loading_before_screenshot()
    run_capture(world, stages, instances, deadline)


if __name__ == "__main__":
    try:
        main()
    except Exception:
        ue.log_error("RENDER FAILED\n" + traceback.format_exc())
        ue.SystemLibrary.quit_editor()
