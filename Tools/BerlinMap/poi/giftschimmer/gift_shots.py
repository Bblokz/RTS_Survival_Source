# Game-camera SceneCapture shots of the Giftschimmer foliage on Ger_Berlin (throwaway editor). Send once with
# TAG="_warm" (a fresh editor draws decals black on its first capture), then again with the real tag.
import math

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/GroundFoliage/giftschimmer/berlin_shots/"
TAG = globals().get("TAG", "")
# name: target x, y, arm, pitch, fov  (game camera: arm 5000, pitch -65, FOV 60, yaw 0)
VIEWS = {
    "crater_wide": (-2167, -3000, 16000, -65, 60),
    "ring_north": (6400, -2500, 5000, -65, 60),
    "ring_west": (-2700, -11000, 5000, -65, 60),
    "ring_east": (-1500, 6500, 5000, -65, 60),
    "site_E5": (-5950, 19914, 5000, -65, 60),
    "site_start": (16700, 48124, 7000, -65, 60),
    "site_E2": (19944, 16536, 5000, -65, 60),
}
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
unreal.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
cap = next((a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SceneCapture2D)
            if a.get_actor_label() == "TMP_GiftCapture"), None)
if cap is None:
    cap = actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 5000))
    cap.set_actor_label("TMP_GiftCapture")
rt = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
c = cap.capture_component2d
c.set_editor_property("texture_target", rt)
c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_TONE_CURVE_HDR)
c.set_editor_property("capture_every_frame", False)
for name, (x, y, arm, pitch, fov) in VIEWS.items():
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    z = hit.to_tuple()[4].z if hit else 0.0
    p = math.radians(pitch)
    eye = unreal.Vector(x - math.cos(p) * arm, y, z - math.sin(p) * arm)
    cap.set_actor_location(eye, False, True)
    cap.set_actor_rotation(unreal.Rotator(0, pitch, 0), False)
    c.set_editor_property("fov_angle", fov)
    c.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, rt, OUT, f"{name}{TAG}.png")
    print("shot", name, TAG)
