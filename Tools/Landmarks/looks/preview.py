"""blender -b -t 4 -P lib/preview.py -- <asset> <variant,...> [game,low,near] [width]  ->  work/<asset>/preview/<variant>_<view>.jpg"""
import bpy,sys,os,json,math,mathutils
R=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/'; a=sys.argv[sys.argv.index('--')+1:]; A=a[0]; VS=a[1].split(','); VW=(a[2] if len(a)>2 else 'game,low,near').split(','); W=int(a[3]) if len(a)>3 else 1100
bpy.ops.wm.open_mainfile(filepath=R+'work/'+A+'/model.blend'); sc=bpy.context.scene; obs=[o for o in bpy.data.objects if o.type=='MESH']
if A=='reichstag':
    by={o.name:o for o in obs}; L=json.load(open(R+'work/reichstag/layout.json'))['pieces']; new=[]
    for i,p in enumerate(L):
        o=bpy.data.objects.new('i%d'%i,by[p['piece']].data); x,y,z=p['location_cm']; o.location=(x/100,-y/100,z/100); o.rotation_euler=(0,0,-math.radians(p['yaw'])); s=p.get('scale',1); o.scale=(s,s,s) if not isinstance(s,list) else s; sc.collection.objects.link(o); new.append(o)
    for o in obs: bpy.data.objects.remove(o)
    obs=new
bpy.context.view_layer.update(); P=[o.matrix_world@mathutils.Vector(c) for o in obs for c in o.bound_box]; lo=[min(p[i] for p in P) for i in range(3)]; hi=[max(p[i] for p in P) for i in range(3)]; C=mathutils.Vector([(lo[i]+hi[i])/2 for i in range(3)]); C.z=(hi[2]*.42); r=max(hi[0]-lo[0],hi[1]-lo[1],(hi[2]-lo[2])*1.25)
bpy.ops.mesh.primitive_plane_add(size=900,location=(C.x,C.y,0)); g=bpy.context.object; gm=bpy.data.materials.new('g'); gm.use_nodes=True; b=gm.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(.12,.105,.085,1); b.inputs['Roughness'].default_value=1; g.data.materials.append(gm)
m=bpy.data.materials.new('look'); m.use_nodes=True; nt=m.node_tree; b=nt.nodes['Principled BSDF']; l=nt.links.new; uv=nt.nodes.new('ShaderNodeUVMap'); uv.uv_map='Atlas'; I={}
for k,cs in(('BC','sRGB'),('N','Non-Color'),('RAOM','Non-Color')): t=nt.nodes.new('ShaderNodeTexImage'); l(uv.outputs[0],t.inputs[0]); I[k]=t
mx=nt.nodes.new('ShaderNodeVectorMath'); mx.operation='MULTIPLY'; l(I['BC'].outputs[0],mx.inputs[0]); s=nt.nodes.new('ShaderNodeSeparateColor'); l(I['RAOM'].outputs[0],s.inputs[0]); mr=nt.nodes.new('ShaderNodeMapRange'); mr.inputs[3].default_value=.55; l(s.outputs[1],mr.inputs[0]); l(mr.outputs[0],mx.inputs[1]); l(mx.outputs[0],b.inputs['Base Color']); l(s.outputs[0],b.inputs['Roughness']); l(s.outputs[2],b.inputs['Metallic'])
n=nt.nodes.new('ShaderNodeSeparateColor'); l(I['N'].outputs[0],n.inputs[0]); iv=nt.nodes.new('ShaderNodeMath'); iv.operation='SUBTRACT'; iv.inputs[0].default_value=1; l(n.outputs[1],iv.inputs[1]); c=nt.nodes.new('ShaderNodeCombineColor'); l(n.outputs[0],c.inputs[0]); l(iv.outputs[0],c.inputs[1]); l(n.outputs[2],c.inputs[2]); nm=nt.nodes.new('ShaderNodeNormalMap'); nm.uv_map='Atlas'; l(c.outputs[0],nm.inputs[1]); 
gc=nt.nodes.new('ShaderNodeNewGeometry'); ns=nt.nodes.new('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value=6; ns.inputs['Detail'].default_value=5; ns.inputs['Roughness'].default_value=.7; tc=nt.nodes.new('ShaderNodeTexCoord'); l(tc.outputs['Object'],ns.inputs['Vector']); bp=nt.nodes.new('ShaderNodeBump'); bp.inputs['Strength'].default_value=.35; bp.inputs['Distance'].default_value=.05; l(ns.outputs[0],bp.inputs['Height']); l(nm.outputs[0],bp.inputs['Normal']); l(bp.outputs[0],b.inputs['Normal'])
for d in {o.data for o in obs}:
    d.materials.clear(); d.materials.append(m)
    for p in d.polygons: p.material_index=0
su=bpy.data.lights.new('s','SUN'); su.energy=3.6; su.angle=.02; su.color=(1,.94,.85); so=bpy.data.objects.new('s',su); so.rotation_euler=(math.radians(48),0,math.radians(-62)); sc.collection.objects.link(so)
w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.62,.72,.85,1); w.node_tree.nodes['Background'].inputs[1].default_value=.75
sc.render.engine='CYCLES'; sc.cycles.device='CPU'; sc.cycles.samples=24; sc.cycles.use_denoising=True; sc.cycles.max_bounces=3; sc.render.resolution_x=W; sc.render.resolution_y=int(W*.625); sc.view_settings.view_transform='Standard'; sc.render.image_settings.file_format='JPEG'; sc.render.image_settings.quality=92
cd=bpy.data.cameras.new('c'); cam=bpy.data.objects.new('c',cd); sc.collection.objects.link(cam); sc.camera=cam; cd.angle=math.radians(35); cd.clip_end=3000; o_=R+'work/'+A+'/preview/'; os.makedirs(o_,exist_ok=True)
V={'game':(48,-35,r*1.75,C),'low':(16,-55,r*1.7,C),'back':(40,145,r*1.75,C),'near':(28,-30,r*.62,mathutils.Vector((C.x,C.y-(hi[1]-lo[1])*.18,hi[2]*.36)))}
for v in VS:
    for k,f in(('BC','_BC'),('N','_N'),('RAOM','_RAOM')): I[k].image=bpy.data.images.load(R+'work/'+A+'/out/'+v+f+'.png'); I[k].image.colorspace_settings.name='sRGB' if k=='BC' else 'Non-Color'
    for q in VW:
        e,z,d,t=V[q]; e,z=math.radians(e),math.radians(z); cam.location=t+mathutils.Vector((math.cos(e)*math.sin(-z)*-d,-math.cos(e)*math.cos(z)*d,math.sin(e)*d)); cam.rotation_euler=(t-cam.location).to_track_quat('-Z','Y').to_euler(); sc.render.filepath=o_+v+'_'+q+'.jpg'; bpy.ops.render.render(write_still=True); print('PREVIEW',v,q,flush=True)
