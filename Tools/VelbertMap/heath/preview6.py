"""Preview of the round 6 pieces: preview_walls.py with the new materials and names. Same arguments; HEATH_PLACES names another list."""
import os
s = open('D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/preview_walls.py', encoding='utf-8').read()
s = s.replace("np.load('V:/RR_Velbert/terrain/gen/height.npy')", "np.load(os.environ.get('HEATH_HEIGHT', 'V:/RR_Velbert/terrain/gen/height.npy'))").replace("OUT + 'extra_places.json'", "OUT + 'extra_places6.json'")
s = s.replace("OUT + 'wall_places.json'", "OUT + os.environ.get('HEATH_PLACES', 'wall_places6.json')")
s = s.replace("def plant_material(m):", "def plant_material(m, pic='tex/T_VEL_Heath_Plants'):").replace("OUT + 'tex/T_VEL_Heath_Plants_BC.png'", "OUT + pic + '_BC.png'").replace("OUT + 'tex/T_VEL_Heath_Plants_ORM.png'", "OUT + pic + '_ORM.png'")
s = s.replace("    sc = bpy.context.scene\n    sc.render.engine", """    ground(0, 0, 5)                                             # makes the ground material: the cap is the same ground, torn off inland
    g = bpy.data.materials['ground']
    c = bpy.data.materials['MI_VEL_Cap']
    c.use_nodes = True
    N, L = c.node_tree.nodes, c.node_tree.links
    N.clear()
    for n in g.node_tree.nodes:
        k = N.new(n.bl_idname)
        k.name = n.name
        k.location = n.location
        if n.bl_idname == 'ShaderNodeTexNoise':
            for i in ('Scale', 'Detail'):
                k.inputs[i].default_value = n.inputs[i].default_value
        if n.bl_idname == 'ShaderNodeValToRGB':
            for a, b in zip(k.color_ramp.elements, n.color_ramp.elements):
                a.color, a.position = b.color, b.position
        if n.bl_idname == 'ShaderNodeBsdfPrincipled':
            k.inputs['Roughness'].default_value = 0.95
    for l in g.node_tree.links:
        L.new(N[l.from_node.name].outputs[l.from_socket.identifier], N[l.to_node.name].inputs[l.to_socket.identifier])
    v, sp, t, a, gt, sb = N.new('ShaderNodeVertexColor'), N.new('ShaderNodeSeparateColor'), N.new('ShaderNodeTexNoise'), N.new('ShaderNodeMath'), N.new('ShaderNodeMath'), N.new('ShaderNodeMath')
    v.layer_name = 'Col'
    t.inputs['Scale'].default_value, t.inputs['Detail'].default_value = 1.3, 8
    geo = next(n for n in N if n.bl_idname == 'ShaderNodeNewGeometry')
    L.new(geo.outputs['Position'], t.inputs['Vector'])
    L.new(v.outputs[0], sp.inputs[0])
    sb.operation, sb.inputs[1].default_value = 'MULTIPLY', 2.4
    L.new(t.outputs[0], sb.inputs[0])
    a.operation = 'ADD'
    L.new(sp.outputs[2], a.inputs[0])
    L.new(sb.outputs[0], a.inputs[1])
    gt.operation, gt.inputs[1].default_value = 'GREATER_THAN', 1.7
    L.new(a.outputs[0], gt.inputs[0])
    L.new(gt.outputs[0], next(n for n in N if n.bl_idname == 'ShaderNodeBsdfPrincipled').inputs['Alpha'])
    c.blend_method = c.shadow_method = 'CLIP'
    c.use_backface_culling = True
    plant_material(bpy.data.materials['MI_VEL_Mats'], 'tex6/T_VEL_Heath_Mats')
    rock_material(bpy.data.materials['MI_VEL_Lip'], 'StrataA')
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    sc = bpy.context.scene
    sc.render.engine""", 1)
s = s.replace("VIEWS = {", "VIEWS = {'border1': ((300, 0, 0), 52, 58, 0), 'border2': ((300, 200, 0), 52, 58, 0), 'headclose': ((312, 228, -2), 26, 50, 0), 'south1': ((-312, 5, -2), 40, 57, 0), 'n66': ((66, -210, 9), 30, 57, 0), 'n134': ((134, 168, 9), 30, 57, 0), 'n134c': ((134, 168, 9), 15, 50, 0), 'e96': ((96, 6, 0), 40, 57, 0), 's34': ((36, -290, 9), 30, 57, 0), ", 1)
exec(compile(s, 'preview6', 'exec'))
