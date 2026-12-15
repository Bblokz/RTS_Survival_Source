"""Zeiss optics concept round for the FG 42 and StG 44: three large scope designs, built procedurally on the game meshes
and rendered with game-like light, so the owner can pick one before the real scoped meshes are modelled.

  A  Zielvier hochmontage  - ZF 4 style 4x scope on a tall claw mount, close over the receiver.
  B  Zielsechs langrohr    - long 6x scope with a 50 mm objective, sun hood and big turrets on a saddle mount.
  C  Nachtsicht (Vampir)   - night optic: thick converter scope with a large infrared lamp drum riding on top.

Run: Blender5.0.exe -b --factory-startup --python zeiss_concepts.py -- <concept letter> <out dir>
"""
import math
import sys

import bmesh
import bpy
from mathutils import Vector

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WeaponOptics')
import blender_scene as scene_setup  # noqa: E402

# Where the optic sits on each gun (metres, game mesh space with X toward the muzzle and Z up).
# AxisZ: bore line of the scope; MountZ: top of the receiver the mount stands on; EyeX: rear end of the optic.
GUNS = {
    'SM_Ger_InfWeapon_FG42': {'AxisZ': 0.142, 'MountZ': 0.096, 'EyeX': -0.175, 'MountXs': (-0.115, 0.000)},
    'SM_Weapon_MP44': {'AxisZ': 0.178, 'MountZ': 0.113, 'EyeX': -0.150, 'MountXs': (-0.080, 0.060)},
}
SEGMENTS = 56


def make_material(name, colour, roughness, metallic=0.0, emission=None, coat=0.0):
    material = bpy.data.materials.get(name)
    if material:
        return material
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    shader = material.node_tree.nodes['Principled BSDF']
    shader.inputs['Base Color'].default_value = (*colour, 1.0)
    shader.inputs['Roughness'].default_value = roughness
    shader.inputs['Metallic'].default_value = metallic
    shader.inputs['Coat Weight'].default_value = coat
    if emission:
        shader.inputs['Emission Color'].default_value = (*emission[0], 1.0)
        shader.inputs['Emission Strength'].default_value = emission[1]
    return material


def materials():
    return {
        'paint': make_material('Zeiss_BlackEnamel', (0.022, 0.022, 0.024), 0.52, 0.25, coat=0.08),
        'steel': make_material('Zeiss_BluedSteel', (0.05, 0.055, 0.06), 0.33, 0.85),
        'rubber': make_material('Zeiss_Rubber', (0.012, 0.011, 0.01), 0.85),
        'glass': make_material('Zeiss_CoatedGlass', (0.02, 0.03, 0.06), 0.03, 0.0, coat=1.0),
        'lamp': make_material('Vampir_IRLens', (0.035, 0.004, 0.006), 0.04, 0.0, emission=((0.6, 0.04, 0.02), 0.12),
                              coat=1.0),
        'brass': make_material('Zeiss_Brass', (0.45, 0.33, 0.14), 0.4, 1.0),
        'olive': make_material('Vampir_Feldgrau', (0.12, 0.13, 0.10), 0.62, 0.15),
    }


def lathe(name, profile, material, origin, segments=SEGMENTS):
    """Revolves (x, radius) pairs round the X axis; a radius of 0 at an end closes it."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    rings = []
    for x, radius in profile:
        ring = []
        for step in range(segments):
            angle = 2.0 * math.pi * step / segments
            ring.append(bm.verts.new((x, radius * math.cos(angle), radius * math.sin(angle))))
        rings.append(ring)
    for first, second in zip(rings, rings[1:]):
        for step in range(segments):
            following = (step + 1) % segments
            bm.faces.new((first[step], first[following], second[following], second[step]))
    for ring in (rings[0], rings[-1]):
        bm.faces.new(ring if ring is rings[-1] else list(reversed(ring)))
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    obj.location = origin
    mesh.materials.append(material)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def box(name, centre, size, material, bevel=0.0015):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=centre)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(scale=True)
    modifier = obj.modifiers.new('Bevel', 'BEVEL')
    modifier.width = bevel
    modifier.segments = 2
    obj.data.materials.append(material)
    return obj


def cylinder(name, centre, radius, depth, material, axis='Z', vertices=40):
    rotation = {'Z': (0.0, 0.0, 0.0), 'Y': (math.radians(90), 0.0, 0.0), 'X': (0.0, math.radians(90), 0.0)}[axis]
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius, depth=depth, location=centre,
                                        rotation=rotation)
    obj = bpy.context.active_object
    obj.name = name
    modifier = obj.modifiers.new('Bevel', 'BEVEL')
    modifier.width = min(radius, depth) * 0.12
    modifier.segments = 2
    for polygon in obj.data.polygons:
        polygon.use_smooth = True
    obj.data.materials.append(material)
    return obj


def knurled_drum(name, centre, radius, depth, material, axis='Z'):
    drum = cylinder(name, centre, radius, depth, material, axis, vertices=36)
    cap = cylinder(name + '_Cap', centre, radius * 0.78, depth * 1.18, material, axis)
    return [drum, cap]


def strip_fg42_scope(weapon):
    """The FG 42 game mesh carries a small ZFG 42 and its claw mount: both make way for the new optic."""
    bm = bmesh.new()
    bm.from_mesh(weapon.data)
    doomed = [face for face in bm.faces if all(v.co.z > 0.1 and -0.11 < v.co.x < 0.07 for v in face.verts)]
    bmesh.ops.delete(bm, geom=doomed, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(weapon.data)
    bm.free()


def ring_mount(parts, mats, x, axis_z, mount_z, tube_radius, width=0.012, lever=False):
    """A clamp ring round the tube on a post down to the receiver."""
    ring = lathe('Ring', [(x - width / 2, tube_radius + 0.0045), (x + width / 2, tube_radius + 0.0045)],
                 mats['steel'], (0.0, 0.0, axis_z))
    parts.append(ring)
    post_height = axis_z - tube_radius - mount_z
    parts.append(box('Post', (x, 0.0, mount_z + post_height / 2), (width * 0.9, 0.016, post_height), mats['steel']))
    if lever:
        parts.append(box('Lever', (x, -0.022, axis_z - tube_radius - 0.004), (0.006, 0.02, 0.006), mats['steel']))


def build_zielvier(mats, gun):
    """A: ZF 4 style 4x, 30 cm, 26 mm tube with a 48 mm objective bell, high claw mount."""
    eye, axis_z = gun['EyeX'], gun['AxisZ']
    profile = [(0.000, 0.0), (0.000, 0.0185), (0.012, 0.0195), (0.050, 0.0195), (0.075, 0.0135), (0.215, 0.0135),
               (0.250, 0.0240), (0.300, 0.0240), (0.300, 0.0)]
    parts = [lathe('Zielvier_Tube', profile, mats['paint'], (eye, 0.0, axis_z))]
    parts.append(lathe('Zielvier_Eye', [(-0.001, 0.0), (-0.001, 0.0165), (0.0, 0.0165), (0.0, 0.0)], mats['glass'],
                       (eye, 0.0, axis_z)))
    parts.append(lathe('Zielvier_Objective', [(0.300, 0.0), (0.300, 0.021), (0.301, 0.021), (0.301, 0.0)],
                       mats['glass'], (eye, 0.0, axis_z)))
    turret_x = eye + 0.145
    parts += knurled_drum('Zielvier_Elevation', (turret_x, 0.0, axis_z + 0.0225), 0.0125, 0.018, mats['paint'])
    parts += knurled_drum('Zielvier_Windage', (turret_x, -0.0225, axis_z), 0.0105, 0.016, mats['paint'], 'Y')
    for x in gun['MountXs']:
        ring_mount(parts, mats, x, axis_z, gun['MountZ'], 0.0135, lever=True)
    parts.append(box('Zielvier_Base', ((gun['MountXs'][0] + gun['MountXs'][1]) / 2, 0.0, gun['MountZ'] + 0.006),
                     (gun['MountXs'][1] - gun['MountXs'][0] + 0.03, 0.02, 0.012), mats['steel']))
    return parts


def build_zielsechs(mats, gun):
    """B: long 6x, 42 cm, 30 mm tube, 50 mm objective with a sun hood, rubber eyecup and big drums."""
    eye, axis_z = gun['EyeX'] - 0.02, gun['AxisZ'] + 0.008
    profile = [(0.000, 0.0), (0.000, 0.021), (0.010, 0.0225), (0.060, 0.0225), (0.090, 0.015), (0.290, 0.015),
               (0.335, 0.0305), (0.420, 0.0305), (0.420, 0.0)]
    parts = [lathe('Zielsechs_Tube', profile, mats['paint'], (eye, 0.0, axis_z))]
    parts.append(lathe('Zielsechs_Eyecup', [(-0.030, 0.0215), (-0.028, 0.025), (0.004, 0.024), (0.004, 0.0215)],
                       mats['rubber'], (eye, 0.0, axis_z)))
    parts.append(lathe('Zielsechs_Eye', [(0.002, 0.0), (0.002, 0.019), (0.003, 0.019), (0.003, 0.0)], mats['glass'],
                       (eye, 0.0, axis_z)))
    parts.append(lathe('Zielsechs_Objective', [(0.385, 0.0), (0.385, 0.027), (0.386, 0.027), (0.386, 0.0)],
                       mats['glass'], (eye, 0.0, axis_z)))
    parts.append(lathe('Zielsechs_Band', [(0.330, 0.031), (0.338, 0.031)], mats['brass'], (eye, 0.0, axis_z)))
    turret_x = eye + 0.19
    parts.append(lathe('Zielsechs_Saddle', [(-0.03, 0.0175), (0.03, 0.0175)], mats['paint'],
                       (turret_x, 0.0, axis_z)))
    parts += knurled_drum('Zielsechs_Elevation', (turret_x, 0.0, axis_z + 0.031), 0.0175, 0.026, mats['paint'])
    parts += knurled_drum('Zielsechs_Windage', (turret_x, -0.031, axis_z), 0.0155, 0.024, mats['paint'], 'Y')
    parts += knurled_drum('Zielsechs_Focus', (turret_x, 0.029, axis_z), 0.012, 0.018, mats['paint'], 'Y')
    rear, front = gun['MountXs'][0] - 0.02, gun['MountXs'][1] + 0.04
    for x in (rear, front):
        ring_mount(parts, mats, x, axis_z, gun['MountZ'] + 0.01, 0.015, width=0.016, lever=True)
    parts.append(box('Zielsechs_Saddle_Base', ((rear + front) / 2, 0.0, gun['MountZ'] + 0.007),
                     (front - rear + 0.04, 0.026, 0.016), mats['steel']))
    return parts


def build_vampir(mats, gun):
    """C: night optic, a 30 cm converter scope (36 mm) under a 13 cm infrared lamp drum on a bracket."""
    eye, axis_z = gun['EyeX'] - 0.01, gun['AxisZ'] + 0.006
    profile = [(0.000, 0.0), (0.000, 0.022), (0.015, 0.024), (0.070, 0.024), (0.085, 0.019), (0.240, 0.019),
               (0.262, 0.027), (0.300, 0.027), (0.300, 0.0)]
    parts = [lathe('Vampir_Scope', profile, mats['olive'], (eye, 0.0, axis_z))]
    parts.append(lathe('Vampir_Eyecup', [(-0.035, 0.022), (-0.033, 0.027), (0.002, 0.026), (0.002, 0.022)],
                       mats['rubber'], (eye, 0.0, axis_z)))
    parts.append(lathe('Vampir_Objective', [(0.300, 0.0), (0.300, 0.023), (0.301, 0.023), (0.301, 0.0)],
                       mats['glass'], (eye, 0.0, axis_z)))
    lamp_z = axis_z + 0.075
    lamp_x = eye + 0.16
    lamp_profile = [(0.000, 0.0), (0.000, 0.022), (0.030, 0.040), (0.105, 0.052), (0.125, 0.056), (0.135, 0.056),
                    (0.135, 0.0)]
    parts.append(lathe('Vampir_Lamp', lamp_profile, mats['olive'], (lamp_x, 0.0, lamp_z)))
    parts.append(lathe('Vampir_LampLens', [(0.135, 0.0), (0.135, 0.050), (0.137, 0.050), (0.137, 0.0)],
                       mats['lamp'], (lamp_x, 0.0, lamp_z)))
    parts.append(lathe('Vampir_LampRim', [(0.126, 0.058), (0.137, 0.058)], mats['steel'], (lamp_x, 0.0, lamp_z)))
    # A wire guard over the lens, as on the real lamp, breaks up the flat disc.
    for offset in (-0.03, 0.0, 0.03):
        parts.append(box('Vampir_LensGuard', (lamp_x + 0.139, offset, lamp_z), (0.003, 0.004, 0.1), mats['steel'], 0.0008))
    for offset in (0.035, 0.095):
        parts.append(box('Vampir_Bracket', (lamp_x + offset, 0.0, (axis_z + lamp_z) / 2),
                         (0.012, 0.03, lamp_z - axis_z - 0.02), mats['steel']))
    parts.append(box('Vampir_Switch', (eye + 0.04, -0.03, axis_z + 0.01), (0.03, 0.014, 0.022), mats['olive']))
    parts.append(cylinder('Vampir_Cable', (eye + 0.015, 0.0, axis_z - 0.03), 0.006, 0.05, mats['rubber'], 'Z'))
    for x in gun['MountXs']:
        ring_mount(parts, mats, x, axis_z, gun['MountZ'], 0.019, width=0.014, lever=True)
    parts.append(box('Vampir_Base', ((gun['MountXs'][0] + gun['MountXs'][1]) / 2, 0.0, gun['MountZ'] + 0.006),
                     (gun['MountXs'][1] - gun['MountXs'][0] + 0.03, 0.022, 0.012), mats['steel']))
    return parts


BUILDERS = {'A': build_zielvier, 'B': build_zielsechs, 'C': build_vampir, '0': lambda mats, gun: []}


def render_gun(concept, gun_name, out_dir):
    scene = scene_setup.reset_scene()
    weapon = scene_setup.import_weapon(gun_name)
    if gun_name == 'SM_Ger_InfWeapon_FG42' and concept != '0':
        strip_fg42_scope(weapon)
    parts = BUILDERS[concept](materials(), GUNS[gun_name])
    low, high = scene_setup.world_bounds([weapon] + parts)
    scene_setup.add_game_lighting(scene, low.z - 0.04)
    centre = (low + high) / 2
    length = high.x - low.x
    views = {'hero': (-62.0, 16.0, 1.45, 1600, 900), 'side': (-90.0, 0.0, 2.1, 1600, 700),
             'game': (-55.0, 52.0, 9.0, 420, 300)}
    for view, (yaw, pitch, distance_scale, width, height) in views.items():
        for obj in list(scene.objects):
            if obj.type == 'CAMERA':
                bpy.data.objects.remove(obj)
        camera = scene_setup.add_camera(scene, centre, length * distance_scale, yaw, pitch, lens=55.0)
        if view == 'side':
            camera.data.type = 'ORTHO'
            camera.data.ortho_scale = max(length * 1.12, (high.z - low.z) * 2.7)
        scene.cycles.samples = 64 if view != 'game' else 48
        scene_setup.render(scene, '%s/%s_%s_%s.png' % (out_dir, concept, gun_name, view), width, height)


def main():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    concept, out_dir = arguments[0], arguments[1]
    for gun_name in GUNS:
        render_gun(concept, gun_name, out_dir)


if __name__ == '__main__':
    main()
