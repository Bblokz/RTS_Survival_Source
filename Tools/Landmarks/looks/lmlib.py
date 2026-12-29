"""Shared painter for the landmark looks. Everything works on flat arrays: one row per covered texel of the unique texture layout.

    g = Geo('gate', size=2048)          # 2048 while designing, 4096 for the final maps
    g.pos (M,3) metres, z up   g.nor (M,3) unit normal   g.slot (M,) index in g.info['slots']   g.piece (M,)
    g.ao (M,) 0..1 (0 = deep corner, looks 4 m far)      g.edge (M,) 0..1 worn edge / corner line (use AO to tell inside corners)
    g.vcol (M,4) vertex colours 0..1    g.up = nor.z    g.wall = 1-|nor.z|
    c, h = g.tile('brick_red', 4.0)     # colour (M,3) sRGB 0..1 and height (M,) about -1..1, projected in world space, 4.0 = metres per repeat
    n = g.noise(3.0, seed=1, octaves=4) # smooth 0..1 noise with blobs of about 3 m
    g.save('A', col, height_m, rough, metal=0, ao=None)   # writes work/<asset>/out/A_BC.png, A_N.png (DirectX), A_RAOM.png
"""
import json, os, numpy as np, cv2
from scipy import ndimage as nd
ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/'; _T={}
def smooth(a,b,x): t=np.clip((x-a)/(b-a+1e-9),0,1); return t*t*(3-2*t)
def mix(a,b,t):
    t=np.asarray(t,np.float32); t=t[:,None] if np.ndim(a)==2 or np.ndim(b)==2 else t
    return a*(1-t)+b*t
def rgb(r,g,b): return np.array([[r,g,b]],np.float32)/255
def luma(c): return c@np.array([.299,.587,.114],np.float32)
def grade(c,tint=(1,1,1),sat=1.0,gain=1.0,contrast=1.0):
    """Recolour a tile: saturation, contrast round its own mean, gain, tint."""
    l=luma(c)[:,None]; c=l+(c-l)*sat; m=c.mean(0); return np.clip(((c-m)*contrast+m)*gain*np.array(tint,np.float32),0,1)
def recolor(c,target,keep=1.0):
    """Keep the tile's light/dark pattern, give it the colour target (an rgb(...))."""
    l=luma(c); return np.clip(target*(1+(l/ max(l.mean(),1e-3)-1)*keep)[:,None],0,1)
def hblend(h_low,h_top,mask,sharp=.25):
    """Height-aware mask: the top layer (0..1 mask) breaks up along the relief instead of fading."""
    return smooth(-sharp,sharp,(mask*2-1)*1.3+(h_top-h_low)*.5)
class Geo:
    def __init__(s,asset,size=2048):
        s.asset=asset; s.size=size; d=ROOT+'work/'+asset+'/geo/'; s.info=json.load(open(d+'info.json')); k=4096//size; f=lambda n:np.load(d+n+'.npy',mmap_mode='r')[k//2::k,k//2::k]
        sl=np.array(f('slot')); s.mask=sl!=255; s.slot=sl[s.mask]; s.piece=np.array(f('piece'))[s.mask]; s.pos=np.array(f('pos'))[s.mask]; s.nor=np.array(f('nor'))[s.mask].astype(np.float32)/127; s.nor/=np.maximum(np.linalg.norm(s.nor,axis=1,keepdims=True),1e-3); s.vcol=np.array(f('vcol'))[s.mask].astype(np.float32)/255
        r=lambda n:cv2.resize(cv2.imread(d+n+'.png',0),(size,size),interpolation=cv2.INTER_LINEAR)[s.mask].astype(np.float32)/255
        s.ao=r('ao'); s.edge=r('edge'); s.up=s.nor[:,2]; s.wall=1-np.abs(s.up); s.zmin=float(s.pos[:,2].min()); s.zmax=float(s.pos[:,2].max())
        P=np.zeros((size,size,3),np.float32); P[s.mask]=s.pos; g=np.linalg.norm(np.roll(P,-1,1)-P,axis=2); ok=s.mask&np.roll(s.mask,-1,1)&(g<.6); g[~ok]=0; w=cv2.blur(ok.astype(np.float32),(9,9)); m=cv2.blur(g,(9,9))/np.maximum(w,1e-3); m[w<1e-3]=1/s.info['px_per_m']*k; s._mpt=np.clip(m,.005,.5)
    def is_slot(s,*names): return np.isin(s.slot,[i for i,n in enumerate(s.info['slots']) if any(q.lower() in n.lower() for q in names)])
    def is_piece(s,*names): return np.isin(s.piece,[i for i,n in enumerate(s.info['pieces']) if any(q.lower() in n.lower() for q in names)])
    def field(s,v,fill=0.0): a=np.full((s.size,s.size),fill,np.float32); a[s.mask]=v; return a
    def noise(s,scale,seed=0,octaves=4,rough=.5,stretch=(1,1,1)):
        """stretch=(1,1,6) gives long vertical streaks."""
        out=np.zeros(len(s.pos),np.float32); amp=1; tot=0
        for o in range(octaves):
            L=np.random.default_rng(seed*31+o).random((32,32,32),dtype=np.float32); q=(s.pos/np.array(stretch,np.float32)*(2**o/scale)+seed*7.3+o*3.1).T%32; out+=amp*nd.map_coordinates(L,q,order=1,mode='grid-wrap'); tot+=amp; amp*=rough
        out/=tot; return np.clip((out-.5)*1.9+.5,0,1)
    def _lod(s,name,tx):
        if name not in _T: _T[name]=(cv2.imread(ROOT+'tiles2k/'+name+'_c.png')[...,::-1].astype(np.float32)/255,cv2.imread(ROOT+'tiles2k/'+name+'_h.png',-1).astype(np.float32)/65535*2-1)
        lod=float(np.median(s._mpt))/tx
        if lod<=1.5: return _T[name]
        key=(name,round(lod,1))
        if key not in _T:
            g=lambda A:np.dstack([nd.gaussian_filter(A[...,i],lod*.42,mode='wrap') for i in range(A.shape[2])]) if A.ndim==3 else nd.gaussian_filter(A,lod*.42,mode='wrap')
            _T[key]=tuple(g(A).astype(np.float32) for A in _T[name])
        return _T[key]
    def cylinder(s,cx,cy,radius):
        """(u,v) in metres round a vertical column at cx,cy: g.tile(name,m,plane=g.cylinder(...)). Pick m so that 2*pi*radius/m is a whole number (no seam)."""
        return np.arctan2(s.pos[:,1]-cy,s.pos[:,0]-cx)*radius,s.pos[:,2]
    def tile(s,name,metres,offset=(0,0),turn=False,plane=None):
        """World projection with soft blending between the three directions: walls run along the wall with z up, floors from above. 
        metres = width of one repeat. plane=(u,v) overrides it with your own coordinates in metres. turn swaps u and v."""
        C0=s._lod(name,1e9)[1]; h0,w0=C0.shape; tx=metres/w0; C,H=s._lod(name,tx); h,w=H.shape
        def samp(u,v):
            if turn: u,v=v,u
            q=np.stack([((-(v+offset[1]))/tx)%h,((u+offset[0])/tx)%w]); f=lambda A:nd.map_coordinates(A,q,order=1,mode='grid-wrap').astype(np.float32)
            return np.stack([f(C[...,i]) for i in range(3)],1),f(H)
        if plane is not None: return samp(*plane)
        x,y,z=s.pos.T; a=np.abs(s.nor); out=np.zeros((len(x),3),np.float32); hh=np.zeros(len(x),np.float32); W=np.stack([a[:,0],a[:,1],a[:,2]*1.05],1)**12; W/=W.sum(1,keepdims=True); W[W<.03]=0; W/=W.sum(1,keepdims=True)
        for i,(u,v) in enumerate(((y,z),(x,z),(x,y))):
            m=W[:,i]>0
            if not m.any(): continue
            uu,vv=u[m],v[m]; q=np.stack([((-((uu if turn else vv)+offset[1]))/tx)%h,(((vv if turn else uu)+offset[0])/tx)%w]); f=lambda A:nd.map_coordinates(A,q,order=1,mode='grid-wrap').astype(np.float32)
            out[m]+=np.stack([f(C[...,k]) for k in range(3)],1)*W[m,i][:,None]; hh[m]+=f(H)*W[m,i]
        return out,hh
    def save(s,var,col,height,rough,metal=0.0,ao=None,max_slope=1.0,name=None):
        """height in metres (brick joints about .008, broken plaster edge .02, stone blocks .02). ao default = baked AO."""
        o=ROOT+'work/'+s.asset+'/out/'; os.makedirs(o,exist_ok=True); n=len(s.pos); full=lambda v:np.broadcast_to(np.asarray(v,np.float32),(n,)) if np.ndim(v)<2 else v
        H=s.field(full(height)); idx=nd.distance_transform_edt(~s.mask,return_distances=False,return_indices=True); fill=lambda A:A[idx[0],idx[1]]; H=fill(H); m=s.mask; t=s._mpt
        def der(ax):
            a=np.roll(H,-1,ax)-H; b=H-np.roll(H,1,ax); A=m&np.roll(m,-1,ax); B=m&np.roll(m,1,ax); lim=lambda d:np.clip(d,-.3,.3); return (np.where(A,lim(a),0)+np.where(B,lim(b),0))/np.maximum(A.astype(np.float32)+B,1)/t
        dx,dy=der(1),der(0); L=np.hypot(dx,dy); k=np.where(L>1e-6,max_slope*np.tanh(L/max_slope)/np.maximum(L,1e-6),1); N=np.dstack([-dx*k,-dy*k,np.ones_like(dx)]); N/=np.linalg.norm(N,axis=2,keepdims=True)
        w=lambda f,a:cv2.imwrite(o+var+f,np.clip(a[...,::-1]*255+.5,0,255).astype(np.uint8),[cv2.IMWRITE_PNG_COMPRESSION,3])
        C=np.zeros((s.size,s.size,3),np.float32); C[m]=np.clip(col,0,1); w('_BC.png',fill(C)); w('_N.png',fill(N)*.5+.5)
        R=np.dstack([s.field(full(rough)),s.field(s.ao if ao is None else full(ao)),s.field(full(metal))]); w('_RAOM.png',fill(R)); json.dump(dict(variant=var,name=name or var,size=s.size),open(o+var+'.json','w'))
        c=np.clip(col,0,1); print('%s %s: mean colour %s, light/dark 5-95%% %.2f-%.2f, rough %.2f-%.2f'%(s.asset,var,(c.mean(0)*255).astype(int).tolist(),*np.percentile(luma(c),[5,95]),*np.percentile(full(rough),[5,95])))
