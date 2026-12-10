"""Play-in-Editor test for Greenhouse WPO, surface shading and the four skeletal clips."""

import json
import math
import traceback
from pathlib import Path

import unreal


ROOT = Path(unreal.Paths.project_dir()).resolve() / "Saved" / "GreenhouseUnreal"
IMPORT = json.loads((ROOT / "Import_Report.json").read_text(encoding="utf-8"))
CAPTURES = ROOT / "Captures"
CAPTURES.mkdir(parents=True, exist_ok=True)
EDITOR = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LEVEL = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
STATE = {"phase": "place", "elapsed": 0.0, "trees": {}, "animations": {}, "results": {}}
ORIGIN = unreal.Vector(10000, 7000, 11000)


def spawn(cls, label, position=ORIGIN):
    actor = ACTORS.spawn_actor_from_class(cls, position)
    if not actor:
        raise RuntimeError(f"Cannot spawn test actor {label}")
    actor.set_actor_label(label)
    actor.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    actor.tags = [label]
    return actor


def place():
    for index, (name, info) in enumerate(IMPORT["meshes"].items()):
        position = ORIGIN + unreal.Vector(index * 4500, 0, 0)
        if name.startswith("SM_GreenhouseTree"):
            actor = spawn(unreal.StaticMeshActor, name, position)
            actor.static_mesh_component.set_static_mesh(unreal.load_asset(info["mesh"]))
            STATE["trees"][name] = info
        elif "animation" in info:
            actor = spawn(unreal.SkeletalMeshActor, name, position)
            actor.skeletal_mesh_component.set_skeletal_mesh_asset(unreal.load_asset(info["mesh"]))
            STATE["animations"][name] = info
    spawn(unreal.SceneCapture2D, "GreenhousePreviewCamera")
    key = spawn(unreal.PointLight, "GreenhousePreviewLight")
    key.set_actor_location(ORIGIN + unreal.Vector(-1600, -2500, 2400), False, True)
    key.point_light_component.set_intensity(8200.0)
    key.point_light_component.set_attenuation_radius(12000.0)
    LEVEL.editor_request_begin_play()


def start(world):
    actors = {str(a.tags[0]): a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
              if a.tags and str(a.tags[0]).startswith(("SM_GreenhouseTree", "SK_Greenhouse", "GreenhousePreview"))}
    for command in ("r.AntiAliasingMethod 0", "r.MotionBlurQuality 0", "r.EyeAdaptationQuality 0",
                    "r.ScreenPercentage 100", "r.BloomQuality 0"):
        unreal.SystemLibrary.execute_console_command(world, command)
    STATE["world"] = world
    unreal.GameplayStatics.set_game_paused(world, False)
    STATE["capture"] = actors["GreenhousePreviewCamera"]
    STATE["light"] = actors["GreenhousePreviewLight"]
    cap = STATE["capture"].capture_component2d
    target = unreal.RenderingLibrary.create_render_target2d(world, 600, 600,
                                                           unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cap.texture_target = target
    cap.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    cap.primitive_render_mode = unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST
    cap.capture_every_frame = False
    cap.capture_on_movement = False
    STATE["target"] = target
    STATE["actors"] = actors
    STATE["queue"] = []

    for name, info in STATE["trees"].items():
        material = actors[name].static_mesh_component.create_dynamic_material_instance(0)
        if not material:
            raise RuntimeError(f"Cannot create runtime material for {name}")
        glow = material.get_scalar_parameter_value("RadixiteGlow")
        metallic = material.get_scalar_parameter_value("MineralMetallic")
        roughness = material.get_scalar_parameter_value("MineralRoughness")
        pairs = (
            ("wind_off_0", 0.0, 0.0, glow, 1.0, metallic, roughness),
            ("wind_off_1", 0.0, 1.15, glow, 1.0, metallic, roughness),
            ("wind_0", 36.0, 0.0, glow, 1.0, metallic, roughness),
            ("wind_1", 36.0, 1.15, glow, 1.0, metallic, roughness),
            ("glow_moderate", 0.0, 0.0, 3.2, 1.0, metallic, roughness),
            ("glow_off", 0.0, 0.0, 0.0, 1.0, metallic, roughness),
            ("metal_off", 0.0, 0.0, 0.0, 1.0, 0.0, roughness),
            ("rough_ore", 0.0, 0.0, 0.0, 1.0, metallic, 0.7),
            ("normal_off", 0.0, 0.0, glow, 0.0, metallic, roughness),
            ("live_0", 36.0, -1.0, glow, 1.0, metallic, roughness),
            ("live_1", 36.0, -1.0, glow, 1.0, metallic, roughness),
        )
        for sample in pairs:
            STATE["queue"].append((name, info["size_cm"], material, *sample))
    for name, info in STATE["animations"].items():
        comp = actors[name].skeletal_mesh_component
        comp.set_editor_property("visibility_based_anim_tick_option",
                                 unreal.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)
        comp.set_animation(unreal.load_asset(info["animation"]))
        comp.set_position(0.0, False)
        comp.stop()


def render(name, size, label=None):
    actor = STATE["actors"][name]
    camera = STATE["capture"]
    cap = camera.capture_component2d
    cap.clear_show_only_components()
    cap.show_only_actor_components(actor, True)
    origin = actor.get_actor_location()
    STATE["light"].set_actor_location(origin + unreal.Vector(-1600, -2500, 2400), False, True)
    look = origin + unreal.Vector(0, 0, size * 0.42)
    eye = look + unreal.Vector(-size * 0.82, -size * 1.48, size * 0.68)
    camera.set_actor_location(eye, False, True)
    camera.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    cap.fov_angle = 43.0
    cap.capture_scene()
    if label is not None:
        unreal.RenderingLibrary.export_render_target(STATE["world"], STATE["target"], str(CAPTURES),
                                                    f"{name}_{label}.png")


def pose(component):
    out = {}
    for i in range(component.get_num_bones()):
        bone = component.get_bone_name(i)
        transform = component.get_socket_transform(bone, unreal.RelativeTransformSpace.RTS_COMPONENT)
        p, q = transform.translation, transform.rotation
        out[str(bone)] = (p.x, p.y, p.z, q.x, q.y, q.z, q.w)
    return out


def diff(rest, other):
    max_angle, max_offset = 0.0, 0.0
    for name, first in rest.items():
        second = other[name]
        max_offset = max(max_offset, math.dist(first[:3], second[:3]))
        dot = abs(sum(a * b for a, b in zip(first[3:], second[3:])))
        max_angle = max(max_angle, math.degrees(2 * math.acos(min(1.0, dot))))
    return {"angle_deg": round(max_angle, 3), "offset_cm": round(max_offset, 3)}


def finish(error=None):
    if error:
        unreal.log_error(error)
    report = {"animations": STATE["results"], "error": error, "tested_world": STATE.get("world_name")}
    (ROOT / "PIE_Report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    STATE["phase"] = "done"
    unreal.SystemLibrary.quit_editor()


def start_animations():
    STATE["rest"], STATE["end_samples"], STATE["trigger_frames"] = {}, {}, {}
    for name, info in STATE["animations"].items():
        comp = STATE["actors"][name].skeletal_mesh_component
        STATE["rest"][name] = pose(comp)
        render(name, info["size_cm"], "rest")
    for name, info in STATE["animations"].items():
        STATE["actors"][name].skeletal_mesh_component.play_animation(unreal.load_asset(info["animation"]), False)


def sample_animations():
    for name, info in STATE["animations"].items():
        comp = STATE["actors"][name].skeletal_mesh_component
        position = comp.get_position()
        if 0.68 < position < 1.24 and name not in STATE["trigger_frames"]:
            STATE["trigger_frames"][name] = (position, pose(comp))
        if position >= info["clip_seconds"] - 0.025:
            STATE["end_samples"][name] = (position, pose(comp))
    if len(STATE["end_samples"]) != len(STATE["animations"]):
        return False
    for name, (position, end) in STATE["end_samples"].items():
        if name not in STATE["trigger_frames"]:
            raise RuntimeError(f"No runtime trigger sample for {name}")
        trigger_time, triggered = STATE["trigger_frames"][name]
        rest = STATE["rest"][name]
        moving = diff(rest, triggered)
        final = diff(rest, end)
        expected_hold = "BurstPod" in name
        pose_changed = moving["angle_deg"] > 8 or moving["offset_cm"] > 6
        end_changed = final["angle_deg"] > 8 or final["offset_cm"] > 6
        STATE["results"][name] = {"trigger": moving, "end": final, "trigger_time": trigger_time,
                                  "end_time": position, "holds_open": expected_hold,
                                  "pass": pose_changed and (end_changed == expected_hold)}
        comp = STATE["actors"][name].skeletal_mesh_component
        comp.set_position(0.78, False)
        comp.stop()
    return True


def tick(delta):
    if STATE["phase"] == "done":
        return
    STATE["elapsed"] += delta
    phase = STATE["phase"]
    if STATE["elapsed"] > 180:
        finish(f"PIE test timed out in {phase}")
        return
    try:
        world = EDITOR.get_game_world()
        if phase == "place":
            place()
            STATE["phase"] = "start"
        elif phase == "start" and world:
            STATE["world_name"] = world.get_path_name()
            start(world)
            # Prime the shared material and atlas before saving the first control.
            name, size, *_ = STATE["queue"][0]
            render(name, size)
            STATE["phase"], STATE["mark"] = "warmup", STATE["elapsed"]
        elif phase == "warmup" and STATE["elapsed"] - STATE["mark"] > 2.0:
            STATE["phase"], STATE["mark"] = "treeshot", STATE["elapsed"]
        elif phase == "treeshot" and STATE["elapsed"] - STATE["mark"] > 0.32:
            if STATE["queue"]:
                name, size, material, label, strength, clock, glow, normal, metallic, roughness = STATE["queue"].pop(0)
                for param, value in (("WindStrengthCm", strength), ("WindClockOverride", clock),
                                     ("RadixiteGlow", glow), ("NormalStrength", normal),
                                     ("MineralMetallic", metallic), ("MineralRoughness", roughness)):
                    material.set_scalar_parameter_value(param, value)
                render(name, size, label)
                STATE["mark"] = STATE["elapsed"]
            else:
                STATE["phase"] = "animation_start"
        elif phase == "animation_start":
            start_animations()
            STATE["phase"] = "animation_playing"
        elif phase == "animation_playing" and sample_animations():
            STATE["phase"], STATE["mark"] = "animation_capture", STATE["elapsed"]
        elif phase == "animation_capture" and STATE["elapsed"] - STATE["mark"] > 0.3:
            for name, info in STATE["animations"].items():
                render(name, info["size_cm"], "trigger")
            fail = [name for name, row in STATE["results"].items() if not row["pass"]]
            finish(f"Animation failures: {fail}" if fail else None)
    except Exception:
        finish(traceback.format_exc())


unreal.register_slate_post_tick_callback(tick)
