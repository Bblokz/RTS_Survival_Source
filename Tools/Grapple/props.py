"""Blender 4 headless. Build the two handheld traversal props, line, traveling hook and card render."""
import bpy, math, sys
from pathlib import Path
from mathutils import Vector
P=Path(__file__).resolve().parent
OUT=P.parents[2]/'Saved/GrappleArt'
OUT.mkdir(exist_ok=True)
preview='--preview' in sys.argv
sys.dont_write_bytecode=True
sys.path.insert(0,'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/SovietsStuff/SovietCrane')
import generate_soviet_crane as g
bpy.ops.wm.read_factory_settings(use_empty=True)
S=bpy.context.scene
S.unit_settings.system='METRIC'
S.unit_settings.scale_length=.01
m=g.make_material('M_ZoneIndustry_Atlas2',g.ATLAS_TEXTURE,.47,.45)
g.ATLAS['RED']=(.766,.295,.84,.398)
g.ATLAS['HAZARD']=(.214,.55,.237,.96)
D='DARK'
H='HAZARD'
def box(pos,sz,t=D,b=.65):
    g.add_box('plating',pos,sz,m,'',bevel=b,atlas_region=t)
def disc(pos,r,h,t=D,side=True,n=12):
    g.add_cylinder('reel',pos,r,h,m,'',vertices=n,rotation=(math.pi/2,0,0) if side else (0,math.pi/2,0),atlas_region=t,bevel=min(.32,h*.15))
def link(a,b,t,th=2.5):
    g.add_beam_between('link',a,b,th,m,'',bevel=.22,atlas_region=t)
def hook(x,z,t):
    disc((x,0,z),3,6,t,False,8)
    for sign in (-1,1):
        link((x+1,0,z),(x+6,0,z+sign*7),t,2.4)
        link((x+6,0,z+sign*7),(x-4,0,z+sign*10),t,2.4)
        link((x-4,0,z+sign*10),(x-6,0,z+sign*7),D,2.4)
def save(suffix):
    bpy.ops.object.select_all(action='SELECT')
    bpy.context.view_layer.objects.active=bpy.context.selected_objects[0]
    bpy.ops.object.join()
    o=bpy.context.object
    bpy.ops.object.origin_set(type='ORIGIN_CURSOR')
    o.name=o.data.name='SM_Grapple_'+suffix
    g.recalculate_normals(o)
    g.triangulate(o)
    g.set_face_smoothing(o)
    if not preview:
        bpy.ops.export_scene.fbx(filepath=str(OUT/(o.name+'.fbx')),object_types={'MESH'},axis_forward='X',axis_up='Z',apply_scale_options='FBX_SCALE_ALL',mesh_smooth_type='FACE',bake_anim=False,path_mode='STRIP')
    print(o.name,o.dimensions,len(o.data.polygons))
    return o
def clear():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete()
disc((50,0,0),1,100,H,False,6)
save('Line')
clear()
hook(0,0,H)
save('Hook')
clear()
for russian in [True,False]:
    paint='RED' if russian else 'BLUE'
    link((0,0,-10),(3,0,6),D,6)
    box((10,0,5),(36,9,10),paint,1.3)
    box((10,0,10),(33,6,3),D)
    box((23,0,6),(7,10,12),H)
    disc((30,0,5),4.5,10,D,False)
    disc((34,0,5),5.4,3,paint,False)
    if russian:
        disc((-4,0,8),12,12,paint)
    else:
        box((-5,0,8),(21,12,21),paint,3)
        box((-5,0,17),(17,13,4),H)
    for sign in [-1,1]:
        disc((-4,sign*6.4,8),9.2,2,D)
        disc((-4,sign*7.7,8),7.4,1.6,paint)
        disc((-4,sign*8.6,8),3.2,1.1,H)
        for i in range(3):
            box((9+i*3.4,sign*4.65,6),(1.6,.6,6),D,.15)
    obj=save('Rus' if russian else 'Ger')
    if russian and preview:
        obj.hide_set(True)
        obj.location.z -= 37
    elif russian:
        clear()
# A posed render of the stowed claw for the card only.
hook(41,5,H)
S.render.engine='CYCLES'
S.cycles.samples=20
S.render.resolution_x=S.render.resolution_y=384
S.render.film_transparent=True
S.world=bpy.data.worlds.new('Studio')
S.world.color=(.7,.74,.85)
for pos,energy in [((35,-65,80),125000),((-40,60,55),105000)]:
    bpy.ops.object.light_add(type='AREA',location=pos)
    lamp=bpy.context.object
    lamp.data.energy=energy
    lamp.data.size=48
    g.track(lamp,(10,0,5))
bpy.ops.object.camera_add(location=(40,-100,33))
cam=S.camera=bpy.context.object
cam.data.type='ORTHO'
cam.data.ortho_scale=68
g.track(cam,(14,0,6))
cam.rotation_euler.rotate_axis('Z',-.64)
S.render.filepath=str(OUT/'T_AB_Grapple.png')
if preview:
    hook(41,-32,H)
    S.render.film_transparent=False
    S.render.resolution_x=960
    S.render.resolution_y=900
    S.cycles.samples=16
    S.cycles.max_bounces=4
    cam.location=(56,-145,27)
    g.track(cam,(15,0,-13))
    cam.data.ortho_scale=86
    S.render.filepath=str(OUT/'Grapple_Factions.png')
    S.world.use_nodes=True
    nodes=S.world.node_tree.nodes
    mix=nodes.new('ShaderNodeMixRGB')
    mix.inputs[1].default_value=(.7,.74,.85,1)
    mix.inputs[2].default_value=(.014,.021,.029,1)
    S.world.node_tree.links.new(nodes.new('ShaderNodeLightPath').outputs[0],mix.inputs[0])
    S.world.node_tree.links.new(mix.outputs[0],nodes.get('Background').inputs[0])
bpy.ops.render.render(write_still=True)
