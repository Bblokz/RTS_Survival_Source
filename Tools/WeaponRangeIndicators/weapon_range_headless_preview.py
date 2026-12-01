"""Throwaway-editor run: builds the weapon range materials, then captures them top-down on real engine planes.
Never run this in the shared editor; it quits the editor when done.
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding

The shaders read the plane's local position, so a canvas draw (draw_material_to_render_target) cannot preview them.
Each case is set up the way URTSRadiusPoolSubsystem does it: the 100 cm engine plane scaled to the diameter, a MID
with RadiusCm (and WeaponArc, the half-angle). The arc cases are yawed so "the wedge follows actor forward" is proven:
in every picture, image up is world +X and the actor's forward is drawn as a small cube 1.15 R out.
M_CommandAuraRadius is the control: if it is blank too, the capture is at fault, not the new shaders.
Output: Saved/WeaponRangeIndicators/*.png + result.json.
"""
import json
import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/WeaponRangeIndicators/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/WeaponRangeIndicators/'
FOLDER = '/Game/RTS_Survival/Materials/RadiusMaterials/'
# name, material, radius cm, half-angle (None = no arc), actor yaw
CASES = [
    ('circle_new_3000', 'M_WeaponRangeRadius', 3000.0, None, 0.0),
    ('circle_new_900', 'M_WeaponRangeRadius', 900.0, None, 0.0),
    ('arc_new_15deg_yaw90', 'M_WeaponArcRange', 3000.0, 15.0, 90.0),
    ('arc_new_60deg_yaw0', 'M_WeaponArcRange', 3000.0, 60.0, 0.0),
    ('arc_new_25deg_yaw-135_r1500', 'M_WeaponArcRange', 1500.0, 25.0, -135.0),
    ('circle_old_3000', 'MI_WeaponRange', 3000.0, None, 0.0),
    ('arc_old_15deg_yaw90', 'M_ArcRange', 3000.0, 15.0, 90.0),
    ('control_command_aura_3000', 'M_CommandAuraRadius', 3000.0, None, 0.0),
]
SPACING = 9000.0
PIXELS = 768
S = {'phase': 'build', 't': 0.0, 'mark': 0.0, 'log': [], 'spawned': [], 'rigs': []}


def log(message):
    S['log'].append(str(message))
    unreal.log('WRANGE ' + str(message))


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def ground_z(x, y):
    hit = unreal.SystemLibrary.line_trace_single(world(), unreal.Vector(x, y, 50000.0), unreal.Vector(x, y, -50000.0),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return 0.0
    return hit.to_tuple()[4].z


def spawn(cls, location, rotation):
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, location, rotation)
    S['spawned'].append(actor)
    return actor


def build():
    exec(open(TOOLS + 'build_weapon_range_materials.py').read(), {'__name__': 'weapon_range_build'})
    for name in ('M_WeaponArcRange', 'M_WeaponRangeRadius'):
        material = unreal.load_asset(FOLDER + name)
        log(f'{name} exists={material is not None}')


def stats():
    for name in ('M_WeaponArcRange', 'M_WeaponRangeRadius'):
        material = unreal.load_asset(FOLDER + name)
        try:
            statistics = unreal.MaterialEditingLibrary.get_statistics(material)
            log(f'{name} pixel instructions={statistics.num_pixel_shader_instructions} '
                f'vertex={statistics.num_vertex_shader_instructions}')
        except Exception as error:
            log(f'{name} statistics failed: {error}')


def set_up_rigs():
    plane = unreal.load_asset('/Engine/BasicShapes/Plane')
    cube = unreal.load_asset('/Engine/BasicShapes/Cube')
    for index, (name, material_name, radius, half_angle, yaw) in enumerate(CASES):
        x = (index % 3 - 1) * SPACING
        y = (index // 3 - 1) * SPACING
        z = ground_z(x, y) + 25.0
        material = unreal.load_asset(FOLDER + material_name)
        disc = spawn(unreal.StaticMeshActor, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
        component = disc.static_mesh_component
        component.set_mobility(unreal.ComponentMobility.MOVABLE)
        component.set_static_mesh(plane)
        component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        component.set_cast_shadow(False)
        disc.set_actor_scale3d(unreal.Vector(2.0 * radius / 100.0, 2.0 * radius / 100.0, 1.0))
        dynamic = component.create_dynamic_material_instance(0, material)
        dynamic.set_scalar_parameter_value('RadiusCm', radius)
        if half_angle is not None:
            dynamic.set_scalar_parameter_value('WeaponArc', half_angle)
        # Forward marker: a small cube on the actor's +X, outside the disc.
        forward = disc.get_actor_forward_vector()
        marker = spawn(unreal.StaticMeshActor, unreal.Vector(x + forward.x * radius * 1.15, y + forward.y * radius * 1.15, z),
                       unreal.Rotator(0.0, 0.0, 0.0))
        marker.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        marker.static_mesh_component.set_static_mesh(cube)
        marker.set_actor_scale3d(unreal.Vector(radius / 1000.0, radius / 1000.0, 0.5))

        capture = spawn(unreal.SceneCapture2D, unreal.Vector(x, y, z + 6000.0), unreal.Rotator(0.0, -90.0, 0.0))
        capture_component = capture.capture_component2d
        capture_component.set_editor_property('projection_type', unreal.CameraProjectionMode.ORTHOGRAPHIC)
        capture_component.set_editor_property('ortho_width', radius * 2.5)
        capture_component.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        capture_component.set_editor_property('capture_every_frame', False)
        capture_component.set_editor_property('capture_on_movement', False)
        settings = capture_component.get_editor_property('post_process_settings')
        settings.set_editor_property('override_auto_exposure_method', True)
        settings.set_editor_property('auto_exposure_method', unreal.AutoExposureMethod.AEM_MANUAL)
        settings.set_editor_property('override_auto_exposure_apply_physical_camera_exposure', True)
        settings.set_editor_property('auto_exposure_apply_physical_camera_exposure', False)
        settings.set_editor_property('override_auto_exposure_bias', True)
        settings.set_editor_property('auto_exposure_bias', 0.0)
        capture_component.set_editor_property('post_process_settings', settings)
        capture_component.set_editor_property('post_process_blend_weight', 1.0)
        target = unreal.RenderingLibrary.create_render_target2d(world(), PIXELS, PIXELS,
                                                                unreal.TextureRenderTargetFormat.RTF_RGBA8)
        capture_component.set_editor_property('texture_target', target)
        S['rigs'].append((name, capture_component, target))
        log(f'{name}: {material_name} R={radius} arc={half_angle} yaw={yaw} at ({x},{y},{z:.0f}) '
            f'forward=({forward.x:.2f},{forward.y:.2f})')


def capture(suffix):
    for name, capture_component, target in S['rigs']:
        capture_component.capture_scene()
        unreal.RenderingLibrary.export_render_target(world(), target, OUT, f'{name}{suffix}.png')
    log(f'captured {len(S["rigs"])} {suffix}')


def finish():
    for actor in S['spawned']:
        try:
            actor.destroy_actor()
        except Exception:
            pass
    json.dump(S['log'], open(OUT + 'result.json', 'w'), indent=1)
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def tick(delta):
    S['t'] += delta
    try:
        if S['phase'] == 'build' and S['t'] > 20.0:
            S['phase'] = 'building'
            build()
            S['phase'] = 'compile_wait'
            S['mark'] = S['t']
        elif S['phase'] == 'compile_wait' and S['t'] - S['mark'] > 15.0:
            set_up_rigs()
            S['phase'] = 'warm'
            S['mark'] = S['t']
        elif S['phase'] == 'warm' and S['t'] - S['mark'] > 90.0:
            stats()
            capture('_a')
            S['phase'] = 'settle'
            S['mark'] = S['t']
        elif S['phase'] == 'settle' and S['t'] - S['mark'] > 60.0:
            capture('')
            finish()
    except Exception as error:
        log(f'ERROR in {S["phase"]}: {error}')
        finish()


unreal.register_slate_post_tick_callback(tick)
