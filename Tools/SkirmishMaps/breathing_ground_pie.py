"""Verify the placed breathing ground Blueprints in a temporary PIE world."""

import json
import traceback
from pathlib import Path

import unreal


ROOT = Path(__file__).resolve().parents[3] / "Saved" / "RadixiteBreathingGround"
HOME = "/Game/RTS_Survival/Blueprints/Environment/AmbientFx/RadixiteBreathingGround"
CAPTURES = ROOT / "Captures"
CAPTURES.mkdir(parents=True, exist_ok=True)
EDITOR = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LEVEL = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ORIGINS = {"DustSigh": unreal.Vector(10000, 7000, 11500),
           "PressureTiles": unreal.Vector(13100, 7000, 11500)}
STATE = {"phase": "place", "wall_time": 0.0, "rows": {}}
STAGES = {"DustSigh": (1.14, 2.25), "PressureTiles": (1.17, 1.91)}


def spawn(cls, label, position):
    actor = ACTORS.spawn_actor_from_class(cls, position)
    if actor is None:
        raise RuntimeError(f"Unable to spawn {label}")
    actor.set_actor_label(label)
    actor.tags = [label]
    return actor


def place():
    starter = "/Game/RTS_Survival/StarterContent/Materials"
    surfaces = {"DustSigh": f"{starter}/M_Ground_Gravel", "PressureTiles": f"{starter}/M_Concrete_Grime"}
    for name, origin in ORIGINS.items():
        blueprint = unreal.load_asset(f"{HOME}/BP_Radixite{name}")
        actor = spawn(blueprint.generated_class(), f"Breath_{name}", origin)
        actor.set_editor_property("m_first_delay", unreal.Vector2D(2.4, 2.4))
        actor.set_editor_property("m_idle_delay", unreal.Vector2D(1.0, 1.0))
        floor = spawn(unreal.StaticMeshActor, f"Breath_Floor_{name}", origin + unreal.Vector(0, 0, -6.0))
        floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
        floor.static_mesh_component.set_material(0, unreal.load_asset(surfaces[name]))
        floor.set_actor_scale3d(unreal.Vector(8.0, 7.0, 0.12))
    spawn(unreal.SceneCapture2D, "Breath_Camera", ORIGINS["DustSigh"])
    light = spawn(unreal.PointLight, "Breath_Key", ORIGINS["DustSigh"])
    light.point_light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    light.point_light_component.set_intensity(135.0)
    light.point_light_component.set_attenuation_radius(2000.0)
    light.point_light_component.set_light_color(unreal.LinearColor(0.84, 0.91, 1.0))
    LEVEL.editor_request_begin_play()


def begin(world):
    unreal.GameplayStatics.set_game_paused(world, False)
    for cmd in ("r.AntiAliasingMethod 0", "r.MotionBlurQuality 0", "r.EyeAdaptationQuality 0",
                "r.ScreenPercentage 100", "r.BloomQuality 3", "rts.AmbientFx 2"):
        unreal.SystemLibrary.execute_console_command(world, cmd)
    STATE["world"] = world
    for light_class in (unreal.DirectionalLight, unreal.SkyLight):
        for light in unreal.GameplayStatics.get_all_actors_of_class(world, light_class):
            light.get_component_by_class(unreal.LightComponentBase).set_visibility(False)
    for volume in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PostProcessVolume):
        volume.set_editor_property("enabled", False)
    STATE["actors"] = {str(actor.tags[0]): actor for actor in
                       unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
                       if actor.tags and str(actor.tags[0]).startswith("Breath_")}
    STATE["capture"] = STATE["actors"]["Breath_Camera"]
    cap = STATE["capture"].capture_component2d
    STATE["target"] = unreal.RenderingLibrary.create_render_target2d(
        world, 720, 480, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cap.texture_target = STATE["target"]
    cap.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    cap.primitive_render_mode = unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST
    cap.capture_every_frame = False
    cap.capture_on_movement = False
    for name in ORIGINS:
        actor = STATE["actors"][f"Breath_{name}"]
        components = {component.get_name(): component for component in actor.get_components_by_class(
            unreal.StaticMeshComponent)}
        sound = actor.get_editor_property("m_breath_sound")
        STATE["rows"][name] = {
            "actor": actor, "parts": components, "frames": set(), "first_start": None,
            "first_end": None, "second_start": None,
            "report": {
                "sound": sound.get_name() if sound else None,
                "collision_free": all(part.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION
                                      for part in components.values()),
                "dust_max_cm": 0.0, "fissure_max": 0.0, "vapor_max": 0.0, "seam_max": 0.0,
                "tile_peaks_cm": [0.0] * 4, "tile_peak_seconds": [0.0] * 4,
            },
        }
    render("DustSigh")


def render(name, label=None):
    capture = STATE["capture"]
    cap = capture.capture_component2d
    cap.clear_show_only_components()
    cap.show_only_actor_components(STATE["actors"][f"Breath_{name}"], True)
    cap.show_only_actor_components(STATE["actors"][f"Breath_Floor_{name}"], True)
    origin = ORIGINS[name]
    light = STATE["actors"]["Breath_Key"]
    light.set_actor_location(origin + unreal.Vector(-256, -375, 420), False, True)
    eye = origin + unreal.Vector(-162, -340, 365)
    capture.set_actor_location(eye, False, True)
    capture.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, origin), True)
    cap.fov_angle = 52.0
    cap.capture_scene()
    if label is not None:
        unreal.RenderingLibrary.export_render_target(STATE["world"], STATE["target"], str(CAPTURES),
                                                     f"{name}_{label}.png")


def gather(name, row, age):
    parts = row["parts"]
    report = row["report"]
    report["vapor_max"] = max(report["vapor_max"], amount(parts["Vapor"]))
    if name == "DustSigh":
        drift = parts["Vapor"].get_editor_property("relative_location").y
        report["dust_max_cm"] = max(report["dust_max_cm"], drift)
        report["fissure_max"] = max(report["fissure_max"], amount(parts["Fissure"]))
        return
    for index in range(4):
        tile = parts[f"PressureTile{index + 1}"]
        seam = parts[f"PressureSeam{index + 1}"]
        report["seam_max"] = max(report["seam_max"], amount(seam))
        lift = tile.get_editor_property("relative_location").z - 1.4
        if lift > report["tile_peaks_cm"][index]:
            report["tile_peaks_cm"][index] = lift
            report["tile_peak_seconds"][index] = age


def amount(component):
    return component.get_material(0).get_scalar_parameter_value("Amount")


def check_rest(name, parts):
    if abs(amount(parts["Vapor"])) >= 0.01:
        return False
    if name == "DustSigh":
        return abs(amount(parts["Fissure"])) < 0.01
    return all(abs(amount(parts[f"PressureSeam{i}"])) < 0.01
               and abs(parts[f"PressureTile{i}"].get_editor_property("relative_location").z - 1.4) < 0.1
               for i in range(1, 5))


def check_effect(name, row, now):
    active = row["actor"].is_actor_tick_enabled()
    if row["first_start"] is None:
        if active:
            row["first_start"] = now
        elif "rest" not in row["frames"] and now > 0.8:
            render(name, "rest")
            row["frames"].add("rest")
        return

    if active and row["first_end"] is None:
        age = now - row["first_start"]
        gather(name, row, age)
        for label, threshold in zip(("release", "drift"), STAGES[name]):
            if age >= threshold and label not in row["frames"]:
                render(name, label)
                row["frames"].add(label)
        return

    if row["first_end"] is None:
        row["first_end"] = now
        row["report"]["settled"] = check_rest(name, row["parts"])
        render(name, "settled")
    elif active and row["second_start"] is None:
        row["second_start"] = now


def finish(error=None):
    report = {"error": error, "pass": error is None, "effects": {}}
    for name, row in STATE["rows"].items():
        result = row["report"]
        sequence = result["tile_peak_seconds"]
        motion = (result["dust_max_cm"] > 70 and result["fissure_max"] > 0.8 if name == "DustSigh" else
                  min(result["tile_peaks_cm"]) > 8.5 and all(b - a > 0.22 for a, b in zip(sequence, sequence[1:])))
        repeated = row["first_end"] is not None and row["second_start"] is not None
        result["automatic_repeat"] = repeated
        surface = result["vapor_max"] > 0.65 and (name == "DustSigh" or result["seam_max"] > 0.9)
        result["pass"] = bool(motion and surface and repeated and result.get("settled") and result["collision_free"]
                              and result["sound"] and row["frames"] == {"rest", "release", "drift"})
        report["effects"][name] = result
        report["pass"] = report["pass"] and result["pass"]
    (ROOT / "PIE_Report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if report["pass"]:
        unreal.log("RADIXITE BREATH PIE PASS")
    else:
        unreal.log_error(f"RADIXITE BREATH PIE FAILED {report}")
    STATE["phase"] = "done"
    unreal.SystemLibrary.quit_editor()


def tick(delta):
    if STATE["phase"] == "done":
        return
    STATE["wall_time"] += delta
    if STATE["wall_time"] > 100.0:
        finish("Timed out before both Blueprints repeated")
        return
    try:
        world = EDITOR.get_game_world()
        if STATE["phase"] == "place":
            place()
            STATE["phase"] = "start"
        elif STATE["phase"] == "start" and world:
            begin(world)
            STATE["phase"] = "watch"
        elif STATE["phase"] == "watch":
            now = unreal.GameplayStatics.get_time_seconds(world)
            for name, row in STATE["rows"].items():
                check_effect(name, row, now)
            if all(row["second_start"] is not None for row in STATE["rows"].values()):
                finish()
    except Exception:
        finish(traceback.format_exc())


unreal.register_slate_post_tick_callback(tick)
