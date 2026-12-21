"""Perspective captures of every MenuVista_ (start and end pose) and a few low views, for a look check without a game
run: Saved/MenuBerlin/vistas/<label>_<a|b><tag>.png. Run once with VISTA_TAG='_warm' first (decal warm-up)."""
import math
import os
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/MenuBerlin/vistas"
os.makedirs(OUT, exist_ok=True)
TAG = globals().get("VISTA_TAG", "")
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def look_rotation(cam, aim):
    dx, dy, dz = aim.x - cam.x, aim.y - cam.y, aim.z - cam.z
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    return unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw)


def shoot(name, cam, aim, fov):
    target = unreal.RenderingLibrary.create_render_target2d(WORLD, 960, 540, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    actor = SUBSYSTEM.spawn_actor_from_class(unreal.SceneCapture2D, cam, look_rotation(cam, aim))
    comp = actor.capture_component2d
    comp.set_editor_property("fov_angle", fov)
    comp.set_editor_property("texture_target", target)
    comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    comp.capture_scene()
    unreal.RenderingLibrary.export_render_target(WORLD, target, OUT, name + TAG + ".png")
    SUBSYSTEM.destroy_actor(actor)


unreal.SystemLibrary.execute_console_command(WORLD, "r.TextureStreaming 0")
count = 0
try:
    for actor in SUBSYSTEM.get_all_level_actors():
        if actor.get_class().get_name() != "RTSMenuBattleVista":
            continue
        t = actor.get_actor_transform()
        for suffix, cam_key, look_key in (("a", "m_camera_start", "m_look_start"), ("b", "m_camera_end", "m_look_end")):
            cam = t.transform_location(actor.get_editor_property(cam_key))
            aim = t.transform_location(actor.get_editor_property(look_key))
            shoot("%s_%s" % (actor.get_actor_label(), suffix), cam, aim, actor.get_editor_property("m_field_of_view"))
            count += 1
finally:
    unreal.SystemLibrary.execute_console_command(WORLD, "r.TextureStreaming 1")
print("vista shots", count)
