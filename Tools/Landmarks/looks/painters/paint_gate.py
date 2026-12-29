"""Brandenburg Gate. python -B work/gate/paint_gate.py 2048 ABC
Preview notes, first game / near
 A: plain plaster and pale loose debris. Open the brick skin low down, add a
    dado, darken and vary fallen blocks, and keep the roof patina less blue.
 B: hard to read the brick in the shadow. Enlarge the bond and bring out
    the capitals, dressed trim and pale newly split material against burnt stone.
 C: olive runs in one stripe, cement obscures the drums. Break the paint into
    irregular angular fields and restrict the cement to impact repairs.
 Shared: interrupt the cigar-like dark rings, strengthen rain tails, give the
    edge of the sheet roof a folded cap and vary dust coverage.
Second game / low
 A: bare red walls too close to B. Save more lime near the broken lodge and
    shift its brick toward chestnut. Keep the copper runoff near the attic.
 B: hard to read the brick courses, bars too orange. Match relief to the 52
    bed joints per repeat and use more heat damage around passage heads.
 C: chip the too-neat bands on the lower storey and add rough patch edges.
 Shared: overlapping faces at 19.305 m still self-shadow in the preview.
    Do not alter source topology or bake lighting to counteract this.
Third comparison / near
 A: copper statue competes with the roof, deepen its verdigris. Vary the
    wetting on the bottom drums.
 B: mortar reads in raking light but has long bright lines. Break up lime
    bedding and let a little more tone through in the blackened shafts.
 C: zinc sheets look equally aged. Add newer seamed patches on the eastern
    lodge and at the edge of the blast, plus a damp greenish plinth.
All dimensions are metres. Palette entries are sRGB, heights are signed.
"""
import os,sys,time,copy,functools
for key in ('OMP_NUM_THREADS','MKL_NUM_THREADS','NUMEXPR_NUM_THREADS','OPENBLAS_NUM_THREADS'):
    os.environ[key]='1' if key!='OMP_NUM_THREADS' else '4'
sys.path.insert(0,os.path.abspath(os.path.join(os.path.dirname(__file__),'../../lib')))
from lmlib import *
cv2.setNumThreads(3)
start=time.monotonic()
def log(*a): print(round(time.monotonic()-start,1),*a,flush=True)
def band(x,period):
    return abs((x+period*.5)%period-period*.5)
def rand(a,b):
    # Discrete keyed blocks, constant across islands.
    return table[a.astype('i')%256,b.astype('i')%256]
table=np.random.default_rng(413).random((256,256),dtype='f')-.5
@functools.lru_cache(None)
def source(name,size):
    # Area filter before projection. Normalize once per source, never per chunk.
    root=ROOT+'tiles2k/'+name
    c=cv2.imread(root+'_c.png'); h=cv2.imread(root+'_h.png',-1)
    sz=(size,round(size*c.shape[0]/c.shape[1]))
    c=cv2.resize(c,sz,interpolation=cv2.INTER_AREA)[...,::-1].astype('f')
    h=cv2.resize(h,sz,interpolation=cv2.INTER_AREA).astype('f')/32767.5-1
    return c/c.mean((0,1),dtype=np.float64).astype('f'),h
class Region(Geo):
    def _lod(self,name,tx):
        return source(name,self.res)
    def sub(self,m):
        r=copy.copy(self)
        r.pos=self.pos[m]; r.nor=self.nor[m]
        return r
    def sample(self,m,n,width,offset=(0,0),wrap=None):
        r=self.sub(m)
        r.res=round(width*self.size*28.4/4096)
        plane=None if wrap is None else r.cylinder(*[a[m] for a in wrap])
        return r.tile(n,width,offset=offset,plane=plane)
def coords(p):
    return tuple(np.rint((p.T+np.array([[34],[14],[1]],'f'))*5).astype('i'))
def damage(g):
    # Distances to actual fracture geometry, plus deposition below exposed bars.
    shape=(340,145,132)
    d=np.ones(shape,np.uint8)
    d[coords(g.pos[g.slot==1])]=0
    dist=nd.distance_transform_edt(d).astype('f')*.2
    r=np.zeros(shape,'f')
    r[coords(g.pos[g.slot==3])]=1
    r=nd.maximum_filter(r,size=(3,3,1))
    for k in range(shape[-1]-2,-1,-1):
        r[:,:,k]=np.maximum(r[:,:,k],r[:,:,k+1]*.90)
    return nd.gaussian_filter(dist,.65),nd.gaussian_filter(r,(.65,.65,.5))
def spatial(g,dm):
    x,y,z=g.pos.T
    X,Y=abs(x),abs(y)
    g.dist,g.drip=[nd.map_coordinates(a,(g.pos.T+np.array([[34],[14],[1]],'f'))*5,order=1) for a in dm]
    g.broad=g.noise(6.6,9,3)
    g.mid=g.noise(2.15,21,3)
    g.grit=g.noise(.49,18,2)
    g.rain=g.noise(.39,17,2,stretch=(1,1,8))
    g.fume=g.noise(1.33,30,3,stretch=(1,1,3))
    # Shafts taper from .85 to .75, with smaller porticoes at the ends.
    wing=X>18
    cx=np.where(wing,20+2.05*np.clip(np.rint((X-20)/2.05),0,5),
                 np.where(X<6.45,3.69,np.where(X<12,9.22,14.755))).astype('f')*np.sign(x)
    cy=np.where(wing,-4.15,4.6*np.sign(y)).astype('f')
    rad=np.where(wing,.41,.81).astype('f')
    g.wrap=(cx,cy,rad)
    g.shaft=(np.abs(np.hypot(x-cx,y-cy)-rad)<.105)&(z>np.where(wing,.5,.3))&(z<np.where(wing,7,12.8))
    g.shaft&=((x-cx)*g.nor[:,0]+(y-cy)*g.nor[:,1]>.62*rad)
    g.u,g.v=g.cylinder(cx,cy,rad)
    g.upright=(abs(g.nor[:,0])>.997)|(abs(g.nor[:,1])>.997)|(abs(g.up)>.997)

def paint(g,V):
    A,B,C=V=='A',V=='B',V=='C'
    def pick(*p): return p['ABC'.index(V)]
    x,y,z=g.pos.T
    X,Y=abs(x),abs(y)
    wing=X>18
    nx,ny,nz=g.nor.T
    u=np.where(abs(nx)>abs(ny),y,x)
    v=np.where(abs(nz)>.72,y,z)
    u=np.where(abs(nz)>.72,x,u)
    stone,br,cu,bar=[g.slot==k for k in range(4)]
    cx,cy,r=g.wrap
    up=smooth(.52,.98,nz)
    large,mid,chip,rain,fume=g.broad,g.mid,g.grit,g.rain,g.fume
    salt=chip-.5
    loss=1-smooth(.10,1.3,g.dist)
    # Distinguish fallen material from the surviving side walls, slab and shafts.
    floor=stone&(z<.51)&g.upright&((abs(z-.3)<.012)|(abs(z-.15)<.012)|(abs(z-.50)<.012)|(z<.02))
    rubble=stone&~floor&~g.shaft&((~g.upright&((z<3.15)|(Y>5.72)|(wing&(z<6.9))))|((Y>6.43)&(z>.01)))
    roof=stone&(nz>.96)&(((abs(z-9.8)<.012)&wing)|((abs(z-19.30)<.012)|(abs(z-20)<.012)|(abs(z-20.71)<.012)|(abs(z-21.31)<.012)))
    shaft=stone&g.shaft
    cap=stone&~rubble&np.where(wing,(z>=7)&(z<8)&(y< -3.48),(z>=12.8)&(z<13.8)&(Y>3.54))
    frieze=stone&~shaft&~rubble&np.where(wing,(z>=8)&(z<9),(z>=15)&(z<16.30))
    fascia=stone&(z>17.25)&(z<18.75)&(Y>=5.08)&(X<8.6)
    lip=stone&~rubble&np.where(wing,(z>=9)&(z<9.41),((z>=16.3)&(z<16.91))|((z>=19)&(z<19.29)))
    wall=stone&~floor&~rubble&~shaft&~cap&np.where(wing,(z<8)&(y> -3.35),(z<13.79)&(Y<4.24))
    foot=(shaft|wall)&(z<np.where(wing,1.42,1.66))
    main=stone&~floor&~rubble&~roof&~shaft
    core=br|rubble
    col=np.zeros_like(g.pos); H,R,M,occ=np.zeros((4,len(x)),'f')
    def tex(m,key,w,off=(0,0),wrap=None):
        return g.sample(m,key,w,off,wrap)
    def layer(m,c,h,rough,metal=0,cavity=0):
        col[m]=c; H[m]=h; R[m]=rough; M[m]=metal; occ[m]=cavity
    def dyed(t,p,contrast=1):
        return rgb(*p)*np.clip(1+(t-1)*contrast,.36,1.68)
    def courses(m,w,ht,start=0):
        a,b,wear=u[m],v[m]-start,salt[m]
        row=np.floor(b/ht)
        a=a+(row%2)*w*.49+.2
        t=rand(np.floor(a/w),row)
        d=np.minimum(band(a,w),band(b,ht))+.065*wear
        joint=1-smooth(.009,.088,d)
        arris=smooth(.055,.105,d)*(1-smooth(.105,.175,d))
        return t,joint,arris
    # Saw-cut facing and broken ashlar. Offset the underlying pores across courses.
    t,h=tex(main,'granite',5.7)
    t2,h2=tex(main,'plaster_grey',8.8,(1.2,3))
    k=mid[main]
    q,j,e=courses(main,pick(1.68,2.1,1.92),pick(.76,.92,.79),13.80)
    f=mix(t,t2,k); relief=mix(h,h2,k)
    face=pick((160,131,92),(86,87,92),(164,162,149))
    c=dyed(f,face,1.34)*(1+.34*q-.35*j+.08*e)[:,None]
    layer(main,c,.021*relief+.016*q-.031*j+.004*e,.755+.1*q+.09*j,0,j*.22)
    # Shafts are single drums with circular fluting. Integer wrap of the stone texture.
    m=shaft
    big=~wing[m]
    angle=g.u[m]/r[m]
    ts=np.zeros_like(col[m]); hs=np.zeros_like(z[m])
    for largecol,radius in [(True,.81),(False,.41)]:
        idx=m&((~wing)==largecol)
        if idx.any():
            ts[big==largecol],hs[big==largecol]=tex(idx,'plaster_grey',2*np.pi*radius,(0,.24),g.wrap)
    step=np.where(big,1.114,.807).astype('f')
    b=z[m]-np.where(big,1.66,1.42).astype('f')
    row=np.floor(b/step)
    q=rand(np.round(cx[m]*10)+np.sign(y[m])*87,row)
    j=(1-smooth(.003,.084,band(b,step)+salt[m]*.058))*(.56+.44*mid[m])
    groove=(.5+.5*np.cos(angle*np.where(big,16,10).astype('f')))**2
    groove*=smooth(.2,.52,b)*smooth(0,.35,np.where(big,12.8,7)-z[m])
    c=dyed(ts,pick((177,146,102),(81,80,79),(177,176,160)),1.28)
    layer(m,c*(1+.29*q-.33*j-.125*groove)[:,None],.019*hs+.013*q-.031*j-.023*groove,.74+.1*q+.07*groove,0,.24*j+.08*groove)
    # Dressed granite plinth, crowning blocks and projecting cornices
    for m,p,base in [(foot,pick((87,81,73),(115,103,88),(77,83,80)),.3),
                     (lip,pick((102,87,70),(189,174,144),(113,122,116)),16.3),
                     (cap,pick((178,157,120),(182,166,135),(153,149,130)),12.8)]:
        t,h=tex(m,'granite',4.2,(2,1.8))
        j=1-smooth(.01,.08,band(z[m]-base,.68 if m is foot else .54)+.03*salt[m])
        j=np.where(shaft[m]|(m is cap),j,np.maximum(j,1-smooth(0,.08,band(u[m],1.75))))
        layer(m,dyed(t,p,1.7)*(1-.32*j)[:,None],.024*h-.023*j,.62+.08*j,0,j*.18)
    # Doric frieze: recessed metopes between fluted triglyphs, with a moulded bed.
    for m,tone,trim,high in [(frieze,pick((94,76,57),(76,67,61),(107,115,100)),pick((154,130,94),(166,148,116),(164,157,132)),False),
                             (fascia,pick((128,109,80),(70,67,64),(153,145,127)),pick((166,143,109),(136,125,103),(93,99,88)),True)]:
        t,h=tex(m,'concrete_dark',5.3)
        w=np.where(wing[m],2.05,2.76).astype('f') if not high else 4.12
        h0,h1=(17.25,18.75) if high else (np.where(wing[m],8.,15.).astype('f'),np.where(wing[m],9.,16.3).astype('f'))
        a=band(u[m],w); b=np.minimum(z[m]-h0,h1-z[m])
        d=np.minimum(a-(.14 if high else .36),b-.14)+salt[m]*.047
        raised=1-smooth(-.04,.04,d)
        flutes=(1-smooth(.014,.062,band(a,.205)))*smooth(.08,.2,b)*(1-smooth(.27,.34,a))*(not high)
        cut=1-smooth(.012,.092,abs(d-.07))
        c=mix(dyed(t,tone,1.1),dyed(t,trim),raised)
        layer(m,c*(1-.33*flutes-.32*cut)[:,None],.014*h+.044*raised-.024*flutes-.013*cut,.78-.09*raised,0,.17*cut+.18*flutes)

    # Lime parging on passage walls. Heat and impact separate it from brick infill.
    m=wall&~foot
    bond=pick(.244,.28,.255)
    t,h=tex(m,'brick_red',52*bond,(1.71,.76))
    f,l=tex(m,'plaster_grey',7.9,(3.4,.8))
    b=dyed(t,pick((118,79,56),(143,75,47),(124,101,77)),.92)
    bed=1-smooth(.006,.058,band(z[m]+.76,bond)+salt[m]*.022)
    b=mix(b,rgb(*pick((147,129,99),(173,142,115),(153,138,111))),bed*(.40+.58*mid[m]))
    h=np.clip(h*.63-bed,-1,1)
    p=dyed(f,pick((156,145,116),(122,116,106),(172,169,149)),1.28)
    field=.37*large[m]+.26*mid[m]+.14*chip[m]+.13*fume[m]+.1*rain[m]
    # Salt damage and remnants of a contrasting mineral-painted dado
    dado=smooth(-.035,.035,3.8+.06*salt[m]-z[m])
    p=mix(p,dyed(f,pick((105,110,92),(91,87,79),(130,123,101)),1.42),dado)
    score=field-.13*dado-.38*loss[m]+.09*(z[m]>8)-pick(.065,.14,.12)*(x[m]<-12)
    plaster=hblend(.34*h,.27*l,score+pick(.115,-.03,.22),.092)
    edge=4*plaster*(1-plaster)
    layer(m,mix(b,p,plaster)*(1-.32*edge)[:,None],mix(.019*h-.037,.012*l,plaster),.8+.085*plaster,0,.19*edge+.23*np.maximum(0,-h)*(1-plaster))
    if C:
        # Field-painted lower storey: overlapping angled bands of grey-green distemper.
        m=(wall|shaft)&~foot
        a=x[m]+.38*y[m]
        top=8.35+1.9*np.sin(.36*a)+.63*np.cos(.87*a)+salt[m]*.32
        cutoff=smooth(-.04,.04,top-z[m])
        wave=band(a+1.03*z[m]+abs(band(z[m]+a*.33,8.)-2)*1.13+.54*salt[m]+mid[m],7.65)
        stripe=1-smooth(1.34,1.48,wave)
        stripe*=smooth(.35,.44,large[m]+.24*mid[m])
        k=cutoff*hblend(-H[m]*5,salt[m]*.46,.805-.33*loss[m]-.29*mid[m]-.15*chip[m],.087)
        H[m]+=.012*k
        pat=mix(np.broadcast_to(rgb(72,81,66),col[m].shape),rgb(135,126,97),stripe)
        col[m]=mix(col[m],pat*(.19+1.3*luma(col[m]))[:,None],k)
        R[m]=mix(R[m],.84,k)
    # Loss of veneer and carried-out repairs on the lintels.
    m=(main&~wall&~cap&~lip)|shaft
    t,h=tex(m,'concrete_board' if C else 'stone_core',5.8,(1.2,2.1))
    score=.57*loss[m]+.18*mid[m]+.20*chip[m]+.09*large[m]-.14
    if C: score+=.092*(mid[m]>.5)
    k=hblend(H[m]*6,h*.32,score,.09)
    p=dyed(t,pick((128,100,75),(123,93,72),(105,103,96)),.92)
    edge=4*k*(1-k)
    col[m]=mix(col[m],p,k)*(1-.27*edge)[:,None]
    H[m]=mix(H[m],h*.024+(.028 if C else -.041),k)
    occ[m]=mix(occ[m],.19*np.maximum(-h,0),k)+.16*edge
    R[m]=mix(R[m],.88,k)
    # Loose rubble and split faces are unpainted throughout.
    m=core
    t,h=tex(m,'rubble_stone',4.85)
    f,l=tex(m,'rubble_brick',3.65,(1.43,.5))
    k=hblend(h*.48,l*.48,mid[m]*.67+large[m]*.33+pick(-.07,.02,-.02),.14)
    c=mix(dyed(t,pick((164,139,107),(191,166,136),(143,134,115)),.83),
          dyed(f,pick((125,89,67),(141,81,56),(120,97,77)),.89),k)
    r0=mix(h,l,k)
    layer(m,c*(1+.37*(large[m]-.5)+.09*br[m]-.28*rubble[m])[:,None],.043*r0-.043-.016*k,.91-.07*r0,0,.3*np.maximum(-r0,0))
    # Stone steps with inset lanes of dark setts
    m=floor
    t,h=tex(m,'setts',6.9)
    f,l=tex(m,'granite',4.7)
    q,j,e=courses(m,1.3,.81)
    lane=(abs(y[m])<5.24)&(np.minimum(abs(X[m]-6.45),X[m])<1.85)
    p=dyed(f,pick((128,117,99),(113,108,101),(136,133,122)),1.53)
    layer(m,mix(p*(1+.25*q-.32*j)[:,None],dyed(t,(89,85,79)),lane),
          mix(.02*l-.028*j,.029*h,lane),.69-.12*lane,0,.2*mix(j,np.maximum(0,-h),lane))
    # Standing seams with alternate transverse laps and panel-to-panel changes
    m=roof
    a,b=x[m],y[m]
    pitch=pick(.82,1.06,.735)
    ix=np.floor(a/pitch); b=b+(ix%2)*1.48
    q=rand(ix,np.floor(b/3.16))
    seam=1-smooth(.02,.114,band(a,pitch))
    lap=1-smooth(.007,.088,band(b,3.16))
    t,h=tex(m,'concrete_dark',5.6)
    f,l=tex(m,'rust_steel',3.8,(2,1.4))
    patina=hblend(.25*h,.28*l,.47*large[m]+.33*mid[m]+.2*chip[m]+.24*q+pick(.105,.025,-.13),.18)
    p=dyed(t,pick((67,72,65),(66,66,65),(108,122,133)),1.05)
    oxid=dyed(f,pick((80,121,104),(135,70,40),(114,86,66)),.61)
    layer(m,mix(p,oxid,patina)*(1+.37*q-.33*seam-.25*lap)[:,None],
          .012*h+.047*seam+.024*lap+.014*q+.01*patina,.43+.31*patina,.72*(1-patina),.17*seam+.1*lap)
    if C:
        # Newer galvanised sheets: whole standing-seam bays down to the lap.
        replaced=((x[m]>21)&(ix<33)&(b>0)&(b<3.16))|((ix>=6)&(ix<=8)&(b<0)&(b>-3.16))
        col[m]=mix(col[m],dyed(t,(134,140,142),.83)*(1-.39*seam-.21*lap)[:,None],replaced)
        R[m]=mix(R[m],.39+.10*lap,replaced)
        M[m]=mix(M[m],.81,replaced)
        H[m]+=.026*replaced
    # Lead edge roll and dirty collar along raised steps
    border=np.where(wing[m],np.minimum(4.14-abs(y[m]-.2),5.78-abs(X[m]-25.1)),
            np.select([z[m]<19.5,z[m]<20.2,z[m]<21],
            [np.minimum(5.3-Y[m],13.9-X[m]),np.minimum(4.4-Y[m],7.6-X[m]),
             np.minimum(3.8-Y[m],5.6-X[m])],np.minimum(2.8-Y[m],3.3-X[m])))
    roll=1-smooth(.18,.26,border)
    H[m]+=.031*roll
    col[m]*=(1-.36*roll+.24*(1-smooth(.03,.094,abs(border-.24))))[:,None]
    for m,bronze in [(cu,True),(bar,False)]:
        t,h=tex(m,'rust_steel',2.45)
        k=hblend(h*.4,salt[m]*.4,.32*mid[m]+.42*chip[m]+.26*large[m]+.105,.18)
        p=dyed(t,(91,70,44) if bronze else (76,74,71),.61)
        o=dyed(t,pick((65,111,92),(62,103,94),(72,112,97)) if bronze else (111,63,38),.68)
        layer(m,mix(p,o,k),.013*h+.009*k,.39+.39*k,.93*(1-k))
    # Rain, soot and rubble dust. Restrict runoff to faces below ledges.
    edge=g.edge*smooth(.28,.76,g.ao)
    ledge=np.where(wing,np.where(z<8,8,9.8),np.where(z<13.8,13.8,np.where(z<16.3,16.3,19.3)))
    below=np.maximum(ledge-z,0).astype('f')
    streak=smooth(.41,.96,rain)*(.32+.68*fume)*np.exp(-below/3.8)*g.wall
    rim=smooth(.54,.91,rain)*np.exp(-below*1.35)
    ground=smooth(2.4,.15,z+.45*salt+.6*(mid-.5))
    wet=ground*(.35+.55*fume+.10*rain)+.28*(1-g.ao)*mid
    burnt=smooth(.31,.86,.51*fume+.25*large+.24*mid+.32*loss)
    east=smooth(-19,13,x)
    smoke=((.22+.78*burnt)*(.49+.51*(1-east))*(.32+.68*smooth(0,10,z)))
    smoke+=.46*loss*(1-up)+.37*rim+.22*streak
    # Smoke plumes over the two passage heads, heavier on the collapsed side.
    head=smooth(12.1,13.85,z)*smooth(17.2,14.4,z)*smooth(4.17,5.1,Y)
    plume=np.maximum(smooth(3.2,.35,abs(x+6.6)),.68*smooth(3.1,.35,abs(x-.5)))
    smoke+=head*plume*(.42+.82*fume)*pick(.6,1.3,.44)
    smoke=np.clip(smoke,0,1)*np.where(core,.32,1).astype('f')*(~(cu|bar))
    col*= (1+.27*(large-.5)+.18*(mid-.5)+.13*salt+.10*(east-.5)-.52*streak)[:,None]
    # projecting trim stays lighter, soot collects in the reveals
    if B: smoke*=np.where(cap|lip|wall,.54,1.)
    col=mix(col,rgb(39,35,32),smoke*pick(.49,.86,.43))
    col*= (1-.37*wet)[:,None]
    moss=wet*smooth(.5,.8,mid*.4+rain*.28+chip*.32)*pick(.75,.49,.92)
    col=mix(col,rgb(65,68,42),moss)
    spill=streak*smooth(8,3,X)*smooth(12,18,z)
    col=mix(col,rgb(60,93,79),np.minimum(1,spill*1.29)*stone)
    rust=g.drip*(.32+.61*rain)*g.wall*(~(cu|bar))
    col=mix(col,rgb(108,58,32),rust)
    dust=up*np.clip(.07+.13*mid+.21*loss+.19*edge,0,.72)*(~(cu|bar))
    col=mix(col,rgb(*pick((169,149,119),(147,125,104),(169,159,138))),dust)
    col*=((.86+.14*g.ao)*(1+.21*edge))[:,None]
    H+=.007*edge-.009*loss*chip
    R+=.08*smoke-.19*wet-.09*streak+.10*salt
    R=mix(R,.91,dust)
    M*=1-dust
    # Coplanar top faces in the source occlude each other even under open sky.
    ao=g.ao.copy()
    twin=roof&(abs(z-19.30)<.012)&((Y>4.42)|((X>7.68)&(Y>2.32)))
    ao[twin]=np.maximum(ao[twin],.76)
    return np.clip(col,.085,.79),H,np.clip(R,.24,.98),M,ao*np.clip(1-occ,.48,1)

if __name__=='__main__':
    size=int(sys.argv[1]); variants=sys.argv[2]
    g=Region('gate',size)
    log(size,len(g.pos))
    dm=damage(g)
    out={v:np.empty((len(g.pos),7),'f') for v in variants}
    for i in range(0,len(g.pos),620000):
        s=slice(i,i+620000)
        t=g.sub(s)
        for key in ('slot','ao','edge','wall','up'): setattr(t,key,getattr(g,key)[s])
        spatial(t,dm)
        for v in variants:
            c,h,r,m,a=paint(t,v)
            out[v][s,:3]=c
            for j,b in enumerate((h,r,m,a),3): out[v][s,j]=b

        log('paint',s.stop)
    del t,dm
    for v in variants:
        block=out.pop(v)
        g.save(v,block[:,:3],*block[:,3:].T,name={'A':'Spree Sandstone','B':'Firestorm Brick','C':'Field Distemper'}[v])
        del block
        log('saved',v)
