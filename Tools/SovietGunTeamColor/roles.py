"""Role table: which connected piece of each gun is what. The design rules (design.osl) only see the role and the
normalised coordinates, never the gun. Units: Unreal cm, x forward, y right, z up (reference pose)."""
import numpy as np
from parts import read,comps
NONE,PLATE,DECK,TRAIL,JACKET,BARREL,HUB,TYRE=range(8)
def box(q,b): # face-centre box test
    b=list(b); return ((q[:,0]>=b[0])&(q[:,0]<=b[1])&(q[:,1]>=b[2])&(q[:,1]<=b[3])&(q[:,2]>=b[4])&(q[:,2]<=b[5]))
G={
 "SK_TW_Zis3":dict(plate=[56],trail_b=[8,9],jacket_b=[4],barrel_b=[5],wheel_b=[6,7],hub=.62,bolt_b=[4],bolt=[]),
 "SK_TW_53K":dict(plate=[33],trail_b=[8,9],jacket=[4],barrel_b=[5],wheel_b=[6,7],hub=.62,bolt_b=[4],bolt=[]),
 "SK_TW_BS3":dict(plate=[55],trail_b=[8,9],jacket=[60,37],barrel_b=[5],wheel_b=[6,7],hub=.55,bolt_b=[4],bolt=[]),
 "SK_TW_ML20":dict(plate=[733],trail_b=[5,6],jacket_b=[2],barrel_b=[3,4],wheel_b=[7,8],hub=.62,bolt_b=[2],bolt=[],flat=[39,51]),
 "SK_ML20Pit_Gun":dict(plate=[826],trail_b=[5,6],jacket_b=[2],barrel_b=[3,4],wheel_b=[7,8],hub=.62,bolt_b=[2],bolt=[],flat=[39,51]),
 "SK_TW_SovietHowitzer":dict(plate=[69],trail_b=[7,8],jacket_b=[3],barrel_b=[4],wheel_b=[5,6],hub=.68,bolt_b=[3],bolt=[]),
 "SK_Bofors_WeaponSystem":dict(plate=[121,175,111,174],deck=[29],jacket=[75],barrel_b=[2],wheel_b=[],bolt=[42,41,5,180,153,154],bolt_b=[]),
 "SK_TW_mortar120":dict(plate=[],deck_b=[3],jacket_b=[5],barrel_b=[],wheel_b=[6,7],hub=.60,bolt_b=[4],bolt=[]),
 "sk_TW_Maxim":dict(plate=[64],trail_box=(-90,-19,-30,30,-2,24),jacket=[87],barrel_b=[],wheel_c=[80,82,81,76,73,68],hub=.70,bolt_b=[],bolt=[43,66,51,6,50,49]),
 "SK_TW_B4_Howitzer":dict(plate=[],deck_box=(-600,-105,-140,140,-10,120),deck_bone=1,jacket_b=[2],barrel_b=[3,4],track=True,wheel_b=[],bolt_b=[],bolt=[459,472,473,1052,1158,1093,897,894,310,402]),
 "SM_TW_Bofors_DeployLeg":dict(plate=[],wheel_b=[],barrel_b=[],bolt_b=[],bolt=[]),
}
def attributes(name):
    """per face: role, bolt; per face corner: a (across), b (along), sizes la, lb (cm), gx (0 front of the carriage..1 rear end)"""
    v,f,bn=read(name); c=comps(v,f); d=G[name]; q=v[f]; ctr=q.mean(1); fb=bn[f[:,0]]
    role=np.zeros(len(f),int); bolt=np.zeros(len(f))
    A=np.zeros((len(f),3)); B=np.zeros((len(f),3)); LA=np.ones(len(f)); LB=np.ones(len(f))
    def sel(k):
        m=np.zeros(len(f),bool)
        if k in d: m|=np.isin(c,d[k])
        if k+"_b" in d: m|=np.isin(fb,d[k+"_b"])
        if k+"_box" in d: m|=box(ctr,d[k+"_box"])&(fb==d.get(k+"_bone",0))
        return m
    def span(m,ax): w=q[m][:,:,ax]; return w.min(),w.max()
    m=sel("jacket")
    if m.any():
        big=m&np.isin(c,[k for k in np.unique(c[m]) if (c==k).sum()>0]); x0,x1=span(big,0); role[m]=JACKET; B[m]=(q[m][:,:,0]-x0)/(x1-x0); LB[m]=x1-x0; LA[m]=15
    role[sel("barrel")]=BARREL
    m=sel("deck")
    if m.any():
        x0,x1=span(m,0); y=np.abs(q[m][:,:,1]).max(); role[m]=DECK; B[m]=(x1-q[m][:,:,0])/(x1-x0); A[m]=q[m][:,:,1]/y; LB[m]=x1-x0; LA[m]=y
    m=sel("trail")
    if m.any():
        x0,x1=span(m,0); y=np.abs(q[m][:,:,1]).max(); role[m]=TRAIL; B[m]=(x1-q[m][:,:,0])/(x1-x0); A[m]=q[m][:,:,1]/y; LB[m]=x1-x0; LA[m]=y
    m=sel("plate")
    if m.any():
        y=np.abs(q[m][:,:,1]).max(); z0,z1=span(m,2); role[m]=PLATE; A[m]=q[m][:,:,1]/y; B[m]=(q[m][:,:,2]-z0)/(z1-z0); LA[m]=y; LB[m]=z1-z0
    groups=[fb==k for k in d.get("wheel_b",[])]
    if "wheel_c" in d:
        w=np.isin(c,d["wheel_c"]); groups=[w&(ctr[:,1]>0),w&(ctr[:,1]<0)]
    for m in groups:
        x0,x1=span(m,0); z0,z1=span(m,2); R=(x1-x0)/2; r=np.hypot(q[:,:,0]-(x0+x1)/2,q[:,:,2]-(z0+z1)/2)/R
        cr=np.hypot(ctr[:,0]-(x0+x1)/2,ctr[:,2]-(z0+z1)/2)/R
        role[m]=np.where(cr[m]<d["hub"]+.25,HUB,TYRE); B[m]=r[m]/d["hub"]; LB[m]=R*d["hub"]
    if 'flat' in d: bolt[np.isin(c,d['flat'])]=2   # flat top plates of a box trail: painted in design C
    if d.get("track"): role[(fb==0)|(fb>=5)]=TYRE
    bolt[sel("bolt")&(bolt==0)]=1
    if name in ('SK_TW_B4_Howitzer','sk_TW_Maxim'): bolt[role==JACKET]=1   # cradle cover / water jacket are the recoil cover here
    nb=role!=BARREL; x0,x1=q[nb][:,:,0].min(),q[nb][:,:,0].max(); GX=(x1-q[:,:,0])/(x1-x0)
    return role,bolt,A,B,LA,LB,GX
