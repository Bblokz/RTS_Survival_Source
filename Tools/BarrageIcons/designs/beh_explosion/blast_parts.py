"""Rendered explosions for PBR icons (Cycles volumes): fireball, smoke shroud, shockwave ring, sparks, armour plate.
Used by the OverpressureRounds_E* designs (2026-11-30). Import after pbr_icon_lib; call inside a run() build."""
import math, random
import bpy
from mathutils import Vector
import pbr_icon_lib as L


def _rehome(o):
    L.rehome(o)
    return o


def mat_fire_volume(name, density=22.0, emit=38.0, seed=0.0):
    """Hot core volume: density + blackbody-ish emission from noise, fading toward the edge of the object."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    for n in list(nt.nodes):
        if n.type != 'OUTPUT_MATERIAL':
            nt.nodes.remove(n)
    out = nt.nodes["Material Output"]
    vol = nt.nodes.new("ShaderNodeVolumePrincipled")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    nz = nt.nodes.new("ShaderNodeTexNoise")
    nz.inputs["Scale"].default_value = 5.5
    nz.inputs["Detail"].default_value = 12.0
    nz.inputs["Roughness"].default_value = 0.68
    if "W" in nz.inputs:
        nz.noise_dimensions = '4D'
        nz.inputs["W"].default_value = seed
    nt.links.new(tc.outputs["Object"], nz.inputs["Vector"])
    # radial falloff: 1 at centre, 0 at the object's unit radius
    ln = nt.nodes.new("ShaderNodeVectorMath")
    ln.operation = 'LENGTH'
    nt.links.new(tc.outputs["Object"], ln.inputs[0])
    fall = nt.nodes.new("ShaderNodeMapRange")
    fall.inputs["From Min"].default_value = 0.25
    fall.inputs["From Max"].default_value = 1.0
    fall.inputs["To Min"].default_value = 1.0
    fall.inputs["To Max"].default_value = 0.0
    nt.links.new(ln.outputs["Value"], fall.inputs["Value"])
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = 'MULTIPLY'
    nt.links.new(nz.outputs["Fac"], mul.inputs[0])
    nt.links.new(fall.outputs["Result"], mul.inputs[1])
    dens = nt.nodes.new("ShaderNodeMapRange")
    dens.inputs["From Min"].default_value = 0.28
    dens.inputs["From Max"].default_value = 0.42
    dens.inputs["To Min"].default_value = 0.0
    dens.inputs["To Max"].default_value = density
    dens.clamp = True
    nt.links.new(mul.outputs["Value"], dens.inputs["Value"])
    nt.links.new(dens.outputs["Result"], vol.inputs["Density"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    cr = ramp.color_ramp
    cr.elements[0].position = 0.15
    cr.elements[0].color = (0.05, 0.01, 0.0, 1)
    cr.elements[1].position = 0.75
    cr.elements[1].color = (1.0, 0.92, 0.6, 1)
    e = cr.elements.new(0.35)
    e.color = (0.75, 0.12, 0.01, 1)
    e = cr.elements.new(0.55)
    e.color = (1.0, 0.45, 0.05, 1)
    nt.links.new(mul.outputs["Value"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], vol.inputs["Emission Color"])
    vol.inputs["Emission Strength"].default_value = emit
    vol.inputs["Color"].default_value = (0.08, 0.06, 0.05, 1)
    nt.links.new(vol.outputs["Volume"], out.inputs["Volume"])
    return m


def mat_smoke_volume(name, density=14.0, color=(0.05, 0.045, 0.04)):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    for n in list(nt.nodes):
        if n.type != 'OUTPUT_MATERIAL':
            nt.nodes.remove(n)
    out = nt.nodes["Material Output"]
    vol = nt.nodes.new("ShaderNodeVolumePrincipled")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    nz = nt.nodes.new("ShaderNodeTexNoise")
    nz.inputs["Scale"].default_value = 3.2
    nz.inputs["Detail"].default_value = 6.0
    nt.links.new(tc.outputs["Object"], nz.inputs["Vector"])
    ln = nt.nodes.new("ShaderNodeVectorMath")
    ln.operation = 'LENGTH'
    nt.links.new(tc.outputs["Object"], ln.inputs[0])
    fall = nt.nodes.new("ShaderNodeMapRange")
    fall.inputs["From Min"].default_value = 0.55
    fall.inputs["From Max"].default_value = 1.0
    fall.inputs["To Min"].default_value = 1.0
    fall.inputs["To Max"].default_value = 0.0
    nt.links.new(ln.outputs["Value"], fall.inputs["Value"])
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = 'MULTIPLY'
    nt.links.new(nz.outputs["Fac"], mul.inputs[0])
    nt.links.new(fall.outputs["Result"], mul.inputs[1])
    dens = nt.nodes.new("ShaderNodeMapRange")
    dens.inputs["From Min"].default_value = 0.32
    dens.inputs["From Max"].default_value = 0.45
    dens.inputs["To Max"].default_value = density
    dens.clamp = True
    nt.links.new(mul.outputs["Value"], dens.inputs["Value"])
    nt.links.new(dens.outputs["Result"], vol.inputs["Density"])
    vol.inputs["Color"].default_value = (*color, 1)
    nt.links.new(vol.outputs["Volume"], out.inputs["Volume"])
    return m


def blob(name, loc, radius, mat, seed=0, squash=(1.0, 1.0, 1.0), lumps=0.5):
    """Lumpy sphere (displaced icosphere) as a volume container."""
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=4, radius=1.0, location=(0, 0, 0))
    o = _rehome(bpy.context.active_object)
    o.name = name
    tex = bpy.data.textures.new(name + "_tx", 'CLOUDS')
    tex.noise_scale = 0.38
    d = o.modifiers.new("Lumps", 'DISPLACE')
    d.texture = tex
    d.strength = lumps
    d.texture_coords = 'LOCAL'
    random.seed(seed)
    o.location = loc
    o.rotation_euler = (random.random() * 6.28, random.random() * 6.28, random.random() * 6.28)
    o.scale = (radius * squash[0], radius * squash[1], radius * squash[2])
    o.data.materials.append(mat)
    o.visible_shadow = False
    return o


def shock_ring(name, loc, radius, normal, thick=0.009, strength=1.1, color=(1.0, 0.55, 0.2)):
    """Thin glowing pressure ring plus a fainter wide halo, both facing `normal`."""
    out = []
    for i, (r, t, s) in enumerate(((radius, thick, strength), (radius * 0.96, thick * 4.0, strength * 0.12))):
        bpy.ops.mesh.primitive_torus_add(major_radius=r, minor_radius=t, major_segments=128, minor_segments=12)
        o = _rehome(bpy.context.active_object)
        o.name = f"{name}{i}"
        o.data.materials.append(L.mat_emit(f"{name}Mat{i}", color, s))
        o.location = loc
        o.rotation_mode = 'QUATERNION'
        o.rotation_quaternion = Vector(normal).normalized().to_track_quat('Z', 'Y')
        o.visible_shadow = False
        bpy.ops.object.shade_smooth()
        out.append(o)
    return out


def sparks(prefix, origin, count, r_min, r_max, seed=3, size=0.022, cone_dir=None, cone_deg=180.0):
    """Hot shrapnel streaks flying out of origin (optionally within a cone around cone_dir)."""
    random.seed(seed)
    mat = L.mat_emit(prefix + "Hot", (1.0, 0.62, 0.18), 6.0)
    made = []
    o0 = Vector(origin)
    while len(made) < count:
        v = Vector((random.uniform(-1, 1), random.uniform(-1, 1), random.uniform(-0.4, 1))).normalized()
        if cone_dir is not None and math.degrees(v.angle(Vector(cone_dir).normalized())) > cone_deg:
            continue
        dist = random.uniform(r_min, r_max)
        ln = random.uniform(0.08, 0.22)
        o = L.lathe(f"{prefix}{len(made)}", [(0.0, ln), (size, ln * 0.6), (size * 0.8, 0.0), (0.0, -0.01)], mat, segs=8, smooth=80)
        o.visible_shadow = False
        L.aim(o, o0 + v * dist, v)
        made.append(o)
    return made


def armour_plate(name, loc, size, tilt_deg, mat, rivets=6):
    """Thick rolled-steel plate with bevelled edges and a row of rivets along the top edge."""
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, 0))
    o = _rehome(bpy.context.active_object)
    o.name = name
    o.scale = size
    o.data.materials.append(mat)
    bv = o.modifiers.new("Bevel", 'BEVEL')
    bv.width = 0.03
    bv.segments = 3
    o.location = loc
    o.rotation_euler = (math.radians(tilt_deg), 0, math.radians(-30))
    for i in range(rivets):
        x = -size[0] * 0.42 + i * (size[0] * 0.84 / max(rivets - 1, 1))
        r = L.rivet(f"{name}Rv{i}", x, size[1] * 0.4, size[2] / 2, 0.035, L.MATS["steel"]) if hasattr(L, "rivet") else None
        if r:
            r.parent = o
    return o
