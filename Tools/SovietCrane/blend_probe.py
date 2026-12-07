import bpy
s = bpy.context.scene
print('PROBE unit', s.unit_settings.system, s.unit_settings.scale_length)
for o in bpy.data.objects:
    print('PROBE obj', o.name, o.type, tuple(round(v,3) for v in o.dimensions), o.parent.name if o.parent else None,
          [m.type for m in o.modifiers], o.animation_data.action.name if o.animation_data and o.animation_data.action else None)
    if o.type == 'MESH':
        print('PROBE groups', [g.name for g in o.vertex_groups], len(o.data.vertices), [m.name for m in o.data.materials])
print('PROBE actions', [a.name for a in bpy.data.actions])
