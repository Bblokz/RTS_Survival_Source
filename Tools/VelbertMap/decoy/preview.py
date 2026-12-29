"""Small Blender picture. blender -b --python preview.py -- <out.jpg> <lie> <n[,n]> <state> <night|day> <view> [glow]     view: play | front | near | side | back"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, "V:/RR_Velbert/terrain")
import bpy  # noqa: E402
import light_rig as rig  # noqa: E402
import kitlib as K  # noqa: E402
import decoy_kit as D  # noqa: E402
import decoy_layout as DL  # noqa: E402

TEX = "V:/RR_Velbert/decoy/textures/T_VEL_Decoy_%s_%s.png"


def node(t, kind, **inputs):
    n = t.nodes.new(kind)
    for key, val in inputs.items():
        n.inputs[int(key[1:]) if key[0] == "i" and key[1:].isdigit() else key].default_value = val
    return n


def material(name, glow):
    m = bpy.data.materials.get("VEL_" + name) or bpy.data.materials.new("VEL_" + name)
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    out, b = t.nodes.new("ShaderNodeOutputMaterial"), t.nodes.new("ShaderNodeBsdfPrincipled")
    if name == "Pool":                                                            # additive in Unreal only
        t.links.new(t.nodes.new("ShaderNodeBsdfTransparent").outputs[0], out.inputs[0])
        return m
    t.links.new(b.outputs[0], out.inputs[0])

    def tex(kind, colour):
        n = t.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(TEX % (name, kind), check_existing=True)
        n.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
        n.image.alpha_mode = "CHANNEL_PACKED"
        return n
    bc, nm, orm = tex("BC", True), tex("N", False), tex("ORM", False)
    vc = t.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Col"
    vs, os_ = t.nodes.new("ShaderNodeSeparateColor"), t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(vc.outputs[0], vs.inputs[0])
    t.links.new(orm.outputs[0], os_.inputs[0])
    mr = node(t, "ShaderNodeMapRange", i3=0.62, i4=1.38)
    t.links.new(vs.outputs[2], mr.inputs[0])
    ao = node(t, "ShaderNodeMapRange", i3=0.45, i4=1.0)
    t.links.new(os_.outputs[0], ao.inputs[0])
    mul = t.nodes.new("ShaderNodeMath")
    mul.operation = "MULTIPLY"
    t.links.new(mr.outputs[0], mul.inputs[0])
    t.links.new(ao.outputs[0], mul.inputs[1])
    mix = t.nodes.new("ShaderNodeVectorMath")
    mix.operation = "SCALE"
    t.links.new(bc.outputs[0], mix.inputs[0])
    t.links.new(mul.outputs[0], mix.inputs[3])
    t.links.new(mix.outputs[0], b.inputs["Base Color"])
    t.links.new(os_.outputs[1], b.inputs["Roughness"])
    t.links.new(os_.outputs[2], b.inputs["Metallic"])
    sep, com = t.nodes.new("ShaderNodeSeparateColor"), t.nodes.new("ShaderNodeCombineColor")
    inv = node(t, "ShaderNodeMath", i0=1.0)
    inv.operation = "SUBTRACT"
    t.links.new(nm.outputs[0], sep.inputs[0])
    t.links.new(sep.outputs[0], com.inputs[0])
    t.links.new(sep.outputs[1], inv.inputs[1])
    t.links.new(inv.outputs[0], com.inputs[1])
    t.links.new(sep.outputs[2], com.inputs[2])
    n = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(com.outputs[0], n.inputs[1])
    t.links.new(n.outputs[0], b.inputs["Normal"])
    if name in ("Paint", "Metal", "Char"):
        g = node(t, "ShaderNodeMath", i1=glow * (1.35 if name != "Char" else 6.0))
        g.operation = "MULTIPLY"
        if name == "Char":
            em = t.nodes.new("ShaderNodeMath")
            em.operation = "MULTIPLY"
            t.links.new(orm.outputs[1], em.inputs[0])
            t.links.new(vc.outputs[1], em.inputs[1])
            t.links.new(em.outputs[0], g.inputs[0])
        else:
            t.links.new(orm.outputs[1], g.inputs[0])
        b.inputs["Emission Color"].default_value = (1, 0.50, 0.15, 1) if name != "Char" else (1, 0.2, 0.03, 1)
        t.links.new(g.outputs[0], b.inputs["Emission Strength"])
    if name in ("Char", "Ground"):
        t.links.new(bc.outputs[1], b.inputs["Alpha"])
    return m


def mesh(k, name, glow=0.0, at=(0, 0, 0)):
    """Stage (east, north, up) -> Blender (north, west, up)."""
    me = bpy.data.meshes.new(name)
    me.from_pydata([(p[1], -p[0], p[2]) for p in k.v], [], k.f)
    uv, col = me.uv_layers.new(name="UVMap"), me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
    uv.data.foreach_set("uv", [float(c) for p in k.uv for c in p])
    col.data.foreach_set("color", [float(c) for p in k.col for c in p])
    used = sorted(set(k.slot))
    for s in used:
        me.materials.append(material(K.SLOTS[s], glow))
    me.polygons.foreach_set("material_index", [used.index(s) for s in k.slot])
    me.polygons.foreach_set("use_smooth", k.smooth)
    me.validate()
    o = bpy.data.objects.new(name, me)
    o.location = at
    bpy.context.scene.collection.objects.link(o)
    return o


def ground(size=140):
    me = bpy.data.meshes.new("Field")
    me.from_pydata([(-size, -size, 0), (size, -size, 0), (size, size, 0), (-size, size, 0)], [], [(0, 1, 2, 3)])
    o = bpy.data.objects.new("Field", me)
    bpy.context.scene.collection.objects.link(o)
    m = bpy.data.materials.new("Field")
    m.use_nodes = True
    t = m.node_tree
    b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    co = t.nodes.new("ShaderNodeTexCoord")
    n1, n2 = node(t, "ShaderNodeTexNoise", Scale=0.35, Detail=9.0), node(t, "ShaderNodeTexNoise", Scale=7.0, Detail=8.0)
    r = t.nodes.new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].position, r.color_ramp.elements[0].color = 0.35, (0.055, 0.062, 0.028, 1)
    r.color_ramp.elements[1].position, r.color_ramp.elements[1].color = 0.65, (0.115, 0.085, 0.055, 1)
    bp = node(t, "ShaderNodeBump", Strength=0.7, Distance=0.1)
    for n in (n1, n2):
        t.links.new(co.outputs["Object"], n.inputs["Vector"])
    t.links.new(n1.outputs[0], r.inputs[0])
    t.links.new(r.outputs[0], b.inputs["Base Color"])
    t.links.new(n2.outputs[0], bp.inputs["Height"])
    t.links.new(bp.outputs[0], b.inputs["Normal"])
    b.inputs["Roughness"].default_value = 0.95
    me.materials.append(m)


def shoot(out, view, mode, lamps, target=(0, 0, 2)):
    getattr(rig, "daylight" if mode == "day" else "night")()
    arm, pitch, yaw, fov = {"play": (52, 57, 0, 60), "near": (24, 50, 12, 60), "front": (30, 16, 0, 70), "all": (150, 57, 0, 60), "film": (20, 4, -20, 45), "lampnear": (5, 6, -25, 60), "far": (62, 50, 20, 60), "low": (32, 8, 25, 65), "side": (30, 34, 58, 60), "back": (28, 30, 180, 65), "close": (13, 35, -20, 60)}[view]
    rig.camera(target, arm, pitch, yaw, fov)
    for p in lamps:
        rig.lamp(p, "amber", 420, 11)
    s = bpy.context.scene
    s.render.engine = "BLENDER_EEVEE"
    s.eevee.taa_render_samples = 24
    s.render.resolution_x, s.render.resolution_y = 1280, 720
    s.render.image_settings.file_format, s.render.image_settings.quality = "JPEG", 88
    s.render.filepath = out
    bpy.ops.render.render(write_still=True)
    print("RENDERED", out)


if __name__ == "__main__":
    a = sys.argv[sys.argv.index("--") + 1:]
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    ground()
    import lie_kit as LK
    jobs = a[0].split(";")                                                       # out,lie,n,state,mode,view,glow ; ...
    last = None
    for j in jobs:
        out, lie, n, state, mode, view, glow = j.split(",")
        if (lie, n, state, glow) != last:
            for o in [o for o in bpy.data.objects if o.name.startswith("SM_")]:
                bpy.data.objects.remove(o)
            if n.isdigit():
                k = D.dummy(int(lie), int(n)).build(state)
                mesh(k, "SM_%s" % state, float(glow))
                print("BUILT", lie, n, state, k.triangles(), "tris")
            elif n == "lamp":
                pole, swing, hook = LK.opening_lamp()
                mesh(pole, "SM_pole", float(glow))
                mesh(swing, "SM_swing", float(glow), (hook[1], -hook[0], hook[2]))
            else:                                                               # the whole lie; state = states of the dummies 1-4, for example 1131; "f" in front = fallen
                fallen = state[0] == "f"
                parts = LK.parts(int(lie))
                for q, (k, at) in parts.items():
                    base = q.split("_")[0]
                    if base == "Haze":
                        continue
                    if base in ("Chimney", "Lights", "Switch") and fallen or base.endswith("Fallen") and not fallen:
                        continue
                    mesh(k, "SM_" + q, float(glow), (at[1], -at[0], 0))
                c = parts["Siding_" + lie][1]
                for i, (x, kind) in enumerate(LK.WAGONS[int(lie)]):
                    mesh(LK.wagon(kind, 50 + i), "SM_w%d" % i, float(glow), (c[1], -c[0] - x, 0))
                for q, ch in enumerate(state.strip("f")):
                    p = DL.plot(int(lie), q + 1)["local"]
                    mesh(D.dummy(int(lie), q + 1).build({"0": "Plot", "3": "Burnt"}.get(ch, "Stand")), "SM_d%d" % q, float(glow), (p[0] / 100, -p[1] / 100, 0))
            last = (lie, n, state, glow)
        if not n.isdigit():
            s = 1 if n == "lamp" else LK.DL.S[int(lie)]
            lamps = [] if float(glow) == 0 else [LK_at for LK_at in ([(-.16, -1.42, 5.0)] if n == "lamp" else [(q[1] * s, -q[0] * s, 4) for q in ((-7, -30), (-10, 0), (-38, -3), (20, -10), (54, -8), (-5, 28), (22, 38))])]
            shoot("V:/RR_Velbert/decoy/pics/" + out + ".jpg", view, mode, lamps, {"lamp": (0, -.6, 4.2)}.get(n, (float(n.split("/")[1]) * s, -float(n.split("/")[2]) * s, 1) if "/" in n else (0, 0, 2)))
            continue
        d = D.dummy(int(lie), int(n))
        lamps = [(-d.D / 2 - 2.5, y, 3.5) for y in (-d.W / 4, d.W / 4)] if float(glow) > 0 and state == "Stand" else []
        shoot("V:/RR_Velbert/decoy/pics/" + out + ".jpg", view, mode, lamps, (0, 0, 9 if int(n) == 4 and state != "Plot" else 2.5))
