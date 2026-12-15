"""Renders the Sperber lamp on Panther D / G / II and the searchlight truck's beam in Unreal (real materials) for the
owner and for tuning BeamIntensity. The Sperber lamp is runtime-only, so the render mounts it like the kit does:
on the turret mesh component, at the placement of final/placements.json, world scale 1.
Run in a rendering editor (not -nullrhi), headless with -RenderOffscreen: "-ExecCmds=py <copy of this file>".
Writes Saved/ClaudeExports/LampBeams/ingame/<shot>.png.
"""
import json
import math

import unreal

exec(open("D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/TechIcons/ue_render_unit.py").read())  # noqa: S102

OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/ingame"
PLACEMENTS = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/final/placements.json"
VEHICLES = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
LAMP_MESH = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits/SperberNightSight/SM_SperberLamp"
UNITS = {
    "PantherD": VEHICLES + "Ger_Heavy/PantherD/Ger_Vehicle_PantherD",
    "PantherG": VEHICLES + "Ger_Heavy/PantherG/Ger_Vehicle_PantherG",
    "PantherII": VEHICLES + "Ger_Heavy/PantherII/Ger_Vehicle_PantherII",
    "SearchlightTruck": VEHICLES + "Ger_ArmoredCar/Sdkfz7_Flak/Ger_Vehicle_Sdkfz7Flak_SearchlightTruck",
}
HIDE = ("Selection", "Collision", "Decal", "Preview")
PLANE = "/Engine/BasicShapes/Plane"
GROUND_COLOUR = unreal.LinearColor(0.07, 0.065, 0.05, 1.0)
LIGHT_INTENSITY = 4.0
ROW_SPACING = 1100.0
CLOSE_DISTANCE = 1900.0
CLOSE_ELEVATION = 38.0
CLOSE_AZIMUTH = -150.0
RTS_ELEVATION = 52.0
RTS_DISTANCE = 7600.0
RTS_AZIMUTH = -120.0
FOV = 30.0
CAPTURE_AT_SECONDS = (25.0, 50.0)
QUIT_AT_SECONDS = 55.0
_state = {"elapsed": 0.0, "done": set(), "handle": None}


def turret_mesh_with_placement(actors, placements):
    for actor in actors:
        for component in actor.get_components_by_class(unreal.MeshComponent):
            asset = None
            if isinstance(component, unreal.SkinnedMeshComponent):
                asset = component.get_skinned_asset()
            elif isinstance(component, unreal.StaticMeshComponent):
                asset = component.static_mesh
            if asset is None:
                continue
            path = asset.get_path_name().split(".")[0]
            for spec in placements.values():
                if spec["asset"] == path:
                    return component, spec
    return None, None


def mount_lamp(spawned, actors, placements):
    turret_mesh, spec = turret_mesh_with_placement(actors, placements)
    if turret_mesh is None:
        unreal.log_error("LAMP_RENDER no placement matches %s" % [a.get_name() for a in actors])
        return None
    lamp = _spawn_asset(LAMP_MESH, 0.0)
    spawned.append(lamp)
    rule = unreal.AttachmentRule.KEEP_RELATIVE
    lamp.root_component.attach_to_component(turret_mesh, "", rule, rule, rule, False)
    lamp.root_component.set_relative_transform(
        unreal.Transform(unreal.Vector(*spec["location_cm"]), unreal.Rotator(0.0, spec["pitch_degrees"], 0.0)),
        False, False)
    lamp.root_component.set_world_scale3d(unreal.Vector(1.0, 1.0, 1.0))
    return lamp


def spawn_unit(spawned, name, location, placements):
    root = _spawn_asset(UNITS[name], 0.0, location)
    spawned.append(root)
    actors = _collect_actors(root)
    spawned.extend(a for a in actors if a is not root)
    if name != "SearchlightTruck":
        lamp = mount_lamp(spawned, actors, placements)
        if lamp is not None:
            actors.append(lamp)
    _visible_mesh_components(actors, HIDE)
    return actors


def spawn_ground(spawned, size_metres):
    ground = _spawn_asset(PLANE, 0.0, (0.0, 0.0, 0.0))
    ground.set_actor_scale3d(unreal.Vector(size_metres, size_metres, 1.0))
    material = ground.static_mesh_component.create_dynamic_material_instance(0)
    material.set_vector_parameter_value("Color", GROUND_COLOUR)
    spawned.append(ground)
    return ground


def capture(name, actors, centre, distance, azimuth, elevation, light_radius, res=1280):
    spawned = list(_spawn_studio_lights(centre, light_radius, azimuth, LIGHT_INTENSITY))
    az, el = math.radians(azimuth), math.radians(elevation)
    offset = unreal.Vector(math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)) * distance
    cam_loc = centre + offset
    cam_rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, centre)
    cap_actor, cap, rt = _make_capture(_world(), res, unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR,
                                       unreal.TextureRenderTargetFormat.RTF_RGBA8, actors, cam_loc, cam_rot, FOV, 0.0,
                                       AMBIENT_CUBEMAP, 1.5)
    spawned.append(cap_actor)
    cap.capture_scene()
    unreal.RenderingLibrary.export_render_target(_world(), rt, OUT_DIR, name + ".png")
    _destroy(spawned)
    unreal.log("LAMP_RENDER wrote %s" % name)


def render_closeups(placements):
    for name in UNITS:
        spawned = []
        try:
            actors = spawn_unit(spawned, name, (0.0, 0.0, 0.0), placements)
            actors.append(spawn_ground(spawned, 80.0))
            centre = STUDIO_LOCATION + unreal.Vector(350.0, 0.0, 150.0)
            capture("close_" + name, actors, centre, CLOSE_DISTANCE, CLOSE_AZIMUTH, CLOSE_ELEVATION, 900.0)
        finally:
            _destroy(spawned)


def render_rts(placements):
    spawned = []
    try:
        actors = []
        for index, name in enumerate(UNITS):
            actors.extend(spawn_unit(spawned, name, (0.0, (index - 1.5) * ROW_SPACING, 0.0), placements))
        actors.append(spawn_ground(spawned, 150.0))
        centre = STUDIO_LOCATION + unreal.Vector(500.0, -250.0, 100.0)
        capture("rts_all", actors, centre, RTS_DISTANCE, RTS_AZIMUTH, RTS_ELEVATION, 2500.0, res=1600)
    finally:
        _destroy(spawned)


def render_all(label):
    try:
        with open(PLACEMENTS) as handle:
            placements = json.load(handle)
        render_closeups(placements)
        render_rts(placements)
        unreal.log("LAMP_RENDER pass %s done" % label)
    except Exception as error:  # noqa: BLE001
        unreal.log_error("LAMP_RENDER FAILED %s %s" % (label, error))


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
