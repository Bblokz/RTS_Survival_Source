"""Top-down orthographic captures of the arena candidates (Saved/MenuBerlin/arena_candidates.json, top N per site)
into Saved/MenuBerlin/sites/<site>_<rank>.png with a JSON of the capture frames. Run a warm-up request first (decals
draw black on a fresh editor's first capture): CAPTURE_TAG='_warm'."""
import json
import os
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/MenuBerlin/sites"
os.makedirs(OUT, exist_ok=True)
TOP_N = globals().get("CAPTURE_TOP_N", 2)
TAG = globals().get("CAPTURE_TAG", "")
ORTHO_WIDTH = 16000.0
SIZE = 1024
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def capture(name, x, y, width=ORTHO_WIDTH):
    target = unreal.RenderingLibrary.create_render_target2d(WORLD, SIZE, SIZE,
                                                           unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    actor = SUBSYSTEM.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(x, y, 30000),
                                             unreal.Rotator(roll=0.0, pitch=-90.0, yaw=0.0))
    comp = actor.capture_component2d
    comp.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    comp.set_editor_property("ortho_width", width)
    comp.set_editor_property("texture_target", target)
    comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    comp.set_editor_property("capture_every_frame", False)
    comp.capture_scene()
    unreal.RenderingLibrary.export_render_target(WORLD, target, OUT, name + TAG + ".png")
    SUBSYSTEM.destroy_actor(actor)
    return dict(file=name + TAG + ".png", x=x, y=y, width=width, size=SIZE)


def run():
    with open("D:/UE5Projects/RTS_Survival/Saved/MenuBerlin/arena_candidates.json") as handle:
        candidates = json.load(handle)
    frames = {}
    unreal.SystemLibrary.execute_console_command(WORLD, "r.TextureStreaming 0")
    try:
        for site, data in candidates.items():
            for rank, cand in enumerate(data["top"][:TOP_N]):
                frames["%s_%d" % (site, rank)] = dict(capture("%s_%d" % (site, rank), cand["x"], cand["y"]),
                                                       cand=cand, preset=data["preset"], region=data["region"])
    finally:
        unreal.SystemLibrary.execute_console_command(WORLD, "r.TextureStreaming 1")
    with open(os.path.join(OUT, "frames%s.json" % TAG), "w") as handle:
        json.dump(frames, handle, indent=1)
    print("captured", len(frames))


run()
