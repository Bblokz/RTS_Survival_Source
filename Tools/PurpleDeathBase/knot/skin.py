"""The painted materials of the sketch (render.py there), baked to
D (colour; alpha = cracks that glow in the hard shell), N (relief) and M (R roughness, G metal, B edge between wet flesh and shell, alpha = cells of the glow).
The shell opens where light passes, so the edge is kept and the material of the game cuts it itself (ue_knot_assets.py)."""
import importlib.util, os
import bpy
import numpy as np
spec = importlib.util.spec_from_file_location("chimney_skin", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "chimney", "skin.py")); base_skin = importlib.util.module_from_spec(spec); spec.loader.exec_module(base_skin)
HARD = 1.4                                                     # brightest place of the thread


class N(base_skin.N):
    def many(self, op, v):
        r = v[0]
        for x in v[1:]: r = self.f(op, r, x)
        return r
    def mul(self, *v): return self.many("MULTIPLY", v)
    def add(self, *v): return self.many("ADD", v)


def flesh(g):
    o, one, occ = g.attr("outer"), g.attr("single"), g.attr("occ"); ragged, fine, big = g.noise(2.6, 5, warp=.6), g.noise(9, 5, warp=.4), g.noise(.9, 3)
    ang = g.f("ARCTAN2", g.attr("ty"), g.attr("tx")); grain = g.f("SINE", g.add(g.mul(ang, 7.0), g.mul(ragged, 9.0))); ridge = g.mul(g.add(g.mul(grain, .5), .5), one)
    edge = g.add(g.mul(o, .80), g.mul(g.f("SUBTRACT", ragged, .5), 1.5), g.mul(g.f("SUBTRACT", big, .5), .5), g.mul(g.f("SUBTRACT", one, 1.0), .35)); shell = g.ss(.02, .14, edge)
    crest = g.mul(g.ss(.10, .22, edge), g.ss(.42, .22, edge)); plum = g.mix((.015, .0045, .021), (.050, .013, .068), g.ss(.42, .60, big)); hard = g.mix(plum, (.010, .027, .032), g.ss(.42, .58, g.noise(.55, 2), 0, .9))
    hard = g.mix(hard, (.30, .22, .33), g.mul(crest, g.ss(.48, .68, fine), .45)); hard = g.mix(hard, (.16, .11, .17), g.mul(g.ss(.70, .95, ridge), .25))
    wet = g.mix((.010, .0022, .013), (.060, .010, .072), g.ss(.40, .62, fine)); rough = g.add(g.mul(g.f("SUBTRACT", 1.0, shell), g.ss(.35, .65, g.noise(3, 4), .10, .38)), g.mul(shell, g.add(g.ss(.40, .62, fine, .15, .40), g.mul(ridge, .10))))
    h = g.add(g.mul(shell, 1.0), g.mul(shell, ridge, .35), g.mul(fine, .55), g.mul(ragged, .5))
    return dict(base=g.scale(g.mix(wet, hard, shell), g.ss(.25, .95, occ, .25, 1.0)), rough=rough, metal=g.mul(shell, .55), normal=g.bump(h, .075, .85),
                edge=g.add(g.mul(edge, .5), .5), cells=g.ss(.38, .66, g.noise(3.2, 5, warp=1.0)), crack=g.mul(g.ss(.80, .97, ridge), g.ss(.42, .56, fine)))


def horn(g):
    ring = g.noise(5, 5, (.6, .6, 3)); stain = g.ss(.40, .62, g.noise(3.5, 5, warp=.5))
    return dict(base=g.mix((.46, .37, .27), (.12, .055, .09), g.mul(stain, .75)), rough=g.ss(.35, .65, ring, .20, .50), metal=0.0, normal=g.bump(ring, .03, .8), edge=1.0, cells=stain, crack=0.0)


def glass(g):
    vein = g.ss(.045, .0, g.f("ABSOLUTE", g.f("SUBTRACT", g.noise(1.3, 3, warp=1.4), .5)))
    return dict(base=g.mix((.012, .004, .016), (.06, .012, .07), vein), rough=.06, metal=0.0, normal=g.bump(g.noise(2.0, 3), .05, .5), edge=1.0, cells=vein, crack=0.0)


def thread(g): return dict(base=(.075, .004, .007), rough=.25, metal=0.0, normal=g.bump(g.noise(9, 4), .02, .6), edge=1.0, cells=g.ss(.35, .62, g.noise(4, 3), .3 / HARD, 1.0), crack=0.0)


def bake(o, names, size, folder):
    from PIL import Image
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.use_denoising = False; sc.cycles.samples = 4
    s = sc.render.bake; s.use_selected_to_active = False; s.margin = 0
    G = [N(m) for m in o.data.materials]; G = [(g, dict(Flesh=flesh, Horn=horn, Glass=glass, Thread=thread)[n](g)) for g, n in zip(G, names)]; got = {}
    for what in ("base", "rough", "metal", "edge", "cells", "crack", "cover", "normal"):
        im = bpy.data.images.new(what, size, size, alpha=False, float_buffer=True); im.colorspace_settings.name = "Non-Color"
        for g, made in G:
            node = g.n("TexImage"); node.image = im; g.t.nodes.active = node; g.t.links.new((g.s if what == "normal" else g.e).outputs[0], g.out.inputs["Surface"])
            if what == "normal": g.put(g.s.inputs["Normal"], made["normal"]); continue
            for l in list(g.e.inputs[0].links): g.t.links.remove(l)
            v = 1.0 if what == "cover" else made[what]; g.put(g.e.inputs[0], (v,) * 3 if isinstance(v, float) else v)
        bpy.ops.object.bake(type="NORMAL" if what == "normal" else "EMIT"); d = np.empty(size * size * 4, np.float32); im.pixels.foreach_get(d); got[what] = d.reshape(size, size, 4)[::-1, :, :3].copy(); bpy.data.images.remove(im)
        print("BAKED", what, got[what].mean((0, 1)), got[what].max(), flush=True)
    n = got["normal"]; n[..., 1] = 1 - n[..., 1]; c = np.clip(got["base"], 0, 1); c = np.where(c <= .0031308, 12.92 * c, 1.055 * np.maximum(c, 1e-6) ** (1 / 2.4) - .055); one = lambda k: got[k][..., :1]
    for k, a in (("D", np.concatenate([c, one("crack")], -1)), ("N", n), ("M", np.concatenate([one("rough"), one("metal"), one("edge"), one("cells")], -1))): np.save(os.path.join(folder, "raw_%s.npy" % k), (np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))
    np.save(os.path.join(folder, "raw_empty.npy"), got["cover"][..., 0] < .99)
