"""Renders the pictures of the five trench positions from the game's own meshes and textures.

Two kinds of picture per position:
  option    the position unmanned on its stand in a run of field trench on sunlit sand (the look of the gun pit
            pictures): <name>.png, plus <name>_mask.png whose alpha is where the position shows.
  operator  the weapon alone on a transparent film, for the small icon above the vacant spot: <name>_operator.png.

Sources: Saved/TrenchPositionIcons/src (ue_export_trench_icon_sources.py + convert_trench_icon_textures.py).
Meshes, materials and the studio rig come from the house PBR icon library (BarrageIcons/pbr_icon_lib.py and
designs/mesh/game_mesh.py). Cycles on the CPU, so it never touches the GPU an open editor is using.

  blender.exe -b --factory-startup --python blender_trench_position_icons.py -- <out dir> [names] [kinds] [size] [samples]
  names: comma list of MG42,Panzerschreck,Mortar,Observation,DShK (default all)
  kinds: comma list of option,operator (default both)
Then trench_position_icons_finish.py grades them, scales them and engraves the placard badges.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
BARRAGE_ICONS = os.path.join(HERE, '..', 'BarrageIcons')
sys.path.insert(0, BARRAGE_ICONS)
sys.path.insert(0, os.path.join(BARRAGE_ICONS, 'designs', 'mesh'))
import pbr_icon_lib as L  # noqa: E402
import game_mesh as GM  # noqa: E402

GM.SRC = 'D:/UE5Projects/RTS_Survival/Saved/TrenchPositionIcons/src/'
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT_DIR = argv[0] if argv else 'D:/UE5Projects/RTS_Survival/Saved/TrenchPositionIcons/renders'
ONLY = argv[1].split(',') if len(argv) > 1 and argv[1] else None
KINDS = argv[2].split(',') if len(argv) > 2 and argv[2] else ['option', 'operator']
SIZE = int(argv[3]) if len(argv) > 3 else 768
SAMPLES = int(argv[4]) if len(argv) > 4 else 128

TRENCH_FLOOR = 0.04
PIECE_LENGTH = 2.5
# The turret rigs on their posts, in metres: these mirror MG42Height, MG42TurretScale and DShKHeight in
# RTS_Survival/Buildings/FieldTrench/Modifications/TrenchModificationTypes.cpp.
MG42_HEIGHT = 0.93
MG42_TURRET_SCALE = 0.66
DSHK_HEIGHT = 0.53
# Linear colours. The sand is the ground of the gun pit pictures; the bank is the same sand, dug up.
SAND = (0.56, 0.20, 0.042)
SAND_DARK = (0.36, 0.115, 0.024)
BANK = (0.46, 0.17, 0.04)
# The stands' steel: M_TrenchPosition_Steel (ue_setup_trench_positions.py).
STAND_STEEL = (0.085, 0.095, 0.08)

# One row per position.
#   kit        which trench: Ger or Sov
#   yaw        degrees the position is turned in the trench (0 = the gun points along the trench's +X)
#   target     the point the camera looks at (metres; x along the trench, y across it, z up)
#   azimuth    degrees of the camera round the target, 0 = looking along the trench, 90 = across it
#   elevation  degrees of the camera above the ground
#   width      metres of scene across the picture at the target
#   sun        the sun: degrees round the target from the camera (positive = on the camera's left) and degrees
#              above the ground
ICONS = {
    # Framed closer than the DShK: the trench MG 42 is drawn at MG42_TURRET_SCALE.
    'MG42': dict(kit='Ger', yaw=115.0, target=(0.0, 0.1, 1.4), azimuth=135.0, elevation=40.0, width=1.8,
                 sun=(35.0, 38.0)),
    'Panzerschreck': dict(kit='Ger', yaw=115.0, target=(0.0, 0.1, 1.5), azimuth=135.0, elevation=40.0, width=2.3,
                          sun=(35.0, 38.0)),
    'Mortar': dict(kit='Ger', yaw=115.0, target=(0.0, 0.05, 0.36), azimuth=135.0, elevation=45.0, width=1.5,
                   sun=(35.0, 38.0)),
    # Turned so both arms of the scissor scope show.
    'Observation': dict(kit='Ger', yaw=72.0, target=(0.0, 0.0, 1.12), azimuth=135.0, elevation=40.0, width=1.75,
                        sun=(35.0, 38.0)),
    'DShK': dict(kit='Sov', yaw=115.0, target=(0.0, 0.1, 1.45), azimuth=135.0, elevation=40.0, width=2.3,
                 sun=(35.0, 38.0)),
}
# The operator icons: the weapon alone. yaw turns it about Z, pitch lifts the muzzle, both in degrees; the camera
# looks along +Y from a little above and frames the weapon's bounds.
OPERATOR = {
    'MG42': dict(yaw=28.0, pitch=0.0, elevation=14.0, mount=True),
    'Panzerschreck': dict(yaw=20.0, pitch=33.0, elevation=10.0),
    'Mortar': dict(yaw=-35.0, pitch=0.0, elevation=14.0),
    'Observation': dict(yaw=62.0, pitch=0.0, elevation=8.0),
    'DShK': dict(yaw=28.0, pitch=0.0, elevation=14.0, mount=True),
}


# ---------------------------------------------------------------------------------------------------------- materials

def sand_material(name, colour, dark, ripple):
    """Dry sand: two tones, fine grain, and wind ripples when ripple > 0."""
    material, tree, bsdf = L.new_mat(name)
    coordinates = tree.nodes.new('ShaderNodeTexCoord')
    patches = L.noise(tree, 0.9, 5.0)
    tree.links.new(coordinates.outputs['Object'], patches.inputs['Vector'])
    ramp = tree.nodes.new('ShaderNodeValToRGB')
    ramp.color_ramp.elements[0].position = 0.3
    ramp.color_ramp.elements[0].color = (*dark, 1.0)
    ramp.color_ramp.elements[1].position = 0.7
    ramp.color_ramp.elements[1].color = (*colour, 1.0)
    tree.links.new(patches.outputs['Fac'], ramp.inputs['Fac'])
    tree.links.new(ramp.outputs['Color'], bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.9
    grain = L.noise(tree, 140.0, 4.0)
    tree.links.new(coordinates.outputs['Object'], grain.inputs['Vector'])
    height = grain.outputs['Fac']
    if ripple > 0.0:
        stretch = tree.nodes.new('ShaderNodeMapping')
        stretch.inputs['Rotation'].default_value = (0.0, 0.0, math.radians(35.0))
        stretch.inputs['Scale'].default_value = (1.0, 0.18, 1.0)
        tree.links.new(coordinates.outputs['Object'], stretch.inputs['Vector'])
        waves = tree.nodes.new('ShaderNodeTexWave')
        waves.inputs['Scale'].default_value = 5.0
        waves.inputs['Distortion'].default_value = 3.0
        waves.inputs['Detail'].default_value = 2.0
        tree.links.new(stretch.outputs['Vector'], waves.inputs['Vector'])
        mix = tree.nodes.new('ShaderNodeMath')
        mix.operation = 'MULTIPLY_ADD'
        mix.inputs[1].default_value = ripple
        tree.links.new(waves.outputs['Fac'], mix.inputs[0])
        tree.links.new(grain.outputs['Fac'], mix.inputs[2])
        height = mix.outputs['Value']
    bump = tree.nodes.new('ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.6
    bump.inputs['Distance'].default_value = 0.03
    tree.links.new(height, bump.inputs['Height'])
    tree.links.new(bump.outputs['Normal'], bsdf.inputs['Normal'])
    return material


def steel(name, colour, low, high):
    return L.mat_metal(name, colour, low, high, 0.03)


def trench_materials(kit):
    """Slot index -> material of a trench piece."""
    bank = sand_material('TrenchBank', BANK, SAND_DARK, 0.0)
    if kit == 'Ger':
        piece = 'SM_FieldTrench_Straight_250_A'
        return {
            0: GM.pbr('TrenchPlanks', piece, 'T_GerCamoConretePalet_D', 'T_GerCamoConretePalet_N',
                      'T_GerCamoConretePalet_RAOM', 'RAOM', rough=(0.55, 1.0), metal=0.0, ao=0.3, bright=1.15),
            1: GM.pbr('TrenchSandbags', piece, 'T_Sn0Sn1Sn2Scaffold_Atlas_Diffuse',
                      'T_Sn0Sn1Sn2Scaffold_Atlas_Normal', 'T_Sn0Sn1Sn2Scaffold_Atlas_RAOM', 'RAOM',
                      rough_const=0.9, metal_const=0.0, ao=0.0, tint=(1.1, 1.0, 0.82), bright=1.7,
                      nstrength=0.6),
            2: bank,
        }
    piece = 'SM_SovFieldTrench_Straight_250_A'
    return {
        # M_SovFieldTrench_Wood: Brightness 1.25.
        0: GM.pbr('SovTrenchLogs', piece, 'T_SovFieldTrench_Wood_D', 'T_SovFieldTrench_Wood_N', rough_const=0.8,
                  metal_const=0.0, bright=1.25),
        1: GM.pbr('SovTrenchSandbags', piece, 'T_SandBag_DesertColor', 'T_SandBag_01_Normal', rough_const=0.9,
                  metal_const=0.0),
        2: bank,
    }


def stand_materials(mesh):
    wood = GM.pbr('StandWood', mesh, 'T_SovFieldTrench_Wood_D', 'T_SovFieldTrench_Wood_N', rough_const=0.8,
                  metal_const=0.0, tint=(1.0, 0.86, 0.66), bright=0.95)
    return {0: wood, 1: L.mat_paint('StandSteel', STAND_STEEL, 0.45, 0.6)}


def mg42_materials():
    """The MG 42 has no material in game (17 empty slots). Its slots do part it by material, so each gets what the
    real gun has there: blued steel, a darker barrel, a wooden stock and grip, a field grey belt drum, brass."""
    body = steel('MG42Body', (0.18, 0.19, 0.205), 0.38, 0.56)
    barrel = steel('MG42Barrel', (0.10, 0.105, 0.115), 0.32, 0.5)
    parts = steel('MG42Parts', (0.28, 0.29, 0.31), 0.3, 0.46)
    wood = L.mat_wood('MG42Stock', (0.30, 0.115, 0.04))
    drum = L.mat_paint('MG42Drum', (0.11, 0.125, 0.10), 0.4, 0.55)
    materials = {index: parts for index in range(17)}
    materials.update({1: body, 11: barrel, 16: wood, 7: drum, 8: drum, 9: drum})
    materials.update({index: L.MATS['brass'] for index in (2, 3, 4, 5)})
    return materials


def rig_materials(kit):
    """The DShK rig (tripod, cradle and the DShK itself): its one slot is named M_IS2 but carries the engine's grey
    grid in game. Sov: M_IS2's own texture (the IS tanks' roof DShK uses it). Ger: field grey paint, for the MG 42
    position's tripod."""
    if kit == 'Ger':
        return {0: L.mat_paint('RigFieldGrey', (0.13, 0.15, 0.125), 0.4, 0.55)}
    return {0: GM.pbr('RigIS2', 'IS-3_TopMG', 'IS2_1944_Base_Color', rough_const=0.45, metal_const=0.7,
                      bright=1.25)}


def panzerschreck_materials():
    mesh = 'SK_GerPanzerschreckPit_Gun'
    return {0: GM.pbr('Panzerschreck', mesh, 'T_Ger_InfWeapons_Base_atlas', 'T_Ger_InfWeapons_Normal_Atlas',
                      'T_Ger_InfWeapons_MetRouAO_Atlas', 'MRAO', rough=(0.35, 0.85), metal=0.25, ao=0.0,
                      bright=1.25)}


def mortar_materials():
    # MI_gerMortar: MetallicScalar 0.5.
    mesh = 'SK_GrW34_251MortarTW'
    return {0: GM.pbr('Mortar', mesh, 'T_GerMortar_mortar_dif', 'T_GerMortar_mortar_norm', rough_const=0.42,
                      metal_const=0.2, bright=1.7)}


# ------------------------------------------------------------------------------------------------------------- meshes

def empty(name, location=(0.0, 0.0, 0.0), yaw=0.0, scale=1.0, parent=None):
    node = bpy.data.objects.new(name, None)
    L.link(node)
    node.location = location
    node.rotation_euler = (0.0, 0.0, yaw)
    node.scale = (scale, scale, scale)
    node.parent = parent
    return node


def place(mesh_object, parent, location=(0.0, 0.0, 0.0), scale=1.0):
    mesh_object.parent = parent
    mesh_object.location = location
    mesh_object.scale = (scale, scale, scale)
    return mesh_object


def split_loose(mesh_object):
    bpy.context.view_layer.objects.active = mesh_object
    bpy.ops.object.select_all(action='DESELECT')
    mesh_object.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.separate(type='LOOSE')
    bpy.ops.object.mode_set(mode='OBJECT')
    return list(bpy.context.selected_objects)


def box_of(mesh_object):
    corners = [mesh_object.matrix_world @ Vector(corner) for corner in mesh_object.bound_box]
    low = Vector((min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)))
    high = Vector((max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)))
    return low, high


def rig_parts(kit, gun_wanted, mount_wanted, spare_boxes_wanted=True):
    """The DShK rig split into the gun (what hangs on the Gun bone) and its mount (tripod, cradle, ammunition box).
    The reference pose carries no weights, so the gun is told from the mount by height."""
    gun_bone_floor = 0.875
    kept = []
    for part in split_loose(GM.load('SK_DShKPit_Gun', rig_materials(kit))):
        low, high = box_of(part)
        # The ammunition box beside the cradle is not on the Gun bone: it stays when the MG 42 replaces the gun.
        is_gun = low.z >= gun_bone_floor and low.y < 0.085
        # Two spare boxes stand on the ground beside a leg.
        is_spare_box = high.z < 0.4 and -0.5 < low.x and high.x < -0.25 and low.y > 0.3
        if is_spare_box and not spare_boxes_wanted:
            bpy.data.objects.remove(part)
        elif (is_gun and gun_wanted) or (not is_gun and mount_wanted):
            kept.append(part)
        else:
            bpy.data.objects.remove(part)
    return kept


def build_trench(kit):
    names = {'Ger': ['SM_FieldTrench_Straight_250_A', 'SM_FieldTrench_Straight_250_B'],
             'Sov': ['SM_SovFieldTrench_Straight_250_A', 'SM_SovFieldTrench_Straight_250_B',
                     'SM_SovFieldTrench_Straight_250_C']}[kit]
    materials = trench_materials(kit)
    for index in range(-5, 5):
        piece = GM.load(names[index % len(names)], materials, obj_name='Trench{}'.format(index))
        # The position stands in the middle of the piece at the origin.
        piece.location = (index * PIECE_LENGTH + PIECE_LENGTH * 0.5, 0.0, 0.0)
    bpy.ops.mesh.primitive_plane_add(size=600.0, location=(0.0, 0.0, 0.0))
    bpy.context.active_object.data.materials.append(sand_material('Sand', SAND, SAND_DARK, 0.5))


def build_mg42(position, with_stand=True, with_mount=True):
    """The HQ MG 42 turret: the DShK rig with its Gun bone hidden and the MG 42 mesh at 0.2 on that bone
    (UPitMG42VisualComponent). On the trench post the whole rig, tripod and gun, is drawn at MG42_TURRET_SCALE about
    the rig's origin, which stands on the post's top at MG42_HEIGHT. Without the stand (the operator icon) the rig
    is at the origin, unscaled."""
    if with_stand:
        place(GM.load('SM_TrenchPosition_GunPost', stand_materials('SM_TrenchPosition_GunPost')), position)
        rig = empty('Rig', (0.0, 0.0, MG42_HEIGHT), scale=MG42_TURRET_SCALE, parent=position)
    else:
        rig = empty('Rig', parent=position)
    if with_mount:
        for part in rig_parts('Ger', False, True, with_stand):
            part.parent = rig
    place(GM.load('MG42', mg42_materials()), rig, (0.2, 0.0, 1.06), 0.2)


def build_dshk(position, with_stand=True, with_mount=True):
    if with_stand:
        place(GM.load('SM_TrenchPosition_GunPost_Sov', stand_materials('SM_TrenchPosition_GunPost_Sov')), position)
    rig = empty('Rig', (0.0, 0.0, DSHK_HEIGHT if with_stand else 0.0), parent=position)
    for part in rig_parts('Sov', True, with_mount, with_stand):
        part.parent = rig


def build_panzerschreck(position, with_stand=True, with_mount=True):
    if with_stand:
        place(GM.load('SM_TrenchPosition_Step', stand_materials('SM_TrenchPosition_Step')), position)
    gun = GM.load('SK_GerPanzerschreckPit_Gun', panzerschreck_materials())
    if with_stand:
        place(gun, position, (0.0, 0.0, 0.12))
        return
    # The mesh carries the crate the tube stands on in the pit: the operator icon shows the tube alone.
    crate_top = 1.3
    for part in split_loose(gun):
        if box_of(part)[1].z < crate_top:
            bpy.data.objects.remove(part)
        else:
            part.parent = position


def build_mortar(position, with_stand=True, with_mount=True):
    if with_stand:
        place(GM.load('SM_TrenchPosition_MortarBed', stand_materials('SM_TrenchPosition_MortarBed')), position)
    place(GM.load('SK_GrW34_251MortarTW', mortar_materials()), position, (0.0, 0.0, -0.24), 0.56)


def build_observation(position, with_stand=True, with_mount=True):
    place(GM.load('SM_TrenchPosition_ScissorScope', stand_materials('SM_TrenchPosition_ScissorScope')), position)


BUILDERS = {'MG42': build_mg42, 'Panzerschreck': build_panzerschreck, 'Mortar': build_mortar,
            'Observation': build_observation, 'DShK': build_dshk}


# -------------------------------------------------------------------------------------------------------------- scene

def new_scene(transparent):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = SAMPLES
    scene.cycles.use_denoising = True
    scene.cycles.denoiser = 'OPENIMAGEDENOISE'
    scene.cycles.max_bounces = 8
    scene.render.resolution_x = SIZE
    scene.render.resolution_y = SIZE
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = transparent
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA' if transparent else 'RGB'
    scene.view_settings.view_transform = 'Standard'
    scene.view_settings.look = 'None'
    L.COLL = scene.collection
    L.build_mats()
    return scene


def direction_of(azimuth_degrees, elevation_degrees):
    """Unit vector from the scene towards a camera or a light at that azimuth and elevation."""
    azimuth = math.radians(azimuth_degrees)
    elevation = math.radians(elevation_degrees)
    return Vector((math.cos(elevation) * math.cos(azimuth), -math.cos(elevation) * math.sin(azimuth),
                   math.sin(elevation)))


def add_sun(name, direction_to_light, strength, colour, angle_degrees):
    light = bpy.data.lights.new(name, 'SUN')
    light.energy = strength
    light.color = colour
    light.angle = math.radians(angle_degrees)
    sun = bpy.data.objects.new(name, light)
    L.link(sun)
    sun.rotation_euler = Vector(direction_to_light).normalized().to_track_quat('Z', 'Y').to_euler()


def setup_daylight(scene, icon, camera_direction):
    """Key: a low warm sun that throws long shadows, as in the gun pit pictures. Fill: a blue sky. Rim: a cool
    light from behind the position, so every edge of the weapon towards the camera's far side is lit."""
    world = bpy.data.worlds.new('Sky')
    world.use_nodes = True
    tree = world.node_tree
    sky = tree.nodes.new('ShaderNodeTexSky')
    sky.sky_type = 'NISHITA'
    sky.sun_disc = False
    sun_azimuth = icon['azimuth'] + icon['sun'][0]
    sky.sun_elevation = math.radians(icon['sun'][1])
    sky.sun_rotation = math.radians(sun_azimuth - 90.0)
    background = tree.nodes['Background']
    tree.links.new(sky.outputs['Color'], background.inputs['Color'])
    background.inputs['Strength'].default_value = 0.3
    scene.world = world
    add_sun('Key', direction_of(sun_azimuth, icon['sun'][1]), 4.6, (1.0, 0.93, 0.80), 2.5)
    side = Vector((-camera_direction.y, camera_direction.x, 0.0)).normalized()
    rim = -camera_direction * 0.8 + side * 0.55 + Vector((0.0, 0.0, 0.75))
    add_sun('Rim', rim, 1.6, (0.80, 0.90, 1.0), 8.0)
    target = Vector(icon['target'])
    # A softbox beside the camera: a broad highlight for the steel, which a sun alone does not give.
    L.add_area('Softbox', target + camera_direction * 3.0 + side * -2.2 + Vector((0.0, 0.0, 1.6)), 150.0, 2.2,
               (1.0, 0.97, 0.92), target)


def setup_camera(scene, target, direction, width, lens=85.0):
    camera_data = bpy.data.cameras.new('IconCamera')
    camera_data.lens = lens
    camera_data.sensor_width = 36.0
    camera_data.clip_start = 0.1
    camera_data.clip_end = 500.0
    camera = bpy.data.objects.new('IconCamera', camera_data)
    L.link(camera)
    distance = width * lens / 36.0
    camera.location = Vector(target) + direction * distance
    camera.rotation_euler = (-direction).to_track_quat('-Z', 'Y').to_euler()
    scene.camera = camera
    return camera


def render_option(name):
    icon = ICONS[name]
    scene = new_scene(False)
    build_trench(icon['kit'])
    position = empty('Position', (0.0, 0.0, TRENCH_FLOOR), math.radians(icon['yaw']))
    BUILDERS[name](position)
    direction = direction_of(icon['azimuth'], icon['elevation'])
    setup_camera(scene, icon['target'], direction, icon['width'])
    setup_daylight(scene, icon, direction)
    scene.render.filepath = '{}/{}.png'.format(OUT_DIR, name)
    bpy.ops.render.render(write_still=True)
    render_mask(scene, name, position)
    print('[TrenchPositionIcon] rendered', scene.render.filepath)


def render_mask(scene, name, position):
    """<name>_mask.png: alpha is where the position shows (the trench in front of it cuts it out)."""
    own = set(position.children_recursive)
    for scene_object in scene.objects:
        if scene_object.type == 'MESH' and scene_object not in own:
            scene_object.is_holdout = True
    scene.render.film_transparent = True
    scene.render.image_settings.color_mode = 'RGBA'
    scene.cycles.samples = 24
    scene.render.filepath = '{}/{}_mask.png'.format(OUT_DIR, name)
    bpy.ops.render.render(write_still=True)


def render_operator(name):
    """The weapon alone under the house studio rig, framed to its bounds."""
    pose = OPERATOR[name]
    scene = new_scene(True)
    L.setup_world()
    weapon = empty('Weapon')
    BUILDERS[name](weapon, with_stand=False, with_mount=pose.get('mount', False))
    weapon.rotation_euler = (0.0, math.radians(-pose['pitch']), math.radians(pose['yaw']))
    bpy.context.view_layer.update()
    parts = [part for part in weapon.children_recursive if part.type == 'MESH']
    low, high = GM.bounds(parts)
    if name == 'Observation':
        # Only the scope and the head of its tripod: the whole stand is a thin line at icon size.
        low.z = high.z - 0.72
    centre = (low + high) * 0.5
    direction = direction_of(90.0, pose['elevation'])
    side = Vector((1.0, 0.0, 0.0))
    up = side.cross(-direction).normalized() * -1.0
    corners = [Vector((x, y, z)) for x in (low.x, high.x) for y in (low.y, high.y) for z in (low.z, high.z)]
    half_width = max(abs((corner - centre).dot(side)) for corner in corners)
    half_height = max(abs((corner - centre).dot(up)) for corner in corners)
    extent = 2.0 * max(half_width, half_height)
    camera_data = bpy.data.cameras.new('OperatorCamera')
    camera_data.type = 'ORTHO'
    camera_data.ortho_scale = extent * 1.08
    camera = bpy.data.objects.new('OperatorCamera', camera_data)
    L.link(camera)
    camera.location = centre + direction * 20.0
    camera.rotation_euler = (-direction).to_track_quat('-Z', 'Y').to_euler()
    scene.camera = camera
    # Key high on the camera's left, a strong cool rim behind on the right, a soft fill: the house rig's layout,
    # scaled to the weapon.
    reach = extent
    L.add_area('Key', centre + Vector((-0.9, -1.0, 1.1)) * reach, 150.0 * reach * reach, 1.2 * reach,
               (1.0, 0.96, 0.9), centre)
    L.add_area('Rim', centre + Vector((1.0, 1.0, 0.7)) * reach, 200.0 * reach * reach, 0.8 * reach,
               (0.85, 0.93, 1.0), centre)
    L.add_area('Fill', centre + Vector((1.1, -1.0, -0.1)) * reach, 40.0 * reach * reach, 1.8 * reach,
               (1.0, 1.0, 1.0), centre)
    scene.render.filepath = '{}/{}_operator.png'.format(OUT_DIR, name)
    bpy.ops.render.render(write_still=True)
    print('[TrenchPositionIcon] rendered', scene.render.filepath)


os.makedirs(OUT_DIR, exist_ok=True)
for icon_name in ICONS:
    if ONLY is not None and icon_name not in ONLY:
        continue
    if 'option' in KINDS:
        render_option(icon_name)
    if 'operator' in KINDS:
        render_operator(icon_name)
