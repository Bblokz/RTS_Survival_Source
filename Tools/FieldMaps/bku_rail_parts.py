"""Blender: split SM_RTS_Railway_Track_01 (FBX) into loose parts and report each part's material, bounds and UV range,
to see which parts (rails, sleepers, plates, ballast) the turnout / crossing builder can reuse."""
import bpy, bmesh, sys, mathutils
a = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=a[0])
for o in [o for o in bpy.context.scene.objects if o.name.startswith("UCX_")]:
    bpy.data.objects.remove(o)
o = [o for o in bpy.context.scene.objects if o.type == "MESH"][0]
print("XFORM", [round(v, 3) for v in o.location], [round(v, 3) for v in o.rotation_euler], [round(v, 3) for v in o.scale])
bm = bmesh.new(); bm.from_mesh(o.data)
uv = bm.loops.layers.uv.active
seen, parts = set(), []
for f in bm.faces:
    if f.index in seen:
        continue
    stack, comp = [f], []
    seen.add(f.index)
    while stack:
        g = stack.pop(); comp.append(g)
        for e in g.edges:
            for h in e.link_faces:
                if h.index not in seen:
                    seen.add(h.index); stack.append(h)
    vs = {v for g in comp for v in g.verts}
    mn = [min(v.co[i] for v in vs) for i in range(3)]; mx = [max(v.co[i] for v in vs) for i in range(3)]
    us = [l[uv].uv for g in comp for l in g.loops]
    parts.append((comp[0].material_index, len(comp), mn, mx, (min(u.x for u in us), max(u.x for u in us), min(u.y for u in us), max(u.y for u in us))))
parts.sort(key=lambda p: (p[0], p[2][0], p[2][1]))
from collections import Counter
sig = Counter((p[0], round(p[3][0] - p[2][0], 2), round(p[3][1] - p[2][1], 2), round(p[3][2] - p[2][2], 2), p[1]) for p in parts)
print("NPARTS", len(parts))
for k, n in sorted(sig.items()):
    print("SIG mat=%d dx=%.2f dy=%.2f dz=%.2f faces=%d  x%d" % (k[0], k[1], k[2], k[3], k[4], n))
for p in parts[:6] + parts[-6:]:
    print("PART mat=%d faces=%d min=%s max=%s uv=%s" % (p[0], p[1], [round(v, 3) for v in p[2]], [round(v, 3) for v in p[3]], [round(v, 3) for v in p[4]]))
