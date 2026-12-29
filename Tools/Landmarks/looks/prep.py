"""blender -b -t 5 -P prep.py -- <asset>   Makes work/<asset>/geo: position, normal, slot, piece, vertex colour, AO, edge maps in the unique UV layout, plus model.blend."""
import bpy, sys, os, math, json, time, numpy as np
R='D:/UE5Projects/RTS_Survival/Saved/LandmarkLooks/'; A=sys.argv[sys.argv.index('--')+1]; T0=time.time()
import glob
SRC={'flak_damaged':['SM_BF_FlakTower_Damaged'],'flak_light':['SM_BF_FlakTower_LightDamage'],'gate':['SM_BrandenburgGate_Ruin'],'column':['SM_BLV_VictoryColumn'],'hall':['SM_Berlin_BreweryHall'],'vaults':['SM_Berlin_BreweryVaults'],'reichstag':sorted(os.path.basename(f)[:-4] for f in glob.glob(R+'fbx/SM_RT_*.fbx'))}[A]
OUT=R+'work/'+A+'/geo/'; os.makedirs(OUT,exist_ok=True); N=4096; NEW=True
bpy.ops.wm.read_factory_settings(use_empty=True); obs=[]
for n in SRC:
    b=set(bpy.data.objects); bpy.ops.import_scene.fbx(filepath=R+'fbx/'+n+'.fbx'); new=[o for o in bpy.data.objects if o not in b]
    ms=[o for o in new if o.type=='MESH' and not o.name.startswith(('UCX','UBX','UCP'))]; o=ms[0]; mw=o.matrix_world.copy(); o.parent=None; o.data.transform(mw); o.matrix_world.identity(); o.name=n
    for q in new:
        if q is not o: bpy.data.objects.remove(q)
    obs.append(o)
import mathutils
from mathutils.bvhtree import BVHTree
DD=json.load(open(R+'dump.json'))['mesh']; q=[v for k,v in DD.items() if k.endswith('/'+obs[0].name)][0]; bpy.context.view_layer.update()
co=[v.co for v in obs[0].data.vertices]; h=max(c.z for c in co)-min(c.z for c in co); S=(q['max'][2]-q['min'][2])/100/h
for o in obs: o.data.transform(mathutils.Matrix.Scale(S,4))   # metres
for o in obs:
    uv=o.data.uv_layers; print('PREP uv',o.name,[u.name for u in uv],'cm-scale',S)
    if NEW:
        l=uv.get('Atlas') or uv.new(name='Atlas'); uv.active=l; l.active_render=True
    else: uv[1].name='Atlas'; uv.active=uv['Atlas']; uv['Atlas'].active_render=True
bpy.context.view_layer.update()
if NEW:
    for o in obs: o.select_set(True)
    bpy.context.view_layer.objects.active=obs[0]; bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.smart_project(angle_limit=math.radians(60),island_margin=0.0,area_weight=0.0,correct_aspect=True,scale_to_bounds=False)
    bpy.ops.uv.select_all(action='SELECT'); bpy.ops.uv.average_islands_scale(); bpy.ops.object.mode_set(mode='OBJECT')
    import random; random.seed(3); hid=0; tot=0
    D=[]
    for i in range(24):
        z=(i+.5)/24; f=i*2.399963; r=math.sqrt(1-z*z); D.append((r*math.cos(f),r*math.sin(f),z))
    for o in obs:   # islands that nobody can see from outside get 0.4 of the size
        me=o.data; bvh=BVHTree.FromObject(o,bpy.context.evaluated_depsgraph_get()); uv=me.uv_layers['Atlas'].data; par=list(range(len(me.polygons)))
        def fnd(a):
            while par[a]!=a: par[a]=par[par[a]]; a=par[a]
            return a
        E={}
        for p in me.polygons:
            L=list(p.loop_indices)
            for a,b in zip(L,L[1:]+L[:1]):
                va,vb=me.loops[a].vertex_index,me.loops[b].vertex_index; ua,ub=uv[a].uv,uv[b].uv; k=(va,vb,round(ua.x,6),round(ua.y,6),round(ub.x,6),round(ub.y,6)); k2=(vb,va,k[4],k[5],k[2],k[3])
                if k2 in E: par[fnd(p.index)]=fnd(E[k2])
                E[k]=p.index
        isl={}
        for p in me.polygons: isl.setdefault(fnd(p.index),[]).append(p)
        for ps in isl.values():
            vis=0; ar=sum(p.area for p in ps)
            for p in random.sample(ps,min(6,len(ps))):
                c=p.center+p.normal*.03; n=0
                for d in D:
                    d=mathutils.Vector(d)
                    if d.dot(p.normal)>.05 and bvh.ray_cast(c,d)[0] is None: n+=1
                vis=max(vis,n)
            tot+=ar
            if vis<2:
                hid+=ar; ls=[l for p in ps for l in p.loop_indices]; cx=sum(uv[l].uv.x for l in ls)/len(ls); cy=sum(uv[l].uv.y for l in ls)/len(ls)
                for l in ls: uv[l].uv=(cx+(uv[l].uv.x-cx)*.4,cy+(uv[l].uv.y-cy)*.4)
    print('PREP hidden share %.2f %ds'%(hid/tot,time.time()-T0),flush=True)
    bpy.context.view_layer.objects.active=obs[0]; bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.select_all(action='SELECT'); bpy.ops.uv.pack_islands(rotate=True,margin_method='FRACTION',margin=2.0/N,shape_method='AABB'); bpy.ops.object.mode_set(mode='OBJECT'); print('PREP unwrap %ds'%(time.time()-T0))
SL=[]; pos=np.zeros((N,N,3),np.float32); nor=np.zeros((N,N,3),np.int8); slot=np.full((N,N),255,np.uint8); piece=np.full((N,N),255,np.uint8); col=np.zeros((N,N,4),np.uint8); cnt=np.zeros((N,N),np.uint8); area=0; uvarea=0
for k,o in enumerate(obs):
    me=o.data; me.calc_loop_triangles(); me.calc_normals_split(); L=np.empty(len(me.loop_triangles)*3,np.int32); me.loop_triangles.foreach_get('loops',L); V=np.empty(len(L),np.int32); me.loop_triangles.foreach_get('vertices',V); mi=np.empty(len(me.loop_triangles),np.int32); me.loop_triangles.foreach_get('material_index',mi)
    co=np.empty(len(me.vertices)*3,np.float32); me.vertices.foreach_get('co',co); co=co.reshape(-1,3); uvs=np.empty(len(me.loops)*2,np.float32); me.uv_layers['Atlas'].data.foreach_get('uv',uvs); uvs=uvs.reshape(-1,2); no=np.empty(len(me.loops)*3,np.float32); me.loops.foreach_get('normal',no); no=no.reshape(-1,3)
    vc=np.zeros((len(me.loops),4),np.float32)
    if me.color_attributes:
        c=me.color_attributes[0]; q=np.empty(len(c.data)*4,np.float32); c.data.foreach_get('color',q); q=q.reshape(-1,4); lv=np.empty(len(me.loops),np.int32); me.loops.foreach_get('vertex_index',lv); vc=q if c.domain=='CORNER' else q[lv]
    names=[m.name.split('.')[0] if m else '' for m in me.materials]
    for n in names:
        if n not in SL: SL.append(n)
    P=co[V].reshape(-1,3,3); U=uvs[L].reshape(-1,3,2)*N; U[...,1]=N-U[...,1]; NN=no[L].reshape(-1,3,3); C=vc[L].reshape(-1,3,4); area+=np.linalg.norm(np.cross(P[:,1]-P[:,0],P[:,2]-P[:,0]),axis=1).sum()/2
    e1=U[:,1]-U[:,0]; e2=U[:,2]-U[:,0]; det=e1[:,0]*e2[:,1]-e1[:,1]*e2[:,0]; uvarea+=abs(det).sum()/2
    for t in range(len(P)):
        if abs(det[t])<1e-6: continue
        u=U[t]; x0,y0=np.floor(u.min(0)-1).astype(int); x1,y1=np.ceil(u.max(0)+1).astype(int); x0=max(x0,0);y0=max(y0,0);x1=min(x1,N);y1=min(y1,N)
        if x1<=x0 or y1<=y0: continue
        X=np.arange(x0,x1)+.5-u[0,0]; Y=(np.arange(y0,y1)+.5-u[0,1])[:,None]; a=(X*e2[t,1]-Y*e2[t,0])/det[t]; b=(Y*e1[t,0]-X*e1[t,1])/det[t]; m=(a>=-1e-4)&(b>=-1e-4)&(a+b<=1.0001)
        if not m.any(): continue
        ys,xs=np.nonzero(m); a=a[m][:,None]; b=b[m][:,None]; ys+=y0; xs+=x0; c=1-a-b; pos[ys,xs]=P[t,0]*c+P[t,1]*a+P[t,2]*b; q=NN[t,0]*c+NN[t,1]*a+NN[t,2]*b; q/=np.maximum(np.linalg.norm(q,axis=1,keepdims=True),1e-6); nor[ys,xs]=(q*127).astype(np.int8); slot[ys,xs]=SL.index(names[mi[t]]) if names else 0; piece[ys,xs]=k; col[ys,xs]=(np.clip(C[t,0]*c+C[t,1]*a+C[t,2]*b,0,1)*255).astype(np.uint8); cnt[ys,xs]+=1
np.save(OUT+'pos.npy',pos); np.save(OUT+'nor.npy',nor); np.save(OUT+'slot.npy',slot); np.save(OUT+'piece.npy',piece); np.save(OUT+'vcol.npy',col)
info=dict(asset=A,size=N,slots=SL,pieces=[o.name for o in obs],area_m2=round(float(area),1),coverage=round(float((slot!=255).mean()),3),px_per_m=round(math.sqrt(uvarea/area),1),visible_px_per_m=0,overlap=round(float((cnt>1).sum()/max(1,(cnt>0).sum())),4),bounds_m=[pos[slot!=255].min(0).tolist(),pos[slot!=255].max(0).tolist()],new_uv=NEW)
json.dump(info,open(OUT+'info.json','w'),indent=1); print('PREP info',info,'%ds'%(time.time()-T0))
bpy.ops.wm.save_as_mainfile(filepath=OUT+'../model.blend')
# AO and edge bake, one image each
if A=='reichstag':     # pieces apart while baking
    for i,o in enumerate(obs): o.location=((i%5)*60,(i//5)*60,0)
    bpy.context.view_layer.update()
    for o in bpy.data.objects: o.select_set(o in obs)
    bpy.context.view_layer.objects.active=obs[0]; bpy.ops.object.join(); obs=[bpy.context.view_layer.objects.active]; obs[0].data.uv_layers.active=obs[0].data.uv_layers['Atlas']; obs[0].data.uv_layers['Atlas'].active_render=True
sc=bpy.context.scene; sc.render.engine='CYCLES'; sc.cycles.device='CPU'; sc.cycles.samples=24; sc.render.bake.margin=0; sc.render.bake.use_clear=False
w=bpy.data.worlds.new('w'); sc.world=w
def bake(name,build,samples):
    img=bpy.data.images.new(name,2048,2048,float_buffer=False); img.colorspace_settings.name='Non-Color'; ms={}
    for o in obs:
        for s in o.material_slots:
            if s.material not in ms: ms[s.material]=1
    for m in ms:
        m.use_nodes=True; nt=m.node_tree; nt.nodes.clear(); out=nt.nodes.new('ShaderNodeOutputMaterial'); em=nt.nodes.new('ShaderNodeEmission'); build(nt,em); nt.links.new(em.outputs[0],out.inputs[0]); t=nt.nodes.new('ShaderNodeTexImage'); t.image=img; nt.nodes.active=t
    sc.cycles.samples=samples
    for o in obs:
        bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active=o; bpy.ops.object.bake(type='EMIT')
    img.filepath_raw=OUT+name+'.png'; img.file_format='PNG'; img.save(); print('PREP bake',name,'%ds'%(time.time()-T0),flush=True)
def ao(nt,em):
    a=nt.nodes.new('ShaderNodeAmbientOcclusion'); a.inputs['Distance'].default_value=4.0; a.samples=8; nt.links.new(a.outputs['AO'],em.inputs[0])
def edge(nt,em):
    b=nt.nodes.new('ShaderNodeBevel'); b.samples=8; b.inputs['Radius'].default_value=.18; g=nt.nodes.new('ShaderNodeNewGeometry'); d=nt.nodes.new('ShaderNodeVectorMath'); d.operation='DOT_PRODUCT'; nt.links.new(b.outputs[0],d.inputs[0]); nt.links.new(g.outputs['Normal'],d.inputs[1]); r=nt.nodes.new('ShaderNodeMapRange'); r.inputs[1].default_value=1.0; r.inputs[2].default_value=.75; nt.links.new(d.outputs['Value'],r.inputs[0]); nt.links.new(r.outputs[0],em.inputs[0])
bake('ao',ao,12); bake('edge',edge,8); print('PREP DONE',A,'%ds'%(time.time()-T0))
