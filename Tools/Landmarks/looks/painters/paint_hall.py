"""Shared brewhouse and lager vault painter. From LandmarkLooks run
python work/hall/paint_hall.py 4096 hall,vaults ABC
"""
import sys,os,time
os.environ['OMP_NUM_THREADS']='4'
os.environ['OPENBLAS_NUM_THREADS']='1'
sys.path.insert(0,os.path.abspath(os.path.join(os.path.dirname(__file__),'../../lib')))
from lmlib import *
import functools
cv2.setNumThreads(3)
F=np.float32
clip=lambda a:np.clip(a,0,1)
def tint(c,f): return c*f[:,None]
def line(a,w=.04):return smooth(w,0,abs(a))
def mod(u,w):return u-np.floor(u/w)*w
def dist(u,w):return abs(mod(u+w*.5,w)-w*.5)
def remap(t,u,v):
    n=len(u)
    pad=lambda a: np.pad(a,(0,-n%1024)).astype(F,copy=False).reshape(-1,1024)
    return cv2.remap(t,pad(u),pad(v),cv2.INTER_LINEAR,borderMode=cv2.BORDER_WRAP).reshape(-1,*t.shape[2:])[:n]
@functools.lru_cache(None)
def lattice(seed):
    return np.random.default_rng(seed).random((512,512),dtype=F)
def rnd(u,v,seed=5):
    return lattice(seed)[np.floor(v).astype('i')%512,np.floor(u).astype('i')%512]
def grid(u,v,w,h,bond=0):
    b=v/h; a=u/w+bond*mod(np.floor(b),2)
    return rnd(a,b),dist(a,1)*w,dist(b,1)*h
@functools.lru_cache(None)
def tilemap(name,width,ppm):
    c=cv2.imread(ROOT+'tiles2k/'+name+'_c.png')
    h=cv2.imread(ROOT+'tiles2k/'+name+'_h.png',-1)
    nh,nw=h.shape
    a=np.dstack((c[:,:,::-1].astype(F)/255,h.astype(F)/32768-1))
    w=round(width*ppm)
    return cv2.resize(a,(w,round(nh*w/nw)),interpolation=cv2.INTER_AREA)
def sample(name,u,v,width):
    arr=tilemap(name,width,ppm)
    a=remap(arr,u*(arr.shape[1]/width),-v*(arr.shape[1]/width))
    return a[:,:3],a[:,3]
def grain(x,y,z,scale,seed,stretch=1):
    a=lattice(seed)
    q=remap(a,(x+.38*y+.46*z/stretch)/scale,(y-.35*x+z/stretch)/scale)
    return (q-.5)*1.42
# base brick, second brick, dress stone, plinth, render, field glaze, border glaze, stripe, roof patina
colors=[
[(144,76,53),(184,145,86),(172,152,117),(69,63,61),(153,135,105),(53,110,86),(28,62,54),(191,174,128),(65,124,111)],
[(120,62,49),(77,62,56),(132,121,102),(74,74,67),(184,169,135),(179,162,127),(97,46,32),(48,57,51),(102,78,59)],
[(65,67,71),(118,74,51),(157,146,129),(96,78,67),(128,131,117),(162,102,49),(48,63,74),(194,163,99),(77,91,97)]]
names=['Spree Maltworks','Limewash Reserve','Midnight Kilns']
def paint(g,s,m):
    hall=g.asset=='hall'
    x,y,z=g.pos[m].T
    nx,ny,nz=g.nor[m].T
    soot,loss,dust=g.vcol[m,:3].T
    ao=g.ao[m]; edge=g.edge[m]; up=clip(nz)
    X=abs(nx)>abs(ny); top=abs(nz)>.71
    u=np.where(X&~top,y,x);v=np.where(top,y,z)
    def noise(scale,seed,stretch=1):return grain(x,y,z,scale,seed,stretch)
    big=noise(5.4,2)*.75+noise(2.4,13)*.45
    mid=noise(1.05,16)*.75+noise(.43,8)*.48
    chip=noise(.14,19)*.8+noise(.087,4)*.42
    drip=noise(.24,41,12)*.71+noise(.115,33,16)*.54
    rain=smooth(.03,.61,drip+mid*.23)
    side=clip(.43+.028*(y-x)+.42*big)
    damp=smooth(1.55,-.15,z+.62*mid+.32*big)*(.55+.45*rain)
    dusting=up*clip(.19+.5*dust+.27*mid+.12*chip)
    char=clip(.88*soot+.08*rain)
    # arc length across a segmental vault, centred on each bay
    arch=mod(y,7.6)-3.8
    crown=(abs(nx)<.05)&(abs(nz)>.08)&(z>1.099)&(z<2.71)&(abs(arch)<2.78)&(x<12.01)&(x>-12.51)&(abs(y)<15.21)
    if not hall and s==0:
        u=np.where(crown,x,u)
        v=np.where(crown,3.18*np.arctan2(arch,z+.48)+np.floor(y/7.6)*8,v)
    # Break periodicity with two independently offset scales of lime and concrete
    pat,ph=sample('plaster_grey',u+.7,v,5.9)
    grit,gh=sample('concrete_board',u-2.2,v+3.1,8.7)
    weather=clip(.53+big+.36*mid)
    stain=mix(luma(pat)-.61,luma(grit)-.39,weather)
    micro=mix(ph,gh,weather)
    detail=mid*.17+chip*.13+stain*.84+big*.18
    zero=np.zeros_like(x)
    metal=zero
    ao1=ao.copy()
    if s==0:
        # scaled handmade stretchers with irregular bed joints
        brick,dx,dy=grid(u+chip*.013,v+.009*chip,.46,.18,.5)
        joint=smooth(.002,.032,np.minimum(dx,dy)+.006*micro)
        bh=joint*.013+brick*.005+micro*.005
        core,ch=sample('brick_red',u+.5,v-.4,7.5)
        core=grade(core,sat=.75,contrast=.93,gain=1.05)
        rc,rh=sample('rubble_brick',u,v,3.6)
        if hall:
            head=x>4.5
            stage=(x>-9.71)&(x<2.51)&(y>-8.91)&(y<-2.59)&(z<=1.325)
            pier=((x< -10.785)|(x>3.985))&~head
            # nearest spring point for the six side arches and rear windows
            across=np.where(x<0,y+.375,y-.375)
            du=np.where(abs(x+3.4)>6.55,mod(across+9.6,3.2)-1.6,mod(x+5.2,3.6)-1.8)
            dz=z-6.8
            radius=np.hypot(du,np.maximum(0,dz))
            frame=(radius>.76)&(radius<1.14)&(z>1.24)&(((y>9.6)&(abs(x+3.4)<5))|(abs(x+3.4)>6.55)&((x<0)|(y>3)|(abs(y+4.42)<1.21)))&~head
            smoke=smooth(1.42,.34,abs(du+mid*.29))*smooth(6.6,7.5,z)*smooth(10.2,7.6,z)
            char=clip(char+.44*smoke+.32*smooth(10,14,z)+.23*smooth(8.45,9.7,z))
            rust=smooth(.27,0,dist(y+1,2))*rain*smooth(6,9.6,z)*(y<0)
            cornice=((z>9.23)&pier)|((y>9.5)&(z>=9.97)&(mod(z-10,1.1)<.17))|(head&(z>=3.29))
            broken=((~X)&(abs(y)<9.57)&(abs(x+3.4)>6.57)&~pier)|((y< -9.6)&(y> -10.36)&(z>1.3)&(abs(x+3.4)<6.53))
            broken|=(abs(nz)>.06)&(z>1.5)&(y<.3)&~pier
            broken &= ~head&~stage
            broken &= ~(frame&(abs(nz)<.98))
            char=clip(char+.44*smooth(-4,-10,y)*smooth(3.3,9,z)*clip(.69+mid+big))
            plinth=(z<1.08)&~stage
            dress=cornice|((z>=1.08)&(z<1.44))|(pier&(z>8.85))
            band=((z>2.88)&(z<3.24))|((z>=6.48)&(z<7.02))|((z>8.28)&(z<8.64))
            render=~pier&~frame&~cornice&(z>1.36)
            deck=stage|((z<.11)&head&top)
            damp*=1-.8*stage
        else:
            head=(z>3.26)&(abs(y)<14.8)
            pier=(abs(arch)>2.58)&(z<=1.12)&(abs(y)<15.2)
            frame=zero>1
            broken=((abs(nx)>.1)&(abs(x)<11.99)&(y<15.2)&~head)|(abs(ny)>.94)&(z>1.11)&(abs(y)<15.22)
            cornice=(z>4.22)|(head&(z>5.04))
            plinth=(z<.55)
            band=((z>1.8)&(z<2.16)&~crown)|(crown&(abs(arch)>1.91))
            dress=cornice|((z>=.55)&(z<.9))|((z>=2.6)&(x< -12.51))
            render=~pier&~head
            deck=pier&top
            rust=zero
            smokestack=np.minimum(np.hypot((x+8)*.72,y-3.8),np.hypot((x-7.5)*.8,y+3.8))
            char=clip(char+.29*smooth(2,3,z)*(.6+big)+.24*smooth(5,-11,y)+.77*smooth(3.4,.4,smokestack+1.3*mid))
            damp=clip(damp+deck*smooth(-.11,.26,mid+.5*big)*.9)
            # brick ribs at the original bay spacing
            rib=dist(x+.65,4.35)
            dress|=crown&(rib<.22)&(z>1.17)
            wear_arc=clip(.32*mid+.32*big+.38*smooth(1.85,.25,rib))
            dusting*=.59
        # loss driven by fire, vertex data and fractured arrises
        wear=.56*mid+.34*chip+.19*micro+.53*big+.24*loss+.27*edge+.41*soot
        if hall:
            wear+=.29*smooth(-4,-10,y)*smooth(1,7,z)+.12*rain
        else:
            wear+=.21*wear_arc
        block,sx,sy=grid(u,v,.91,.415,.5)
        if hall:
            ax=dist(np.arctan2(du,np.maximum(.001,dz)),np.pi/13)
            sx=np.where(frame&(dz>0),ax,sx);sy=np.where(frame,abs(radius-1.17),sy)
        stone=smooth(.001,.043,np.minimum(sx,sy)+chip*.012)
        for k in variants:
            base,second,trim,foot,lime,glaze,border,stripe,roof=pal[k]
            accents=band if k==0 else (pier|band if k==1 else band&~pier)
            bc=mix(base,second,accents)
            bc=tint(bc,1+(brick-.5)*.46+.12*(side-.5))
            c=mix(rgb(98,89,76),bc,joint)
            h=bh.copy();r=.89-.13*joint+.12*(brick-.5)
            if k==2:r-=.095
            if hall:
                dressed=dress|frame|(pier&(k==2))
                renderzone=render&~dressed
                if k==1:
                    frieze=(z>7.93)&(z<9.12)&renderzone
                    em=abs(du)+abs(z-8.51)
                    deco=(abs(z-8.51)>.47)|((em<.43)&(em>.26))
                    lime=mix(lime,mix(rgb(107,48,33),rgb(193,149,88),deco),frieze)
                patch=(head|(y<-8.9)) if k==0 else (((y>5)&(z<5.4))|((y<-9.4)&(x>-.92)&(z<5.18))|head)
            else:
                dressed=dress|(pier&(k==2))
                renderzone=render&~dressed
                patch=(y>7.6)&(x>3) if k==0 else (x<-6)&(y>0)
            coat=renderzone&(~plinth)&~broken&~deck
            if k!=1: coat&=patch
            layer=coat*hblend(ch,micro,clip(.5+(.50 if k==1 else .35)-wear),.09)
            c=mix(c,lime,layer)
            r=mix(r,.91+.055*ph,layer)
            h=mix(h,.039+.007*micro,layer)
            c=tint(c,1-.21*line(wear-(.50 if k==1 else .35),.09)*coat)
            # stone surrounds and foundations
            stoneface=dressed|plinth|deck
            blockColor=mix(trim,foot,plinth|deck)
            if hall: blockColor=mix(blockColor,rgb(121,113,97),deck&top)
            sc=tint(blockColor,.69+.33*stone+.28*(block-.5))
            c=mix(c,sc,stoneface)
            h=mix(h,.013+.017*stone+.007*gh+.005*block,stoneface)
            r=mix(r,.79+.09*gh-.14*plinth,stoneface)
            # shattered core and old brickwork showing through lost render
            fracture=broken|((wear>1.09)&~deck&~dressed)
            if hall:
                blast=clip(smooth(-8.8,-10,y)*smooth(.9,4.6,z)*smooth(6.6,1.3,abs(x+3.46)+.9*mid))
                fracture|=(blast+.48*mid+.29*chip+.16*micro>.85)&~dressed
                c=tint(c,1-.34*blast)
            c=mix(c,mix(core,rc,broken*.72),fracture)
            h=mix(h,mix(ch*.017,rh*.028,broken)-.012,fracture)
            r=mix(r,.94,fracture)
            c=mix(c,rgb(103,55,31),rust*.67)
            if hall:
                leak=clip(.31+.95*big)*rain*smooth(3,10,z)*~head
                c=mix(c,rgb(54,50,43),.44*leak)
            else:
                vent=(np.minimum(np.hypot(x+8,y-3.8),np.hypot(x-7.5,y+3.8))<.55)&(z>2.65)
                lip=(z>5.04)|(abs(z-3.11)<.165)
                c=mix(c,mix(rgb(127,75,48),rgb(179,156,117),lip),vent)
                if k==variants[0]: char=np.where(vent,.48*char+.21*rain,char)
                c=tint(c,1-.36*line(dist(z,.21),.029)*vent)
                h+=vent*(.022*lip-.013*line(dist(z,.21),.035))
            yield k,finish(c,h,r,metal,ao1,detail,dusting,char,damp,rain,edge,mid)

    elif s==1:
        rc,rh=sample('rubble_brick',u+.7,v,6.6)
        stone,sh=sample('rubble_stone',u+.7,v,6.1)
        mortar=hblend(rh,sh,clip(.43+.47*big+.6*mid+.22*dust))
        c=mix(rc*np.array([1.02,.96,.91],F),tint(stone,.79+.14*chip),mortar*.95)
        h=mix(.049*rh,.048*sh,mortar)
        debris=clip((c-.39)*1.39+.34)
        c=tint(debris,.79+.29*smooth(.06,1.42,z)+.42*big+.24*mid)
        c=mix(c,rgb(53,45,38),.53*smooth(.08,-.41,rh)*smooth(.75,-.35,mid))
        rubble=~((abs(z-.1)<.01)&top) if hall else (z<2.66)
        ao=ao*(1-.27*rubble*smooth(.0,-.026,h))
        char=clip(char+rubble*.43*smooth(1.42,.12,z+.47*mid))
        if hall:
            floor=(abs(z-.1)<.01)&top
            a,p,q=grid(u,v,.63,.36,.5)
            j=smooth(0,.033,np.minimum(p,q))
            c=mix(c,tint(rgb(84,74,63),.78+.22*j+.34*a),floor)
            h=mix(h,.016*j+.009*ph,floor)
        else:
            plank=((abs(x+1.6)<.61)&(abs(y+3.8)<2.9)|(abs(x+7.61)<.86)&(abs(y-11.4)<2.9))&(abs(z-1.46)<.05)
            timber,th=sample('timber',y,x,3.6)
            c=mix(c,timber*1.35,plank)
            h=mix(h,th*.013,plank)
        for k in variants:
            debris_c=mix(c,pal[k][0],rubble*.25*smooth(-.32,.19,rh))
            debris_c=mix(debris_c,rgb(56,52,47),rubble*smooth(-.11,.53,big*.54+.24*mid+.32*np.sin(y*.78+x*.32))*.47)
            yield k,finish(debris_c,h,.92+.06*rh,zero,ao,detail,dusting*.62,char,damp*.52,rain*.2,edge,mid)
    elif not hall:
        floor=(z<.14)&top
        horizontal=top&(floor|(z>2.65))
        a=np.where(horizontal,x,np.where(X,y,x))
        b=np.where(horizontal,y,z)
        along=mod(y,7.6)-3.8
        across=abs(along)
        for k in variants:
            base,second,trim,foot,lime,glaze,border,stripe,roof=pal[k]
            w=[.38,.46,.32][k]
            t,p,q=grid(a+.08,b+.04,w,w)
            seam=np.minimum(p,q)
            face=smooth(.001,.029,seam+.005*chip)
            # border rails and alternating ceramic inlay
            rail=np.where(floor,across,np.where(horizontal,dist(y,7.6),z))
            rail=np.where(horizontal,rail,rail-.14)
            end=np.where(horizontal,2.25,1.81)
            field=rail<end-.39
            zig=mod(np.floor((a+.08)/w)+np.floor((b+.04)/w),2)==0
            tile=mix(glaze,border,~field)
            inlay=(abs(rail-end+.19)<.105)|((abs(rail-end+.55)<.15)&zig)
            if k==2:inlay&=zig
            tile=mix(tile,stripe,inlay)
            if k==1:tile=mix(tile,border,field&zig&(mod(np.floor((a+.08)/w),4)==0)&(abs(rail)>.68))
            if k==2:tile=mix(tile,border,(horizontal&~floor&field)|(z<.38)&~horizontal)
            tile=tint(tile,.8+.36*t+.15*side)
            damage=.52*big+.45*mid+.21*chip+.57*edge+.51*t+.11*micro+.12*up
            intact=hblend(gh,face*.38,clip(.974-damage),.11)
            c=mix(rgb(67,63,54),tile,face)
            c=mix(tint(rgb(118,105,87),.93+.26*gh+.14*mid),c,intact)
            h=mix(gh*.016,.021+.011*face+.004*t+.002*ph,intact)
            wet=smooth(.03,.24,mid+.68*big+.48*(1-ao))*floor
            c=tint(c,1-.21*wet)
            smoke2=clip(char+.37*smooth(4,-11,y)*smooth(-.1,.52,big+.65*mid))
            r=mix(.87,.75-face*.45+.09*t,intact)-.18*wet
            yield k,finish(c,h,r,zero,ao*(1-.18*(1-face)*intact),detail*.72,dusting*.56,smoke2,damp*.48+wet*.63,rain*.58,edge,mid)
    elif s==2:
        cx=np.where(x< -3.6,-6.6,-.6).astype(F)
        radius=np.hypot(x-cx,y+5.7)
        kettle=(radius<2.24)&(z>1.3)&(z<11.63)
        lantern=(z>15.24)
        angle=np.arctan2(y+5.7,x-cx)
        a=np.where(kettle,angle*(8/np.pi),np.where(lantern,u,y))
        b=np.where(kettle,z,np.where(lantern,v,abs(x+3.4)*1.23))
        
        # longitudinal standing seams and folded transverse laps
        
        rolled=line(z-1.76,.075)+line(z-4.39,.074)+line(z-5.3,.064)
        corrosion=noise(.19,7,3)*.26+mid*.48+big*.66+.17*chip
        for k in variants:
            roof=pal[k][-1]
            sw,sl=[(.80,2.24),(.64,2.85),(1.01,1.68)][k]
            a0=np.where(kettle,a/.8,(a+.22*k)/sw)
            b0=(b+.63*np.floor(a0))/sl
            p=dist(a0,1)*sw
            seam=line(p,.055); lap=line(dist(b0,1)*sl,.054)
            folded=np.where(kettle,rolled+.33*seam,seam+lap*.68)
            sheet=rnd(a0,b0,seed=k+5)
            oxide=corrosion+sheet*.64
            runoff=smooth(1.58,.74,abs(y-5)+.26*mid)*clip(.49+noise(.14,21,5)*.49+.26*big)*(~kettle&~lantern)
            patina=smooth(.10,.34,oxide+[.30,-.45,.04][k])
            patina=np.where(kettle,[.85,.61,.94][k]*smooth(.41,.89,oxide+.17*(cx> -1)+.16*rain+[-.16,-.37,.11][k]),patina)
            brown=mix(rgb(97,55,36),rgb(155,88,56),sheet)
            if k==2:brown=mix(brown,rgb(64,58,51),zero+.64)
            copper=tint(rgb(184,103,58),.89+.31*sheet+.09*rolled)
            c=mix(mix(brown,copper,kettle),mix(roof,rgb(72,113,96),kettle),patina)
            c=tint(c,.91+.17*sheet-.32*folded+.18*line(p-.045,.033))
            burnt=clip(smooth(2.4,-1.9,y+mid*1.5+big*.66)*(.65+.25*sheet)+.21*rain)*~kettle
            c=mix(c,rgb(44,40,37),burnt*.75)
            c=mix(c,rgb(42,56,48),runoff*.66)
            if k==2:c=mix(c,rgb(66,49,39),.28*kettle)
            if k==1:c=mix(c,rgb(72,113,96),.54*lantern)
            if k==0:c=mix(c,rgb(94,57,38),.53*lantern*(z<16.7))
            h=.032*folded+.003*micro+.006*sheet-.003*patina
            bare=clip(1-patina)*np.where(kettle,.91,.72).astype(F)*(1-burnt)
            rough=.38+.25*patina+[-.082,-.022,.19][k]*kettle+.14*burnt+.16*rain+.11*mid
            yield k,finish(c,h,rough,bare,ao,detail*.78,dusting*.27,char*.85,damp*.19,rain*.42,edge,mid)
    else:
        steel,sh=sample('rust_steel',u,v,2.3)
        rust=smooth(.1,.55,mid*.64+.25*big+.28*chip+.4*sh+.23)
        c=mix(rgb(65,67,65),steel*1.41,rust)
        for k in variants:
            yield k,finish(c,.012*sh+.005*rust,.41+.38*rust,.88*(1-rust),ao,detail,dusting*.53,char,damp,rain,edge,mid)
def finish(c,h,r,metal,ao,detail,dust,char,damp,rain,edge,mid):
    c=tint(c,clip(1-.13*(1-ao))*(1+detail-.2*rain))
    c=mix(c,rgb(62,67,44),clip(damp*.52+(.65-ao)*.46)*smooth(-.26,.35,mid))
    c=tint(c,1-.28*clip(damp))
    c=mix(c,rgb(38,34,32),clip(char)*.82)
    c=mix(c,rgb(163,145,116),dust*.69)
    c=mix(c,rgb(189,164,132),edge*.32*ao)
    r=np.clip(r+.07*mid+.06*char-.23*damp-.05*rain+.11*dust,.16,.98)
    return np.clip(c,.062,.83),h+.003*edge,r,metal*(1-dust)*(1-.67*char),clip(ao)
if __name__=='__main__':
    size=int(sys.argv[1]);ppm=round(size/72)
    variants=['ABC'.index(v) for v in sys.argv[3]]
    pal=[[rgb(*p) for p in row] for row in colors]
    for asset in sys.argv[2].split(','):
        t0=time.time()
        g=Geo(asset,size)
        out={k:np.empty((len(g.pos),7),F) for k in variants}
        for s in np.unique(g.slot):
            ids=np.flatnonzero(g.slot==s)
            for m in np.array_split(ids,len(ids)//350000+1):
                for k,values in paint(g,s,m):
                    out[k][m]=np.column_stack(values)
            print(asset,s,round(time.time()-t0,1),flush=True)
        for k in variants:
            a=out.pop(k)
            g.save('ABC'[k],a[:,:3],*a[:,3:].T,name=names[k])
            del a
        del g
        print('finished',asset,round(time.time()-t0,1),flush=True)
