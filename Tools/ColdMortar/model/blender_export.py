"""Blender (background) step: _geo_<name>.npz -> <name>.fbx. One mesh object per file, no node transform,
vertex data in centimetres, Z up, custom corner normals, sharp edges marked, one material per slot (named like the
game asset). Extra file SM_RusColdMortar_WithUCX.fbx = the standing mesh plus every collision box as its own
UCX_SM_RusColdMortar_NN object (Unreal turns those into simple convex collision on import)."""
import os

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
NAMES = ('SM_RusColdMortar', 'SM_RusColdMortar_Wreck', 'SM_RusColdMortar_Col')


def make_object(name):
    d = np.load(os.path.join(HERE, '_geo_%s.npz' % name))
    verts, tris, normals, uvs, mat = d['verts'], d['tris'], d['normals'], d['uvs'], d['mat']
    slots = [str(s) for s in d['slots']]
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], [tuple(int(i) for i in t) for t in tris])
    me.update(calc_edges=True)
    # from_pydata keeps the face order and the corner order
    for p in me.polygons:
        assert tuple(p.vertices) == tuple(int(i) for i in tris[p.index]), 'corner order changed'
    for s in slots:
        me.materials.append(bpy.data.materials.new(s))
    me.polygons.foreach_set('material_index', mat.astype(np.int32))
    me.polygons.foreach_set('use_smooth', np.ones(len(tris), bool))
    uv = me.uv_layers.new(name='UVMap')
    uv.data.foreach_set('uv', uvs.reshape(-1).astype(np.float32))
    sharp = set((int(a), int(b)) for a, b in d['sharp'])
    for e in me.edges:
        a, b = e.vertices
        if (min(a, b), max(a, b)) in sharp:
            e.use_edge_sharp = True
    me.use_auto_smooth = True
    me.normals_split_custom_set([tuple(n) for n in normals.reshape(-1, 3)])
    me.update()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.select_set(True)
    return ob, slots


def hull_objects(base):
    """Each connected box of the collision mesh as its own flat-shaded object UCX_<base>_NN."""
    d = np.load(os.path.join(HERE, '_geo_%s_Col.npz' % base))
    verts, tris = d['verts'], d['tris']
    par = list(range(len(verts)))

    def find(a):
        while par[a] != a:
            par[a] = par[par[a]]
            a = par[a]
        return a
    for t in tris:
        a, b, c = (find(int(i)) for i in t)
        par[b] = a
        par[c] = a
    comp = np.array([find(int(t[0])) for t in tris])
    obs = []
    for k, cid in enumerate(np.unique(comp)):
        tt = tris[comp == cid]
        used = np.unique(tt)
        remap = {int(v): i for i, v in enumerate(used)}
        me = bpy.data.meshes.new('UCX_%s_%02d' % (base, k + 1))
        me.from_pydata([tuple(verts[v]) for v in used], [], [tuple(remap[int(i)] for i in t) for t in tt])
        me.update(calc_edges=True)
        ob = bpy.data.objects.new(me.name, me)
        bpy.context.scene.collection.objects.link(ob)
        ob.select_set(True)
        obs.append(ob)
    return obs


def export(out):
    bpy.ops.export_scene.fbx(filepath=out, use_selection=True, object_types={'MESH'}, global_scale=0.01,
                             apply_unit_scale=False, apply_scale_options='FBX_SCALE_NONE', axis_forward='Y', axis_up='Z',
                             bake_space_transform=False, mesh_smooth_type='EDGE', use_mesh_modifiers=False,
                             use_tspace=False, add_leaf_bones=False, bake_anim=False, use_custom_props=False)


for n in NAMES:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    ob, slots = make_object(n)
    bpy.context.view_layer.objects.active = ob
    export(os.path.join(HERE, n + '.fbx'))
    print('EXPORTED', n, len(ob.data.polygons), 'tris', slots)

bpy.ops.wm.read_factory_settings(use_empty=True)
ob, slots = make_object('SM_RusColdMortar')
hulls = hull_objects('SM_RusColdMortar')
bpy.context.view_layer.objects.active = ob
export(os.path.join(HERE, 'SM_RusColdMortar_WithUCX.fbx'))
print('EXPORTED SM_RusColdMortar_WithUCX', len(ob.data.polygons), 'tris +', len(hulls), 'hulls', [h.name for h in hulls])
