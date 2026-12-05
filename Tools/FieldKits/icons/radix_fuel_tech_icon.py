"""Radix Fuel Injection research icon render (Cycles, PBR). A modelled tank exhaust (round muffler with strap bands,
heat-tinted and rust-spotted steel, bent outlet pipe blowing a radixite-green flame) and the in-game FieldSupply fuel
jerrycan (SM_BF_Jerrycan_Fuel with its own PBR textures, exported by export_radix_fuel_icon_props.py) standing behind.
The in-game engine-deck muffler is a low-poly debris mesh that reads flat at icon size, so the exhaust is modelled.
Run: blender.exe -b --factory-startup --python radix_fuel_tech_icon.py -- <out_dir> [samples] [res] [A|B|C]
  A: high 3/4 view from the front right.   B: lower view from the front left.   C: low close view on the outlet.
Writes <out_dir>/RadixFuelTech_<variant>.png (RGBA) and .blend.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BarrageIcons")
import pbr_icon_lib as L  # noqa: E402

PROPS = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RadixFuelIcons/props/"
JERRYCAN = "SM_BF_Jerrycan_Fuel"
RADIX_GREEN = (0.1, 1.0, 0.22)
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
VARIANT = ARGS[3] if len(ARGS) > 3 else "A"

MUFFLER_LENGTH = 0.56
MUFFLER_RADIUS = 0.105
PIPE_RADIUS = 0.034
# Outlet pipe in muffler space (muffler axis = local Z, local -X = world up once the muffler lies along X).
PIPE_POINTS = [(0.0, 0.0, MUFFLER_LENGTH - 0.02), (0.0, 0.0, MUFFLER_LENGTH + 0.09),
               (-0.075, 0.0, MUFFLER_LENGTH + 0.19)]

# Camera per variant: azimuth (deg, 0 = straight from the front, + = from the right), elevation (deg), lens (mm),
# frame fill (bounding radius share of the half frame).
CAMERAS = {"A": (28.0, 30.0, 85.0, 1.0), "B": (-32.0, 22.0, 85.0, 1.0), "C": (42.0, 14.0, 85.0, 0.95)}


# ---------------------------------------------------------------- materials
def texture_node(nt, path, non_color):
    node = nt.nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.load(path)
    if non_color:
        node.image.colorspace_settings.name = "Non-Color"
    return node


def jerrycan_material(name):
    """Principled material from the UE textures: BaseColor, NormalDX (green flipped), ORM (R AO, G rough, B metal)."""
    stem = "T_BF_FieldSupply_"
    files = {f[len(stem):-4]: PROPS + f for f in os.listdir(PROPS) if f.startswith(stem) and f.endswith(".tga")}
    m, nt, b = L.new_mat(name)
    if "BaseColor" in files:
        tex = texture_node(nt, files["BaseColor"], False)
        # A little darker and richer so the paint does not wash out next to the glow.
        hsv = nt.nodes.new("ShaderNodeHueSaturation")
        hsv.inputs["Saturation"].default_value = 1.15
        hsv.inputs["Value"].default_value = 0.82
        nt.links.new(tex.outputs["Color"], hsv.inputs["Color"])
        nt.links.new(hsv.outputs["Color"], b.inputs["Base Color"])
    if "NormalDX" in files:
        tex = texture_node(nt, files["NormalDX"], True)
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        inv = nt.nodes.new("ShaderNodeMath")
        inv.operation = 'SUBTRACT'
        inv.inputs[0].default_value = 1.0
        comb = nt.nodes.new("ShaderNodeCombineColor")
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nmap.inputs["Strength"].default_value = 1.6
        nt.links.new(tex.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Red"], comb.inputs["Red"])
        nt.links.new(sep.outputs["Green"], inv.inputs[1])
        nt.links.new(inv.outputs["Value"], comb.inputs["Green"])
        nt.links.new(sep.outputs["Blue"], comb.inputs["Blue"])
        nt.links.new(comb.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], b.inputs["Normal"])
    if "ORM" in files:
        tex = texture_node(nt, files["ORM"], True)
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(tex.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], b.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], b.inputs["Metallic"])
    print("RADIXFUEL_ICON jerrycan textures", sorted(files))
    return m


def heat_steel(name):
    """Exhaust steel: dark gunmetal at the engine end running into bronze and blue-violet heat tint at the outlet,
    rust patches (rough, non-metal) from noise, fine pitting bump. Gradient follows muffler-space Z."""
    m, nt, b = L.new_mat(name)
    coords = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(coords.outputs["Object"], sep.inputs["Vector"])
    along = nt.nodes.new("ShaderNodeMapRange")
    along.inputs["From Min"].default_value = 0.0
    along.inputs["From Max"].default_value = MUFFLER_LENGTH + 0.2
    nt.links.new(sep.outputs["Z"], along.inputs["Value"])
    heat = nt.nodes.new("ShaderNodeValToRGB")
    elements = heat.color_ramp.elements
    elements[0].position = 0.0
    elements[0].color = (0.055, 0.052, 0.05, 1)
    elements[1].position = 1.0
    elements[1].color = (0.26, 0.17, 0.08, 1)
    for position, colour in ((0.5, (0.065, 0.058, 0.052, 1)), (0.72, (0.19, 0.1, 0.045, 1)),
                             (0.88, (0.085, 0.07, 0.17, 1))):
        element = elements.new(position)
        element.color = colour
    nt.links.new(along.outputs["Result"], heat.inputs["Fac"])
    rust_noise = L.noise(nt, 7.0, 9.0)
    rust_mask = nt.nodes.new("ShaderNodeValToRGB")
    rust_mask.color_ramp.elements[0].position = 0.6
    rust_mask.color_ramp.elements[1].position = 0.67
    nt.links.new(rust_noise.outputs["Fac"], rust_mask.inputs["Fac"])
    colour = nt.nodes.new("ShaderNodeMixRGB")
    colour.inputs["Color2"].default_value = (0.11, 0.042, 0.018, 1)
    nt.links.new(rust_mask.outputs["Color"], colour.inputs["Fac"])
    nt.links.new(heat.outputs["Color"], colour.inputs["Color1"])
    nt.links.new(colour.outputs["Color"], b.inputs["Base Color"])
    metal = nt.nodes.new("ShaderNodeMapRange")
    metal.inputs["To Min"].default_value = 0.8
    metal.inputs["To Max"].default_value = 0.15
    nt.links.new(rust_mask.outputs["Color"], metal.inputs["Value"])
    nt.links.new(metal.outputs["Result"], b.inputs["Metallic"])
    rough_noise = L.noise(nt, 22.0)
    rough = nt.nodes.new("ShaderNodeMapRange")
    rough.inputs["To Min"].default_value = 0.4
    rough.inputs["To Max"].default_value = 0.6
    nt.links.new(rough_noise.outputs["Fac"], rough.inputs["Value"])
    rough_total = nt.nodes.new("ShaderNodeMath")
    rough_total.operation = 'MAXIMUM'
    nt.links.new(rough.outputs["Result"], rough_total.inputs[0])
    rust_rough = nt.nodes.new("ShaderNodeMath")
    rust_rough.operation = 'MULTIPLY'
    rust_rough.inputs[1].default_value = 0.88
    nt.links.new(rust_mask.outputs["Color"], rust_rough.inputs[0])
    nt.links.new(rust_rough.outputs["Value"], rough_total.inputs[1])
    nt.links.new(rough_total.outputs["Value"], b.inputs["Roughness"])
    L.bump(nt, b, 0.06, 90.0)
    return m


def strap_steel(name):
    """Painted dark-grey strap bands with worn edges (field grey)."""
    return L.mat_paint(name, (0.035, 0.038, 0.036), 0.5, 0.7, (0.3, 0.3, 0.31))


def green_flame(name, length, mouth_radius, tail_radius, strength, core):
    """Emissive cone along local -Z: narrow and opaque at the pipe mouth, wider and fading out at the tail."""
    m = L.mat_trail(name + "Mat", (0.05, 1.0, 0.16), strength)
    ramp = next(n for n in m.node_tree.nodes if n.type == 'VALTORGB')
    ramp.color_ramp.elements[0].color = (0.0, 0.25, 0.03, 1)
    ramp.color_ramp.elements[-1].color = core
    bpy.ops.mesh.primitive_cone_add(vertices=48, radius1=tail_radius, radius2=mouth_radius, depth=length,
                                    location=(0, 0, -length / 2))
    cone = bpy.context.active_object
    L.rehome(cone)
    cone.name = name
    cone.data.materials.append(m)
    cone.visible_shadow = False
    bpy.ops.object.shade_smooth()
    bpy.ops.object.transform_apply(location=True)
    return cone


# ---------------------------------------------------------------- geometry
def muffler_profile():
    """(radius, z) along the muffler: domed caps, three raised strap bands."""
    radius = MUFFLER_RADIUS
    length = MUFFLER_LENGTH
    profile = [(0.0, -0.022), (0.045, -0.02), (0.078, -0.013), (0.097, -0.004), (radius, 0.012)]
    for band in (0.09, length * 0.5, length - 0.09):
        profile += [(radius, band - 0.026), (radius + 0.006, band - 0.022), (radius + 0.006, band + 0.022),
                    (radius, band + 0.026)]
    profile += [(radius, length - 0.012), (0.097, length + 0.004), (0.078, length + 0.013), (0.045, length + 0.02),
                (0.0, length + 0.022)]
    return profile


def pipe(name, points, radius, material):
    data = bpy.data.curves.new(name, 'CURVE')
    data.dimensions = '3D'
    data.bevel_depth = radius
    data.bevel_resolution = 8
    data.use_fill_caps = True
    spline = data.splines.new('BEZIER')
    spline.bezier_points.add(len(points) - 1)
    for point, location in zip(spline.bezier_points, points):
        point.co = location
        point.handle_left_type = 'AUTO'
        point.handle_right_type = 'AUTO'
    data.materials.append(material)
    return L.link(bpy.data.objects.new(name, data))


def build_exhaust():
    """The exhaust lying along world X (outlet at +X), resting on the ground."""
    root = bpy.data.objects.new("Exhaust", None)
    L.link(root)
    steel = heat_steel("ExhaustSteel")
    strap = strap_steel("ExhaustStrap")
    parts = [L.lathe("Muffler", muffler_profile(), steel, segs=96, smooth=40)]
    parts.append(pipe("OutletPipe", PIPE_POINTS, PIPE_RADIUS, steel))
    mouth = Vector(PIPE_POINTS[-1])
    mouth_dir = (Vector(PIPE_POINTS[-1]) - Vector(PIPE_POINTS[-2])).normalized()
    lip = L.torus("OutletLip", PIPE_RADIUS * 1.05, PIPE_RADIUS * 0.28, (0, 0, 0), steel)
    lip.rotation_mode = 'QUATERNION'
    lip.rotation_quaternion = mouth_dir.to_track_quat('Z', 'Y')
    lip.location = mouth
    parts.append(lip)
    # Inlet stub from the engine under the muffler, and two strap brackets.
    parts.append(pipe("InletPipe", [(MUFFLER_RADIUS * 0.6, 0.0, 0.05), (MUFFLER_RADIUS + 0.05, 0.0, 0.0),
                                    (MUFFLER_RADIUS + 0.09, 0.0, -0.06)], PIPE_RADIUS * 0.9, steel))
    for index, band in enumerate((0.09, MUFFLER_LENGTH - 0.09)):
        parts.append(L.bar(f"Bracket{index}", (0.03, 0.05, 0.03), (MUFFLER_RADIUS + 0.02, 0.0, band), strap,
                           bevel=0.004))
    for band_index, band in enumerate((0.09, MUFFLER_LENGTH * 0.5, MUFFLER_LENGTH - 0.09)):
        ring = L.lathe(f"Strap{band_index}", [(MUFFLER_RADIUS + 0.0062, band - 0.02),
                                              (MUFFLER_RADIUS + 0.0062, band + 0.02),
                                              (MUFFLER_RADIUS + 0.0001, band + 0.02)], strap, segs=96)
        parts.append(ring)
    for part in parts:
        part.parent = root
    # Muffler space Z -> world +X, muffler space -X -> world +Z (up).
    root.rotation_euler = (0.0, math.radians(90), 0.0)
    root.location = (-MUFFLER_LENGTH * 0.5, 0.0, MUFFLER_RADIUS + 0.006)
    bpy.context.view_layer.update()
    world_mouth = root.matrix_world @ mouth
    world_dir = (root.matrix_world.to_3x3() @ mouth_dir).normalized()
    return root, world_mouth, world_dir


def import_jerrycan():
    before = set(bpy.data.objects)
    bpy.ops.wm.obj_import(filepath=PROPS + JERRYCAN + ".obj")
    objects = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
    material = jerrycan_material("JerrycanPaint")
    for o in objects:
        for collection in o.users_collection:
            collection.objects.unlink(o)
        L.link(o)
        o.scale = (0.01, 0.01, 0.01)
        if o.material_slots:
            for slot in o.material_slots:
                slot.material = material
        else:
            o.data.materials.append(material)
    bpy.context.view_layer.update()
    return objects


def bounds(objects):
    points = [o.matrix_world @ Vector(c) for o in objects for c in o.bound_box]
    low = Vector((min(p.x for p in points), min(p.y for p in points), min(p.z for p in points)))
    high = Vector((max(p.x for p in points), max(p.y for p in points), max(p.z for p in points)))
    return low, high


def place_jerrycan(objects, location, yaw):
    low, high = bounds(objects)
    centre = (low + high) / 2
    root = bpy.data.objects.new("Jerrycan", None)
    L.link(root)
    for o in objects:
        o.location -= Vector((centre.x, centre.y, low.z))
        o.parent = root
    root.location = location
    root.rotation_euler = (0, 0, math.radians(yaw))
    bpy.context.view_layer.update()


# ---------------------------------------------------------------- lights and camera
def tune_lighting(mouth):
    world = bpy.context.scene.world
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.22
    # The shared rig is set up for small shells; these props are bigger and paler, so pull exposure down for form.
    bpy.context.scene.view_settings.exposure = -0.55
    # Harder, smaller key from the upper left for form and contact shadows.
    L.add_area("KeyHard", (-1.6, -1.2, 2.4), 160, 0.35, (1.0, 0.95, 0.88), (0.0, 0.1, 0.15))
    glow = bpy.data.lights.new("RadixGlow", 'POINT')
    glow.energy = 16
    glow.color = RADIX_GREEN
    glow.shadow_soft_size = 0.05
    light = bpy.data.objects.new("RadixGlow", glow)
    L.link(light)
    light.location = mouth + Vector((0.12, -0.08, 0.06))


def fit_camera(objects, azimuth, elevation, lens, fill):
    low, high = bounds(objects)
    centre = (low + high) / 2
    radius = (high - low).length / 2
    half_fov = math.atan(18.0 / lens)
    distance = radius / math.tan(half_fov) / fill
    az = math.radians(azimuth)
    el = math.radians(elevation)
    direction = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el)))
    return L.make_camera("Cam", False, lens, tuple(centre + direction * distance), tuple(centre))


def build():
    exhaust, mouth, mouth_dir = build_exhaust()
    can_objects = import_jerrycan()
    place_jerrycan(can_objects, (-0.1, 0.27, 0.0), -24.0 if VARIANT != "B" else 18.0)
    flame_length = 0.5 if VARIANT != "C" else 0.58
    outer = green_flame("RadixFlameOuter", flame_length, PIPE_RADIUS * 1.05, PIPE_RADIUS * 2.6, 1.4,
                        (0.35, 1.0, 0.4, 1))
    L.aim(outer, mouth, -mouth_dir)
    core = green_flame("RadixFlameCore", flame_length * 0.55, PIPE_RADIUS * 0.7, PIPE_RADIUS * 1.2, 3.2,
                       (0.8, 1.0, 0.75, 1))
    L.aim(core, mouth, -mouth_dir)
    tune_lighting(mouth)
    framed = [o for o in bpy.data.objects if o.type in {'MESH', 'CURVE'} and o.name != "Catcher"]
    azimuth, elevation, lens, fill = CAMERAS.get(VARIANT, CAMERAS["A"])
    print("RADIXFUEL_ICON mouth", tuple(round(v, 3) for v in mouth), "dir", tuple(round(v, 2) for v in mouth_dir))
    return fit_camera(framed, azimuth, elevation, lens, fill)


L.run(f"RadixFuelTech_{VARIANT}", build, rim=(0.6, 0.85, 0.65))
