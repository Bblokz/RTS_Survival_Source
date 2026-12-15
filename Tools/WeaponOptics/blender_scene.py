"""Shared Blender setup for the Zeiss optics concepts: imports a weapon FBX with its game texture and lights it like the
game (warm low sun, cool sky fill, ambient occlusion), so concept renders read like the in-game weapons.

Imported by the concept scripts; run Blender headless:
  Blender5.0.exe -b --factory-startup --python <script>
"""
import math

import bpy
from mathutils import Vector

SOURCE_DIR = 'D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/WeaponOptics/source/'
TEXTURES = {'SM_Weapon_MP44': 'MP44_albedo.tga', 'SM_Ger_InfWeapon_FG42': 'T_Ger_InfWeapons_Base_atlas.tga',
            'SM_Ger_InfWeapon_KarSniper': 'T_Ger_InfWeapons_Base_atlas.tga'}


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = 96
    scene.cycles.use_denoising = True
    scene.render.film_transparent = False
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast'
    return scene


def make_weapon_material(texture_file, name):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    nodes = material.node_tree.nodes
    links = material.node_tree.links
    shader = nodes['Principled BSDF']
    image = nodes.new('ShaderNodeTexImage')
    image.image = bpy.data.images.load(SOURCE_DIR + texture_file, check_existing=True)
    links.new(image.outputs['Color'], shader.inputs['Base Color'])
    # The game's metal/roughness atlas could not be exported: worn gun metal and oiled wood read close enough.
    shader.inputs['Roughness'].default_value = 0.52
    shader.inputs['Metallic'].default_value = 0.35
    return material


def import_weapon(mesh_name):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=SOURCE_DIR + mesh_name + '.fbx')
    imported = [obj for obj in bpy.data.objects if obj not in before]
    weapon = next(obj for obj in imported if obj.type == 'MESH')
    material = make_weapon_material(TEXTURES[mesh_name], mesh_name + '_game')
    weapon.data.materials.clear()
    weapon.data.materials.append(material)
    for obj in imported:
        if obj is not weapon:
            bpy.data.objects.remove(obj)
    bpy.ops.object.select_all(action='DESELECT')
    weapon.select_set(True)
    bpy.context.view_layer.objects.active = weapon
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return weapon


def world_bounds(objects):
    points = [obj.matrix_world @ Vector(corner) for obj in objects for corner in obj.bound_box]
    low = Vector((min(p.x for p in points), min(p.y for p in points), min(p.z for p in points)))
    high = Vector((max(p.x for p in points), max(p.y for p in points), max(p.z for p in points)))
    return low, high


def add_game_lighting(scene, ground_z):
    world = bpy.data.worlds.new('GameSky')
    scene.world = world
    world.use_nodes = True
    background = world.node_tree.nodes['Background']
    background.inputs['Color'].default_value = (0.42, 0.47, 0.55, 1.0)
    background.inputs['Strength'].default_value = 0.55
    sun_data = bpy.data.lights.new('Sun', 'SUN')
    sun_data.energy = 4.2
    sun_data.color = (1.0, 0.9, 0.78)
    sun_data.angle = math.radians(2.5)
    sun = bpy.data.objects.new('Sun', sun_data)
    sun.rotation_euler = (math.radians(52), math.radians(8), math.radians(-38))
    scene.collection.objects.link(sun)
    rim_data = bpy.data.lights.new('Rim', 'AREA')
    rim_data.energy = 60.0
    rim_data.size = 1.5
    rim_data.color = (0.75, 0.82, 1.0)
    rim = bpy.data.objects.new('Rim', rim_data)
    rim.location = (-1.2, 1.4, ground_z + 1.0)
    rim.rotation_euler = (math.radians(-60), 0.0, math.radians(-140))
    scene.collection.objects.link(rim)
    ground_material = bpy.data.materials.new('Ground')
    ground_material.use_nodes = True
    ground_shader = ground_material.node_tree.nodes['Principled BSDF']
    ground_shader.inputs['Base Color'].default_value = (0.20, 0.18, 0.15, 1.0)
    ground_shader.inputs['Roughness'].default_value = 0.95
    bpy.ops.mesh.primitive_plane_add(size=20.0, location=(0.0, 0.0, ground_z))
    bpy.context.active_object.data.materials.append(ground_material)


def add_camera(scene, target, distance, yaw_degrees, pitch_degrees, lens=70.0):
    camera_data = bpy.data.cameras.new('Camera')
    camera_data.lens = lens
    camera = bpy.data.objects.new('Camera', camera_data)
    scene.collection.objects.link(camera)
    yaw = math.radians(yaw_degrees)
    pitch = math.radians(pitch_degrees)
    offset = Vector((math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch))) * distance
    camera.location = target + offset
    direction = target - camera.location
    camera.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    scene.camera = camera
    return camera


def render(scene, path, width=1600, height=900):
    scene.render.resolution_x = width
    scene.render.resolution_y = height
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
