"""Throwaway-editor run: captures infantry selection rings the way the game camera sees them.
Never run this in the shared editor; it quits the editor when done. Runner: run_selection_decal_capture.sh.

Places two loose squads of an infantry blueprint, one on the dark test landscape and one on a light ground patch
(contrast is what matters), plus one tank for comparison on RTS_ToCopySmall. Each soldier shows the material its own
SelectionComponent holds (selected, or deselected for the last two), so the shot follows the blueprint, not this file.
The camera is set up like the RTS camera pawn (spring arm pitch and FOV read from RTS_BP_CameraPawn), manual exposure,
at three arm lengths.
Pass a case name in SELDECAL_CASE (env) to tag the output; output: Saved/SelectionDecals/<case>_<shot>.png.
"""
import json
import math
import os
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/SelectionDecals/'
CASE = os.environ.get('SELDECAL_CASE', 'current')
INFANTRY = '/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Ger_Inf_Kar'
TANK = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/TigerII/Ger_Vehicle_TigerII'
LIGHT_GROUND = '/Engine/EngineMaterials/DefaultMaterial'
# Light patch centre offset from the dark squad (cm) and its size (m).
LIGHT_OFFSET = (0.0, 1100.0)
LIGHT_PATCH_METRES = 9.0
EXPOSURE_BIAS = 0.0
# The test map is lit for gameplay tests, not looks: a temporary sun makes the ground read at daylight brightness.
SUN_LUX = 10.0
SUN_PITCH = -55.0
# Soldier offsets from the group centre (cm): a loose squad of five, the last two deselected.
SOLDIERS = [(0, 0, True), (180, 120, True), (-160, 150, True), (60, -200, False), (-220, -120, False)]
TANK_OFFSET = (900.0, 0.0)
# name, arm length (cm)
SHOTS = [('close', 1500.0), ('mid', 3000.0), ('far', 5200.0)]
DEFAULT_PITCH = -70.0
WIDTH, HEIGHT = 1280, 720
S = {'phase': 'wait', 't': 0.0, 'mark': 0.0, 'log': [], 'spawned': [], 'rigs': []}


def log(message):
    S['log'].append(str(message))
    unreal.log_warning('SELDECAL ' + str(message))


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def ground_z(x, y):
    hit = unreal.SystemLibrary.line_trace_single(world(), unreal.Vector(x, y, 50000.0), unreal.Vector(x, y, -50000.0),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return 0.0
    return hit.to_tuple()[4].z


def spawn_bp(path, location, yaw):
    cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
        cls, location, unreal.Rotator(0.0, 0.0, yaw))
    S['spawned'].append(actor)
    return actor


def camera_rig():
    """Reads the camera pawn's spring arm pitch and camera field of view."""
    bp = unreal.load_asset('/Game/RTS_Survival/Blueprints/Player/RTS_BP_CameraPawn')
    pitch, fov = DEFAULT_PITCH, 90.0
    subsys = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for handle in subsys.k2_gather_subobject_data_for_blueprint(bp):
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(
            unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
        if isinstance(obj, unreal.SpringArmComponent):
            rotation = obj.get_editor_property('relative_rotation')
            log(f'spring arm rotation {rotation} length {obj.get_editor_property("target_arm_length")}')
            if abs(rotation.pitch) > 1.0:
                pitch = rotation.pitch
        if isinstance(obj, unreal.CameraComponent):
            fov = obj.get_editor_property('field_of_view')
            log(f'camera fov {fov} rotation {obj.get_editor_property("relative_rotation")}')
    return pitch, fov


def show_decal(actor, selected):
    selection = actor.get_components_by_class(unreal.SelectionComponent)
    if len(selection) == 0:
        log(f'{actor.get_name()} has no SelectionComponent')
        return
    # SELDECAL_DESELECTED=hostile shows the red ring hostile soldiers get instead of the deselected ring.
    deselected_slot = ('hostile_marker_material' if os.environ.get('SELDECAL_DESELECTED') == 'hostile'
                       else 'deselected_material')
    material = selection[0].get_editor_property('selected_material' if selected else deselected_slot)
    log(f'{actor.get_name()} {"selected" if selected else "deselected"} material '
        f'{material.get_path_name() if material else None}')
    for component in actor.get_components_by_class(unreal.DecalComponent):
        component.set_decal_material(material)
        component.set_visibility(True, False)
        component.set_hidden_in_game(False, False)
        log(f'{actor.get_name()} decal {component.get_name()} size={component.get_editor_property("decal_size")} '
            f'scale={component.get_editor_property("relative_scale3d")} fade={component.get_editor_property("fade_screen_size")}')


def light_patch(x, y):
    z = ground_z(x, y) + 3.0
    patch = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
        unreal.StaticMeshActor, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, 0.0))
    S['spawned'].append(patch)
    component = patch.static_mesh_component
    component.set_mobility(unreal.ComponentMobility.MOVABLE)
    component.set_static_mesh(unreal.load_asset('/Engine/BasicShapes/Plane'))
    component.set_material(0, unreal.load_asset(LIGHT_GROUND))
    component.set_cast_shadow(False)
    patch.set_actor_scale3d(unreal.Vector(LIGHT_PATCH_METRES, LIGHT_PATCH_METRES, 1.0))
    return z


def squad(cx, cy, floor_z=None):
    for dx, dy, selected in SOLDIERS:
        z = (floor_z if floor_z is not None else ground_z(cx + dx, cy + dy)) + 92.0
        soldier = spawn_bp(INFANTRY, unreal.Vector(cx + dx, cy + dy, z), 30.0 * dx / 100.0)
        show_decal(soldier, selected)


def exposure(component):
    settings = component.get_editor_property('post_process_settings')
    settings.set_editor_property('override_auto_exposure_method', True)
    settings.set_editor_property('auto_exposure_method', unreal.AutoExposureMethod.AEM_MANUAL)
    settings.set_editor_property('override_auto_exposure_apply_physical_camera_exposure', True)
    settings.set_editor_property('auto_exposure_apply_physical_camera_exposure', False)
    settings.set_editor_property('override_auto_exposure_bias', True)
    settings.set_editor_property('auto_exposure_bias', EXPOSURE_BIAS)
    component.set_editor_property('post_process_settings', settings)
    component.set_editor_property('post_process_blend_weight', 1.0)


def sun():
    light = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
        unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 3000.0), unreal.Rotator(0.0, SUN_PITCH, 35.0))
    S['spawned'].append(light)
    component = light.get_component_by_class(unreal.DirectionalLightComponent)
    component.set_editor_property('intensity', SUN_LUX)
    component.set_editor_property('atmosphere_sun_light_index', 1)


def set_up():
    cx, cy = 0.0, 0.0
    sun()
    squad(cx, cy)
    lx, ly = cx + LIGHT_OFFSET[0], cy + LIGHT_OFFSET[1]
    squad(lx, ly, light_patch(lx, ly))
    tx, ty = cx + TANK_OFFSET[0], cy + TANK_OFFSET[1]
    tank = spawn_bp(TANK, unreal.Vector(tx, ty, ground_z(tx, ty) + 60.0), 90.0)
    show_decal(tank, True)

    pitch, fov = camera_rig()
    focus = unreal.Vector(cx + 350.0, cy + LIGHT_OFFSET[1] * 0.5, ground_z(cx, cy))
    for name, arm in SHOTS:
        # Spring arm: the camera sits arm cm back along the pitched view direction from the focus.
        p = math.radians(-pitch)
        location = unreal.Vector(focus.x - arm * math.cos(p), focus.y, focus.z + arm * math.sin(p))
        capture = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
            unreal.SceneCapture2D, location, unreal.Rotator(0.0, pitch, 0.0))
        S['spawned'].append(capture)
        component = capture.capture_component2d
        component.set_editor_property('fov_angle', fov)
        component.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        component.set_editor_property('capture_every_frame', False)
        component.set_editor_property('capture_on_movement', False)
        exposure(component)
        target = unreal.RenderingLibrary.create_render_target2d(world(), WIDTH, HEIGHT,
                                                                unreal.TextureRenderTargetFormat.RTF_RGBA8)
        component.set_editor_property('texture_target', target)
        S['rigs'].append((name, component, target))
        log(f'shot {name}: arm {arm} pitch {pitch} fov {fov} camera {location}')


def capture(suffix):
    for name, component, target in S['rigs']:
        component.capture_scene()
        unreal.RenderingLibrary.export_render_target(world(), target, OUT, f'{CASE}_{name}{suffix}.png')
    log(f'captured {len(S["rigs"])}{suffix}')


def finish():
    for actor in S['spawned']:
        try:
            actor.destroy_actor()
        except Exception:
            pass
    os.makedirs(OUT, exist_ok=True)
    json.dump(S['log'], open(OUT + CASE + '_log.json', 'w'), indent=1)
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def tick(delta):
    S['t'] += delta
    try:
        if S['phase'] == 'wait' and S['t'] > 20.0:
            set_up()
            S['phase'] = 'warm'
            S['mark'] = S['t']
        elif S['phase'] == 'warm' and S['t'] - S['mark'] > 60.0:
            capture('')
            finish()
    except Exception as error:
        log(f'ERROR in {S["phase"]}: {error}')
        finish()


unreal.register_slate_post_tick_callback(tick)
