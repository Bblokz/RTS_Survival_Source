"""Round two, Berlin Flakturm. Run from LandmarkLooks:
python work/flak_damaged/paint_flak2.py 4096 damaged light
Uses the static cut-face atlases made by inspect_mesh.py and round-one projection helpers.
"""
import os,sys,copy,time
sys.dont_write_bytecode=True
os.environ.update(OMP_NUM_THREADS='4',OPENBLAS_NUM_THREADS='1',MKL_NUM_THREADS='1')
from paint_flak_damaged import Geo,ROOT,tex,fracture,ridge,band,rnd,tone,S,luma,mix,rgb,hblend
import numpy as np, cv2
from scipy import ndimage as nd
from scipy.spatial import cKDTree
cv2.setNumThreads(4)
titles=['Furnace Black','Artillery Barrage','Last Stand']
def sat(a): return np.clip(a,0,1)
def maximum(*args):
    v=args[0]
    for a in args[1:]: v=np.maximum(v,a)
    return v

def faults(rng,R,reach):
    # Draw broken polylines and sub-branches in the local tangent plane.
    px=23
    w=int(np.ceil(reach*px))+3
    im=np.zeros((2*w,2*w),np.uint8)
    def split(start,angle,length,width,branch):
        d=0
        while d<length:
            step=rng.uniform(.16,.67)
            a=angle+rng.normal(0,.35)
            end=start+step*np.array([np.cos(a),np.sin(a)])
            cv2.line(im,np.rint(w+start*px).astype(int),np.rint(w+end*px).astype(int),255,
                     max(1,round(width*(1-.73*d/length))),cv2.LINE_AA)
            if branch and d>.5 and rng.random()<.16:
                split(end,angle+rng.choice([-1,1])*rng.uniform(.43,1.25),rng.uniform(.36,1.65),1,False)
            start=end
            d+=step
            angle+=rng.normal(0,.13)
    for a in rng.uniform(-np.pi,np.pi,rng.integers(4,9)):
        split(.47*R*np.array([np.cos(a),np.sin(a)]),a,rng.uniform(1.05,2.95)*R+.48,rng.uniform(1.15,2.9),True)
    return cv2.GaussianBlur(im,(5,5),.74).astype('f')/208,w,px

def source(asset,v):
    # Sample actual surface positions on a fixed grid independent of render resolution.
    root=ROOT+'work/'+asset+'/geo/'
    read=lambda s:np.load(root+s+'.npy',mmap_mode='r')[2::4,2::4]
    mask=read('slot')==0
    p=read('pos')[mask]
    n=read('nor')[mask].astype('f')/127
    n/=np.maximum(.001,np.linalg.norm(n,axis=1,keepdims=True))
    x,y,z=p.T
    ax,ay=abs(x),abs(y)
    r=np.hypot(ax-11.5,ay-14.5)
    light=asset=='flak_light'
    rng=np.random.default_rng(4332+v*116+int(light))
    U=rng.uniform
    stamps=[]
    def add(P,N,kind,R):
        R=float(R)
        br=kind=='hit' and R>.76 or kind=='stress'
        reach={'hit':(4.12*R+1 if br else 3.6*R),'slab':R*1.8,'spray':4.3,
               'stress':4*R+1,'flame':11,'fire':1.94*R}[kind]
        detail=faults(rng,R,reach) if br else None
        if kind=='spray':
            # Fragment cones and short bursts with one favoured axis.
            j=int(rng.integers(15,35))
            a=U(0,6.28)
            u=rng.normal(0,1.16,j)
            d=rng.normal(0,U(.23,.82),j)
            detail=cKDTree(np.stack((u*np.cos(a)-d*np.sin(a),d*np.cos(a)+u*np.sin(a)),1))
        stamps.append((P,N,kind,R,reach,detail,float(U(0,6.28)),float(U(.68,1.18))))
    for side in range(5):
        deck=side==4
        if deck:
            valid=(n[:,2]>.99)&(z>21.58)&((abs(z-21.6)<.04)|(abs(z-27.15)<.03)|(abs(z-25.6)<.03))
            hot=valid&(r<6)
        else:
            axis=side%2
            sign=1 if side>1 else -1
            u=p[:,1-axis]
            wing=abs(u)>(6 if axis else 9)
            base=15+3*axis+2*wing
            valid=(n[:,axis]*sign>.93)&(abs(p[:,axis]*sign-base)<.39)&(z>.65)&(z<26.91)
            hot=valid&((abs((z%3.6)-1.9)<1.02)|(z>22))
        ids=np.flatnonzero(valid)
        targets=np.flatnonzero(hot)
        push=(v==2 and side in (0,3,4))
        count=[30,60,55 if push else 31][v]
        if light: count=max(25,round(count*.79))
        heavy=[2,5,4 if push else 1][v]-(1 if light else 0)
        for j,k in enumerate(rng.choice(ids,count,replace=False)):
            R=U(2.42,3.41) if j<heavy else .31+(U()**2)*[1.23,1.73,1.58 if push else 1.16][v]
            if light: R*=.91
            # Keep large strikes legible and leave quieter runs between them.
            R=max(.30,R if j<heavy else R*[.77,.76,.72][v])
            if deck and v==1 and j==0:
                # Direct hit in the open run between the hoist and stair.
                k=ids[np.argmin(np.sum((p[ids]-np.array([-2.6,-7.2,21.6],'f'))**2,axis=1))]
                R=2.44 if light else 3.03
            add(p[k],n[k],'hit',R)
            if j>=56 and not deck: stamps.pop()  # reserve four hits for the rails, preserve seed sequence
            if j<heavy+2 and not deck: add(p[k],n[k],'flame',R)
        for k in rng.choice(ids,[5,12,10 if push else 5][v]-2*light,replace=False):
            add(p[k],n[k],'slab',max(1.53,U(1.8,4.95)*(.87 if light else 1)*[.72,.79,.69][v]))
        for k in rng.choice(targets,[8,14,22][v]-2*light,replace=False):
            add(p[k],n[k],'spray',1)
        if not deck:
            for k in rng.choice(np.flatnonzero(valid&(abs(u)>(14 if axis else 17))),3):
                add(p[k],n[k],'stress',U(1.12,2.18))
    # Oil fires, stairs, central hoist, and blast pans in the gun tubs.
    up=np.array([0,0,1],'f')
    for sx in (-1,1):
        for sy in (-1,1):
            R=[5.35,2.95,5.6 if sy<0 else 3.1][v]*(.9 if light else 1)
            add(np.array([sx*11.5+U(-1.5,1.5),sy*14.5+U(-1,1),25.6],'f'),up,'fire',R)
            add(np.array([sx*7.9,sy*8.15,21.6],'f'),up,'fire',R*.87)
            add(np.array([sx*11.5,sy*14.5,27.15],'f'),up,'stress',2.4)
    for u,t,R in [[(-2,0,8.4),(4,-11,6),(-3,13,5.5)],[(4,2,3.2),(-2,-10,3.8)],
                  [(6,-7,7.2),(1,-14,5.9),(5,7,5.2)]][v]:
        add(np.array([u,t,21.6],'f'),up,'fire',R*(.84 if light else 1))
    # Exposed concrete guard rails catch fragments above the recessed walls.
    # Work from the actual rail face so that missing spans remain missing.
    for axis,limit in ((1,21.8),(0,18.8)):
        for sign in (-1,1):
            mask=(abs(p[:,axis]-sign*limit)<.025)&(n[:,axis]*sign>.98)&(abs(z-19.32)<.4)
            for loc in (-11.,-2.,5.,12.):
                group=np.flatnonzero(mask&(abs(p[:,1-axis]-loc)<1.9))
                if not len(group):continue
                k=rng.choice(group)
                if v==1 or loc<0:
                    add(p[k],n[k],'hit',U(.33,.56))
                if v!=0 or loc>0:
                    add(p[k],n[k],'spray',1)
    return stamps

def strike(g,tree,ids,stamps,wear,chip,rock,run):
    # Each channel represents a physical layer. Maxima keep overlapping
    # blasts from making double rings or accumulating impossible depths.
    m=len(ids)
    channels=np.zeros((12,m),'f')
    cavity,depth,lip,blast,dust,crack,slab,fire,heat,pock,pit,leak=channels
    def mark(buf,i,v):buf[i]=np.maximum(buf[i],v)
    for P,N,kind,R,reach,detail,phase,scale in stamps:
        j=np.asarray(tree.query_ball_point(P,reach),np.int32)
        if not len(j):continue
        d=tree.data[j].astype('f')-P
        side=d@N
        limit=.46 if kind!='fire' else 1.83
        ok=((g.nor[ids[j]]@N)>.63)&(abs(side)<limit)
        if not ok.any():continue
        j=j[ok]
        d=d[ok]
        u=np.array([-N[1],N[0],0],'f') if abs(N[2])<.9 else np.array([1,0,0],'f')
        u/=np.linalg.norm(u)
        a,b=d@u,d@np.cross(N,u)
        k=ids[j]
        if kind=='spray':
            dist=detail.query(np.column_stack((a,b)),distance_upper_bound=.32)[0].astype('f')
            dist*=1+.34*chip[k]+.31*wear[k]
            mark(pock,j,S(.231,.107,dist))
            mark(pit,j,S(.13,.027,dist))
            continue
        w,c,h=wear[k],chip[k],rock[k]
        grit=.34*w+.38*c+.19*h
        if kind=='flame':
            s=run[k]
            length=5+R*1.8
            f=(.69+R*.53+.081*b-abs(a-.13*b+.64*w+.35*s))*.48+grit*.67+.57*s
            mark(fire,j,S(-.18,.27,f)*S(-.45,.49,b)*S(length,1.1,b-4*s-w))
            continue
        if kind=='fire':
            q=np.sqrt((a*.85-.32*b)**2+(b*1.15)**2+side[ok]**2)/R-grit-.19*w
            mark(fire,j,S(1.31,.66,q))
            mark(heat,j,S(.62,.19,q)*(.72+.25*scale))
            continue
        if kind=='slab':
            # Broken panels, angular edges and jumps at concrete lifts.
            A=abs(a+.21*b*np.cos(phase))
            B=abs(b-.09*a)
            q=maximum(A/R,B/(R*.61*scale),(A+B*.77)/(R*1.25))-.85*grit
            q+=.078*np.sin(np.floor((b+phase)*1.3)*3.2)
            mark(slab,j,S(1.04,.96,q))
            mark(lip,j,.71*band(q-1,.055,.062))
            continue
        if detail is not None:
            im,o,px=detail
            xx=o+px*(a+.125*c)
            yy=o+px*(b+.17*w-.1*c)
            val=nd.map_coordinates(im,(yy,xx),order=1)
            mark(crack,j,val)
        if kind=='stress': continue
        ang=np.arctan2(b,a)+phase
        rad=np.sqrt(a*a+(b*scale)**2+side[ok]**2)
        q=rad/R+grit+.107*np.sin(ang*5+phase)+.066*np.sin(ang*9-1)
        inner=S(1.09,.94,q)
        mark(cavity,j,inner*(1.17-.78*sat(q)))
        mark(depth,j,(.14+.112*R)*inner*(1-.73*sat(q)**2))
        mark(lip,j,band(q-1.09,.127,.106))
        star=maximum(0*a,np.sin(ang*11+phase)*.5+np.sin(ang*19)*.36+.28*np.cos(ang*32))
        streak=S(1.48+1.89*star,1.08+1.23*star,rad/R+grit*.87)
        mark(blast,j,maximum(streak*.99,S(1.89,.96,q)*.78))
        mark(dust,j,.62*band(q-1.76-.86*star,.14,.28)+.29*S(2.87,1.1,q))
        if abs(N[2])<.5:
            j2=np.asarray(tree.query_ball_point(P-np.array([0,0,R+1.3]),R+2.35),np.int32)
            delta=tree.data[j2].astype('f')-P
            ii=ids[j2]
            down=-delta[:,2]
            dx=abs(delta@u)
            wet=S(.28,.025,abs(delta@N))*S(R*1.14,.28*R,dx)*S(0,R*.4,down)*S(R+3.9,.8*R,down-2*run[ii])
            mark(leak,j2,wet*S(-.08,.32,run[ii]+.18*np.sin(dx*12)))
    out=np.zeros((12,len(g.pos)),'f')
    out[:,ids]=channels
    return out


def paint(g,f,grid,sources):
    x,y,z=g.pos.T
    nx,ny,nz=g.nor.T
    ax,ay=abs(x),abs(y)
    up=S(.55,.94,nz)
    wall=S(.42,.93,g.wall)
    vx=abs(nx)>abs(ny)
    u=np.where(vx,y,x)
    outer=np.where(vx,ax,ay)
    wing=abs(u)>np.where(vx,9,6)
    face=np.where(vx,15,18).astype('f')+wing*np.float32(2)
    ext=(outer>face-.17)|(ax>16.97)|(ay>19.97)
    outside=ext|(z>=18.43)
    pod=(ax>5.6)&(ay>8.6)
    r=np.hypot(ax-11.5,ay-14.5)
    drum=pod&(z>=21.57)
    gallery=(z>=16.32)&(z<19.03)&((ax>17.01)|(ay>20.01)|((~wing)&(outer>face+.08)))
    cap=((z>=18.46)&(z<19.87)&outside)|((z>25.55)&pod)
    t=np.where(drum,np.arctan2(ay-14.5,ax-11.5)*5.8,u)
    q=g.pos.T*4+np.array([[120],[128],[6]],'f')
    dist=nd.map_coordinates(grid,q,order=1,mode='nearest')
    q[2]-=9
    smoke=nd.map_coordinates(grid,q,order=1,mode='nearest')
    q[2]-=10
    smoke2=nd.map_coordinates(grid,q,order=1,mode='nearest')
    del q
    def noise(*args,**kwargs):return g.noise(*args,**kwargs)-.5
    macro=noise(8,28,3)
    wear=noise(2.34,14,3)
    chip=noise(.52,22,2)
    run=noise(.51,7,2,stretch=(1,1,9))
    trail=noise(1.38,34,2,stretch=(1,1,4))
    c,h=tex(g,'concrete_board',16,(2.3,.1))
    concrete=(luma(c)-.33)*2.12
    c,j=tex(g,'concrete_stained',14,(4.1,2.4))
    stain=(luma(c)-.3)*1.44
    c,b=tex(g,'rubble_stone',9.8,(1.1,0))
    rock=(luma(c)-.48)*1.86
    c,l=tex(g,'concrete_light',10.7,(2.65,.53))
    lime=(luma(c)-.45)*2.16
    c,rh=tex(g,'rust_steel',7.4)
    rust=(luma(c)-.21)*3.3
    del c
    corner=1-g.ao
    edge=S(.09,.62,g.edge)
    rim=edge*S(.35,.8,g.ao)
    # Plank impressions and pour joints on walls. Changing grade and
    # aggregate along lifts, deep tie holes, old water streaks.
    zv=z+.038*chip+.024*wear
    row=np.floor(zv/.52)
    lift=np.floor(zv/2.08)
    u0=t+np.sin(row*17.67)*2
    planks=rnd(np.floor(u0/5.4),row)
    line=band(ridge(zv,.52),.044,.067)+.63*band(ridge(u0,5.4),.065,.058)
    pour=band(ridge(zv,2.08),.076+.067*chip,.07)
    form=band(ridge(t+.62*(lift%2),3.6),.061,.064)
    ties=band(np.hypot(ridge(t-.42,2.4),ridge(z-.5,2.08)),.129,.066)
    joint=(pour*.19+line*.109+form*.14+ties*.44)*wall
    baseH=.032*h+.022*l+.008*chip+wall*(.018*planks-.032*pour-.015*line-.019*form-.044*ties)
    variation=.12*chip+.23*wear+.22*macro
    baseL=.67*concrete+.57*stain+.31*lime+variation+wall*(planks*.137+np.cos(lift*2.35)*.073-joint)
    # Find the sill, reveal and lintel of each loophole and turret.
    offset=np.where(vx,14.5,11.5).astype('f')
    horizontal=np.where(wing,ridge(abs(u)-offset,3),ridge(u,2.4))
    level=z-3.6*np.floor(z/3.6)
    above=z>21.59
    dx=np.where(above,ridge(abs(u)-offset,1.63),horizontal)
    level=np.where(above,z-21.62,level)
    window=ext*wall*((z<18.44)|(above&pod&(abs(abs(u)-offset)<2.54)))
    surround=maximum(dx-.41,abs(level-1.9)-.65)
    drainage=S(-.12,.34,run+.54*trail)
    fall=np.where(above,27.15-z,np.where(z>18.49,21.6-z,18.5-z))
    drips=wall*drainage*(.21+.69*S(6,0,fall)+.57*window*S(.82,.18,dx)*S(1.5,.1,level))
    wet=S(2.95,.11,z-1.33*wear-.61*chip-.67*corner)
    # Broken core, rain shadow below ledges.
    grit=.47*wear+.43*chip+.26*b-.12*h
    spall0=maximum(f>0,S(.42,.23,dist-grit*.93),S(.64,.81,grit+rim*.43+.21*wet+.25*corner))
    spall0=np.where(f>0,1,spall0).astype('f')
    scar=S(1.47,.15,dist-.73*grit)
    jet=maximum(S(2.35,.15,smoke-1.48*trail-.7*run),.78*S(2.6,.18,smoke2-1.7*trail-.74*run))*wall*outside
    # Coping joints, bearings, and scuffs around gun traverses.
    theta=np.arctan2(y-np.sign(y)*14.5,x-np.sign(x)*11.5)
    arc=ridge(theta,.39269908)*r
    seam=band(arc+.071*grit,.081,.063)
    bolt=band(np.hypot(arc-.29,r-4.67),.133,.06)
    sector=rnd(np.floor(theta/.39269908),np.sign(x)+2*np.sign(y))
    deck=up*(z>18.93)
    top=(z>27.11)&pod
    tub=drum&(r<4.37)&(z>25.54)
    rings=band(r-3.67,.164)+band(r-1.54,.133)+seam*.71
    drag=band(abs(x+.16*y+.07*chip)-2.4,.15)*S(.14,-.16,wear+chip*.22)
    puddle=S(.29,.44,wear+.61*macro+.63*corner+.12*chip-.12*j)*deck
    # Distorted embedded bars are below the fractured concrete lip.
    bu=np.where(wall>.5,u,x)+.048*chip+.052*wear
    bv=np.where(wall>.5,z,y)+.059*wear-.043*chip
    bar1=band(ridge(bu,.56),.078,.041)
    bar2=band(ridge(bv,.56),.076,.042)
    mesh=maximum(bar1*S(-.37,-.13,wear+.42*b),bar2*S(.36,.14,chip+.47*trail))
    bare=S(.04,-.2,rust+.21*wear-.29*edge)
    ids=np.flatnonzero(((z>18.31)|ext)&(g.slot==0)&(f!=2))
    tree=cKDTree(g.pos[ids])
    light=g.asset=='flak_light'
    def finish(i):
        cavity,depth,lip,blast,dust,crack,slab,fire,heat,pock,pit,leak=strike(g,tree,ids,sources[i],wear,chip,b,run)
        def layer(k,C,H,R,M=0):
            nonlocal col,height,rough,metal
            col=mix(col,C,k)
            height=mix(height,H,k)
            rough=mix(rough,R,k)
            metal=mix(metal,M,k)
        col=tone(baseL,[(131,119,107),(159,154,141),(121,122,109)][i])
        height=baseH
        rough=.8-.09*baseL+.058*wear
        metal=np.zeros_like(z)
        layer((~wing)&(z<21.59),tone(.66*baseL+.51*stain+.11*run,[(105,99,94),(121,124,122),(96,98,93)][i]),baseH*.83+j*.017,.73+.13*stain)
        layer(~outside,tone(lime+variation,(103,98,89)),l*.044+h*.018,.89+.07*lime)
        layer(S(3.41,3.27,z+.14*grit),tone(.59*baseL+.65*stain,(71,70,62)),baseH*.76+.027*j+.034,.61+.15*wear)
        layer(gallery|((z>18)&(z<21.59)&ext),tone(.78*baseL+.42*stain,[(77,73,71),(85,91,92),(107,92,76)][i]),baseH+.016*j,.71+.09*wear)
        layer(drum,tone(baseL,[(114,103,92),(139,142,137),(103,107,94)][i]),baseH,.81+.1*wear)
        layer(cap,tone(.62*baseL+.59*lime,[(151,140,126),(167,159,141),(147,134,108)][i]),baseH+.013*j+.023,.84+.06*chip)
        cut=wall*cap*np.where(z>25.55,seam,band(ridge(t,2.77),.08,.063))
        col*=(1-.37*cut)[:,None]
        height-=.034*cut
        # Scarified screed, puddles, polished drag paths and fresh deck repairs.
        floor=.73*stain+.49*lime+variation*1.14-.31*drag
        layer(deck,tone(floor,[(100,93,85),(142,137,123),(94,99,94)][i]),.037*l+.034*j-.022*drag,.8+.14*wear-.15*drag)
        layer(top,tone(.64*lime+.48*stain+variation+.23*sector-.39*seam-.36*bolt,
              [(143,130,115),(168,163,148),(140,134,114)][i]),.034*l+.021*j+.03*sector-.046*seam-.056*bolt,.82+.12*wear)
        layer(tub,tone(.66*stain+.44*rust+variation-.37*rings,(85,72,61)),.025*j+.028*rh-.041*rings,.63+.12*wear)
        layer((np.hypot(x,y)<3.35)&(z>21.63)&(z<23.25),tone(stain+.46*rust,(78,74,70)),.03*j+.023*rh,.57+.14*wear)
        bay=rnd(np.floor((t+.72)/3.6),np.floor(z/2.08))
        patch=hblend(h,j,.5+(bay-[.455,.46,.32][i])*2.4+.22*grit,.108)*wall*outside*(z>3.57)*(z<25.59)
        patch*=S(-.25,-.145,wear+.64*macro+.42*chip)
        if i==2:
            a=x*.80+y*.63+z*.67+1.35*np.sin(y*.43+z*.48)+wear*1.7+chip*.56
            w=np.sin(a*.51)+np.cos(y*.49-x*.21-z*.34)*.63+macro*1.14
            m=np.cos(x*.45-y*.34+z*.6+wear*.61)+np.sin(y*.27+z*.31)+.75*macro
            paint=S(.038,-.092,grit+.39*edge+.23*wet+.29*run+.17*pour-.17*macro)*outside*(z>3.35)
            cam=tone(baseL*.77+variation*.39,(78,89,55))
            cam=mix(cam,tone(.8*baseL+.23*lime,(151,119,70)),S(.50,.63,w))
            cam=mix(cam,tone(.8*baseL+.24*stain,(56,61,53)),S(.72,.86,m+.26*w))
            layer(paint,cam,height+.011,.72+.08*wear)
        layer(patch,tone(.73*lime+.32*stain+.62*variation,(163,158,142)),l*.031+.034+.013*h,.92-.1*lime)
        col*=(1-.12*corner-.33*drips-.36*puddle)[:,None]
        col=mix(col,tone(.66*stain+variation,(60,61,45)),wet*(.36+.44*S(-.1,.24,grit)))
        rough-=.25*wet+.12*drips+.37*puddle

        # Fire rises across several floors. Per-column phases choose the
        # lowest burning room and the wind drift above each nearby lintel.
        idx=np.rint((u-np.where(wing,offset*np.sign(u),0))/np.where(wing,3.,2.4)).astype('f')
        seed=idx*23.42+np.sign(u)*5.6+wing*17.85+vx*5.49+np.sign(nx+ny)*3.7+i*14.63
        zone=.5+.5*np.sin(seed)
        start=1.92+3.6*np.floor((.5+.499*np.sin(seed*1.53))*3.99)
        start=np.where(above,23.51,start)
        dz=z-start
        sootScale=[1.29,.61,1.0][i]*(.86 if light else 1)
        if i==2: sootScale=sootScale*np.where(vx,.59,1.31).astype('f')
        d=dx+.73*trail+.4*run+.27*chip+.11*np.sin(z*1.2+seed)
        width=(.61+sat(dz/5)*.52+zone*.6)*sootScale
        plume=S(width+.4,width-.44,d)*S(-.5,.82,dz)*S(6.3+4*zone,2.8,dz-trail*4-run*3)*window
        aboveSill=np.where((level<1.17)&(z>3.5)&~above,level+3.6,level)
        flags=window*S(1.45,.24,d)*S(1.65,2.84,aboveSill)*S(4.79,2.57,aboveSill)*(.68+.32*zone)
        carbon=maximum(plume,flags*sootScale,jet*sootScale,
            S(1.47,.19,fall-1.63*trail-.87*run)*wall*outside*.86*sootScale)
        # Broad carbon on the windward wing with fine, forked tongues.
        field=macro+.49*wear+.28*chip+.49*trail+.25*run
        burn=wall*outside*S(.03,.46,field+[.13,-.39,-.18][i]+(.18*(~vx) if i==2 else 0))*S(1,7,z)
        # Gas exiting the high embrasures also rolls above the coping.
        pitch=abs(abs(u)-offset)
        tuft=S(2.38,.13,pitch+trail*.8+run*.48+chip*.46)*S(23.05,24.51,z)*S(28.32,24.9,z-2.6*trail-1.6*run)
        carbon=maximum(carbon,burn*sootScale,fire,.78*scar,
                       tuft*drum*wall*ext*[1.45,1.08,1.31][i])
        bleach=maximum(heat,window*S(.41,.026,surround+grit*.72)*(.4+.56*zone)*S(.89,2.52,level+.54*wear),
                       .76*scar*S(.3,-.17,grit))
        brown=S(.09,.47,carbon+.28*grit)
        black=S(.41,.97,carbon+.27*grit+.13*stain)
        col=mix(col,tone(stain+.42*variation,(72,47,35)),brown*.87)
        col=mix(col,tone(variation+.32*lime+.19*stain,(25,24,24)),black)
        col=mix(col,tone(.44*lime+.74*variation+.32*rock,[(148,125,112),(150,146,134),(136,125,111)][i]),sat(bleach))
        rough=mix(rough,.94+.06*chip,sat(.78*carbon))
        height-=.024*black*chip+.026*bleach
        # Soot rays and an ejecta fringe come before the split concrete.
        col=mix(col,tone(.5*variation+.48*rock,(174,162,140)),sat(dust)*.72)
        col=mix(col,tone(.51*rock+.6*variation,(36,31,29)),blast*.94)
        col=mix(col,tone(.53*lime+.38*variation,(161,149,126)),sat(crack*1.32))
        fissure=S(.20,.75,crack)
        col=mix(col,rgb(26,23,21),fissure)
        height+=.029*sat(crack*1.6)-.121*fissure
        spall=maximum(spall0,slab,S(.34,.48,cavity))
        cutlip=maximum(lip,scar*(1-spall)*.95)
        col=mix(col,tone(.73*rock+.43*variation,(180,168,143)),cutlip)
        height+=.038*cutlip
        coreL=rock+.25*chip+.44*stain+.56*variation
        core=tone(coreL,[(104,91,79),(94,92,86),(104,95,80)][i])
        core=mix(core,tone(coreL,[(154,139,123),(149,146,137),(152,142,117)][i]),sat(.66*spall0+.24*slab+.56*lip+.35*up))
        core=mix(core,tone(coreL,(157,148,133)),S(.28,.51,cavity))
        deep=S(.53,.87,cavity+.15*b)
        core=mix(core,tone(.82*rock,(35,30,27)),deep)
        core=mix(core,tone(.65*coreL,(112,96,78)),(f==2)*S(.4,-.23,macro+chip))
        layer(spall,core,b*.125+.044*chip-.054-depth,.93-.11*b)
        steel=sat(maximum(S(.48,.71,cavity)*S(1.18,.92,cavity+.24*chip),slab*S(.09,-.24,grit),spall0*S(-.22,-.47,grit)))*mesh*spall*(f!=2)
        layer(steel,mix(tone(.67*rust,(100,56,32)),tone(.53*rust,(77,76,71)),bare),-.067+.029*bar1+.018*bar2+.023*rh,.69-.33*bare,.91*bare)
        trim=mix(tone(.65*rust+variation,[(105,62,38),(121,73,42),(150,61,33)][i]),tone(.55*rust,(86,87,86)),bare)
        layer(g.slot==1,trim,.021*rh+.012*edge,.71-.34*bare,bare*.96)
        # Fine splinter pits on surviving cement, deck rubble and oxide wash.
        speck=pock*(1-spall)
        hole=pit*(1-spall)
        col=mix(col,tone(.36*rock,(182,169,143)),speck)
        col=mix(col,rgb(35,31,26),hole)
        height+=.019*speck-.089*hole
        rustwater=maximum(leak,wall*drainage*(.61*S(2.4,0,dist)+.35*S(4.5,1,fall)*S(.05,.46,trail)))
        col=mix(col,tone(.7*variation,(126,62,32)),.63*sat(rustwater)*(1-.69*spall))
        # Secondary fires after the bombardment coat the broken edges too.
        # Soot is confined to the front battery on F, sweeping diagonally
        # across the deck on D. Ash breaks through in the centres of fires.
        if i!=1:
            front=S(-6,-18,y+.29*x+6*wear+2*chip)
            diagonal=S(8,-7,y*.71+x*.91+6*macro+4*wear+chip*2)
            haze=maximum(black,jet,fire)
            if i==0:
                sheet=maximum(diagonal*.84,S(.42,.03,field)*.35)
                coat=maximum(haze*.83,sheet*outside*S(1.3,10,z)*(.84+.35*field))
                coat=maximum(coat,up*sheet*S(18,21,z),tub*.88)
            else:
                coat=front*maximum(haze,.63*S(2,12,z)*outside)
            fresh=S(-.16,.22,wear-.45*macro+.39*chip)
            coat=sat(coat*(1-.55*heat-.35*bleach)*(1-.49*lip)*(1-.38*steel))
            coat*=1-.56*fresh*maximum(scar,spall,pock,cutlip)
            coat*=1-.34*wall*(1-black)
            if i==0:
                # Thin soot changes direction over the exposed balcony.
                remove=S(.12,.58,run*.52+trail*.62+wear*.36+.17*chip-.31*macro)
                coat*=1-.76*remove*wall
                coat*=1-.37*S(.35,.76,wear+.64*macro+.39*chip)*deck
            coat*=np.where(f==2,.12,1.).astype('f')*(.79 if light else .96)
            smokeL=.73*stain+.46*rock+.44*baseL+.16*run
            col=mix(col,tone(smokeL,(28,27,26)),coat)
            rough=mix(rough,.955+.033*wear,coat)
            metal*=1-coat
        else:
            col=mix(col,tone(.7*variation+.49*rock,(167,162,150)),.29*up*scar)
            col=mix(col,tone(.48*variation,(35,32,31)),.58*jet*(1-.61*spall))
        crumbs=deck*S(.46,.72,chip+.54*b+.48*scar+.37*corner+.16*dust)
        col=mix(col,tone(.67*rock,(170,159,138)),crumbs)
        height+=.054*crumbs
        # Spalled fragments in the outer lift, flaking across heat lines.
        height+=.021*wall*black*(l+.53*j)+.014*rim
        col=mix(col,tone(.48*variation,(172,161,141)),sat(.35*rim+.16*up*edge)*(g.slot==0))
        col*=(1+.121*np.tanh((x-y*.45)/13)+.074*macro)[:,None]
        rough=np.clip(rough+.04*corner,.27,.98)
        if i==2:
            paintLeft=paint*(1-patch)*(1-spall)*(1-coat)*(1-black)*(1-blast)*(g.slot==0)
            print('paint remains',round(paintLeft.sum()),'of',len(z),flush=True)
        ao=g.ao*(1-.39*joint)*(1-.22*spall*S(.0,-.4,b))*(1-.49*deep)*(1-.36*fissure)*(1-.34*hole)
        return np.column_stack((np.clip(col,.068,.623),height-.018*edge,rough,metal,ao)).astype('f')
    return [finish(i) for i in range(3)]

def run(asset,size):
    start=time.time()
    g=Geo('flak_'+asset,size)
    f,grid=fracture(g)
    n=len(f)
    sources=[source(g.asset,i) for i in range(3)]
    print(asset,n,'loaded',time.time()-start,flush=True)
    outputs=np.empty((3,n,7),'f')
    for start_i in range(0,n,865000):
        s=slice(start_i,start_i+865000)
        temp=copy.copy(g)
        temp._mpt=np.array([.055*4096/g.size],np.float32)
        for key in ('pos','nor','up','wall','slot','edge','ao'):
            setattr(temp,key,getattr(g,key)[s])
        outputs[:,s]=paint(temp,f[s],grid,sources)
        print('paint',start_i,round(time.time()-start,1),flush=True)
    for i,v in enumerate('DEF'):
        out=outputs[i]
        g.save(v,out[:,:3],*out[:,3:].T,name=titles[i],max_slope=1.62)
        print(v,round(time.time()-start,1),flush=True)
if __name__=='__main__':
    for a in sys.argv[2:]:run(a,int(sys.argv[1]))
