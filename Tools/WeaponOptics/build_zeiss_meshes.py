"""Builds the final Zeiss night optic weapons (owner pick: concept C, 2026-12-15): the FG 42 and StG 44 game meshes with
the Vampir-style night scope and its infrared lamp built in, plus a fake light beam out of the lamp.

For each gun it writes to Saved/ClaudeExports/WeaponOptics/final:
  <mesh>_Zeiss.fbx         one mesh, four material slots: WeaponAtlas (the gun's own material), ZeissOptic (baked
                           scope), ZeissIRLens (glowing lamp lens) and ZeissIRBeam (additive beam cone).
  T_ZeissOptic_<gun>_BaseColor.png / _ORM.png   the scope's baked textures (ORM = occlusion, roughness, metallic).
  preview_<gun>.png        a render with the beam, for the owner.
Run: Blender5.0.exe -b --factory-startup --python build_zeiss_meshes.py
"""
import math
import os
import sys

import bmesh
import bpy
import numpy
from mathutils import Vector

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WeaponOptics')
import blender_scene as scene_setup  # noqa: E402
import zeiss_concepts as concepts  # noqa: E402

OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/WeaponOptics/final'
GUN_LABELS = {'SM_Ger_InfWeapon_FG42': 'FG42', 'SM_Weapon_MP44': 'StG44'}
BAKE_SIZE = 512
ICON_GUN = 'StG44'
# The beam: a soft outer cone and a brighter core, both open, V running from the lens (0) to the far end (1).
BEAM_CONES = ((0.048, 0.55, 3.6), (0.03, 0.2, 2.2))
BEAM_SEGMENTS = 24
BEAM_RINGS = 8
# Parts with these name prefixes are steel, rubber or glass in the bake; everything else is the feldgrau paint.
STEEL_PARTS = ('Ring', 'Post', 'Lever', 'Vampir_Bracket', 'Vampir_LampRim', 'Vampir_LensGuard', 'Vampir_Base')
RUBBER_PARTS = ('Vampir_Eyecup', 'Vampir_Cable')
GLASS_PARTS = ('Vampir_Objective',)


def bake_material(kind):
    """Procedural paint for the bake: feldgrau with worn, bare edges; blued steel; rubber; coated glass."""
    material = bpy.data.materials.new('Bake_' + kind)
    material.use_nodes = True
    nodes = material.node_tree.nodes
    links = material.node_tree.links
    shader = nodes['Principled BSDF']
    colours = {'paint': ((0.115, 0.125, 0.095), 0.62, 0.1), 'steel': ((0.07, 0.072, 0.075), 0.36, 0.9),
               'rubber': ((0.014, 0.013, 0.012), 0.88, 0.0), 'glass': ((0.015, 0.025, 0.05), 0.06, 0.0)}
    colour, roughness, metallic = colours[kind]
    shader.inputs['Roughness'].default_value = roughness
    shader.inputs['Metallic'].default_value = metallic
    if kind not in ('paint', 'steel'):
        shader.inputs['Base Color'].default_value = (*colour, 1.0)
        return material
    # Edge wear: convex edges (pointiness) broken up by noise show bare metal through the paint.
    geometry = nodes.new('ShaderNodeNewGeometry')
    noise = nodes.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = 180.0
    noise.inputs['Detail'].default_value = 6.0
    wear = nodes.new('ShaderNodeMath')
    wear.operation = 'MULTIPLY'
    links.new(geometry.outputs['Pointiness'], wear.inputs[0])
    links.new(noise.outputs['Fac'], wear.inputs[1])
    ramp = nodes.new('ShaderNodeValToRGB')
    ramp.color_ramp.elements[0].position = 0.30 if kind == 'paint' else 0.34
    ramp.color_ramp.elements[1].position = 0.36 if kind == 'paint' else 0.42
    links.new(wear.outputs['Value'], ramp.inputs['Fac'])
    mix = nodes.new('ShaderNodeMix')
    mix.data_type = 'RGBA'
    mix.inputs[6].default_value = (*colour, 1.0)
    mix.inputs[7].default_value = (0.32, 0.31, 0.29, 1.0)
    links.new(ramp.outputs['Color'], mix.inputs['Factor'])
    # Grime: a broad, low-frequency darkening so the paint is not one flat colour.
    grime = nodes.new('ShaderNodeTexNoise')
    grime.inputs['Scale'].default_value = 25.0
    darken = nodes.new('ShaderNodeMix')
    darken.data_type = 'RGBA'
    darken.blend_type = 'MULTIPLY'
    darken.inputs['Factor'].default_value = 0.35
    links.new(mix.outputs[2], darken.inputs[6])
    links.new(grime.outputs['Color'], darken.inputs[7])
    links.new(darken.outputs[2], shader.inputs['Base Color'])
    rough = nodes.new('ShaderNodeMapRange')
    rough.inputs['To Min'].default_value = roughness
    rough.inputs['To Max'].default_value = 0.4
    links.new(ramp.outputs['Color'], rough.inputs['Value'])
    links.new(rough.outputs['Result'], shader.inputs['Roughness'])
    metal = nodes.new('ShaderNodeMapRange')
    metal.inputs['To Min'].default_value = metallic
    metal.inputs['To Max'].default_value = 0.9
    links.new(ramp.outputs['Color'], metal.inputs['Value'])
    links.new(metal.outputs['Result'], shader.inputs['Metallic'])
    return material


def part_kind(name):
    if name.startswith(STEEL_PARTS):
        return 'steel'
    if name.startswith(RUBBER_PARTS):
        return 'rubber'
    if name.startswith(GLASS_PARTS):
        return 'glass'
    return 'paint'


def apply_modifiers(obj):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    for modifier in list(obj.modifiers):
        bpy.ops.object.modifier_apply(modifier=modifier.name)


def join(objects, name):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = name
    return joined


def build_scope(gun_name):
    """Concept C's parts, split into the baked scope body and the glowing lens."""
    materials = concepts.materials()
    parts = concepts.build_vampir(materials, concepts.GUNS[gun_name])
    lens = [part for part in parts if part.name.startswith('Vampir_LampLens')]
    body = [part for part in parts if part not in lens]
    bake_materials = {kind: bake_material(kind) for kind in ('paint', 'steel', 'rubber', 'glass')}
    for part in body:
        apply_modifiers(part)
        part.data.materials.clear()
        part.data.materials.append(bake_materials[part_kind(part.name)])
    scope = join(body, 'ZeissScope')
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.01)
    bpy.ops.object.mode_set(mode='OBJECT')
    lens_object = join(lens, 'ZeissLens')
    return scope, lens_object


def bake_pass(scene, scope, image, bake_type, emission_of=None):
    """Bakes one pass into image; emission_of wires a shader input into emission to bake a plain value."""
    saved = []
    for material in scope.data.materials:
        nodes = material.node_tree.nodes
        target = nodes.new('ShaderNodeTexImage')
        target.image = image
        nodes.active = target
        if emission_of:
            shader = nodes['Principled BSDF']
            source = shader.inputs[emission_of]
            output = nodes['Material Output']
            emission = nodes.new('ShaderNodeEmission')
            if source.is_linked:
                material.node_tree.links.new(source.links[0].from_socket, emission.inputs['Color'])
            else:
                value = source.default_value
                emission.inputs['Color'].default_value = (value, value, value, 1.0)
            previous = output.inputs['Surface'].links[0].from_socket
            material.node_tree.links.new(emission.outputs['Emission'], output.inputs['Surface'])
            saved.append((material, previous, emission))
        saved.append((material, None, target))
    bpy.ops.object.select_all(action='DESELECT')
    scope.select_set(True)
    bpy.context.view_layer.objects.active = scope
    if bake_type == 'DIFFUSE':
        bpy.ops.object.bake(type='DIFFUSE', pass_filter={'COLOR'}, margin=8)
    else:
        bpy.ops.object.bake(type=bake_type, margin=8)
    for material, previous, node in saved:
        if previous is not None:
            output = material.node_tree.nodes['Material Output']
            material.node_tree.links.new(previous, output.inputs['Surface'])
        material.node_tree.nodes.remove(node)


def bake_scope(scene, scope, label):
    scene.cycles.samples = 64
    scene.render.bake.use_selected_to_active = False
    images = {}
    for name in ('colour', 'ao', 'roughness', 'metallic'):
        images[name] = bpy.data.images.new('%s_%s' % (label, name), BAKE_SIZE, BAKE_SIZE, alpha=False)
        if name != 'colour':
            images[name].colorspace_settings.name = 'Non-Color'
    bake_pass(scene, scope, images['colour'], 'DIFFUSE')
    bake_pass(scene, scope, images['ao'], 'AO')
    bake_pass(scene, scope, images['roughness'], 'EMIT', 'Roughness')
    bake_pass(scene, scope, images['metallic'], 'EMIT', 'Metallic')
    pixels = {name: numpy.array(image.pixels[:]).reshape(BAKE_SIZE, BAKE_SIZE, 4) for name, image in images.items()}
    # The occlusion is multiplied into the colour too: the game's weapon atlases carry it the same way.
    colour = pixels['colour'].copy()
    colour[..., :3] *= 0.45 + 0.55 * pixels['ao'][..., :1]
    orm = numpy.ones_like(colour)
    orm[..., 0] = pixels['ao'][..., 0]
    orm[..., 1] = pixels['roughness'][..., 0]
    orm[..., 2] = pixels['metallic'][..., 0]
    paths = {}
    for suffix, data, colour_space in (('BaseColor', colour, 'sRGB'), ('ORM', orm, 'Non-Color')):
        image = bpy.data.images.new('T_ZeissOptic_%s_%s' % (label, suffix), BAKE_SIZE, BAKE_SIZE, alpha=False)
        image.colorspace_settings.name = colour_space
        image.pixels[:] = data.ravel()
        path = '%s/T_ZeissOptic_%s_%s.png' % (OUT_DIR, label, suffix)
        image.filepath_raw = path
        image.file_format = 'PNG'
        image.save()
        paths[suffix] = image
    return paths


def final_material(name, setup):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    setup(material)
    return material


def scope_material(textures):
    def setup(material):
        nodes = material.node_tree.nodes
        shader = nodes['Principled BSDF']
        base = nodes.new('ShaderNodeTexImage')
        base.image = textures['BaseColor']
        orm = nodes.new('ShaderNodeTexImage')
        orm.image = textures['ORM']
        split = nodes.new('ShaderNodeSeparateColor')
        material.node_tree.links.new(base.outputs['Color'], shader.inputs['Base Color'])
        material.node_tree.links.new(orm.outputs['Color'], split.inputs['Color'])
        material.node_tree.links.new(split.outputs['Green'], shader.inputs['Roughness'])
        material.node_tree.links.new(split.outputs['Blue'], shader.inputs['Metallic'])
    return final_material('ZeissOptic', setup)


def lens_material():
    def setup(material):
        shader = material.node_tree.nodes['Principled BSDF']
        shader.inputs['Base Color'].default_value = (0.05, 0.004, 0.006, 1.0)
        shader.inputs['Roughness'].default_value = 0.05
        shader.inputs['Emission Color'].default_value = (1.0, 0.09, 0.03, 1.0)
        shader.inputs['Emission Strength'].default_value = 6.0
    return final_material('ZeissIRLens', setup)


def beam_material():
    """Preview of the game's additive beam: emission fading along V and toward the cone's silhouette."""
    def setup(material):
        nodes = material.node_tree.nodes
        links = material.node_tree.links
        nodes.remove(nodes['Principled BSDF'])
        output = nodes['Material Output']
        uv = nodes.new('ShaderNodeUVMap')
        split = nodes.new('ShaderNodeSeparateXYZ')
        links.new(uv.outputs['UV'], split.inputs['Vector'])
        along = nodes.new('ShaderNodeMath')
        along.operation = 'SUBTRACT'
        along.inputs[0].default_value = 1.0
        links.new(split.outputs['Y'], along.inputs[1])
        falloff = nodes.new('ShaderNodeMath')
        falloff.operation = 'POWER'
        falloff.inputs[1].default_value = 1.8
        links.new(along.outputs['Value'], falloff.inputs[0])
        layer = nodes.new('ShaderNodeLayerWeight')
        layer.inputs['Blend'].default_value = 0.35
        facing = nodes.new('ShaderNodeMath')
        facing.operation = 'SUBTRACT'
        facing.inputs[0].default_value = 1.0
        links.new(layer.outputs['Facing'], facing.inputs[1])
        strength = nodes.new('ShaderNodeMath')
        strength.operation = 'MULTIPLY'
        links.new(falloff.outputs['Value'], strength.inputs[0])
        links.new(facing.outputs['Value'], strength.inputs[1])
        scaled = nodes.new('ShaderNodeMath')
        scaled.operation = 'MULTIPLY'
        scaled.inputs[1].default_value = 0.6
        links.new(strength.outputs['Value'], scaled.inputs[0])
        emission = nodes.new('ShaderNodeEmission')
        emission.inputs['Color'].default_value = (1.0, 0.16, 0.06, 1.0)
        links.new(scaled.outputs['Value'], emission.inputs['Strength'])
        transparent = nodes.new('ShaderNodeBsdfTransparent')
        add = nodes.new('ShaderNodeAddShader')
        links.new(transparent.outputs[0], add.inputs[0])
        links.new(emission.outputs[0], add.inputs[1])
        links.new(add.outputs[0], output.inputs['Surface'])
    return final_material('ZeissIRBeam', setup)


def build_beam(gun_name, material):
    """Open cones out of the lamp lens along +X; U runs round, V from the lens (0) to the far end (1)."""
    gun = concepts.GUNS[gun_name]
    eye, axis_z = gun['EyeX'] - 0.01, gun['AxisZ'] + 0.006
    origin = Vector((eye + 0.16 + 0.138, 0.0, axis_z + 0.075))
    mesh = bpy.data.meshes.new('ZeissBeam')
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new('UVMap')
    for start_radius, end_radius, length in BEAM_CONES:
        rings = []
        for ring_index in range(BEAM_RINGS + 1):
            t = ring_index / BEAM_RINGS
            radius = start_radius + (end_radius - start_radius) * t
            rings.append([bm.verts.new(origin + Vector((length * t, radius * math.cos(a), radius * math.sin(a))))
                          for a in (2.0 * math.pi * s / BEAM_SEGMENTS for s in range(BEAM_SEGMENTS + 1))])
        for ring_index in range(BEAM_RINGS):
            for step in range(BEAM_SEGMENTS):
                face = bm.faces.new((rings[ring_index][step], rings[ring_index][step + 1],
                                     rings[ring_index + 1][step + 1], rings[ring_index + 1][step]))
                corners = ((step, ring_index), (step + 1, ring_index), (step + 1, ring_index + 1),
                           (step, ring_index + 1))
                for loop, (u, v) in zip(face.loops, corners):
                    loop[uv_layer].uv = (u / BEAM_SEGMENTS, v / BEAM_RINGS)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0)
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    beam = bpy.data.objects.new('ZeissBeam', mesh)
    bpy.context.scene.collection.objects.link(beam)
    beam.data.materials.append(material)
    return beam


def add_uv_if_missing(obj):
    if not obj.data.uv_layers:
        obj.data.uv_layers.new(name='UVMap')


def export_fbx(obj, path):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    # Blender metres to Unreal centimetres; the game meshes came in the same way, so the grip stays in place.
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, global_scale=100.0,
                             apply_scale_options='FBX_SCALE_NONE', axis_forward='-Z', axis_up='Y',
                             mesh_smooth_type='FACE', use_tspace=True, add_leaf_bones=False, bake_anim=False)


def build_gun(gun_name):
    label = GUN_LABELS[gun_name]
    scene = scene_setup.reset_scene()
    weapon = scene_setup.import_weapon(gun_name)
    weapon.data.materials[0].name = 'WeaponAtlas'
    if gun_name == 'SM_Ger_InfWeapon_FG42':
        concepts.strip_fg42_scope(weapon)
    scope, lens = build_scope(gun_name)
    textures = bake_scope(scene, scope, label)
    scope.data.materials.clear()
    scope.data.materials.append(scope_material(textures))
    lens.data.materials.clear()
    lens.data.materials.append(lens_material())
    beam = build_beam(gun_name, beam_material())
    for obj in (scope, lens):
        add_uv_if_missing(obj)
    # The weapon keeps its UV channel name, so the joined mesh has one UV set across all four slots.
    uv_name = weapon.data.uv_layers[0].name
    for obj in (scope, lens, beam):
        obj.data.uv_layers[0].name = uv_name
    final = join([weapon, scope, lens, beam], '%s_Zeiss' % gun_name)
    export_fbx(final, '%s/%s_Zeiss.fbx' % (OUT_DIR, gun_name))
    low, high = scene_setup.world_bounds([final])
    print('ZEISS_MESH %s slots=%s verts=%d min=%s max=%s' % (gun_name, [m.name for m in final.data.materials],
                                                             len(final.data.vertices), tuple(low), tuple(high)))
    render_preview(scene, final, label)
    if label == ICON_GUN:
        render_icon(scene, label)


def render_icon(scene, label):
    """Cut-out render for the research icon: transparent film, the gun three-quarter from the front, beam leaving frame."""
    scene.render.film_transparent = True
    for obj in list(scene.objects):
        if obj.type == 'MESH' and obj.name.startswith('Plane'):
            obj.hide_render = True
    scene_setup.add_camera(scene, Vector((0.05, 0.0, 0.08)), 1.55, -38.0, 14.0, lens=50.0)
    scene.cycles.samples = 128
    scene_setup.render(scene, '%s/icon_%s.png' % (OUT_DIR, label), 1080, 1080)
    scene.render.film_transparent = False


def render_preview(scene, final, label):
    gun_low, gun_high = scene_setup.world_bounds([final])
    scene_setup.add_game_lighting(scene, -0.25)
    scene.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.25
    target = Vector((0.15, 0.0, 0.05))
    scene_setup.add_camera(scene, target, 2.6, -70.0, 18.0, lens=45.0)
    scene.cycles.samples = 96
    scene_setup.render(scene, '%s/preview_%s.png' % (OUT_DIR, label), 1600, 900)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    for gun_name in GUN_LABELS:
        build_gun(gun_name)


main()
