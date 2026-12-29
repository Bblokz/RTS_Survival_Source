"""Victory Column, Swedish Red, surface pass. Run python -B work/column/paint_column_a2.py 4096.
Uses the original painter as the colour/material source. All lengths in metres.
"""
from paint_column import *
import gc
import lmlib

def hash2(i,j,seed):
    # different properties and grain orientations on adjacent dressed stones
    x=(i*173+j*479+seed*79)%1021
    return ((x*x+13*x+71*seed)%1021)/1021

def topology(g):
    sl,z=g.slot,g.pos[:,2]
    return np.select([sl>=2,(sl==1)&(z<5),z<6.56,
        (abs(g.up)>.65)&((z<6.64)|(z>10.9)),z<11.91],[0,1,2,3,4],5).astype('u1')

# Local centre, radius, aspect and shared seed. South and west see the heaviest fire.
# The first four shaft strikes and the south-west spall follow A's existing scars.
shaft_hits=[(-6.07,15.90,.57,.84,7),(-4.8,20.54,.71,.83,18),
            (-6.77,27.56,.43,1.12,35),(-3.74,33.23,.54,.83,42),
            (2.60,26,.48,1.03,29),(6.1,22.58,.81,.94,62)]
wall_hits=[[(-6.83,4.0,.62,.81,68),(2.34,4.98,.49,.83,72)],
           [(6.98,2.4,.67,1.18,98)],[(5.8,5.36,.55,.80,89)],
           [(-6.85,2.6,.88,1.03,96)]]

def fissure(u,v,cx,cy,angle,length,width,rng,branches=True):
    # Walk in the direction of stress, splitting partway through. Distance in
    # local coordinates permits resolution-aware thin fractures without stipple.
    dx=u-cx; dy=v-cy
    ca,sa=np.cos(angle),np.sin(angle)
    f=ca*dx+sa*dy
    t=ca*dy-sa*dx
    count=max(4,int(length/.16))
    bends=np.r_[0,np.cumsum(rng.normal(0,.063,count))]
    along=np.linspace(0,length,count+1)
    d=np.abs(t-np.interp(f,along,bends))
    w=width*(1-.66*np.clip(f/length,0,1))
    out=S(w+.014,.002,d)*S(-.02,.04,f)*S(length,length*.83,f)
    if branches:
        for i,k in enumerate([count//3,2*count//3]):
            a=angle+(.63 if i else -.83)+rng.normal(0,.18)
            child=fissure(u,v,cx+along[k]*ca-bends[k]*sa,cy+along[k]*sa+bends[k]*ca,
                          a,length*rng.uniform(.24,.54),width*.71,rng,False)
            out=np.maximum(out,child*.86)
    return out.astype('f')

class Finish(Patch):
    def __init__(self,g,idx):
        super().__init__(g,idx)
        self.grit=self.noise(.132,71,2,.34)-.5
        self.scale=self.noise(.36,51,3,.48,stretch=(1.35,1,.77))-.5
        self.spots=self.noise(1.7,87,3)-.5
        self.rivulet=self.noise(.18,57,2,stretch=(1,1,11))-.5
        self.run=S(.025,.35,self.streak+.56*self.rivulet+.32*self.breaks)
        self.fresh=self.joint=self.oxide=self.shine=self.bare=self.cuts=self.dry=self.glass=0.
        self.fresh=np.zeros_like(self.z)
        self.soot=0.
        self.repair=0.
        self.granite=0.
        self.block_roughness=0.

    def scars(self,p,dist,brick=False):
        # Keep the satellites from A, developing their structure in impact().
        super().scars(p,dist,brick)
        self.old=S(.05,-.015,dist)
        self.fresh=self.old
        p[:,3]-=self.old*(.013-.018*self.grit)

    def courses(self,p,u,v,w,h,wrap=0,stagger=.5,weight=1.,depth=1.):
        # Each stone has a slightly different bedding height and pitch. The
        # shared mortar floor replaces both face planes along the joint.
        j=np.floor(v/h)
        U=u/w+stagger*(j%2)
        i=np.floor(U)
        a=U-i-.5; b=v/h-j-.5
        if wrap: i=i%wrap
        du=(.5-abs(a))*w; dv=(.5-abs(b))*h
        first=np.minimum(du,dv)
        corner=S(.24,.025,np.maximum(du,dv))
        worn=self.scale+.45*self.chip+.46*self.grit+.26*self.spots
        loss=S(.22,.5,worn+.23*corner+.14*self.wear)
        dist=first+.019*self.grit+.014*self.chip-loss*(.035+.058*corner)-.021*corner
        wash=S(-.25,.25,self.breaks+.46*self.streak+.48*self.scale)
        joint=S(.052,.009,dist+.013*(1-wash))
        bevel=S(.104,.012,dist)**2
        m=hash2(i,j,2)
        proud=np.where(m<.5,-1.,1.).astype('f')*(.005+.024*abs(2*m-1))
        tilt=(hash2(i,j,5)-.5)*a*.033+(hash2(i,j,11)-.5)*b*.029
        face=(proud+tilt)*(.88-.24*self.granite)
        # Eroded centres on the softer beds, preserving the harder margin
        soft=S(.22,.85,hash2(i,j,23)+self.spots*.58)
        bowl=S(.04,.31,first)*soft*(.6+.77*self.breaks+.75*self.scale)
        face-=bowl*(.036-.028*self.granite)
        floor=-.004-.033*wash+.012*self.grit+.008*self.chip
        offset=mix(face-.016*bevel, np.minimum(face-.004,floor),joint)
        chipped=loss*S(.165,.033,first)*(.47+.53*wash)
        offset-=chipped*(.025+.037*corner)
        p[:,3]+=weight*depth*offset
        p[:,:3]*=(1+weight*(.106*(hash2(i,j,37)-.5)-.125*wash*joint-.065*bowl))[:,None]
        self.joint=np.maximum(self.joint,weight*joint)
        self.fresh=np.maximum(self.fresh,weight*chipped)
        self.block_roughness=weight*(hash2(i,j,17)-.5)

    def decay(self,p,amount):
        # Selective exfoliation, recessed salt pits and larger arris losses.
        q=self.scale+.68*self.grit+.44*self.chip+.45*self.spots
        edge=S(.09,.65,self.edge)*S(.19,.62,self.ao)
        chip=S(.06,.41,q+.16*edge)*edge
        stone=1-.76*self.granite
        field=self.breaks+.57*self.scale+.45*self.chip+.31*self.grit+.43*self.spots
        flake=S(.292,.39,field)*stone
        lip=S(.08,.0,abs(field-.33))*stone
        pit=S(.17,.48,self.grit-.52*self.chip+.34*self.scale)*S(-.04,.36,q+.18)*stone
        p[:,3]+=amount*(-chip*(.04+.052*edge)-.023*flake+.006*lip
                        -.029*pit+.011*self.scale*stone+.007*self.chip*stone)
        p[:,:3]*=(1+amount*(.055*lip-.19*pit-.055*flake-.14*chip))[:,None]
        self.fresh=np.maximum(self.fresh,amount*(.78*chip+.29*lip))
        self.cuts=np.maximum(self.cuts,amount*pit*.34)

    def impacts(self,p,u,v,mask,hits):
        # Work only in a local window. The stepped floor, spalls and satellite
        # hits interrupt earlier courses. No circular decals on the mortar.
        for cx,cy,r,aspect,seed in hits:
            rng=np.random.default_rng(seed)
            window=max(2.5,4.65*r)
            ids=np.flatnonzero(mask&(abs(u-cx)<window)&(abs(v-cy)<window))
            if not len(ids): continue
            x=u[ids]-cx; y=(v[ids]-cy)/aspect
            b=self.scale[ids]; j=self.chip[ids]; fine=self.grit[ids]
            angle=np.arctan2(y,x)
            scallop=(.072*np.cos(5*angle+seed)+.054*np.sin(8*angle+seed)
                      +.28*b+.23*j+.21*fine)
            d=np.hypot(x,y)/r*(1+scallop)
            floor=S(.96,.54,d)
            bowl=S(1.05,.08,d)
            rim=S(.195,.016,abs(d-.96))*(.63+.7*j)
            fracture=np.zeros(len(ids),'f')
            for k in range(6):
                a=k*pi/3+rng.normal(0,.51)
                reach=r*rng.uniform(1.25,2.22) if k else r*3.65
                f=fissure(x,y,np.cos(a)*r*.69,np.sin(a)*r*.69,a,reach-r*.65,
                           .052 if k==0 else .039,rng,k in (0,3))
                fracture=np.maximum(fracture,f)
            relief=-(.14+.12*r)*bowl+.027*rim+floor*(.093*j+.071*fine+.098*b-.031*S(.06,.13,b+j))
            # Conical pocks grouped in a fan and a short splinter trail.
            holes=np.zeros_like(d); ridges=holes.copy()
            a=rng.uniform(-pi,pi)
            for k in range(9+seed%6):
                rr=rng.uniform(.061,.154 if seed%3 else .198)
                if k<4:
                    theta=rng.uniform(-pi,pi); length=r*rng.uniform(.84,1.63)
                else:
                    theta=a+rng.normal(0,.29); length=r*rng.uniform(1.3,2.86)
                px=length*np.cos(theta); py=length*np.sin(theta)
                distance=np.hypot(x-px,(y-py)*rng.uniform(.73,1.39))/rr+.36*j+.28*fine
                holes=np.maximum(holes,np.clip(1-distance*.95,0,1)**.79)
                ridges=np.maximum(ridges,S(.42,.025,abs(distance-.89))*(.51+.97*j))
            relief+=.019*ridges-.104*holes-.042*fracture
            p[ids,3]=p[ids,3]*(1-.79*floor)+relief
            fresh=np.clip(.82*rim+.36*floor+.89*ridges+.96*holes+.25*bowl,0,1)
            self.fresh[ids]=np.maximum(self.fresh[ids],fresh)
            self.cuts[ids]=np.maximum(self.cuts[ids],np.maximum(fracture,.48*holes+.27*floor))
            p[ids,:3]*=(1-.47*fracture-.31*bowl-.41*holes)[:,None]

    def crack(self,p,u,v,mask,x,y,a,length,seed):
        ids=np.flatnonzero(mask&(abs(u-x)<length*1.35)&(abs(v-y)<length*1.35))
        if not len(ids):return
        f=fissure(u[ids],v[ids],x,y,a,length,.047,np.random.default_rng(seed))
        p[ids,3]-=.039*f
        p[ids,:3]*=(1-.45*f)[:,None]
        self.cuts[ids]=np.maximum(self.cuts[ids],np.sqrt(f))

    def plaster(self,p,patch,u,v):
        # Crazing in the repair coat along warped, intersecting shrinkage lines
        grid=np.minimum(cell(u+.32*v+.16*self.scale,.49),
                        cell(v-.39*u+.105*self.chip+.14*self.scale,.58))
        craze=S(.041,.0,grid)*patch*S(-.22,.13,self.breaks+.4*self.grit)
        torn=4*patch*(1-patch)
        p[:,3]+=patch*(.052*self.breaks+.027*self.scale-.018)-.022*craze-.018*torn
        p[:,:3]*=(1-.31*craze+.11*torn)[:,None]
        self.fresh=np.maximum(self.fresh,.6*torn)
        self.repair=patch

    def red_base(self,p):
        x,y,z,s,u,f=self.x,self.y,self.z,self.side,self.lat,self.face
        flat=abs(self.up)>.65
        U=np.where(flat,x,u); V=np.where(flat,y,z-1.10)
        wall=(z>1.1)&(z<6.10)&(f<8.4)
        plinth=(~wall|(z<1.56))&~((s<1.92)&(z<4.2)&wall)
        door=(f>8.38)&(s<1.51)&(z<=3.81)&(z>=.59)&(f<8.6)
        # Reconstruct the core and cement footprints from A's exact layer blend.
        # Cached inputs are the world-projected tiles from the parent painter.
        ah=self.heights['granite']; bh=self.heights['brick_red']
        ch=self.heights['concrete_board']
        b,j=self.breaks,self.chip
        strike=np.where(x<y,-u,u)
        q,be,st=joints(U+2.075*.5,V,2.075,.833333,j)
        wound=1-np.minimum(np.hypot((strike+6.85)/2.75,(z-2.17)/2.35),np.hypot((strike-2.5)/1.44,(z-4.83)/1.25))
        wound+=.46*b+.27*j+.22*be+.29*self.block+np.where(abs(y)>abs(x),.12,-.07).astype('f')
        core=hblend(ah*.3,bh*.4,.5+wound-.89,.11)*wall
        patch=((u>4.9+.3*b)&(z<2.58+.33*b+.2*j)&(u<7.6+.4*j)|
               (u< -2.05)&(u> -3.72)&(z>4.3+.38*b)&(z<5.53+.42*j))&wall
        fill=patch*hblend(ah,ch,.65+b*.65+j*.47,.12)
        solid=(1-core)*(1-fill)*(~door)
        self.granite=solid
        self.courses(p,U+2.075*.5,V,2.075,.833333,weight=solid*(~plinth))
        block=self.block_roughness
        self.courses(p,U,np.where(flat,V,z-.6),1.46,1.02,weight=solid*plinth)
        self.block_roughness+=block
        self.decay(p,solid)
        # Abraded polish, clustered shallow scoring across the steps and socle
        trace=V+.41*U+.064*self.scale
        score=S(.039,.001,cell(trace,.31))*S(.13,.41,self.spots+b+.38*j)*solid
        p[:,3]-=score*.012
        p[:,:3]*=(1+.14*score)[:,None]
        self.shine=score
        brick=core*(1-fill)
        row=level(z,.22); col=level(u+.235*(row%2),.47)
        mortar=S(.046,.009,np.minimum(cell(z,.22),cell(u+.235*(row%2),.47))+.017*j)
        missing=S(.79,.84,hash2(col,row,69))
        p[:,3]-=brick*(.084*missing+.024*mortar+.015)
        p[:,:3]*=(1-brick*(.36*missing+.21*mortar))[:,None]
        self.joint=np.maximum(self.joint,brick*mortar)
        self.plaster(p,fill,u,z)
        self.dry=np.maximum(brick,fill)
        sides=np.where(abs(y)>=abs(x),np.where(y<0,0,2),np.where(x<0,1,3))
        for i,hits in enumerate(wall_hits):
            self.impacts(p,u,z,wall&(sides==i),hits)
        self.crack(p,u,z,(sides==0)&wall,-2.36,5.94,-1.33,3.8,29)
        self.crack(p,u,z,(sides==1)&wall,-7.3,1.42,.97,4.2,38)
        self.crack(p,x,y,flat&(z<1.1),-8.2,-9.6,.24,5.1,74)
        hardware=S(.085,.04,np.hypot(s-.21,z-2.13))*door
        self.bare=hardware
        self.oxide=door*(1-hardware)
        self.soot=S(2.07,1.2,s)*S(3.75,4.32,z)*S(6.52,4.35,z+.84*b)
        self.metalwork(p,s,z-.8,.75,.92,door,.53)

    def landing(self,p):
        r=self.r; z=self.z
        radial=(self.up>.65)&(z>11.5)
        self.granite=np.where(radial,((r>6.38)|(r<4.2))*1.,.51)
        self.courses(p,self.x,self.y,1.53,.92,weight=~radial)
        primary=self.block_roughness
        self.courses(p,self.angle*32/(2*pi)*1.18,r-4,1.18,1.2,32,weight=radial)
        self.block_roughness+=primary
        self.decay(p,.23+.69*S(-.18,.24,self.spots+.41*self.breaks))
        self.crack(p,self.x,self.y,radial,-1.19,-3.45,-2.26,4.16,12)
        self.crack(p,self.x,self.y,~radial,-6.1,-7.97,1.03,3.7,66)

    def arcade(self,p):
        x,y,z,r=self.x,self.y,self.z,self.r
        inside=self.slot==0
        drum=inside&(r<4.75)
        trim=((z>10.59)|(z<7.22)|inside)&~drum
        axis=np.rint(self.angle*8/pi)*pi/8
        phase=np.arctan2(y-6.3*np.sin(axis),x-6.3*np.cos(axis))
        pier=~trim&~drum
        self.granite=trim.astype('f')
        self.courses(p,phase*.46+np.rint(axis*8/pi)*4,z-6.94,4.,.915,
                     stagger=0,weight=pier,depth=.82)
        protect=S(.07,.34,p[:,5])
        self.courses(p,self.angle*7+pi*7/32,z-10.9,14*pi/32,1.02,32,0,(trim&(z>10.9))*(1-protect))
        self.decay(p,(~drum)*(1-protect)*(.61+.39*S(-.4,.15,self.spots)))
        self.bare=S(.33,.56,p[:,5])
        self.glass=drum*(1-S(.45,.87,p[:,4]))*(1-self.bare)
        self.dry=drum*S(.48,.88,p[:,4])
        p[:,3]+=self.dry*(.026*self.scale-.012)
        p[:,3]+=self.glass*.005*self.scale

    def drums(self,p):
        u,z=self.cylinder(0,0,2.77)
        ht=self.heights['plaster_grey']; hb=self.heights['ashlar_brown']
        b,j=self.breaks,self.chip
        q,be,st=joints(u+pi*2.77,z-13,2*pi*2.77/10,1.,j,wrap=10)
        fix=np.minimum(np.hypot(u+6.6,(z-20.37)*1.03),np.hypot(u+3.1,(z-33.12)*1.23))
        fill=S(.98,.86,fix+.65*b+.37*j-.25*be+.15)*hblend(hb,ht,.72+.66*b+.22*j,.12)
        self.granite=np.maximum((z<13.4)|(z>=36),S(.31,.24,cell(z-13,6)))
        self.courses(p,u+pi*2.77,z-13,2*pi*2.77/10,1.,10,weight=1-fill,depth=.9)
        self.decay(p,(1-fill)*(.45+.52*S(-.23,.22,self.breaks-.48*self.spots)))
        self.plaster(p,fill,u,z)
        self.dry=fill
        self.impacts(p,u,z,self.r>2,shaft_hits)
        self.crack(p,u,z,self.r>2,-2.9,17.41,-1.74,4.75,22)
        self.crack(p,u,z,self.r>2,1.7,31.38,.99,4.73,88)
        self.crack(p,u,z,self.r>2,-7.6,22.53,.77,4.36,71)

    def metalwork(self,p,u,v,w,h,mask,strength=1.):
        # Rolled seams, one raised edge, stamped rivets and dents in the web.
        a=u%w
        hem=np.minimum(cell(u,w),cell(v,h))
        seam=S(.047,.004,hem)
        lift=S(.17,.028,a)*(.42+.68*S(-.21,.26,self.breaks))
        bolt=np.hypot(cell(u-.105,w),cell(v-.14,h*.5))
        boss=S(.067,.029,bolt)
        bruise=S(.12,.43,self.scale+.39*self.breaks+.41*self.chip)
        dent=bruise**1.5
        p[:,3]+=mask*strength*(.031*lift-.024*seam+.03*boss-.034*dent
                              -.009*S(.031,0,abs(bolt-.069))+.007*self.scale)
        p[:,:3]*=(1+mask*strength*(.14*lift-.23*seam+.17*boss-.084*dent))[:,None]
        self.joint=np.maximum(self.joint,mask*seam)
        self.shine=np.maximum(self.shine,mask*boss)

    def bronze(self,p,plaque):
        z=self.z
        if plaque:
            self.metalwork(p,self.side-3.,z-2.4,3.2,2.4,1.,.82)
            self.bare=S(.432,.537,p[:,5])
        else:
            gilt=self.slot==2
            collar=gilt&(z<38.)
            self.metalwork(p,self.angle*2.8,z-17.5,2*pi*2.8/24,1.5,collar)
            fold=cell(self.x+.34*self.y+.18*z,.68)
            lap=S(.044,.003,fold)*gilt*(~collar)*S(.09,.45,self.spots+self.breaks)
            p[:,3]+=.01*self.scale+.008*self.chip-.013*lap
            self.bare=S(.50,.56,p[:,5])
        self.oxide=1-self.bare
        self.gilt=S(.935,.966,p[:,5])
        p[:,3]-=.011*self.oxide*S(-.17,.25,self.scale+self.grit)

    def tile(self,name,*args,**kwargs):
        c,h=super().tile(name,*args,**kwargs)
        self.heights[name]=h
        return c,h

    def finish(self,region):
        self.heights={}
        self.gilt=0.
        _,p=next(getattr(self,region)([0]))
        if region in ('metal','plaques'): self.bronze(p,region=='plaques')
        else:
            {'base':self.red_base,'gallery':self.arcade,'terrace':self.landing,
             'shaft':self.drums}[region](p)
        # Reuse A's grime and smoke. Treat thick deposits as dielectrics.
        p=self.weather(p,0)
        z=self.z; a,b,j=self.block,self.breaks,self.chip
        eaves=np.maximum(S(4.5,6.1,z)*S(6.7,6.1,z),S(10.3,11.9,z)*S(12.4,11.9,z))
        eaves=np.maximum(eaves,S(34.,36.,z)*S(37.1,36.,z))
        smoke=S(-2.2,-7,self.x+.18*self.y+a*3+b*2.7+self.streak*.63)*S(.5,3.8,z)*S(16,6,z)
        soot=np.maximum(self.soot,S(.24,.74,.7*smoke+eaves*(.46+.47*self.run)+.29*self.dirt+.26*self.scale))
        ledge=np.maximum(S(4.18,5.92,z)*S(6.21,6.09,z),S(9.,10.87,z)*S(11.37,11.1,z))
        ledge=np.maximum(ledge,(z>13)*S(2.82,5.16,(z-13)%6))
        seep=self.run*self.wall*(.25+.75*ledge)
        wet=S(.28,.69,.66*S(2.28,.31,z+.66*a+.43*b)+.68*self.dirt+.56*seep+.25*self.spots+.17*b)
        dust=np.clip(self.up,0,1)*S(-.43,.31,b+.41*a+.29*j+.36*self.scale)
        film=np.maximum(np.maximum(.95*soot,.92*dust),np.maximum(.86*self.cuts,.68*self.joint))
        metal=(self.bare>.5)&(film<.46)&(self.fresh<.21)
        rub=S(-.24,.38,.72*a+.81*self.spots+.36*b+.23*self.scale+self.block_roughness-.46*self.wear)
        dull=S(.09,.31,self.spots+.6*self.scale+.49*j+.53*self.shine)
        rough=mix(.575+.092*b,.901+.073*j,rub)
        rough=mix(rough,.302+.086*rub+.23*dull,self.granite)
        rough=mix(rough,.294+.117*rub,self.glass)
        rough=mix(rough,.63+.15*rub+.051*j,self.oxide)
        bronze=mix(.475+.15*rub,.298+.124*rub+.056*b,self.gilt)
        rough=mix(rough,bronze-(.126*self.shine+.09*self.wear)*(1-self.gilt),metal)
        rough=mix(rough,.93+.055*j,np.maximum(self.dry,self.joint))
        rough=mix(rough,.954,.93*soot)
        rough=mix(rough,.39+.091*rub,wet)
        rough=mix(rough,.938,dust*.84*(1-wet))
        rough=mix(rough,.952+.04*j,S(.06,.61,np.maximum(self.fresh,self.cuts)))
        p[:,4]=np.clip(np.where(metal,np.minimum(rough,.635-.18*self.gilt),rough),.25,.985)
        p[:,5]=metal
        p[:,:3]*=(1-.105*seep-.055*wet-.058*soot+.061*self.spots)[:,None]
        p[:,:3]=mix(p[:,:3],tint((149,132,108),1+.23*b+.18*j),dust*.125)
        stone=tint((165,143,115),1+.28*j+.21*self.grit-.32*self.cuts)
        p[:,:3]=mix(p[:,:3],stone,np.clip(self.fresh*.66,0,.9))
        # Keep A's hue and low values; shoulder on pale stone and gold.
        lum=luma(p[:,:3])
        high=np.maximum(lum-.403,0)
        target=lum-high+.153*(1-np.exp(-high/.193))
        p[:,:3]*=(target/np.maximum(lum,.001))[:,None]
        return p

def cavity(g,height):
    # Mask-normalised local means, avoiding zero-height gutters around islands.
    H=g.field(height); M=g.mask.astype('f')
    shadow=np.zeros_like(height)
    for radius,gain in ((.035,9.3),(.119,4.7),(.31,1.9)):
        blur=lambda f:cv2.GaussianBlur(f,(0,0),radius*g.size/4096*52)
        mean=blur(H)[g.mask]/np.maximum(.001,blur(M)[g.mask])
        shadow+=np.clip(mean-height-.001,0,.055)*gain
    return g.ao*np.exp(-np.minimum(.89,shadow))

def report(g,region,var):
    def read(k):
        a=cv2.imread(ROOT+'work/column/out/'+var+'_'+k+'.png')
        return a[g.mask][:,::-1].astype('f')/255
    n=read('N')*2-1
    slope=np.hypot(n[:,0],n[:,1])/n[:,2]
    lum=luma(read('BC'))
    rough,ao,metal=read('RAOM').T
    for i,k in enumerate(names+['overall']):
        m=region==i if i<6 else region>=0
        pct=lambda a:np.round(np.percentile(a[m],[5,50,95]),3)
        print(var,k,'slope',round(float(slope[m].mean()),4),pct(slope),'lum',pct(lum),
              'rough',pct(rough),'metal',round(float(metal[m].mean()),3),flush=True)
    print('max lum',lum.max(),'mean AO',ao.mean(),'baked',g.ao.mean(),'fractional metal',np.mean((metal>0)&(metal<1)),flush=True)

names=['metal','plaques','base','terrace','gallery','shaft']
def main(size):
    start=time.monotonic()
    g=Geo('column',size)
    region=topology(g)
    p=np.empty((len(region),6),'f')
    print(size,len(region),flush=True)
    for i,name in enumerate(names):
        ids=np.flatnonzero(region==i)
        for idx in np.array_split(ids,max(1,int(np.ceil(len(ids)/600000)))):
            p[idx]=Finish(g,idx).finish(name)
        print(name,round(time.monotonic()-start,1),flush=True)
    Patch.textures.clear()
    lmlib._T.clear()
    gc.collect()
    ao=cavity(g,p[:,3])
    p[:,:3]*=(1-.052*(1-ao/np.maximum(.01,g.ao)))[:,None]
    assert np.isfinite(p).all()
    g.save('A2',p[:,:3],p[:,3],p[:,4],p[:,5],ao=ao,max_slope=1.4,name='Swedish Red - relief')
    del p
    report(g,region,'A2')
    print('elapsed',time.monotonic()-start)
if __name__=='__main__': main(int(sys.argv[1]) if len(sys.argv)>1 else 4096)
