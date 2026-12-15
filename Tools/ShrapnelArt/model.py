"""Blender 4 background script. Each exported assembly is in the corresponding UE joint space."""
import bpy, math, mathutils
from math import sin,cos,pi,radians
from pathlib import Path
out=Path(__file__).parent/'Build'
out.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
mat=bpy.data.materials.new('Shrapnel')
def point(x,y,z):
    return mathutils.Vector((x,-y,z))/100
def uv(tile,u,v):
    return ((tile%4+.03+.94*u)/4,1-(tile//4+.03+.94*(1-v))/4)
def finish(o,c,t,b,rot,roundpart=False,face=None):
    verts=o.data.vertices
    layer=o.data.uv_layers.active or o.data.uv_layers.new()
    dims=o.dimensions[:]
    for f in o.data.polygons:
        axis=max(range(3),key=lambda j:abs(f.normal[j]))
        indices=[j for j in range(3) if j!=axis]
        decal=face is not None and axis==0 and f.normal.x>.99
        for k in f.loop_indices:
            p=verts[o.data.loops[k].vertex_index].co
            u,v=[p[j]/dims[j]+.5 for j in indices]
            if roundpart and abs(f.normal.z)<.01:
                mid=math.atan2(f.normal.y,f.normal.x)
                ang=math.atan2(p.y,p.x)
                u=(mid+pi+math.atan2(sin(ang-mid),cos(ang-mid)))/(2*pi)
                v=p.z/dims[2]+.5
            layer.data[k].uv=uv(face if decal else t,u,v)
    o.location=point(*c)
    o.rotation_euler=tuple(map(radians,rot))
    o.data.materials.append(mat)
    if b:
        m=o.modifiers.new('Rolled rim','BEVEL')
        m.width=b/100
        m.segments=2
        m.limit_method='ANGLE'
        m.angle_limit=.57
        m.harden_normals=True
        o.modifiers.new('Plate normals','WEIGHTED_NORMAL')
    return o
def box(c,size,t=0,b=.6,rot=(0,0,0),face=None):
    bpy.ops.mesh.primitive_cube_add(size=1)
    o=bpy.context.object
    o.dimensions=[d/100 for d in size]
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    return finish(o,c,t,b,rot,face=face)
def cyl(c,r,h,t=1,axis='z',b=.35,n=32):
    bpy.ops.mesh.primitive_cylinder_add(radius=r/100,depth=h/100,vertices=n)
    o=bpy.context.object
    for f in o.data.polygons:
        f.use_smooth=abs(f.normal.z)<.01
    return finish(o,c,t,b,{'x':(0,90,0),'y':(90,0,0),'z':(0,0,0)}[axis],True)
def export(name):
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.convert(target='MESH')
    bpy.ops.object.join()
    o=bpy.context.object
    o.name='SM_Shrapnel_'+name
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    o.data.calc_loop_triangles()
    print(o.name,len(o.data.loop_triangles))
    bpy.ops.export_scene.fbx(filepath=str(out/(o.name+'.fbx')),use_selection=True,object_types={'MESH'},
        mesh_smooth_type='FACE',apply_unit_scale=True,bake_anim=False,axis_forward='-Z',axis_up='Y')
    bpy.ops.object.delete()
# Foundation, cast base and bolted turntable
for z,r,h,t in [(5,103,10,1),(12,98,6,12),(18,87,8,10),(40,74,42,0),(59,79,7,10),(65,82,6,1),(70,81,4,2)]:
    cyl((0,0,z),r,h,t,b=.8,n=48)
for j in range(16):
    a=j*pi/8
    cyl((92*cos(a),92*sin(a),17),3.7,5,2,n=6)
    if j%2==0:
        box((75*cos(a),75*sin(a),36),(12,7,29),10,1,(0,0,-j*22.5))
export('Base')
# Sloped olive wing shields, chipped stencil, hinges and side storage.
for z,r,h,t in [(-66,86,8,1),(-60,83,4,12),(-55,79,6,0)]:
    cyl((0,0,z),r,h,t,n=48)
box((-10,0,-37),(122,106,38),10,3)
for sign in [-1,1]:
    def panel(x,y,z):
        return (31+x*cos(.21)-z*sin(.21),sign*y,7+x*sin(.21)+z*cos(.21))
    tilt=(0,-12,0)
    box(panel(0,67,0),(12,79,111),0,3,tilt,8 if sign<0 else 9)
    for z in [-49,49]:
        box(panel(6,67,z),(3,74,4),10,.5,tilt)
    for y in [34,99]:
        box(panel(6,y,0),(3,5,100),10,.5,tilt)
        for z in [-45,-24,0,24,45]:
            stud=cyl(panel(8,y,z),1.85,2.1,2,'x',.16,8)
            stud.rotation_euler.y=radians(78)
    for y in [86,94]:
        box(panel(7,y,3),(2.5,4,65),6,.22,tilt)
    box((0,sign*43,-12),(64,15,68),0,2.5)
    for y,r,t in [(51,21,1),(55,16,12),(59,10,0),(62,5,2)]:
        cyl((0,sign*y,0),r,5,t,'y')
    box((-58,sign*32,-17),(24,9,47),1,1.3)
    for z in [-29,-19,-9,1]:
        box((-71,sign*32,z),(4,10,5),12,.45)
# Riveted timber rack and banded reserve canisters
for z in [-40,-26,-12]:
    box((-32,-79,z),(87,42,13),5,.55)
for x in [-62,-4]:
    box((x,-79,-25),(6,45,46),1,.55)
    for z in [-40,-11]:
        cyl((x,-102,z),1.7,2,2,'y',.15,8)
for j in range(5):
    x=-62+j*15
    cyl((x,-78,2),6.6,22,4)
    cyl((x,-78,10),7,3,7)
    cyl((x,-78,14),5.4,3.8,1)
box((-32,79,-22),(85,44,47),10,2)
box((-32,79,3),(87,46,7),0,.8)
for x in [-59,-6]:
    box((x,79,-20),(5,47,54),1,.6)
    box((x,104,-7),(8,4,12),2,.35)
for j in range(6):
    box((-38+j*5,78,7),(2.8,25,2),3,.25)
# Amber lamp with a hood
for x,r,w,t in [(35,13,22,1),(47,14,4,12),(50,11,3,13),(52,8,2,6)]:
    cyl((x,54,38),r,w,t,'x')
box((43,54,52),(29,32,3),0,.5)
export('Swivel')
# Moving yoke
for sign in [-1,1]:
    y=sign*25
    cyl((13,y,-23),7.4,116,1,'x')
    cyl((23,y,-23),5.9,112,2,'x')
    for j in range(12):
        cyl((-36+j*6,y,-23),8.5,3.3,12,'x',.5,16)
    box((12,y,-32),(119,12,6),10,.7)
export('Yoke')
box((-28,0,0),(99,49,46),1,3)
box((-60,0,0),(26,54,53),12,2)
for z in [-19,19]:
    box((-25,0,z),(90,49,6),0,.8)
for x,r,h,t in [(50,19,96,0),(98,16,94,1),(28,23,10,10),(37,22,5,2),(75,21,8,10),
                (84,20,5,2),(93,19,8,12),(123,17,5,12),(141,21,15,1),(155,23,15,12),
                (161,24,5,1),(163.6,19,1,3),(164.2,15,1,3)]:
    cyl((x,0,0),r,h,t,'x',.35)
for x in (104,111):
    cyl((x,0,0),16.6,3,6,'x',.18)
for sign in (-1,1):
    for x in (-65,-49,-25,0):
        cyl((x,sign*26,6),3,5,2,'y',.18,6)
    for x in (136,142,148,154):
        box((x,sign*21,0),(3,4,12),3,.4)
export('Slide')
cyl((0,0,0),10.5,55,4)
cyl((0,0,-26),11.7,3,4)
cyl((0,0,-27.5),6,1.7,12)
cyl((0,0,20),10.8,5,7)
cyl((0,0,28),9,2,3)
export('Case')

# Six-sided tapered instanced streak. U runs from the dim tail to the hot head.
verts=[]
faces=[]
for axial,radius in [(-50,.15),(23,39),(40,50),(50,.15)]:
    for side in range(6):
        angle=side*pi/3
        verts.append(point(axial,radius*cos(angle),radius*sin(angle)))
for ring in range(3):
    for j in range(6):
        a,b=ring*6+j,ring*6+(j+1)%6
        faces.append((a,a+6,b+6,b))
mesh=bpy.data.meshes.new('Streak')
mesh.from_pydata(verts,[],faces)
mesh.update()
layer=mesh.uv_layers.new()
for face in mesh.polygons:
    for k,j in enumerate(face.loop_indices):
        layer.data[j].uv=(mesh.vertices[mesh.loops[j].vertex_index].co.x+.5,float(k>=2))
o=bpy.data.objects.new('Streak',mesh)
bpy.context.scene.collection.objects.link(o)
bpy.context.view_layer.objects.active=o
o.select_set(True)
export('Streak')

