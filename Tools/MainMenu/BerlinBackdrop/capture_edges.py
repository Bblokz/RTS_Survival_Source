"""Check pictures of the map's edges (step8_edges.py): Saved/MenuBerlin/edges/<name><tag>.png. EDGE_TAG names the round.

Outward looks over each side and corner from the height of the menu's landmark moves, and the vistas nearest the edges.
SKIRT_Plane_* are hidden in captures; MenuHorizon_* lie right under them, so the ground still goes on. The verdict is the
game run (MenuBattles.md, "Testing headlessly"). The first pass in a fresh editor is a warm-up."""
import math

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/MenuBerlin/edges"
TAG = globals().get("EDGE_TAG", "")
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
# name: camera, look at
SHOTS = {
    "north": ((8000, 5000, 3500), (40000, 5000, 0)), "south": ((-8000, 5000, 3500), (-40000, 5000, 0)),
    "east": ((5000, 34000, 3500), (5000, 66000, 0)), "west": ((-3000, -33000, 3500), (-3000, -65000, 0)),
    "corner_ne": ((9000, 38000, 4500), (32000, 60000, 0)), "corner_sw": ((-9000, -34000, 4500), (-32000, -56000, 0)),
    "seam_south_low": ((-20000, 15000, 1400), (-42000, 22000, 300)),
    "top_ne": ((10000, 25000, 30000), (36000, 52000, 0)),
}


def shoot(name, cam, aim, fov):
    dx, dy, dz = aim.x - cam.x, aim.y - cam.y, aim.z - cam.z
    look = unreal.Rotator(roll=0.0, pitch=math.degrees(math.atan2(dz, math.hypot(dx, dy))), yaw=math.degrees(math.atan2(dy, dx)))
    target = unreal.RenderingLibrary.create_render_target2d(WORLD, 960, 540, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    actor = SUB.spawn_actor_from_class(unreal.SceneCapture2D, cam, look)
    comp = actor.capture_component2d
    comp.set_editor_property("fov_angle", fov)
    comp.set_editor_property("texture_target", target)
    comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    comp.capture_scene()
    unreal.RenderingLibrary.export_render_target(WORLD, target, OUT, name + TAG + ".png")
    SUB.destroy_actor(actor)


for shot, (cam, aim) in SHOTS.items():
    shoot(shot, unreal.Vector(*cam), unreal.Vector(*aim), 60.0)
for vista in SUB.get_all_level_actors():
    if isinstance(vista, unreal.RTSMenuBattleVista):
        label = vista.get_actor_label()
        if any(k in label for k in ("Reichstag", "Gate", "FlakTower", "ZooTower")):
            t = vista.get_actor_transform()
            shoot("v_" + label.replace("MenuVista_", ""), t.transform_location(vista.get_editor_property("m_camera_end")),
                  t.transform_location(vista.get_editor_property("m_look_end")), vista.get_editor_property("m_field_of_view"))
print("edge shots", TAG)
