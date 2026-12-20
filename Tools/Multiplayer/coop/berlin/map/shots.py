"""Pictures of the open map. Send with berlin_cmd.py after setting SHOTS = [(name, x, y, width_cm, yaw or None)].
Top-down orthographic with +X up and +Y right. A first pass warms up the shaders."""
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Multiplayer/codex/berlin/shots"
SIZE = 1400


def shoot(name, location, rotation, width=0.0, fov=60.0, size=(SIZE, SIZE)):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.SceneCapture2D, location, rotation, True)
    target = unreal.RenderingLibrary.create_render_target2d(world, size[0], size[1], unreal.TextureRenderTargetFormat.RTF_RGBA8)
    capture = actor.capture_component2d
    capture.set_editor_property("texture_target", target)
    capture.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    capture.set_editor_property("capture_every_frame", False)
    if width:
        capture.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
        capture.set_editor_property("ortho_width", width)
    else:
        capture.set_editor_property("fov_angle", fov)
    flags = capture.get_editor_property("show_flag_settings")
    capture.set_editor_property("show_flag_settings", list(flags) + [unreal.EngineShowFlagsSetting("Fog", False), unreal.EngineShowFlagsSetting("VolumetricFog", False)])
    post = capture.get_editor_property("post_process_settings")
    post.set_editor_property("override_auto_exposure_method", True)
    post.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    post.set_editor_property("override_auto_exposure_bias", True)
    post.set_editor_property("auto_exposure_bias", EXPOSURE)
    capture.set_editor_property("post_process_settings", post)
    capture.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, target, OUT, name)
    actor.destroy_actor()


def top(name, x, y, width):
    shoot(name, unreal.Vector(x, y, 9000.0), unreal.Rotator(0.0, -90.0, 0.0), width)


EXPOSURE = 11.0
