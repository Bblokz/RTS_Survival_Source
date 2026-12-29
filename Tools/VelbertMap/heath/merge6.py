import bpy, sys                      # loose pieces of round 1 to 3 beside the new walls, for previews only -> walls6_all.blend
for f in ('walls', 'trees', 'land'):
    p = 'V:/RR_Velbert/blender/heath/%s.blend' % f
    with bpy.data.libraries.load(p) as (a, b):
        b.meshes = [m for m in a.meshes if any(k in m for k in ('Talus', 'Fall_', 'Block', 'Snag', 'Stump', 'Boulder')) and m not in bpy.data.meshes]
    for m in b.meshes:
        for i, q in enumerate(m.materials):
            k = q.name.split('.')[0]
            if k in bpy.data.materials: m.materials[i] = bpy.data.materials[k]
        m.use_fake_user = True
bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/walls6_all.blend')
