"""Reads the dumped gun meshes (Unreal cm; strongest bone per vertex) and splits them into connected pieces."""
import numpy as np, os, sys
DIRS=("D:/UE5Projects/RTS_Survival/Saved/T34RankCamo/tw/meshes/","D:/UE5Projects/RTS_Survival/Saved/SovietGunTeamColor/meshes/")
def mesh_file(n,ext): return next(d+n+ext for d in DIRS if os.path.exists(d+n+".obj"))
def read(n):
    v=[];f=[]
    for l in open(mesh_file(n,".obj")):
        if l.startswith("v "): v.append([float(x) for x in l.split()[1:4]])
        elif l.startswith("f "): f.append([int(p.split('/')[0])-1 for p in l.split()[1:4]])
    b=np.loadtxt(mesh_file(n,".bone"),dtype=int) if os.path.exists(mesh_file(n,".bone")) else np.zeros(len(v),int)
    return np.array(v),np.array(f),b
def comps(v,f):
    """connected pieces (welded by position) per face"""
    _,inv=np.unique(np.round(v,1),axis=0,return_inverse=True); inv=inv.ravel()
    p=np.arange(inv.max()+1)
    def find(a):
        while p[a]!=a: p[a]=p[p[a]]; a=p[a]
        return a
    for a,b,c in inv[f]:
        a,b,c=find(a),find(b),find(c); p[b]=a; p[find(c)]=a
    r=np.array([find(x) for x in inv[f[:,0]]]); _,c=np.unique(r,return_inverse=True); return c.ravel()
if __name__=="__main__":
    for n in sys.argv[2:]:
        v,f,b=read(n); c=comps(v,f); tri=v[f]; cr=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]); ar=np.linalg.norm(cr,axis=1)/2
        print("##",n,c.max()+1)
        A=np.bincount(c,ar)
        for k in np.argsort(-A)[:int(sys.argv[1])]:
            m=c==k; q=tri[m].reshape(-1,3); nn=np.abs(cr[m]).sum(0); nn=nn/nn.sum()
            print(k,"bone",np.bincount(b[f[m,0]]).argmax(),"n",m.sum(),"A%.0f"%A[k],q.min(0).round().astype(int),q.max(0).round().astype(int),"nrm",nn.round(2))
