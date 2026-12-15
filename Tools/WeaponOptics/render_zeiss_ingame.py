"""Renders the Zeiss night optic meshes in Unreal (real materials, the fake beam included) for the owner and for tuning
M_ZeissIRBeam: default vs _Zeiss close-ups of both guns, and six aiming soldiers seen from the RTS camera, once with the
default StG 44 and once with the kit. Uses the studio helpers of Saved/ClaudeExports/TechIcons/ue_render_unit.py.
Run in a rendering editor (not -nullrhi), headless with -RenderOffscreen: "-ExecCmds=py <copy of this file>".
Captures on editor post-ticks after a wait: a single -ExecCmds pass draws grey default materials.
Writes Saved/ClaudeExports/WeaponOptics/ingame/<shot>.png.
"""
import math

import unreal

exec(open("D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/TechIcons/ue_render_unit.py").read())  # noqa: S102

OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/WeaponOptics/ingame"
WEAPONS = "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/"
MESHES = {
    "StG44_default": WEAPONS + "STG44/Meshes/SM_Weapon_MP44",
    "StG44_zeiss": WEAPONS + "STG44/Meshes/SM_Weapon_MP44_Zeiss",
    "FG42_default": WEAPONS + "FG42/Mesh/SM_Ger_InfWeapon_FG42",
    "FG42_zeiss": WEAPONS + "FG42/Mesh/SM_Ger_InfWeapon_FG42_Zeiss",
}
SQ = "/Game/RTS_Survival/Blueprints/Squads/"
SOLDIER = SQ + "Ger/Burrowers/Mesh/SK_BurrowerKumpel"
AIM = SQ + "SquadUnits/Anims/AO_Rifle_Standing/Aim_Space_Ironsights"
# Weapon offset copied from the squad unit Blueprints (Weapon child actor on GunSocket).
GUN_REL_LOC = (-16.24, 5.25, 1.79)
GUN_REL_ROT = (2.0, -5.0, -179.92)
PLANE = "/Engine/BasicShapes/Plane"
GROUND_COLOUR = unreal.LinearColor(0.16, 0.12, 0.08, 1.0)
CLOSEUP_CENTRE = (12.0, 0.0, 6.0)
CLOSEUP_DISTANCE = 260.0
SQUAD_SPACING = 170.0
SQUAD_YAWS = (-20.0, 10.0, -5.0, 25.0, -15.0, 5.0)
RTS_ELEVATION = 52.0
RTS_DISTANCE = 2600.0
RTS_FOV = 30.0
CAPTURE_AT_SECONDS = (25.0, 50.0)
QUIT_AT_SECONDS = 55.0
_state = {"elapsed": 0.0, "done": set(), "handle": None}


def spawn_ground(spawned, centre, size_metres):
    ground = _spawn_asset(PLANE, 0.0, (centre[0], centre[1], centre[2]))
    ground.set_actor_scale3d(unreal.Vector(size_metres, size_metres, 1.0))
    component = ground.static_mesh_component
    material = component.create_dynamic_material_instance(0)
    material.set_vector_parameter_value("Color", GROUND_COLOUR)
    spawned.append(ground)
    return ground


def capture(name, actors, centre, distance, azimuth, elevation, fov, light_radius, res=1024):
    spawned = list(_spawn_studio_lights(centre, light_radius, azimuth, 8.0))
    az, el = math.radians(azimuth), math.radians(elevation)
    offset = unreal.Vector(math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)) * distance
    cam_loc = centre + offset
    cam_rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, centre)
    cap_actor, cap, rt = _make_capture(_world(), res, unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR,
                                       unreal.TextureRenderTargetFormat.RTF_RGBA8, actors, cam_loc, cam_rot, fov, 0.0,
                                       AMBIENT_CUBEMAP, 2.5)
    spawned.append(cap_actor)
    cap.capture_scene()
    unreal.RenderingLibrary.export_render_target(_world(), rt, OUT_DIR, name + ".png")
    _destroy(spawned)
    unreal.log("ZEISS_RENDER wrote %s" % name)


def render_closeups():
    for name, mesh in MESHES.items():
        spawned = []
        try:
            gun = _spawn_asset(mesh, 0.0)
            spawned.append(gun)
            gun.static_mesh_component.prestream_textures(60.0, True)
            # No ground: the additive beam reads on the black background, as it does on dark terrain.
            centre = STUDIO_LOCATION + unreal.Vector(*CLOSEUP_CENTRE)
            capture("closeup_" + name, [gun], centre, CLOSEUP_DISTANCE, -62.0, 16.0, 30.0, 80.0)
        finally:
            _destroy(spawned)


def spawn_soldier(spawned, index, gun_mesh):
    location = ((index % 3) * SQUAD_SPACING, (index // 3) * SQUAD_SPACING * 1.3, 0.0)
    soldier = _spawn_asset(SOLDIER, SQUAD_YAWS[index], location, anim_path=AIM, anim_time=1.0)
    spawned.append(soldier)
    gun = _spawn_asset(gun_mesh, 0.0)
    spawned.append(gun)
    gun.root_component.attach_to_component(
        soldier.skeletal_mesh_component, "GunSocket", unreal.AttachmentRule.KEEP_RELATIVE,
        unreal.AttachmentRule.KEEP_RELATIVE, unreal.AttachmentRule.KEEP_RELATIVE, False)
    gun.root_component.set_relative_transform(
        unreal.Transform(unreal.Vector(*GUN_REL_LOC), unreal.Rotator(*GUN_REL_ROT)), False, False)
    return [soldier, gun]


def render_squads():
    for label in ("default", "zeiss"):
        spawned = []
        try:
            actors = []
            for index in range(len(SQUAD_YAWS)):
                actors.extend(spawn_soldier(spawned, index, MESHES["StG44_" + label]))
            actors.append(spawn_ground(spawned, (0.0, 0.0, 0.0), 60.0))
            centre = STUDIO_LOCATION + unreal.Vector(SQUAD_SPACING * 1.5, SQUAD_SPACING * 0.6, 60.0)
            capture("squad_rts_" + label, actors, centre, RTS_DISTANCE, -110.0, RTS_ELEVATION, RTS_FOV, 700.0)
        finally:
            _destroy(spawned)


def render_all(label):
    try:
        render_closeups()
        render_squads()
        unreal.log("ZEISS_RENDER pass %s done" % label)
    except Exception as error:  # noqa: BLE001
        unreal.log_error("ZEISS_RENDER FAILED %s %s" % (label, error))


def on_tick(delta_seconds):
    _state["elapsed"] += delta_seconds
    for index, at in enumerate(CAPTURE_AT_SECONDS):
        if _state["elapsed"] >= at and index not in _state["done"]:
            _state["done"].add(index)
            render_all("after %.0f s" % _state["elapsed"])
    if _state["elapsed"] >= QUIT_AT_SECONDS:
        unreal.unregister_slate_post_tick_callback(_state["handle"])
        unreal.SystemLibrary.quit_editor()


render_all("warm-up")
_state["handle"] = unreal.register_slate_post_tick_callback(on_tick)
