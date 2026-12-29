"""Reichstag atlas. Run from LandmarkLooks: python work/reichstag/paint_reichstag.py 4096 ABC"""
import os,sys,time,copy
os.environ['OMP_NUM_THREADS']=os.environ['OPENBLAS_NUM_THREADS']=os.environ['MKL_NUM_THREADS']='4'
sys.path.insert(0,os.path.abspath(os.path.join(os.path.dirname(__file__),'../../lib')))
from lmlib import *
cv2.setNumThreads(4)
S=smooth
def sat(a): return np.clip(a,0,1)
names=['Imperial Sandstone','Brick Redoubt','Zinc and Lime']
# facing, upper storey, plinth, cornice, corner, weathered inner lime, brick, cut stone, deck, roof, iron oxide, rubble
pal=[
[(158,135,102),(132,110,85),(81,73,65),(183,163,127),(142,121,94),(134,124,101),(123,74,54),(184,163,130),(100,87,72),(68,116,100),(102,71,52),(136,115,91)],
[(129,76,57),(104,62,47),(65,60,56),(151,137,112),(114,105,92),(96,87,75),(136,76,56),(156,145,124),(79,72,65),(116,69,46),(134,75,48),(117,83,65)],
[(166,166,151),(137,145,142),(62,73,73),(111,114,106),(79,89,89),(158,153,132),(91,70,62),(182,180,161),(90,96,98),(98,113,127),(81,61,51),(146,139,123)]]
tiles={}
def photo(name,scale,u,v,off=0):
    # Pre-filter both source channels to atlas density before world projection.
    key=(name,scale)
    if key not in tiles:
        f=ROOT+'tiles2k/'+name
        c=cv2.imread(f+'_c.png')[:,:,::-1]; h=cv2.imread(f+'_h.png',-1)
        w=round(scale*17.2); d=(w,round(w*h.shape[0]/h.shape[1]))
        c=cv2.resize(c,d,interpolation=cv2.INTER_AREA).astype('f')/255
        h=cv2.resize(h,d,interpolation=cv2.INTER_AREA).astype('f')/32768-1
        tiles[key]=np.dstack((c/c.mean((0,1)),(h-h.mean())/max(.18,h.std()*2)))
    t=tiles[key]; k=t.shape[1]/scale
    a=np.empty((len(u),4),'f')
    for i in range(0,len(u),30000):
        sl=slice(i,i+30000)
        a[sl]=cv2.remap(t,(u[sl]+off)*k,-v[sl]*k,cv2.INTER_LINEAR,borderMode=cv2.BORDER_WRAP).reshape(-1,4)
    return a[:,:3],a[:,3]

def hash1(i,j,seed):
    k=i.astype('uint32')*374761393+j.astype('uint32')*668265263+seed*179
    k=(k^(k>>13))*1274126177
    return ((k^(k>>16))&65535).astype('f')/65535-.5

def paint(g,j,vs):
    x,y,z=g.pos.T; nx,ny,nz=g.nor.T; ax,ay=abs(x),abs(y)
    wall=j>=10; tower=7<=j<=9; port=j==2; dome=j<=1; heap=3<=j<=6
    frame=g.slot==1; rubble=g.slot==2
    zero=z*0; no=z<-100
    up=S(.35,.91,nz); flat=abs(nz)>.68
    u=np.where((abs(ny)>abs(nx))|flat,x,y); v=np.where(flat,y,z)
    q=np.maximum(ax,ay); r=np.minimum(ax,ay)
    shaft=no; corner=no; inner=no; rim=no; reveal=no; broken=no; deck=no; roof=no
    bay=zero+9; soot=zero; top=zero; run=zero; band=no; cap=no
    if wall:
        # Match both edges of the 4m modules, including their dirt fields.
        w=S(0,.62,np.minimum(x,4-x))
        g.pos=g.pos.copy()
        g.pos[:,1]+=(j-14)*3.3*w
    elif tower or heap:
        g.pos=g.pos.copy()
        g.pos[:,0]+=j*13.4
    def noise(m,seed,oct=2,stretch=(1,1,1)):
        a=g.noise(m,seed,oct,stretch=stretch)
        if wall:
            save=g.pos[:,0].copy()
            g.pos[:,0]-=4
            a=mix(a,g.noise(m,seed,oct,stretch=stretch),S(3.1,4,x))
            g.pos[:,0]=save
        return a
    broad=noise(8,3,3); patch=noise(2.4,11,3); chip=noise(.52,9); drip=noise(.43,17,2,(1,1,8))
    rain=S(.47,.91,drip)
    if tower or wall:
        along=np.where(ay>ax,x,y) if tower else x-2
        bay=np.minimum(abs(along),abs(abs(along)-4.2)) if tower else abs(along)
        depth=q-8.2 if tower else -y-.7
        corner=(r>6.49) if tower else no
        if tower:
            # Wrap the turret masonry. Circumference of 10m gives five full base blocks.
            drum=corner&(np.hypot(ax-8.2,ay-8.2)>1.41)&~flat
            u=np.where(drum,np.arctan2(ay-8.2,ax-8.2)*(10/(2*np.pi)),u)
        inner=(depth<-1.34)&~corner
        reveal=(depth<-.045)&~inner&~corner&(bay<1.09)
        sill=((z>=3.33)&(z<=3.63))|((z>=9.33)&(z<=9.63))
        lintel=((z>7.16)&(z<7.84))|((z>13.36)&(z<14.04))
        rim=((depth>.10)|((sill|lintel)&(bay<1.49)))&~corner&~inner
        band=((z>2.91)&(z<3.25))|((z>7.97)&(z<8.53))|((z>14.96)&(z<16.03))
        # Measure the actual fractured silhouette, excluding sills and the tower finials.
        side=(np.where(ay>ax,2+(y>0).astype(int),(x>0).astype(int)) if tower else 0)
        idx=((along+12)*4).astype(int)+side*112
        crest=np.zeros(448,'f')
        ok=~corner&~frame&~rubble
        np.maximum.at(crest,idx[ok],z[ok])
        crest=nd.maximum_filter1d(crest,3)
        dist=np.maximum(0,crest[idx]-z)
        top=S(2.9,.05,dist+1.4*(patch-.5)+.6*(drip-.5))*(~corner)
        broken=(~corner)&(((dist<.36)&(nz>.15))|((depth<-.08)&(depth>-1.32)&~reveal&~band))
        if wall:
            broken|=((x<.02)|(x>3.98))&(depth<-.05)&(depth>-1.34)
        else:
            deck=(q<6.84)&(flat|frame)
            broken&=~deck
            cap=corner&((z> [17,24.46,32.45][j-7])|(abs(z-15.5)<.51))
        for a in (7.2,13.4):
            t=z-a
            soot=np.maximum(soot,S(-.36,.18,t)*S(3.4,.15,t+1.65*(patch-.5)+.68*(drip-.5))*S(1.48,.54,bay+.4*(chip-.5)))
        soot*=~corner
        run=np.maximum.reduce([S(0,3.8,z-a+3.8)*(z<a) for a in (3.62,8.52,9.61,14,16,29.4)])
    elif port:
        shaft=(z>3.59)&(z<15.23)&~flat
        cx=np.where(ax<7.4,5.,np.where(ax<11.9,9.8,14.))*np.sign(x)
        angle=np.arctan2(y+5.9,x-cx)
        u=np.where(shaft,angle*(4/(2*np.pi)),u).astype('f')
        deck=(z<3.12)&flat
        rim=((z>=3)&(z<16.31))|((z>17.55)&(z<18.45))|((y<-6.8)&(z>18.35))
        roof=(z>18.48)&(nz>.52)
        broken=(z>18.43)&(x>0)&(z+.35*x>22.95)&~roof
        soot=S(8,16,z)*S(9,2,ax)*(z<18.4)
        top=S(18,23,z)*S(-5,9,x)
        run=S(9,15.2,z)+S(0,3,z)*(z<3)
    elif dome:
        rim=((z>16.95)|(z<1.23))&~frame
        roof=((z>17.96)&(nz>.6))|((abs(z-27.45)<.23)|(abs(z-33.7)<.21)|(z>34.36))&frame
        top=S(12,18,z); run=S(11,17,z)
    # Course spacing is independent of tint and of piece. Staggered perpends close every 4m.
    def courses(width,height,seed,bevel):
        yy=(v+.018*(chip-.5))/height
        row=np.floor(yy)
        xx=(u+.022*(chip-.5))/width+.5*(row%2)
        d=np.minimum(abs(xx-np.rint(xx))*width,abs(yy-np.rint(yy))*height)
        joint=S(bevel,.002,d)
        tone=hash1(np.floor(xx)%(round(4/width) if wall else 137),row,seed)
        return joint,tone
    joint,stone=courses(1.33333333,.60,3,.079)
    rust,block=courses(2,.75,17,.115)
    mort,brick=courses(.8,.36,9,.066)
    roughtex,rel=photo('plaster_grey',8 if not wall else 4,u,v)
    fleck=luma(roughtex)-1
    # Mineral and tool marks at different scales, independent of the mortar grid.
    surface,grain=photo('granite',4 if wall else 6,u,v)
    mineral=np.clip(luma(surface)-1,-.28,.25)
    fired,bh=photo('brick_red',16 if not wall else 4,u,v)
    kilntone=np.clip(luma(fired)-1,-.28,.25)
    if wall: kilntone*=.32
    if rubble.any() or broken.any():
        chips,dh=photo('rubble_stone',11,u,v)
        red,dr=photo('rubble_brick',8,u,v,2.1)
    if (frame|roof).any():
        sheet,sh=photo('copper_green',7,u,v)
        steel,fh=photo('rust_steel',5,u,v)
    exposed=S(.12,.74,g.ao)*g.edge
    low=S(2.25,.04,z+.85*(patch-.5)+.5*(drip-.5))
    for vi in vs:
        i='ABC'.index(vi); P=np.array(pal[i],'f')
        col=np.zeros((len(z),3),'f'); H=zero.copy(); R=zero.copy(); M=zero.copy(); occ=zero.copy()
        def put(mask,tint,val,h,rough,groove=0,metal=0):
            if not np.any(mask): return
            def take(a): return a[mask] if np.ndim(a) else a
            b=take(val)
            col[mask]=(P[tint] if isinstance(tint,int) else tint)*(b[:,None] if np.ndim(b)==1 else b)
            H[mask]=take(h); R[mask]=take(rough); M[mask]=take(metal); occ[mask]=take(groove)
        plain=1+.64*fleck+.13*(patch-.5)
        def ash(m,t,base=.022):
            put(m,t,plain+.24*stone-.31*joint,base+.009*rel+.008*stone-.025*joint,.77-.11*stone,.22*joint)
        def granite(m,t):
            put(m,t,plain+.32*block-.39*rust+mineral,.032+.012*grain+.008*rel+.016*block-.043*rust,.66+.14*rust+.085*mineral,.29*rust)
        def brickwork(m,t):
            put(m,t,plain+.54*brick+.35*mort+.76*kilntone,-.009+.006*rel+.011*bh+.014*brick-.022*mort,.84+.1*mort-.08*brick,.13*mort)
        field=~(frame|rubble)
        upper=(z>8.5)&(z<15.96)
        if i==0:
            ash(field,0); ash(upper,1)
        elif i==1:
            brickwork(field,0); brickwork(upper,1)
        else:
            put(field,0,1+fleck*1.25,.024+rel*.011,.9)
            ash(upper,1)
        ash(inner,5)
        if tower or wall:
            # Remnants of interior render, lost first at crests and damp returns.
            put(inner,5,1+fleck,.022+rel*.01,.92)
            granite(corner,4)
            ash(rim|reveal,3)
            ash(band,3)
            granite(z<2.96,2)
            ash(cap,7)
            if tower:
                ash((z>16)&~corner&~inner,1)
                if i==1: brickwork((z>16)&~corner&~inner,0)
                if i==2: granite((z>16)&~corner&~inner,4)
                # Recessed, blocked bays over the existing window axes.
                attic=(z>16.04)&~corner&~inner&~deck
                arch=np.maximum(bay-1.11,np.maximum(17.22-z,np.hypot(bay,np.maximum(0,z-21.1))-1.11))
                surround=attic&(arch<.39)
                infill=attic&(arch<0)
                ash(surround|((abs(z-16.94)<.24)&attic)|((abs(z-25.93)<.45)&attic),3)
                brickwork(infill,6)
                if i==1:
                    put(infill,5,.9+fleck-.26*joint,.001+.014*rel-.014*joint,.9,.13*joint)
                recess=S(.21,0,abs(arch))*surround
                col*=(1-.39*recess-.18*infill)[:,None]
                H-=.022*recess
                occ+=.26*recess
                granite(corner&((z<3.22)|(abs(z-8.28)<.32)|(abs(z-25.85)<.51)),2)
        if port:
            granite(z<3.01,2)
            ash(rim,7)
            ring=S(.085,.005,abs((z-3.6+.725)%1.45-.725))
            flute=(.5+.5*np.cos(angle*16))**2
            put(shaft,7,plain-.17*ring-.097*flute,.032+.006*rel-.019*ring-.022*flute,.66,.17*ring+.06*flute)
            ash((z>16.28)&(z<17.57),4)
            # Spalled impacts on the freestone columns and pediment.
            hit=zero.copy()
            for px,pz,rad in [(-14.2,6,.45),(-13.8,6.6,.19),(-9.5,11,.27),(-4.9,8,.35),(5,5,.22),(4.8,5.6,.16),(10.1,13,.4),(13.7,7,.35),(-4,19.5,.57),(-3.2,20,.25),(3.8,21,.66),(5,20.5,.24)]:
                hit=np.maximum(hit,S(rad+.09,rad-.06,np.hypot(x-px,z-pz)+.45*(chip-.5)+.19*rel)*(y<-5.94))
            H-=.045*hit
            col*=(1-.43*hit+.41*4*hit*(1-hit))[:,None]
            occ+=.22*hit
        if dome:
            granite(z<16.98,4); ash(rim,3)
        if deck.any():
            put(deck,8,plain+.28*stone-.36*joint,.008+.01*rel-.02*joint,.73,.22*joint)
        # Exposed core and repair margins. Tie larger losses to actual damage.
        loss=.26*(broad-.5)+.33*(patch-.5)+.20*(chip-.5)+.065*rain+.09*joint
        loss+=top*.34+low*.12+inner*.19+(.055 if i==2 else 0)
        if tower: loss+=.15*S(-5,8,x)*S(7,18,z)+.11*(j==7)
        if wall: loss+=(.09 if j%2 else -.045)+(.14 if j<12 else 0)
        if port: loss+=.16*S(-4,12,x)+.09*(z>18)
        if i==2: loss+=.14*S(.47,.88,drip)*S(3,10,z)
        loss-=.19*(rim|corner|band|shaft)
        allowed=field&~deck&~roof&~broken
        edge=hblend(rel*.13,-mort*.16,.5+(loss-.395)*2,.135)
        missing=allowed&(edge>.5)
        brickwork(missing|broken,6)
        # Rough cement skim left between finish and core; separate exposed return on each option.
        repair=allowed&~missing&(loss>.27)&~shaft&~rim&~cap
        if i==1:
            repair|=allowed&~corner&(loss>.18)&(z>3)&(z<7.6)&(broad>.55)&~rim
        if i==0: repair&=(z>3.1)
        put(repair,[(112,106,94),(122,116,100),(102,107,103)][i],1+1.36*fleck+.45*mineral,.006+.012*rel,.92,.07)
        if tower:
            smoke=S(-6,6,(x if i!=1 else -y))*S(5,19,z)*(1 if j!=7 else .7)
            stain=corner*(.24*rain+.38*smoke+.27*S(.41,.89,patch)*S(9,24,z))
            col=mix(col,np.array([[45,43,39]],'f'),sat(stain))
            R+=.075*smoke
            if j==8: col*=1-.15*S(-7,6,-y)[:,None]
        if port:
            washed=S(3,5,z)*S(7,4,z)*shaft
            col=mix(col,np.array([[95,84,66]],'f'),washed*(.35+.48*drip))
            if i==1:
                col*=1-.44*(S(-5,12,x)*S(3.2,13,z)*(.6+patch*.65)*shaft)[:,None]
        if (rubble|broken).any():
            brickpile=hblend(dh,dr,.5+1.42*(patch-.5)+.83*(broad-.5)+[.23*(drip-.6),.12+.32*(chip-.5),-.18+.32*(drip-.5)][i],.17)
            blend=mix(chips,red,brickpile)
            crushed=np.clip(blend,.31,1.74)*mix(np.array([[1.1,1.1,1.08]],'f'),np.array([[.91,.64,.54]],'f'),brickpile)
            crushed*=(.59+.47*broad+.19*patch)[:,None]
            if i==2: crushed*=np.array([.78,.8,.82],'f')
            if i==1:
                crushed*=np.array([.98,1.08,1.15],'f')
                crushed*=1+.22*(1-brickpile[:,None])
            if i==0: crushed*=1-.14*brickpile[:,None]
            put(rubble,11,crushed,.045*mix(dh,dr,brickpile),.94,.23*sat(-mix(dh,dr,brickpile)))
            put(broken&(chip+.4*patch>.70),11,chips,.025*dh-.014,.93,.12*sat(-dh))
            if heap: ash(~rubble,7)
        if (frame|roof).any():
            oxide=hblend(fh,sh,.45+1.5*(patch-.5)+.6*(broad-.5),.16)
            bare=frame&~roof&(oxide<.5)
            put(frame,10,np.clip(steel,.6,1.5),fh*.009,.79)
            put(bare,(66,68,66),plain,.009+fh*.006,.41,0,.92)
            patina=roof|((i==0)&frame&(broad>.69)&(z>18))
            # Standing seams run down the pitched faces. Exposed decking where sheets are gone.
            lane=np.floor(v/.89)
            course=u/2.6+(lane%2)*.5
            plate=hash1(lane,np.floor(course),34)
            seam=S(.116,.018,abs(v/.89-np.rint(v/.89))*.89)
            seam2=S(.11,.014,abs(course-np.rint(course))*2.6)
            fold=np.maximum(seam,.67*seam2)
            metalcolor=[(63,89,79),(76,69,63),(78,88,94)][i]
            scale=.91+.39*plate-.37*fold+.33*(patch-.5)
            put(patina,metalcolor,(.69+.31*sheet)*scale[:,None],.021+.007*sh+.036*fold,.59+.08*plate,.23*fold)
            if i==1:
                corrosion=hblend(sh*.4,fh*.6,.31+.29*fold+.33*plate+.61*(broad-.4)+.48*(patch-.5),.12)
                put(roof&(corrosion>.5),(107,72,54),np.clip(steel,.71,1.18)*scale[:,None],.018+.032*fold+.009*fh,.77)
            if i==2:
                put(roof&(u<-.8)&(plate<.17),(91,102,107),scale+.08*sh,.021+.032*fold+.003*sh,.52,.2*fold)
            if port:
                torn=.94*hash1(lane,lane,27)+.14*(chip-.5)
                strip=roof&((plate+.18*(chip-.5)>.44)|(x>10+1.7*torn)|((i==1)&(x>3+2*torn)&(y<-2.8))|((i==2)&(x<-10+3.1*torn)&(y>-4)))
                rimstain=S(.75,.06,np.minimum(abs(y+6.6),abs(y+.3)))*(.4+.6*drip)
                col*=1-.29*(roof*rimstain)[:,None]
                plank=S(.077,.006,abs(x/.32-np.rint(x/.32))*.32)
                put(strip,(76,60,46),plain-.4*plank,-.019+.013*rel-.018*plank,.88,.25*plank)
            if dome:
                streak=rain*S(11,17,z)*(~frame)
                col=mix(col,np.array([[99,54,30]],'f'),streak*.64)
            if i==1: col[frame]*=np.array([.76,.81,.9],'f')
        lip=(1-abs(edge*2-1))*allowed
        H-=.011*lip; occ+=.2*lip
        col*= (1-.32*lip+.18*exposed+.23*(broad-.5)+.10*(chip-.5))[:,None]
        # Combustion, mineral runoff, damp, edge wear, deposits. No directional lighting.
        burn=sat(soot*.88+top*(.43+.44*patch)+.29*rain*run)
        if i==1: burn=sat(burn*1.11+.13*broad)
        if tower: burn=sat(burn+.25*(j==8)*S(4,17,z)+smoke*(.46 if i==1 else .27))
        if wall:
            burn=sat(burn+.24*(j in [11,15,19])*(.25+.75*patch)*S(3,8,z))
        if port: burn=sat(burn+.26*rain*S(18,21,z)*(~roof))
        if dome: burn=sat(burn+.25*rain*S(9,17,z))
        if wall and i==2: burn*=.90
        col=mix(col,np.array([[44,40,37]],'f'),burn*(.75 if i!=1 else .82)*(~frame))
        wet=low*sat(.28+.7*patch+.32*(1-g.ao))
        col=mix(col,np.array([[53,56,39]],'f'),wet*.66*(~frame))
        dust=up*sat(.1+.5*patch+.14*exposed)*(~frame)*(~roof)*(1-.62*rubble)
        col=mix(col,np.array([[171,157,132]],'f'),dust*.68)
        col*=((.85+.15*g.ao)*(1-.13*rain*run))[:,None]
        R=np.clip(R+.08*burn-.24*wet+.08*dust+.09*(chip-.5),.26,.98)
        ao=g.ao
        if port:
            # The coplanar top step has an occluded bake even in the middle of the landing.
            dcol=np.hypot(x-cx,y+5.9)
            ao=np.maximum(ao,((abs(z-3)<.03)&(nz>.9))*(.36+.56*S(1,2.1,dcol)))
        yield vi,(np.clip(col/255,.085,.79),H,R,M,ao*(1-sat(occ)))
def main(size,vs):
    start=time.time()
    g=Geo('reichstag',size)
    maps={k:[np.empty((len(g.pos),3),'f')]+[np.empty(len(g.pos),'f') for _ in range(4)] for k in vs}
    print(len(g.pos),'samples',flush=True)
    for j,n in enumerate(g.info['pieces']):
        m=g.piece==j
        sub=copy.copy(g)
        for key in ('pos','nor','slot','ao','edge'):
            setattr(sub,key,getattr(g,key)[m])
        for k,arrays in paint(sub,j,vs):
            for dst,a in zip(maps[k],arrays): dst[m]=a
        print(n,round(time.time()-start,1),flush=True)
    for k in vs:
        g.save(k,*maps.pop(k),name=names['ABC'.index(k)])
        print('Saved',k,round(time.time()-start,1),flush=True)
if __name__=='__main__': main(int(sys.argv[1]),sys.argv[2])
