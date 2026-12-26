"""paris_walls.py <gen folder> [<gen folder>]   share of road edge with a wall within 15 m / a wall of 10 m or more, built share of the land and
land far from every building.  The counting is the reviewer's of round 4 (critique_r4.md), taken over unchanged."""
import json,math,collections,sys,os
import numpy as np
from scipy import ndimage
R='D:/UE5Projects/RTS_Survival/Saved/Paris/'
sys.path.insert(0,'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain')
import paris_dress_gen as pg
HT={k:v['height_cm'] for k,v in pg.HAUS_PIECES.items()}
S=100; X=np.arange(-22500,22500,S)+50; Y=np.arange(-35000,35000,S)+50
XX,YY=np.meshgrid(X,Y,indexing='ij')
from PIL import Image,ImageDraw
def poly(pts):
    im=Image.new('1',(700,450));ImageDraw.Draw(im).polygon([((y+35000)/100,(x+22500)/100) for x,y in pts],fill=1);return np.asarray(im)
def load(g):
    d=json.load(open(R+'terrain/%s/Coop_Paris_dress.json'%g)); L=json.load(open(R+'terrain/%s/Coop_Paris_layout.json'%g))
    w=np.zeros(XX.shape,bool);t=w.copy();o=w.copy()
    def st(m,x,y,hx,hy,yaw):
        c,s=math.cos(math.radians(yaw)),math.sin(math.radians(yaw));dx,dy=XX-x,YY-y
        m|=(abs(dx*c+dy*s)<=hx)&(abs(-dx*s+dy*c)<=hy)
    for e in d['ruins']:
        a=(e['x'],e['y'],*pg.KIT[e['piece']],e['yaw']); st(w,*a)
        if HT.get(e['piece'],0)>=1000: st(t,*a)
    o|=w
    for r in L['regions']:
        if r['id'] in('ecole','chaillot_w','inv_dome','inv_wall_w','inv_wall_e','arc_mass','orsay','palais','leg_1','leg_2','leg_3','leg_4') and 'polygon' in r['raw']:
            o|=poly(r['raw']['polygon'])
    return d,L,w,t,o
def at(m,q):
    i=int((q[0]+22500)//S);j=int((q[1]+35000)//S)
    return 0<=i<m.shape[0] and 0<=j<m.shape[1] and bool(m[i,j])
def front(L,w,t,reach=1500):
    F={f['id']:f['points'][0] for f in L['features']}; res={}
    for p in L['paths']:
        if p['kind']!='road':continue
        hit=[];th=[];off=[]
        for a,tt in pg.resample([tuple(q) for q in p['points']],200.):
            if abs(a[0])>22500 or abs(a[1])>35000: continue
            pad=min([math.hypot(a[0]-F[k][0],a[1]-F[k][1]) for k in('hq_1','hq_2','hq_soviet')])<5200 or min([math.hypot(a[0]-F[k][0],a[1]-F[k][1]) for k in('crown_arc','crown_invalides')])<3800
            for s in(-1,1):
                n=np.array([-tt[1],tt[0]])*s
                k=[a+n*o for o in range(int(p['width']/2),int(p['width']/2)+reach,100)]
                hit.append(any(at(w,q) for q in k));th.append(any(at(t,q) for q in k));off.append(not pad)
        off=np.array(off);hit=np.array(hit);th=np.array(th)
        res[p['id']]=(len(p['points']),p['width'],len(hit)*2,hit.mean(),th.mean(),hit[off].mean() if off.any() else -1,th[off].mean() if off.any() else -1)
    return res
if __name__ == '__main__':
    import paris_terrain_gen as tg
    names, res = sys.argv[1:], {}
    for g in names:
        d, L, w, t, o = load(g); res[g] = front(L, w, t)
        land = tg.dist_seg_field(XX, YY, L['river']) > 3700
        dw = ndimage.distance_transform_edt(~o) * S
        print(g, 'ruins', len(d['ruins']), 'built share %.1f%%' % (100 * w[land].mean()), 'land >15 m from a building %.0f%%' % (100 * (dw[land] > 1500).mean()), dict(collections.Counter(e['kind'] for e in d['ruins'])))
    print('road, for each folder: all / 10 m+ | without squares and bases')
    for k in res[names[-1]]:
        print('%-10s' % k, '   '.join('%3.0f/%-3.0f | %3.0f/%-3.0f' % tuple(100 * v for v in res[g][k][3:7]) for g in names))
