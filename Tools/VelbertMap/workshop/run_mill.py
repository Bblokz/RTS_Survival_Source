"""blender -b --factory-startup --python <mill>.py -- [shots] [ruin] [export] [tag=<name>]"""
import sys
import time

import bpy
import vel_lib as L


def main(kit, build, target=(0, 0, 4), lamps=(), extra=()):
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    tag = next((x[4:] for x in a if x.startswith("tag=")), "a")
    t = time.time()
    L.C.reset()
    built = {}
    for ruin in (False, True):
        if ruin and "ruin" not in a and "export" not in a:
            continue
        for m in build(ruin).all():
            built[m.name] = L.finish(m)
    parts = []
    for fn, at in extra:                                                      # pieces beside the mill, with their place in its frame
        m = fn()
        built[m.name] = L.finish(m)
        parts.append((built[m.name][0], at))
    print("built in %.0f s" % (time.time() - t), flush=True)
    if "shots" in a:
        L.stage()
        for o, at in parts:
            o.location = (at[0], -at[1], at[2])

        def show(*names):
            for n, (o, _h, _i) in built.items():
                o.hide_render = not (any(n.endswith(k) for k in names) or o in [q for q, _a in parts])
        p = L.OUT + "pics/%s_%s_" % (kit, tag)
        show("Body", "Lit")
        L.shoot(p + "lit.jpg", target, 30, lamps=lamps)
        L.shoot(p + "day.jpg", target, 26, night=False)
        L.shoot(p + "close.jpg", (-8, 5, 2), 15, 40, lamps=lamps)
        show("Body", "Dark")
        L.shoot(p + "dark.jpg", target, 30)
        if any(n.endswith("Ruin") for n in built):
            show("Ruin")
            L.shoot(p + "ruin.jpg", target, 26)
            L.shoot(p + "ruin_day.jpg", target, 26, night=False)
    if "export" in a:
        for o, _at in parts:
            o.location = (0, 0, 0)
        bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/workshop/%s.blend" % kit, compress=True)
        L.export(list(built.values()), kit)
