"""The painted materials of the sketch, baked to D (colour), N (relief) and M (R roughness, G metal, B glow = root of strength / GLOW_MAX)."""
import os
import bpy
import numpy as np
GLOW_MAX = 5.6                                             # brightest thread; the material multiplies with it again


class N:
    def __init__(self, material):
        self.m = material; material.use_nodes = True; self.t = material.node_tree; self.t.nodes.clear(); self.out = self.n("OutputMaterial"); self.e = self.n("Emission"); self.s = self.n("BsdfPrincipled")
    def n(self, kind, **kw):
        x = self.t.nodes.new("ShaderNode" + kind)
        for k, v in kw.items(): setattr(x, k, v)
        return x
    def put(self, sock, v):
        if isinstance(v, bpy.types.NodeSocket): self.t.links.new(v, sock)
        elif isinstance(v, tuple) and len(v) == 3 and sock.type == "RGBA": sock.default_value = (*v, 1)
        else: sock.default_value = v
    def attr(self, name): return self.n("Attribute", attribute_name=name).outputs["Fac"]
    def noise(self, scale, detail=4, stretch=(1, 1, 1), warp=0.0):
        a = self.n("Attribute", attribute_name="rest").outputs["Vector"]; m = self.n("VectorMath", operation="MULTIPLY"); self.put(m.inputs[0], a); m.inputs[1].default_value = stretch
        x = self.n("TexNoise"); self.put(x.inputs["Vector"], m.outputs[0]); x.inputs["Scale"].default_value, x.inputs["Detail"].default_value, x.inputs["Distortion"].default_value = scale, detail, warp; return x.outputs[0]
    def ss(self, a, b, x, lo=0.0, hi=1.0):
        r = self.n("MapRange", interpolation_type="SMOOTHSTEP"); self.put(r.inputs[0], x)
        if a > b: a, b, lo, hi = b, a, hi, lo
        for k, v in zip((1, 2, 3, 4), (a, b, lo, hi)): r.inputs[k].default_value = v
        return r.outputs[0]
    def f(self, op, a, b=0.0):
        x = self.n("Math", operation=op); self.put(x.inputs[0], a); self.put(x.inputs[1], b); return x.outputs[0]
    def mix(self, a, b, f):
        x = self.n("Mix", data_type="RGBA"); self.put(x.inputs[0], f); self.put(x.inputs[6], a); self.put(x.inputs[7], b); return x.outputs[2]
    def scale(self, c, f): return self.mix((0, 0, 0), c, f)
    def bump(self, h, dist, strength=.8):
        b = self.n("Bump"); b.inputs["Strength"].default_value, b.inputs["Distance"].default_value = strength, dist; self.put(b.inputs["Height"], h); return b.outputs[0]


def foot(g):
    fold = g.noise(.9, 7, warp=.8); rid = g.noise(1.6, 6, (.7, 1.5, 1.4), .6); occ = g.attr("occ"); vein = g.ss(.06, .0, g.f("ABSOLUTE", g.f("SUBTRACT", g.noise(.75, 2, warp=1.6), .5)))
    crest = g.f("MULTIPLY", g.ss(.52, .70, rid), g.ss(.60, .9, occ)); base = g.mix((.0065, .0016, .008), (.030, .005, .037), g.ss(.40, .66, fold)); base = g.mix(base, (.065, .014, .078), g.f("MULTIPLY", vein, .6))
    base = g.mix(base, (.10, .055, .12), g.f("MULTIPLY", crest, .35)); base = g.scale(base, g.ss(.15, .75, occ, .18, 1.0)); h = g.f("ADD", g.f("MULTIPLY", rid, .9), g.f("ADD", g.f("MULTIPLY", vein, .35), g.f("MULTIPLY", fold, .7)))
    return dict(base=base, rough=g.f("ADD", g.ss(.35, .65, g.noise(1.3, 4), .13, .42), g.f("MULTIPLY", crest, .15)), metal=g.f("MULTIPLY", crest, .5), normal=g.bump(h, .30, .75), glow=g.f("MULTIPLY", g.ss(.66, .40, fold, .05, 1.3), .70))


def net(g):
    rid = g.noise(5.5, 6, (1, 1, .35), .5); out = g.attr("outer"); patch = g.ss(.42, .60, g.noise(.7, 3)); crest = g.f("MULTIPLY", g.ss(.50, .62, rid), g.ss(.62, .98, out))
    base = g.mix((.014, .004, .019), (.050, .012, .066), patch); base = g.mix(base, (.030, .058, .062), g.f("MULTIPLY", g.ss(.50, .66, g.noise(.5, 3, (1, 1, .5))), .55)); base = g.mix(base, (.22, .15, .23), g.f("MULTIPLY", crest, .45))
    return dict(base=g.scale(base, g.ss(0, .8, out, .16, 1.0)), rough=g.ss(.40, .62, rid, .20, .50), metal=.55, normal=g.bump(rid, .05, .8), glow=g.f("MULTIPLY", g.attr("mask"), .20))


def core(g):
    fib = g.noise(2.6, 6, (1.2, 1.2, .45), 1.2)
    return dict(base=g.mix((.016, .003, .020), (.090, .014, .115), g.ss(.44, .70, fib)), rough=g.ss(.3, .7, g.noise(2, 4), .12, .40), metal=0.0, normal=g.bump(fib, .10, .8), glow=.015)


def horn(g):
    ring = g.noise(3.5, 5, (.5, .5, 4)); tip = g.ss(.15, 1.05, g.f("ADD", g.attr("outer"), g.f("MULTIPLY", g.f("SUBTRACT", ring, .5), .7)))
    return dict(base=g.mix((.022, .008, .022), (.33, .245, .165), tip), rough=g.ss(.35, .65, ring, .22, .48), metal=0.0, normal=g.bump(ring, .03, .7), glow=g.f("MULTIPLY", g.attr("mask"), .35))


def thread(g): return dict(base=(.050, .003, .006), rough=.22, metal=0.0, normal=g.bump(g.noise(8, 4), .03, .6), glow=g.ss(.36, .64, g.noise(2.4, 4, (1, 1, .6)), .8, 5.6))


def bake(o, names, size, folder):
    """Every part is its own light source for the colour maps, so nothing around it matters."""
    from PIL import Image
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.use_denoising = False; sc.cycles.samples = 8
    s = sc.render.bake; s.use_selected_to_active = False; s.margin = 0
    G = [(N(m), None) for m in o.data.materials]; G = [(g, dict(Foot=foot, Net=net, Core=core, Horn=horn, Thread=thread)[n](g)) for (g, _), n in zip(G, names)]
    got = {}
    for what in ("base", "rough", "metal", "glow", "cover", "normal"):
        im = bpy.data.images.new(what, size, size, alpha=False, float_buffer=True); im.colorspace_settings.name = "Non-Color"
        for g, made in G:
            node = g.n("TexImage"); node.image = im; g.t.nodes.active = node; g.t.links.new((g.s if what == "normal" else g.e).outputs[0], g.out.inputs["Surface"])
            if what == "normal": g.put(g.s.inputs["Normal"], made["normal"]); continue
            for l in list(g.e.inputs[0].links): g.t.links.remove(l)
            v = 1.0 if what == "cover" else made[what]; g.put(g.e.inputs[0], (v,) * 3 if isinstance(v, float) else v)
        bpy.ops.object.bake(type="NORMAL" if what == "normal" else "EMIT"); d = np.empty(size * size * 4, np.float32); im.pixels.foreach_get(d); got[what] = d.reshape(size, size, 4)[::-1, :, :3].copy(); bpy.data.images.remove(im)
        print("BAKED", what, got[what].mean((0, 1)), got[what].max(), flush=True)
    n = got["normal"]; n[..., 1] = 1 - n[..., 1]; c = np.clip(got["base"], 0, 1); c = np.where(c <= .0031308, 12.92 * c, 1.055 * np.maximum(c, 1e-6) ** (1 / 2.4) - .055)
    m = np.stack([got["rough"][..., 0], got["metal"][..., 0], np.sqrt(np.clip(got["glow"][..., 0] / GLOW_MAX, 0, 1))], -1); empty = got["cover"][..., 0] < .99
    for k, a in (("D", c), ("N", n), ("M", m)): Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8), "RGB").save(os.path.join(folder, "raw_%s.png" % k))
    Image.fromarray(empty).save(os.path.join(folder, "raw_empty.png"))
