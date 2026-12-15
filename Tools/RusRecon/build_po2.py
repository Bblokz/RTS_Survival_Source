"""Build the Po-2 'Kukuruznik' recon plane for Unreal (Blender 4.0, background):
  blender -b --python build_po2.py
Writes Model/SM_PO2_Frame.fbx, Model/SK_PO2_Prop.fbx (on the Il-2 rotor rig: B_Frame/B_RMaster/B_Rotor1),
Model/T_PO2_Diffuse.png and Model/PO2.blend. The prop hub lands on the Il-2's B_Rotor1 so AnimBp_Sturmovic drives it."""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import recon_kit as R  # noqa: E402
import designs  # noqa: E402
import vtol_kit as K  # noqa: E402

MODEL = os.path.join(os.path.dirname(HERE), 'Model')
IL2_RIG = r'D:/Blender/BlenderProjects/BlenderTanks/AA_LaptopWork/RusAircraft/Sturmovik/SK_Sturmovic_Rotor.fbx'
SPAN_GAME = 10.5            # metres in game (Il-2 is 14.2, Pe-2 11.6)
SPAN_DESIGN = 11.4
HUB_DESIGN = Vector((2.65, 0, 0))
HUB_GAME = Vector((4.106638, 0.011943, -0.014316))   # B_Rotor1 head, Blender space (UE y is flipped)
TEX = 2048


# per kit material: (paint metallic, paint roughness, wear amount: bare aluminium chips + seam wear)
SURF = {
    'rus_red': (0.30, 0.28, 0.95),     # fuselage: glossy red paint, bare aluminium skin (metallic 1) at seams and chips
    'rus_white': (0.30, 0.42, 0.18),   # wings and tail
    'rus_steel': (0.90, 0.32, 0.0),
    'dark': (0.65, 0.42, 0.0),
    'tyre': (0.0, 0.85, 0.0),
    'glass': (0.2, 0.06, 0.0),
    'star': (0.30, 0.40, 0.12),
    'star_rim': (0.30, 0.40, 0.12),
    'canvas': (0.0, 0.8, 0.0),
}
ALU = (0.56, 0.57, 0.59)


def _key(mat):
    n = mat.name.split('.')[0]
    for pre in ('VT_', 'RC_'):
        if n.startswith(pre):
            return n[len(pre):]
    return n


def _wear_nodes(mat):
    """Adds the metal look nodes; returns (colour, orm, normal-from-bump) sockets."""
    nt = mat.node_tree
    p = nt.nodes['Principled BSDF']
    met, rough, amt = SURF.get(_key(mat), (0.3, 0.45, 0.1))
    L = nt.links.new
    N = nt.nodes.new
    if p.inputs['Base Color'].links:
        col = p.inputs['Base Color'].links[0].from_socket
    else:
        rgb = N('ShaderNodeRGB')
        rgb.outputs[0].default_value = p.inputs['Base Color'].default_value
        col = rgb.outputs[0]
    tc = N('ShaderNodeTexCoord')
    br = N('ShaderNodeTexBrick')                       # panel seams, same layout as the paint panels
    br.inputs['Scale'].default_value = 0.32
    br.inputs['Mortar Size'].default_value = 0.006
    br.inputs['Mortar Smooth'].default_value = 0.4
    L(tc.outputs['Object'], br.inputs['Vector'])
    nz = N('ShaderNodeTexNoise')                       # paint chips
    nz.inputs['Scale'].default_value = 7.0
    nz.inputs['Detail'].default_value = 12.0
    nz.inputs['Roughness'].default_value = 0.68
    L(tc.outputs['Object'], nz.inputs['Vector'])
    rp = N('ShaderNodeMapRange')
    rp.inputs['From Min'].default_value = 0.66 - 0.12 * amt
    rp.inputs['From Max'].default_value = 0.70 - 0.12 * amt
    L(nz.outputs['Fac'], rp.inputs['Value'])
    seam = N('ShaderNodeMath')
    seam.operation = 'MULTIPLY'
    seam.inputs[1].default_value = 0.75 * amt
    L(br.outputs['Fac'], seam.inputs[0])
    chips = N('ShaderNodeMath')
    chips.operation = 'MULTIPLY'
    chips.inputs[1].default_value = 1.0 if amt > 0 else 0.0
    L(rp.outputs['Result'], chips.inputs[0])
    mask = N('ShaderNodeMath')
    mask.operation = 'ADD'
    mask.use_clamp = True
    L(chips.outputs[0], mask.inputs[0])
    L(seam.outputs[0], mask.inputs[1])
    mix = N('ShaderNodeMixRGB')
    L(mask.outputs[0], mix.inputs[0])
    L(col, mix.inputs[1])
    mix.inputs[2].default_value = (*ALU, 1)
    rv = N('ShaderNodeTexNoise')                       # roughness streaks
    rv.inputs['Scale'].default_value = 3.0
    rv.inputs['Detail'].default_value = 4.0
    L(tc.outputs['Object'], rv.inputs['Vector'])
    rr = N('ShaderNodeMapRange')
    rr.inputs['To Min'].default_value = rough - 0.07
    rr.inputs['To Max'].default_value = rough + 0.07
    L(rv.outputs['Fac'], rr.inputs['Value'])
    rmix = N('ShaderNodeMix')
    rmix.data_type = 'FLOAT'
    L(mask.outputs[0], rmix.inputs['Factor'])
    L(rr.outputs['Result'], rmix.inputs['A'])
    rmix.inputs['B'].default_value = 0.18
    mmix = N('ShaderNodeMix')
    mmix.data_type = 'FLOAT'
    L(mask.outputs[0], mmix.inputs['Factor'])
    mmix.inputs['A'].default_value = met
    mmix.inputs['B'].default_value = 1.0 if amt > 0 else met
    orm = N('ShaderNodeCombineColor')
    orm.inputs['Red'].default_value = 1.0
    L(rmix.outputs['Result'], orm.inputs['Green'])
    L(mmix.outputs['Result'], orm.inputs['Blue'])
    h = N('ShaderNodeMath')                            # height: seams sunk, chips slightly sunk
    h.operation = 'MULTIPLY_ADD'
    L(br.outputs['Fac'], h.inputs[0])
    h.inputs[1].default_value = -1.0
    h.inputs[2].default_value = 1.0
    h2 = N('ShaderNodeMath')
    h2.operation = 'MULTIPLY_ADD'
    L(chips.outputs[0], h2.inputs[0])
    h2.inputs[1].default_value = -0.35
    L(h.outputs[0], h2.inputs[2])
    bump = N('ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.55
    bump.inputs['Distance'].default_value = 0.004
    L(h2.outputs[0], bump.inputs['Height'])
    return mix.outputs[0], orm.outputs[0], bump.outputs['Normal']


def bake_maps(ob):
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = 8
    sc.render.bake.margin = 8
    imgs = {}
    for name, data in (('Diffuse', False), ('ORM', True), ('Normal', True)):
        im = bpy.data.images.new('T_PO2_' + name, TEX, TEX, alpha=False, float_buffer=False)
        if data:
            im.colorspace_settings.name = 'Non-Color'
        imgs[name] = im
    socks = {}
    for mat in ob.data.materials:
        nt = mat.node_tree
        out = [n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'][0]
        p = nt.nodes['Principled BSDF']
        p.inputs['Transmission Weight'].default_value = 0.0
        c, o, n = _wear_nodes(mat)
        em = nt.nodes.new('ShaderNodeEmission')
        tex = nt.nodes.new('ShaderNodeTexImage')
        nt.nodes.active = tex
        socks[mat.name] = (nt, out, p, em, tex, c, o, n)
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    for name, which in (('Diffuse', 5), ('ORM', 6)):
        for nt, out, p, em, tex, *s in socks.values():
            tex.image = imgs[name]
            nt.links.new(s[which - 5], em.inputs['Color'])
            nt.links.new(em.outputs[0], out.inputs['Surface'])
        bpy.ops.object.bake(type='EMIT')
    for nt, out, p, em, tex, c, o, n in socks.values():
        tex.image = imgs['Normal']
        nt.links.new(n, p.inputs['Normal'])
        nt.links.new(p.outputs[0], out.inputs['Surface'])
    bpy.ops.object.bake(type='NORMAL', normal_space='TANGENT')
    for name, im in imgs.items():
        im.filepath_raw = os.path.join(MODEL, 'T_PO2_%s.png' % name)
        im.file_format = 'PNG'
        im.save()
    return imgs


def preview_material(maps):
    gm = bpy.data.materials.new('M_PO2')
    gm.use_nodes = True
    nt = gm.node_tree
    p = nt.nodes['Principled BSDF']
    d = nt.nodes.new('ShaderNodeTexImage')
    d.image = maps['Diffuse']
    nt.links.new(d.outputs['Color'], p.inputs['Base Color'])
    o = nt.nodes.new('ShaderNodeTexImage')
    o.image = maps['ORM']
    sep = nt.nodes.new('ShaderNodeSeparateColor')
    nt.links.new(o.outputs['Color'], sep.inputs[0])
    nt.links.new(sep.outputs['Green'], p.inputs['Roughness'])
    nt.links.new(sep.outputs['Blue'], p.inputs['Metallic'])
    n = nt.nodes.new('ShaderNodeTexImage')
    n.image = maps['Normal']
    nm = nt.nodes.new('ShaderNodeNormalMap')
    nt.links.new(n.outputs['Color'], nm.inputs['Color'])
    nt.links.new(nm.outputs['Normal'], p.inputs['Normal'])
    return gm


def render_check(ob):
    """Close look at the metal with the baked maps (Concepts/po2_metal_check.png)."""
    K.world_and_sun()
    ground = K.sand_ground(-2.4, size=200)
    c = ob.matrix_world @ Vector((0.6, 0, 0.4))
    for name, cam in (('po2_metal_check', K.rts_cam(c, 13.0, lens=50, pitch=32, yaw=-128)),
                      ('po2_metal_game', K.rts_cam(c, 34.0, lens=50, pitch=55, yaw=-140, name='CamG'))):
        K.render(os.path.join(os.path.dirname(HERE), 'Concepts', name + '.png'), cam, res=(1400, 900), samples=64)
    bpy.data.objects.remove(ground)


def main():
    R.reset()
    pp = Part = R.Part
    prop = Part()
    c, m = designs.b_po2(prop_part=prop)
    body = R.build('PO2_Body', [c], mirror=False)
    side = R.build('PO2_Side', [m], mirror=True)
    pr = R.build('PO2_Prop', [prop], mirror=False)
    s = SPAN_GAME / SPAN_DESIGN
    xf = Matrix.Translation(HUB_GAME - HUB_DESIGN * s) @ Matrix.Scale(s, 4)
    for ob in (body, side, pr):
        ob.data.transform(xf)
    # join everything for one UV layout + bake, remember the prop faces
    for ob in (body, side, pr):
        ob.select_set(True)
    pr['is_prop'] = 1
    for poly in pr.data.polygons:
        poly.material_index = poly.material_index
    vg_mark = pr.data.attributes.new('prop', 'INT', 'FACE')
    for i in range(len(pr.data.polygons)):
        vg_mark.data[i].value = 1
    for ob in (body, side):
        a = ob.data.attributes.new('prop', 'INT', 'FACE')
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.join()
    allob = bpy.context.view_layer.objects.active
    allob.name = 'PO2_All'
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.remove_doubles(threshold=0.0005)
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.004, area_weight=0.0, scale_to_bounds=True)
    bpy.ops.object.mode_set(mode='OBJECT')

    maps = bake_maps(allob)

    # one game material on everything (the Unreal side builds the real M_PO2 from the three maps)
    gm = preview_material(maps)
    allob.data.materials.clear()
    allob.data.materials.append(gm)
    for poly in allob.data.polygons:
        poly.material_index = 0
    render_check(allob)
    bpy.ops.object.select_all(action='DESELECT')
    allob.select_set(True)
    bpy.context.view_layer.objects.active = allob

    # split the prop off by the face attribute
    bpy.ops.object.mode_set(mode='EDIT')
    bm = bmesh.from_edit_mesh(allob.data)
    lay = bm.faces.layers.int.get('prop')
    for f in bm.faces:
        f.select = bool(f[lay])
    bmesh.update_edit_mesh(allob.data)
    bpy.ops.mesh.separate(type='SELECTED')
    bpy.ops.object.mode_set(mode='OBJECT')
    frame = bpy.data.objects['PO2_All']
    frame.name = 'SM_PO2_Frame'
    prop_ob = [o for o in bpy.context.scene.objects if o.type == 'MESH' and o.name.startswith('PO2_All')][0]
    prop_ob.name = 'PO2_PropMesh'
    for ob in (frame, prop_ob):
        ob.data.attributes.remove(ob.data.attributes['prop'])

    os.makedirs(MODEL, exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    frame.select_set(True)
    bpy.ops.export_scene.fbx(filepath=os.path.join(MODEL, 'SM_PO2_Frame.fbx'), use_selection=True,
                             object_types={'MESH'}, mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False)

    # prop on the Il-2 rotor rig
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=IL2_RIG)
    new = [o for o in bpy.data.objects if o not in before]
    arm = [o for o in new if o.type == 'ARMATURE'][0]
    for o in new:
        if o.type == 'MESH':
            bpy.data.objects.remove(o)
    head = arm.matrix_world @ arm.data.bones['B_Rotor1'].head_local
    print('PO2 rotor head', tuple(round(v, 4) for v in head), 'hub', tuple(HUB_GAME))
    mw = prop_ob.matrix_world.copy()
    prop_ob.parent = arm
    prop_ob.matrix_world = mw
    vg = prop_ob.vertex_groups.new(name='B_Rotor1')
    vg.add(list(range(len(prop_ob.data.vertices))), 1.0, 'REPLACE')
    mod = prop_ob.modifiers.new('Armature', 'ARMATURE')
    mod.object = arm
    prop_ob.name = 'SK_PO2_Prop'
    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True)
    prop_ob.select_set(True)
    bpy.ops.export_scene.fbx(filepath=os.path.join(MODEL, 'SK_PO2_Prop.fbx'), use_selection=True,
                             object_types={'MESH', 'ARMATURE'}, add_leaf_bones=False, bake_anim=False,
                             mesh_smooth_type='FACE', use_armature_deform_only=False)
    bf = frame.dimensions
    print('PO2 frame dims', tuple(round(v, 3) for v in bf), 'tris', sum(len(p.vertices) - 2 for p in frame.data.polygons),
          'prop tris', sum(len(p.vertices) - 2 for p in prop_ob.data.polygons))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(MODEL, 'PO2.blend'))


main()
