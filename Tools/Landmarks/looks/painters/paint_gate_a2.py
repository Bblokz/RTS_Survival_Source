"""Spree Sandstone, A2. Run python -B work/gate/paint_gate_a2.py 4096.
A is the palette and layer stack. This pass only writes A2. Distances in metres.

Review notes:
  A clay: weak drum beds and very little variation on the passage walls.
  2K grazing: round pock clusters read as stamps. Sparse, oblique splinter
  chips break these up. Restrict lime crazing to islands of tired plaster.
  4K clay: strong drum and ashlar relief, but the mouldings looked as
  coarse as the fracture core. Reduce their tile displacement between chips.
  4K roof: accents on the raised seams and fasteners disappear in shadow.
  Give exposed crests a narrow polished strip and tighten the bare-metal mask.
"""
from paint_gate import (Region, damage, spatial, paint, rand, band, smooth, mix,
                        rgb, luma, hblend, log, np, nd, cv2, sys, ROOT)
from scipy.spatial import cKDTree

sat=lambda a: np.clip(a,0,1)
def line(d,r):
    return 1-smooth(.09*r,r,abs(d))

# Centres chosen on surviving masonry, avoiding the large modeled holes.
# Last coordinate is radius. Project the bursts onto the nearest real surface.
shells=[
 (-6.14,-5.45,14.48,.67),(5.16,-5.1,17.92,.86),(11.36,-5.45,14.69,.55),
 (3.34,-5.31,7.23,.46),(-4.31,-2.16,9.12,.88),(8.60,-2.5,4.7,.73),
 (25.7,-4.59,8.45,.64),(28.6,4.34,6.3,1.09),
 (-1.84,5.45,14.78,.76),(-6.45,5.1,17.91,.54),
 (4.31,2.1,5.9,.92),(-9.57,5.31,8.72,.44)]
bursts=[
 (-9.58,-5.3,5.5),(-3.88,-5.34,10.36),(3.48,-5.35,3.8),(3.47,-5.31,9.17),
 (8.92,-5.34,8.52),(14.6,-5.34,10.16),(-7.7,-5.45,14.27),
 (-.85,-5.45,14.45),(9.8,-5.35,15.54),(-1.3,-5.1,17.86),
 (3.07,-2.88,6.35),(-4.31,-3.3,3.7),(8.6,-1.7,10.8),
 (22,-4.5,4.27),(26.1,-4.5,3.9),(29.2,-4.59,8.3),
 (25,4.34,4.4),(-25,4.34,3.4),(-3.66,5.38,4.1),(8.9,5.31,6.4),
 (-8.4,5.45,14.6),(5,5.1,17.94),(-14.18,1,6.1),(9.84,3.1,3.56)]

def ordnance(g):
    # Fixed high resolution reference so the study and final atlas match.
    root=ROOT+'work/gate/geo/'
    ref=np.load(root+'pos.npy',mmap_mode='r')[::3,::3]
    ss=np.load(root+'slot.npy',mmap_mode='r')[::3,::3]
    nn=np.load(root+'nor.npy',mmap_mode='r')[::3,::3]
    m=(ss==0)&(abs(nn[:,:,2])<40)
    p=ref[m]; normals=nn[m].astype('f')/127
    tree=cKDTree(p)
    rng=np.random.default_rng(128)
    hits=[]
    for i,point in enumerate(shells+bursts):
        _,j=tree.query(point[:3])
        n=normals[j]
        u=np.array([n[1],-n[0],0],'f'); u/=np.linalg.norm(u)
        v=np.cross(n,u)
        if i<len(shells):
            hits.append((p[j],u,v,point[3],i))
            log('shell',i+1,p[j].round(2))
        tilt=rng.uniform(-.85,.85)
        for k in range(rng.integers(6,15)):
            a,b=rng.normal(size=2)*[.79,.335]
            if i<len(shells): a+=np.sign(a)*point[3]
            target=p[j]+u*a+v*(b+tilt*a)
            d,l=tree.query(target)
            if d>.40 or n@normals[l]<.45: continue
            hits.append((p[l],u,v,rng.uniform(.076,.196),-1))
    return hits

def impacts(g,hits,material,stone_noise,warp):
    # Ragged cone or deep spalled bowl. Fracture rays fork off the main
    # fissure. All distances use the same world coordinates across UV cuts.
    bank=cKDTree(g.pos)
    relief,light,dirt,scorch=np.zeros((4,len(g.pos)),'f')
    for origin,u,v,r,i in hits:
        shell=i>=0
        reach=4.8 if shell else 1.7*r
        ids=np.asarray(bank.query_ball_point(origin,reach),np.int32)
        ids=ids[material[ids]]
        if not len(ids): continue
        p=g.pos[ids]-origin
        a=p@u; b=p@v
        w=stone_noise[ids]; f=warp[ids]
        d=np.linalg.norm(p,axis=1)
        if shell:
            # Fracture continues into the next course, but not through the pier.
            normal=np.cross(u,v)
            face=smooth(.52,.12,abs(p@normal))
            ang=np.arctan2(b,a)
            rr=d/r+.15*np.sin(ang*3+i)+.072*np.cos(ang*7-i)+.33*w+.24*f
            bowl=smooth(1.05,.32,rr)
            rim=line(rr-.91,.24)*smooth(-.36,.21,w+.32*f)
            bed=smooth(.80,.39,rr)
            cut=(.18+.08*r)*bowl+.056*rim+bed*(.135*w+.082*f)
            pale=smooth(1.16,.83,rr)*(.43+.56*w)+.5*rim
            dark=bed*(.38+.48*w)+.21*line(rr-1.10,.10)
            scorch[ids]=np.maximum(scorch[ids],smooth(2.17,.92,rr)*face)
            rng=np.random.default_rng(812+i)
            crack=np.zeros_like(d)
            for k in range(6):
                theta=(k+rng.uniform(-.32,.32))*np.pi/3
                length=rng.uniform(1.35,2.76)*r if k else rng.uniform(3.2,4.5)
                t=a*np.cos(float(theta))+b*np.sin(float(theta))
                l=b*np.cos(float(theta))-a*np.sin(float(theta))
                meander=.075*w+.147*f+.049*np.sin(t*7.7+i)+.023*np.cos(t*18+k)
                x=t/length
                width=(.078 if not k else .059)*(1-.59*sat(x))
                fissure=line(l+meander,width)*smooth(1,.82,x)
                fork=line(l+meander+.53*(t-length*.51),width*.77)
                fissure=np.maximum(fissure,.84*fork*smooth(.48,.54,x)*smooth(.89,.7,x))
                crack=np.maximum(crack,fissure*smooth(.59,.87,t/r))
            cut=(cut+.054*crack)*face
            pale=(pale+.13*crack)*face
            dark=(dark+.69*crack)*face
        else:
            # Oblique splinters leave tapered oval chips among the round pits.
            angle=origin[0]*2.7+origin[2]*1.3
            trans=a*np.sin(angle)+b*np.cos(angle)
            rr=np.sqrt(np.maximum(0,d*d-.56*trans*trans*(r<.133)))/r+.52*w+.2*f
            bowl=sat(1.04-rr)
            rim=line(rr-.84,.39)*smooth(-.31,.24,w+f*.42)
            cut=(.04+.34*r)*bowl+.028*rim
            pale=.93*rim+.42*line(rr-.65,.51)
            dark=.66*smooth(.73,.16,rr)
        relief[ids]=np.maximum(relief[ids],cut)
        light[ids]=np.maximum(light[ids],pale)
        dirt[ids]=np.maximum(dirt[ids],dark)
    return relief,sat(light),sat(dirt),scorch

def refine(g,hits):
    col,H,_,old_m,old_ao=paint(g,'A')
    # Match the selectors and course origins in the original painter exactly.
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

    # A few broad fields control where the stone has actually failed.
    weather=g.noise(1.13,52,3)
    broken=g.noise(.215,42,2)-.5
    warp=g.noise(.76,77,3)-.5
    exposed=g.edge*smooth(.28,.74,g.ao)
    flake_seed=.52*weather+.28*chip+.2*mid+.245*broken
    ledge=np.where(wing,np.where(z<8,8,9.8),np.where(z<13.8,13.8,np.where(z<16.3,16.3,19.3)))
    run=g.wall*np.exp(-np.maximum(ledge-z,0).astype('f')*.49)*smooth(.33,.9,rain+.13*broken)
    damp=smooth(.49,.81,.45*rain+.23*fume+.17*weather+.15*mid+.37*run+
                .39*(1-g.ao)**3+.18*smooth(2.6,.2,z)+.14*broken-.16)
    soot=smooth(.72,.93,.6*fume+.4*large+.18*loss+.18*run+.10*(x<0))
    dust=up*smooth(.28,.74,.50*mid+.30*large+.20*chip+.17*exposed)
    R=.57+.34*smooth(.19,.8,.50*mid+.31*weather+.19*chip+.25*warp-.28*exposed)
    M=np.zeros_like(z)
    fresh,groove,flake=np.zeros((3,len(x)),'f')
    lane=floor&(abs(y)<5.24)&(np.minimum(abs(X-6.45),X)<1.85)
    trim=lip|cap|foot
    blocks=(main&~(wall|frieze|fascia|trim))|(floor&~lane)
    # Beds with patchy pointing. Settling and tilt are keyed per stone, and
    # taper at mortar. Drum tilt is a plane through the cylinder.
    for m in (blocks,shaft&~foot,trim):
        a,b=u[m],v[m]
        drum=shaft[m]
        if m is blocks:
            w=np.where(floor[m],1.3,1.68).astype('f')
            step=np.where(floor[m],.81,.76).astype('f')
            b=b-13.80*(~floor[m]).astype('f')
            a=a+(np.floor(b/step)%2)*w*.49+.2
        elif m is trim:
            w=1.75
            step=np.where(foot[m],.68,.54).astype('f')
            b=z[m]-np.where(foot[m],.3,np.where(lip[m],16.3,12.8)).astype('f')
        else:
            w=1
            step=np.where(wing[m],.807,1.114).astype('f')
            b=z[m]-np.where(wing[m],1.42,1.66).astype('f')
        row=np.floor(b/step)
        ix=np.where(drum,np.round(cx[m]*10)+87*np.sign(y[m]),np.floor(a/w))
        q=rand(ix,row); skew=rand(ix+15,row+4); lean=rand(ix,row+76)
        tilt=np.where(drum,(x[m]-cx[m])*skew+(y[m]-cy[m])*lean,
                     (a%w/w-.5)*skew+(b%step/step-.5)*lean)
        da=np.where(drum|cap[m],1.,band(a,w)); db=band(b,step)
        d=np.minimum(da,db)
        corner=line(da,.21)*line(db,.21)
        n=broken[m]; j=d+.037*n+.032*salt[m]
        gap=line(np.maximum(j,0),.087+.021*warp[m])
        missing=smooth(.27,.75,weather[m]+.38*salt[m]+.18*n)
        chipped=smooth(.62,.76,flake_seed[m]+.20*corner+.23*exposed[m])
        notch=line(d,.19+.095*corner)*chipped
        wash=smooth(.08,.27,d)*smooth(.36,.85,weather[m]+q*.32+warp[m]*.35)
        H[m]+=(.031*q+.029*tilt)*smooth(.014,.093,d)-gap*(.034*missing-.012)
        H[m]-=.014*line(d,.133)+notch*(.048+.036*n)+.031*wash
        groove[m]=gap*(.29+.71*missing)
        fresh[m]=notch
        R[m]+=.145*q
        col[m]*=(1+.072*skew-.058*wash+.088*gap*(1-missing))[:,None]
    # Scoured flutes, sandstone scaling, honeycombing and snapped nosings.
    m=shaft&~foot
    flute=(.5+.5*np.cos(g.u[m]/r[m]*np.where(wing[m],10,16).astype('f')))**2
    H[m]-=.021*flute*(1-.63*loss[m])
    sandstone=(shaft|main|floor)&~(wall|trim)
    pit=smooth(.17,.43,broken+.28*salt+.21*warp)*smooth(.4,.8,weather+.31*loss)
    flake=smooth(.65,.712,flake_seed+.078*loss)*sandstone
    edgechip=exposed*smooth(.415,.67,flake_seed+.22*broken)*(stone&~roof)
    H-=.029*flake+pit*.049*sandstone+edgechip*(.055+.043*broken)
    fresh=np.maximum(fresh,np.maximum(.53*flake,edgechip))
    groove+=.72*pit*sandstone
    # Granite polish is broken by parallel abrasive scores and spalled edges.
    # Back off A's original .024 m granite displacement on the dressed areas.
    _,granite=g.sample(trim,'granite',4.2,(2,1.8))
    H[trim]-=.015*granite
    m=foot|lip|floor
    coord=np.where(shaft[m],g.u[m],u[m])
    scars=line(band(v[m]+.28*coord+.015*broken[m],.316),.066)
    scuff=smooth(.50,.73,weather[m]+.24*salt[m]+.2*broken[m])
    H[m]-=.014*scars*scuff+.018*edgechip[m]
    R[m]=.26+.129*mid[m]+.27*scuff+.106*scars*scuff+.13*lane[m]
    col[m]*=(1+.11*scars*scuff)[:,None]

    # Recompute A's exact plaster boundary. A detached lime skin blisters
    # around the edges. Cracks follow a distorted nearest-cell network.
    m=wall&~foot
    bond=.244
    _,h=g.sample(m,'brick_red',52*bond,(1.71,.76))
    _,l=g.sample(m,'plaster_grey',7.9,(3.4,.8))
    bed=1-smooth(.006,.058,band(z[m]+.76,bond)+salt[m]*.022)
    h=np.clip(h*.63-bed,-1,1)
    field=.37*large[m]+.26*mid[m]+.14*chip[m]+.13*fume[m]+.1*rain[m]
    dado=smooth(-.035,.035,3.8+.06*salt[m]-z[m])
    score=field-.13*dado-.38*loss[m]+.09*(z[m]>8)-.065*(x[m]<-12)
    plaster=hblend(.34*h,.27*l,score+.115,.092)
    edge=4*plaster*(1-plaster)
    zb=z[m]+.76; row=np.floor(zb/bond); a=u[m]+1.71+.245*(row%2)
    brick=rand(np.floor(a/.49),row)
    dj=np.minimum(band(zb,bond),band(a,.49))
    joint=line(dj+.02*broken[m],.06)
    fallen=smooth(.424,.48,brick+.15*salt[m])*(1-plaster)
    wear=smooth(.27,.67,weather[m]+.31*warp[m])
    # Irregular Voronoi fractures. Reference seeds jitter within a 1 m lattice.
    rng=np.random.default_rng(1284)
    sites=np.indices((74,32)).reshape(2,-1).T-[37,3]+rng.uniform(.09,.91,(74*32,2))
    points=np.stack((u[m]+.159*warp[m]+.065*broken[m],z[m]+.175*salt[m]+.17*warp[m]),1)
    ds=cKDTree(sites).query(points,k=2)[0].astype('f')
    net=line(ds[:,1]-ds[:,0],.077)*wear*plaster*smooth(.25,.62,mid[m]+.24*broken[m])
    blister=smooth(.51,.81,flake_seed[m])*plaster
    H[m]+=blister*.035+.009*warp[m]*plaster-.024*edge-.022*net
    H[m]+=(1-plaster)*(.022*brick-.021*joint)-fallen*(.073+.042*broken[m])
    groove[m]=.53*net+.5*joint*(1-plaster)+.78*fallen+.25*edge
    fresh[m]=np.maximum(fresh[m],.55*edge)
    R[m]=.71+.18*plaster+.135*wear-.085*mid[m]
    col[m]*=(1-.20*net-.22*fallen+.085*blister+.12*brick*(1-plaster))[:,None]
    # Newly broken aggregate fractures in facets, with pockets of recessed fill.
    H[core]=-.044+1.59*(H[core]+.044)+.027*broken[core]-.042*pit[core]
    R[core]=.90+.072*chip[core]
    # Shells, fragments and blast deposits.
    cut,pale,dirt,blast=impacts(g,hits,stone&~(roof|rubble),broken,warp)
    H-=cut
    fresh=sat(fresh+pale)
    groove=sat(groove)
    col*= (1-.11*groove-.53*dirt-.072*run-.115*blast-.059*soot+.04*dust)[:,None]
    col=mix(col,rgb(151,133,106),.53*fresh*(1-dirt))
    R=mix(R,.915+.05*chip,sat(.78*dust+soot+.57*groove+.42*flake+blast))
    R=mix(R,.35+.14*weather,damp*(1-.72*soot)*(~core))
    R=mix(R,.911+.066*chip,sat(fresh+smooth(.018,.064,cut)+.48*edgechip))

    # Copper panels: curled laps, dents between standing seams and exposed
    # fasteners set back from the join. Keep metal binary even at the edges.
    m=roof
    a=x[m]; b=y[m]+(np.floor(a/.82)%2)*1.48
    s=band(a,.82); t=band(b,3.16)
    seam=line(s,.116); lap=line(t,.095)
    lift=line(t,.269)*(b%3.16<.27)*smooth(.33,.86,weather[m]+.3*salt[m])
    dent=smooth(.52,.92,chip[m]+.38*warp[m]+.33*loss[m])*smooth(.06,.25,s)
    stud=line(np.hypot(a%.82-.157,band(b-.15,.79)),.092)
    crest=line(s,.059)
    H[m]+=.019*seam+.013*lap+.064*lift-.063*dent+.048*stud+.015*warp[m]+.016*crest
    col[m]*=(1+.41*stud+.076*lift-.075*dent+.27*crest)[:,None]
    for m in (roof,cu,bar):
        wear=chip[m]+.45*warp[m]+.18*broken[m]
        rubbed=wear+.24*exposed[m]
        if m is roof:
            rubbed+=.24*seam+.16*lap+.55*stud+.34*lift
        patina=old_m[m] < (.34 if m is roof else .55)
        bare=(~patina)&(rubbed>.42)&(soot[m]<.54)&(dust[m]<.69)
        M[m]=bare
        R[m]=np.where(patina,.61+.17*weather[m],.57+.065*salt[m])
        R[m]=mix(R[m],.34+.055*broken[m],bare*smooth(.42,.72,rubbed))
        R[m]=mix(R[m],.894,sat(dust[m]*.51+soot[m])*(~bare))
        if m is not roof:
            H[m]+=.012*broken[m]-.017*pit[m]
    # Soft shoulder in luminance, preserving chromaticity and dark values.
    y0=luma(col)
    y1=np.minimum(y0,.447)+.101*np.tanh(np.maximum(y0-.447,0)/.115)
    col*= (y1/np.maximum(y0,1e-4))[:,None]
    return np.clip(col,.065,.75),H,np.clip(R,.25,.978),M,old_ao

def cavity(g,height,base):
    # Compare against nearby heights, masking neighbours across island gaps.
    # Clamp individual contributions so a deep scar cannot cast a dark halo.
    H=g.field(height)
    steps=max(1,g.size//2048)
    occ=np.zeros_like(H)
    for k,weight in [(1,.54),(steps+1,.32),(steps*2+1,.14)]:
        accum=np.zeros_like(H)
        for axis in (0,1):
            for direction in (1,-1):
                ix=direction*k
                valid=np.roll(g.mask,ix,axis)
                for j in range(1,k):
                    valid&=np.roll(g.mask,direction*j,axis)
                delta=(np.roll(H,ix,axis)-H)/(g._mpt*k)
                accum+=np.clip(delta,-.83,1.36)*valid
        occ+=weight*sat(.28*accum)
    return base*(1-.66*occ[g.mask])

def run(size):
    assert size in (2048,4096)
    g=Region('gate',size)
    log(size,len(g.pos))
    hits=ordnance(g)
    dm=damage(g)
    out=np.empty((len(g.pos),7),'f')
    for i in range(0,len(g.pos),520000):
        s=slice(i,i+520000)
        t=g.sub(s)
        for key in ('slot','ao','edge','wall','up'): setattr(t,key,getattr(g,key)[s])
        spatial(t,dm)
        c,h,r,m,a=refine(t,hits)
        out[s,:3]=c
        for j,b in enumerate((h,r,m,a),3): out[s,j]=b
        log('paint',s.stop)
    del t,dm
    out[:,6]=cavity(g,out[:,3],out[:,6])
    log('cavities')
    assert np.isfinite(out).all()
    g.save('A2',out[:,:3],*out[:,3:].T,max_slope=1.4,name='Spree Sandstone | A2')
    n=cv2.imread(ROOT+'work/gate/out/A2_N.png')[g.mask].astype('f')/127.5-1
    slopes=np.hypot(n[:,1],n[:,2])/n[:,0]
    for k in range(4):
        sel=g.slot==k
        log(k,'slope',slopes[sel].mean(),np.percentile(slopes[sel],[10,50,95]),'rough',np.percentile(out[sel,4],[5,50,95]))
    log('mean slope',slopes.mean(),'metal',out[:,5].mean(),'luminance',np.percentile(luma(out[:,:3]),[5,50,95,100]))
if __name__=='__main__':
    run(int(sys.argv[1]) if len(sys.argv)>1 else 4096)
