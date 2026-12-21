# Game-camera SceneCapture shots of the Berlin roads (throwaway editor). Send once with SHOT_TAG="_warm"
# (a fresh editor draws decals black on its first capture), then with the real tag.
import json
import math
import os

import unreal

PLAN = "D:/UE5Projects/RTS_Survival/Saved/Berlin/roads/plan_%s/plan.json" % globals().get("TAG", "Ger")
SHOT_TAG = globals().get("SHOT_TAG", "")
OUT = "D:/UE5Projects/RTS_Survival/Saved/Berlin/roads/shots%s/" % globals().get("SHOT_DIR", "")
os.makedirs(OUT, exist_ok=True)
plan = json.load(open(PLAN))
VIEWS = {}
for cr in ([] if globals().get("ONLY_EXTRA") else plan["craters"]):
    VIEWS["crater_" + cr["name"][20:]] = (cr["x"], cr["y"], 2100, -60, 60)
for r in ([] if globals().get("ONLY_EXTRA") else plan["roads"]):
    pts = r["line"]
    m = pts[len(pts) // 2]
    VIEWS["game_" + r["lid"]] = (m[0], m[1], 5000, -60, 60)
VIEWS.update(globals().get("EXTRA_VIEWS", {}))
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
unreal.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
cap = next((a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SceneCapture2D)
            if a.get_actor_label() == "TMP_RoadCapture"), None)
if cap is None:
    cap = actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 5000))
    cap.set_actor_label("TMP_RoadCapture")
rt = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
c = cap.capture_component2d
c.set_editor_property("texture_target", rt)
c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_TONE_CURVE_HDR)
c.set_editor_property("capture_every_frame", False)
for name, v in VIEWS.items():
    x, y, arm, pitch, fov = v[:5]
    yaw = v[5] if len(v) > 5 else 0.0
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    z = hit.to_tuple()[4].z if hit else 0.0
    p = math.radians(pitch)
    yw = math.radians(yaw)
    eye = unreal.Vector(x - math.cos(p) * math.cos(yw) * arm, y - math.cos(p) * math.sin(yw) * arm, z - math.sin(p) * arm)
    cap.set_actor_location(eye, False, True)
    cap.set_actor_rotation(unreal.Rotator(0, pitch, yaw), False)
    c.set_editor_property("fov_angle", fov)
    c.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, rt, OUT, f"{name}{SHOT_TAG}.png")
print("shots", len(VIEWS), OUT)
