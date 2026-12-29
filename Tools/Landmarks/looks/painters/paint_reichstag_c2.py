"""Reichstag, Zinc and Lime surface pass.

Run python -B work/reichstag/paint_reichstag_c2.py 2048 or 4096.
The material assignment below is the C branch of paint_reichstag.py, with
labels recorded at the point where each layer is painted. Lengths are metres.
"""
import copy
import os
import sys
import time

os.environ.update(OMP_NUM_THREADS="4", OPENBLAS_NUM_THREADS="4", MKL_NUM_THREADS="4")
from paint_reichstag import Geo, ROOT, S, cv2, hash1, hblend, luma, mix, nd, np, pal, photo, sat

ASH, GRANITE, BRICK, LIME, DRUM, DECK, REPAIR, CORE, OXIDE, STEEL, ZINC, TIMBER = range(12)

def paint_piece(g, j):
    position=g.pos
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
    P=np.asarray(pal[2], np.float32)
    col=np.zeros((len(z),3),'f'); H=zero.copy()
    material=np.zeros(len(z), np.uint8)
    def put(mask,tint,val,h,kind):
        if not np.any(mask): return
        def take(a): return a[mask] if np.ndim(a) else a
        b=take(val)
        col[mask]=(P[tint] if isinstance(tint,int) else tint)*(b[:,None] if np.ndim(b)==1 else b)
        material[mask]=kind
        H[mask]=take(h)
    plain=1+.64*fleck+.13*(patch-.5)
    def ash(m,t,base=.022):
        put(m,t,plain+.24*stone-.31*joint,base+.009*rel+.008*stone-.025*joint,ASH)
    def granite(m,t):
        put(m,t,plain+.32*block-.39*rust+mineral,.032+.012*grain+.008*rel+.016*block-.043*rust,GRANITE)
    def brickwork(m,t):
        put(m,t,plain+.54*brick+.35*mort+.76*kilntone,-.009+.006*rel+.011*bh+.014*brick-.022*mort,BRICK)
    field=~(frame|rubble)
    upper=(z>8.5)&(z<15.96)
    put(field,0,1+fleck*1.25,.024+rel*.011,LIME)
    ash(upper,1)
    ash(inner,5)
    if tower or wall:
        # Remnants of interior render, lost first at crests and damp returns.
        put(inner,5,1+fleck,.022+rel*.01,LIME)
        granite(corner,4)
        ash(rim|reveal,3)
        ash(band,3)
        granite(z<2.96,2)
        ash(cap,7)
        if tower:
            granite((z>16)&~corner&~inner,4)
            # Recessed, blocked bays over the existing window axes.
            attic=(z>16.04)&~corner&~inner&~deck
            arch=np.maximum(bay-1.11,np.maximum(17.22-z,np.hypot(bay,np.maximum(0,z-21.1))-1.11))
            surround=attic&(arch<.39)
            infill=attic&(arch<0)
            ash(surround|((abs(z-16.94)<.24)&attic)|((abs(z-25.93)<.45)&attic),3)
            brickwork(infill,6)
            recess=S(.21,0,abs(arch))*surround
            col*=(1-.39*recess-.18*infill)[:,None]
            H-=.022*recess
            granite(corner&((z<3.22)|(abs(z-8.28)<.32)|(abs(z-25.85)<.51)),2)
    if port:
        granite(z<3.01,2)
        ash(rim,7)
        ring=S(.085,.005,abs((z-3.6+.725)%1.45-.725))
        flute=(.5+.5*np.cos(angle*16))**2
        put(shaft,7,plain-.17*ring-.097*flute,.032+.006*rel-.019*ring-.022*flute,DRUM)
        ash((z>16.28)&(z<17.57),4)
        # Spalled impacts on the freestone columns and pediment.
        hit=zero.copy()
        for px,pz,rad in [(-14.2,6,.45),(-13.8,6.6,.19),(-9.5,11,.27),(-4.9,8,.35),(5,5,.22),(4.8,5.6,.16),(10.1,13,.4),(13.7,7,.35),(-4,19.5,.57),(-3.2,20,.25),(3.8,21,.66),(5,20.5,.24)]:
            hit=np.maximum(hit,S(rad+.09,rad-.06,np.hypot(x-px,z-pz)+.45*(chip-.5)+.19*rel)*(y<-5.94))
        H-=.045*hit
        col*=(1-.43*hit+.41*4*hit*(1-hit))[:,None]
    if dome:
        granite(z<16.98,4); ash(rim,3)
    if deck.any():
        put(deck,8,plain+.28*stone-.36*joint,.008+.01*rel-.02*joint,DECK)
    # Exposed core and repair margins. Tie larger losses to actual damage.
    loss=.26*(broad-.5)+.33*(patch-.5)+.20*(chip-.5)+.065*rain+.09*joint
    loss+=top*.34+low*.12+inner*.19+.055
    if tower: loss+=.15*S(-5,8,x)*S(7,18,z)+.11*(j==7)
    if wall: loss+=(.09 if j%2 else -.045)+(.14 if j<12 else 0)
    if port: loss+=.16*S(-4,12,x)+.09*(z>18)
    loss+=.14*S(.47,.88,drip)*S(3,10,z)
    loss-=.19*(rim|corner|band|shaft)
    allowed=field&~deck&~roof&~broken
    edge=hblend(rel*.13,-mort*.16,.5+(loss-.395)*2,.135)
    missing=allowed&(edge>.5)
    brickwork(missing|broken,6)
    # Rough cement skim left between finish and core; separate exposed return on each option.
    repair=allowed&~missing&(loss>.27)&~shaft&~rim&~cap
    put(repair,(102,107,103),1+1.36*fleck+.45*mineral,.006+.012*rel,REPAIR)
    if tower:
        smoke=S(-6,6,x)*S(5,19,z)*(1 if j!=7 else .7)
        stain=corner*(.24*rain+.38*smoke+.27*S(.41,.89,patch)*S(9,24,z))
        col=mix(col,np.array([[45,43,39]],'f'),sat(stain))
        if j==8: col*=1-.15*S(-7,6,-y)[:,None]
    if port:
        washed=S(3,5,z)*S(7,4,z)*shaft
        col=mix(col,np.array([[95,84,66]],'f'),washed*(.35+.48*drip))
    if (rubble|broken).any():
        brickpile=hblend(dh,dr,.5+1.42*(patch-.5)+.83*(broad-.5)+(-.18+.32*(drip-.5)),.17)
        blend=mix(chips,red,brickpile)
        crushed=np.clip(blend,.31,1.74)*mix(np.array([[1.1,1.1,1.08]],'f'),np.array([[.91,.64,.54]],'f'),brickpile)
        crushed*=(.59+.47*broad+.19*patch)[:,None]
        crushed*=np.array([.78,.8,.82],'f')
        put(rubble,11,crushed,.045*mix(dh,dr,brickpile),CORE)
        put(broken&(chip+.4*patch>.70),11,chips,.025*dh-.014,CORE)
        if heap: ash(~rubble,7)
    if (frame|roof).any():
        oxide=hblend(fh,sh,.45+1.5*(patch-.5)+.6*(broad-.5),.16)
        bare=frame&~roof&(oxide<.5)
        put(frame,10,np.clip(steel,.6,1.5),fh*.009,OXIDE)
        put(bare,(66,68,66),plain,.009+fh*.006,STEEL)
        patina=roof
        # Standing seams run down the pitched faces. Exposed decking where sheets are gone.
        lane=np.floor(v/.89)
        course=u/2.6+(lane%2)*.5
        plate=hash1(lane,np.floor(course),34)
        seam=S(.116,.018,abs(v/.89-np.rint(v/.89))*.89)
        seam2=S(.11,.014,abs(course-np.rint(course))*2.6)
        fold=np.maximum(seam,.67*seam2)
        metalcolor=(78,88,94)
        scale=.91+.39*plate-.37*fold+.33*(patch-.5)
        put(patina,metalcolor,(.69+.31*sheet)*scale[:,None],.021+.007*sh+.036*fold,ZINC)
        put(roof&(u<-.8)&(plate<.17),(91,102,107),scale+.08*sh,.021+.032*fold+.003*sh,ZINC)
        if port:
            torn=.94*hash1(lane,lane,27)+.14*(chip-.5)
            strip=roof&((plate+.18*(chip-.5)>.44)|(x>10+1.7*torn)|((x<-10+3.1*torn)&(y>-4)))
            rimstain=S(.75,.06,np.minimum(abs(y+6.6),abs(y+.3)))*(.4+.6*drip)
            col*=1-.29*(roof*rimstain)[:,None]
            plank=S(.077,.006,abs(x/.32-np.rint(x/.32))*.32)
            put(strip,(76,60,46),plain-.4*plank,-.019+.013*rel-.018*plank,TIMBER)
        if dome:
            streak=rain*S(11,17,z)*(~frame)
            col=mix(col,np.array([[99,54,30]],'f'),streak*.64)
    lip=(1-abs(edge*2-1))*allowed
    H-=.011*lip
    col*= (1-.32*lip+.18*exposed+.23*(broad-.5)+.10*(chip-.5))[:,None]
    # Combustion, mineral runoff, damp, edge wear, deposits. No directional lighting.
    burn=sat(soot*.88+top*(.43+.44*patch)+.29*rain*run)
    if tower: burn=sat(burn+.25*(j==8)*S(4,17,z)+smoke*.27)
    if wall:
        burn=sat(burn+.24*(j in [11,15,19])*(.25+.75*patch)*S(3,8,z))
    if port: burn=sat(burn+.26*rain*S(18,21,z)*(~roof))
    if dome: burn=sat(burn+.25*rain*S(9,17,z))
    if wall: burn*=.90
    col=mix(col,np.array([[44,40,37]],'f'),burn*.75*(~frame))
    wet=low*sat(.28+.7*patch+.32*(1-g.ao))
    col=mix(col,np.array([[53,56,39]],'f'),wet*.66*(~frame))
    dust=up*sat(.1+.5*patch+.14*exposed)*(~frame)*(~roof)*(1-.62*rubble)
    col=mix(col,np.array([[171,157,132]],'f'),dust*.68)
    col*=((.85+.15*g.ao)*(1-.13*rain*run))[:,None]
    return finish_piece(
        g, j, position, material, np.clip(col/255,.085,.79), H, g.ao,
        u, v, noise, patch, burn, wet, dust, rain, run, top, exposed,
        rel, grain, lip, broken,
    )


def distance_to_joint(a, spacing):
    return abs(a - np.rint(a / spacing) * spacing)


def bed(u, v, width, row_height, count, wear, chip, wash, hard=False):
    """Adapt the column painter's tilted faces and washed-out mortar beds."""
    row = np.floor(v / row_height)
    along = u / width + .5 * (row % 2)
    course = np.floor(along)
    i = course % count if count else course
    dx = distance_to_joint(along, 1) * width
    dz = distance_to_joint(v, row_height)
    edge = np.minimum(dx, dz)
    corner = S(.27, .04, np.maximum(dx, dz))
    erosion = S(.49, .85, .56 * wear + .44 * chip + .13 * corner)
    chipped = erosion * S(.22, .025, edge) * (.44 + .56 * wash)
    dist = edge + .038 * (chip - .5) - chipped * (.076 + .08 * corner)
    roll = S(.15, .005, dist)
    mortar = S(.093, .015, dist + .028 * (1 - wash))
    shift = hash1(i, row, 52)
    proud = np.copysign(.005 + .047 * abs(shift), shift)
    tilt = .052 * hash1(i, row, 57) * (along - course - .5)
    tilt += .046 * hash1(i, row, 55) * (v / row_height - row - .5)
    hollow = S(.055, .27, edge) * S(.30, .71, wear + .55 * hash1(i, row, 43))
    face = proud + tilt - hollow * (.017 if hard else .041)
    floor = -.012 - .048 * wash + .016 * (chip - .5)
    relief = mix(face - .021 * roll, np.minimum(face - .006, floor), mortar)
    relief -= chipped * (.040 + .056 * corner)
    shade = .094 * hash1(i, row, 58) - .16 * mortar * wash - .057 * hollow
    return relief, mortar, chipped, shade, hash1(i, row, 61)


# Local positions in the kit. The nearest suitably oriented surviving face
# supplies the impact plane. The fourth number is radius in metres.
SHELLS = {
    2: [(-4.1,-6.8,19.65,.78), (8.85,-6.8,19.2,.60), (-14.1,-6.75,8.35,.49)],
    5: [(1.4,-3.3,3.8,1.20)],
    7: [(-5.65,-8.2,6.45,.82), (8.2,-2.62,11.06,.65)],
    8: [(2.68,-8.2,10.72,1.13), (-8.2,2.52,20.18,.73)],
    9: [(5.9,8.2,19.95,.99), (-8.2,5.63,12.42,.90)],
    10: [(1.03,-.74,4.73,.54)],
    11: [(2.76,-.74,6.23,.56)],
    17: [(2.19,-.74,8.91,.73)],
    19: [(1.65,-.74,11.72,.92)],
}


def fissure(a, b, angle, reach, rng, width=.145, start=0., branch=True):
    """Branching cuts adapted from the column painter's piecewise fissures."""
    ca, sa = np.cos(angle), np.sin(angle)
    along = a * ca + b * sa - start
    across = b * ca - a * sa
    count = max(4, round(reach / .36))
    steps = np.linspace(0, reach, count + 1)
    bends = np.r_[0, np.cumsum(rng.normal(0, .087, count))]
    d = abs(across - np.interp(along, steps, bends))
    profile = S(width, .012, d) * S(-.15, .12, along) * S(reach, .79 * reach, along)
    if branch:
        k = count // 2
        origin_a = (steps[k] + start) * ca - bends[k] * sa
        origin_b = (steps[k] + start) * sa + bends[k] * ca
        fork = fissure(a - origin_a, b - origin_b, angle + rng.choice((-.78, .65)),
                       reach * .48, rng, width * .88, branch=False)
        profile = np.maximum(profile, .75 * fork)
    return profile.astype(np.float32)


def local_damage(position, normal, kind, j, chip, weather, keep):
    """Surface-projected spalled bowls and branched cracks, with clustered pocks."""
    from scipy.spatial import cKDTree

    count = len(position)
    cut, rim, dirt, fracture = np.zeros((4, count), np.float32)
    sites = SHELLS.get(j, ())
    if not sites:
        return cut, rim, dirt, fracture

    eligible = kind <= CORE
    if j != 5:
        eligible &= abs(normal[:, 2]) < .58
    candidate = np.flatnonzero(eligible)[::5]
    tree = cKDTree(position[candidate])
    for number, (x, y, z, radius) in enumerate(sites):
        distance, nearest = tree.query((x, y, z))
        if distance > 2.5:
            raise ValueError(f"Shell site {j}/{number} missed surviving geometry by {distance:.2f} m")
        origin = candidate[nearest]
        centre, n = position[origin], normal[origin]
        rng = np.random.default_rng(744 + j * 37 + number)
        delta = position - centre
        site = eligible & (abs(delta).max(axis=1) < max(3.9, 3.65 * radius))
        ids = np.flatnonzero(site)
        p = delta[ids]
        face = S(.48, .13, abs(p @ n)) * S(.36, .76, normal[ids] @ n) * keep[ids]
        axis = np.cross((0, 0, 1) if abs(n[2]) < .8 else (0, 1, 0), n).astype(np.float32)
        axis /= np.linalg.norm(axis)
        a, b = p @ axis, p @ np.cross(n, axis)
        theta = np.arctan2(b, a)
        ragged = (.09 * np.sin(theta * 5 + number) + .064 * np.cos(theta * 7 + j)
                  + .36 * (chip[ids] - .5) + .22 * (weather[ids] - .5))
        r = np.hypot(a, b / rng.uniform(.78, 1.15)) / radius + ragged
        bowl = S(1.09, .12, r)
        floor = S(.92, .48, r)
        flakes = S(.30, .045, abs(r - .95)) * S(.22, .66, chip[ids])
        rays = np.zeros_like(a)
        for k in range(5):
            angle = k * 2 * np.pi / 5 + rng.uniform(-.51, .51)
            length = rng.uniform(1.15, 2.7) * radius if k else rng.uniform(2.1, 3.7)
            ray = fissure(a, b, angle, length, rng, start=.74 * radius, branch=k < 2)
            rays = np.maximum(rays, ray)
        pocks = np.zeros_like(a)
        lips = np.zeros_like(a)
        direction = rng.uniform(-np.pi, np.pi)
        for k in range(8):
            angle = direction + rng.normal(0, .58) if k < 5 else rng.uniform(-np.pi, np.pi)
            offset = radius * rng.uniform(.98, 2.0)
            size = rng.uniform(.126, .198)
            d = np.hypot(a - offset * np.cos(angle), (b - offset * np.sin(angle)) * 1.22)
            q = d / size + .48 * (chip[ids] - .5)
            pocks = np.maximum(pocks, sat(1.08 - q) ** .82)
            lips = np.maximum(lips, S(.48, .07, abs(q - .65)) * S(.29, .72, weather[ids]))
        depression = (.147 + .14 * radius) * bowl - .024 * flakes
        depression += floor * (.112 * (weather[ids] - .5) + .118 * (chip[ids] - .5))
        depression += .071 * pocks - .013 * lips + .044 * rays
        cut[ids] += depression * face
        rim[ids] = np.maximum(rim[ids], sat(.88 * flakes + .46 * floor + .84 * lips) * face)
        dirt[ids] = np.maximum(dirt[ids], sat(.64 * floor + .52 * pocks + .70 * rays) * face)
        fracture[ids] = np.maximum(fracture[ids], sat(bowl + .65 * rays + .72 * pocks) * face)
        print(f"  scar {j}/{number} at {centre.round(2)} d={2*radius:.2f}m", flush=True)
    return cut, rim, dirt, fracture


def small_damage(u, v, wrap, chip, patch):
    """Jittered impact cells with no unique centre on a repeat wall."""
    sockets = np.zeros_like(u)
    spalls = np.zeros_like(u)
    i, j = np.floor(u), np.floor(v / .83)
    for di in (-1, 0, 1):
        for dj in (-1, 0, 1):
            a, b = i + di, j + dj
            k = a % wrap if wrap else a
            da = u - (a + .5 + .83 * hash1(k, b, 83))
            db = v - (b + .5 + .78 * hash1(k, b, 90)) * .83
            size = .129 + .07 * (hash1(k, b, 94) + .5)
            d = np.hypot(da + .36 * db, 1.08 * db) / size + .35 * (chip - .5)
            group = S(.52,.78,patch + .42 * hash1(k,b,98))
            sockets = np.maximum(sockets, sat(1.1 - d) ** .85 * group)
            spalls = np.maximum(spalls, S(.48,.05,abs(d-.74)) * group * S(.25,.68,chip))
    return sockets, spalls


def finish_piece(g, j, position, material, col, base_height, baked_ao,
                 u, v, noise, patch, burn, wet, dust, rain, run, top, exposed,
                 rel, grain, coat_edge, broken):
    x, y, z = position.T
    nx, ny, nz = g.nor.T
    wall = j >= 10
    up = S(.40,.92,nz)
    joint = np.zeros_like(z)
    fresh = joint.copy()
    color_delta = joint.copy()
    block_rub = joint.copy()
    detail = joint.copy()
    score = joint.copy()

    # Lowest fields are single octave to keep erosion readable at 17 texels/m.
    weather = noise(1.6, 73, 2)
    chip = noise(.56, 76, 1)
    crag = noise(.39, 81, 1)
    wash = S(.18, .80, .36 * weather + .36 * rain + .28 * patch)
    weathered = S(.46,.79,.51*weather+.34*patch+.15*rain+.11*exposed)
    seam_distance = np.minimum(x, 4 - x)
    keep = S(.10,.59,seam_distance) if wall else np.ones_like(z)
    stone = (material <= REPAIR) & (material != BRICK)
    hard = material == GRANITE
    lime = (material == LIME) | (material == REPAIR)
    core = material == CORE
    brick = material == BRICK

    # Preserve the C origins, bond sizes and full cylindrical wrap. Compute
    # only on each material's visible texels so narrow trim stays predictable.
    for mask, w, h, count, polished in (
        ((material == ASH) | (material == DECK), 4/3, .60, 3 if wall else 0, False),
        (hard, 2., .75, 2 if wall else 5 if 7 <= j <= 9 else 0, True),
        (brick, .8, .36, 5 if wall else 0, False),
    ):
        if not mask.any():
            continue
        lay, joints, chip_edge, tone, block = bed(
            u[mask], v[mask], w, h, count, weather[mask], chip[mask], wash[mask], polished,
        )
        detail[mask] = lay * (.80 if w == .8 else 1.)
        joint[mask] = joints
        fresh[mask] = chip_edge
        color_delta[mask] += tone
        block_rub[mask] = block
        if w == .8:
            row = np.floor(v[mask] / h)
            bay = np.floor(u[mask] / w + .5*(row % 2))
            if wall:
                bay %= count
            missing = S(.417,.47,hash1(bay,row,87)) * S(.27,.61,weather[mask])
            detail[mask] -= .082 * missing * (1 - .41*joints)
            color_delta[mask] -= .24*missing
            fresh[mask] = np.maximum(chip_edge, .66*missing*joints)

    drum = material == DRUM
    drum_joint = S(.141,.011,distance_to_joint(z - 3.6,1.45)) * drum
    drum_row = np.floor((z-3.6)/1.45)
    detail += drum * (.041*hash1(drum_row, np.floor(x*.42),91)*(1-drum_joint) - .046*drum_joint)
    joint = np.maximum(joint, drum_joint)
    fresh = np.maximum(fresh, drum_joint * S(.57,.84,chip+.17*exposed))

    # Concentrate hollows behind the harder dressed margins, and keep the
    # intact face between decayed areas comparatively smooth.
    pits = S(.64,.89,crag+.20*(chip-.5))*S(.31,.67,weather+.18*wash)
    flakes = S(.628,.702,.54*chip+.29*weather+.17*crag)
    arris = S(.17,.69,exposed)*S(.34,.76,.53*chip+.47*weather) * (stone | core | brick)
    soft = stone * (1 - .78*hard)
    detail -= .100*arris + soft*(.056*pits+.027*flakes)
    detail += soft * (.072*(chip-.5)*weathered + .068*(crag-.5)*pits)
    detail += (core | broken) * (.123*(chip-.5)+.095*(crag-.5)*weathered)
    color_delta += .095*arris - .10*pits*soft - .067*flakes*soft
    fresh = np.maximum(fresh, np.maximum(arris*.80, coat_edge*lime*.49))

    # A thin raised skim becomes brittle on damp, hollowed-out render.
    # Warped shrinkage joints are broken up so they cannot make a tile grid.
    plate = .42*chip + .39*weather + .19*crag
    lost = hblend(rel*.42, grain*.22, .5+2.2*(plate-.71), .16)*lime
    lip = S(.11,.008,abs(lost-.49))*lime
    craze_u = distance_to_joint(u + .31*v + .43*(chip-.5), .97)
    craze_v = distance_to_joint(v - .42*u + .42*(weather-.5), .81)
    craze = S(.135,.013,np.minimum(craze_u,craze_v)) * S(.47,.80,plate) * lime
    detail += lime*(.087*(chip-.5)*weathered + .054*(weather-.5) - .028*lost)
    detail -= .036*craze + .017*coat_edge*lime
    color_delta += lime * (-.104*lost-.19*craze+.07*lip)
    fresh = np.maximum(fresh, .52*lip)

    # Damp-polished granite carries clustered, shallow scoring, not paper grain.
    score = hard * S(.143,.015,distance_to_joint(v+.43*u+.29*weather, .61))
    score *= S(.49,.81,crag+.18*patch)*S(.32,.68,weather)
    detail -= .022*score
    color_delta += .080*score

    # Equal-sized sockets with ragged lips are scattered in loose groups.
    # Wrap the hash every four metres for the repeat walls.
    sockets, spalls = small_damage(u, v, 4 if wall else 0, chip, patch)
    barrage = (stone | brick) * (.24 + .76*S(.25,.87,burn + exposed + .44*weather))
    if wall:
        barrage *= S(.13,.74,seam_distance)
    detail += barrage * (-.105*sockets + .014*spalls)
    color_delta += barrage * (-.17*sockets + .054*spalls)
    fresh = np.maximum(fresh, .56*spalls*barrage)
    cut, impact_rim, impact_dirt, fracture = local_damage(position,g.nor,material,j,chip,weather,keep)
    detail -= cut + .50 * fracture * detail
    color_delta -= .24 * impact_dirt
    fresh = np.maximum(fresh, impact_rim)

    # Keep C's sheet and timber footprints. Model the zinc folds, upturned
    # hems at the existing tears, stressed panels and recessed dents.
    zinc = material == ZINC
    steel = material == STEEL
    oxide = material == OXIDE
    timber = material == TIMBER
    bloom = joint * 0
    rubbing = joint * 0
    if zinc.any():
        lane = np.floor(v / .89)
        course = u / 2.6 + .5*(lane%2)
        seam = S(.139,.021,distance_to_joint(v,.89))
        cross = S(.135,.014,distance_to_joint(course,1)*2.6)
        folded = np.maximum(seam, .53*cross)
        ridge_side = np.minimum(v%.89, (course%1)*2.6)
        curl = S(.36,.035,ridge_side) * S(.54,.82,weather+.30*patch+.17*exposed)
        sag = S(.42,.91,.38*chip+.62*weather)*S(.10,.36,np.minimum(distance_to_joint(v,.89),distance_to_joint(course,1)*2.6))
        detail += zinc*(.049*folded+.050*curl-.059*sag + .009*(chip-.5))
        if timber.any():
            from scipy.spatial import cKDTree
            distance, _ = cKDTree(position[timber]).query(position[zinc], distance_upper_bound=.48)
            lift = S(.41,.026,distance)*S(.31,.77,weather[zinc]+.30*exposed[zinc])
            detail[zinc] += .092*lift
            color_delta[zinc] += .092*lift
        bloom = zinc * S(.46,.74,.54*patch+.16*chip+.30*weather+.13*folded)
        rubbing = zinc * S(.37,.72,.34*wash+.39*weather+.13*crag+.32*folded) * (1-bloom)
        color_delta += zinc * (.22*bloom-.070*sag-.071*seam+.096*curl)
    if (steel | oxide).any():
        # Coarse fastener seats on the frame; actual fastener silhouettes are mesh.
        bolt = S(.145,.055,np.hypot(distance_to_joint(u-.28,1.16),distance_to_joint(v-.18,1.48)))
        dent = S(.52,.80,.62*chip+.38*weather)
        detail += (steel | oxide) * (.033*bolt-.031*dent)
        color_delta += (steel | oxide) * (.15*bolt-.11*dent)
        rubbing += steel*S(.31,.69,.48*chip+.32*weather+.20*exposed+.22*bolt)
    if timber.any():
        plank = S(.095,.012,distance_to_joint(x,.32))
        detail -= timber * (.021*plank + .048*S(.48,.81,.58*chip+.42*weather))
        color_delta -= timber * .107*plank

    # Keep the new work continuous over the face of the module boundary. The
    # existing detail fields wrap in x, and material-specific changes ease
    # into the same shared shallow erosion at the ends of every wall piece.
    if wall:
        shared = .041*(weather-.5)+.056*(chip-.5)+.027*(crag-.5)
        detail = mix(shared, detail, keep)
        color_delta = mix(.067*(weather-.5)+.039*(chip-.5), color_delta, keep)
        fresh *= keep

    rainward = S(.32,.84,rain+.21*(weather-.5))*run*(1-abs(nz))
    seep = S(.40,.77,.31*wet+.25*rainward+.22*(1-baked_ao)**2+.29*patch+.19*weather)
    soot = S(.23,.71,burn+.13*(patch-.5)+.08*top)
    powder = S(.14,.58,dust+.19*up*weather)
    rub = S(.20,.80,.39*weather+.34*patch+.23*chip+.22*block_rub-.20*exposed)
    rough = mix(.57+.11*weather,.85+.097*patch,rub)
    rough = mix(rough,.27+.115*rub+.22*S(.42,.71,chip+.26*score),hard)
    rough = mix(rough,.85+.12*rub,lime | timber | brick | core)
    rough = mix(rough,.63+.15*rub+.14*bloom-.29*rubbing,zinc)
    rough = mix(rough,.66+.22*rub,oxide)
    rough = mix(rough,.44+.16*rub-.11*rubbing,steel)
    rough = mix(rough,.934,np.maximum(.84*joint,np.maximum(.91*powder,.92*soot)))
    rough = mix(rough,.35+.14*rub,seep*(stone | brick))
    rough = mix(rough,.943+.044*chip,S(.08,.58,np.maximum(fresh,fracture)))
    film = np.maximum(.77*soot,.83*powder) + bloom*.92
    metal = steel & (rubbing>.39) & (film<.40)
    if zinc.any():
        metal |= zinc & (folded>.61) & (rubbing>.77) & (film<.31)
    col *= (1 + color_delta - .079*rainward - .054*seep - .075*soot)[:,None]
    col = mix(col,np.array([[.57,.553,.501]],np.float32),.14*powder)
    # A small lift in chips is balanced by dirt in cuts. Keep the inherited hue.
    mineral = col * (1.13+.25*chip)[:,None] + np.array([[.033,.031,.026]],np.float32)
    mineral *= (1-.36*impact_dirt)[:,None]
    col = mix(col,mineral,fresh*.65)
    lum = luma(col)
    high = np.maximum(lum-.405,0)
    target = np.minimum(lum, .405+.140*(1-np.exp(-high/.102)))
    col *= (target/np.maximum(lum,.001))[:,None]
    if wall:
        seam_rough = mix(.53+.12*weather,.85+.09*chip,weathered)
        rough = mix(seam_rough,rough,keep)
    return np.clip(col,.065,.75), base_height, detail, np.clip(rough,.25,.985), metal, baked_ao


def cavity(g, height, baked):
    """Mask-normalized height cavity from the column pass at Reichstag scale."""
    height_atlas = g.field(height)
    coverage = g.mask.astype(np.float32)
    occ = np.zeros_like(height)
    for metres, gain in ((.09,7.8),(.20,4.8),(.36,2.3)):
        sigma = metres*g.info['px_per_m']*g.size/4096
        blurred = cv2.GaussianBlur(height_atlas,(0,0),sigma)[g.mask]
        weight = cv2.GaussianBlur(coverage,(0,0),sigma)[g.mask]
        recess = blurred/np.maximum(weight,.001)-height
        occ += np.clip(recess-.005,0,.056)*gain
    return baked*np.exp(-np.minimum(.77,occ))


def run(size):
    start = time.monotonic()
    g = Geo("reichstag", size)
    count = len(g.pos)
    col = np.empty((count,3), np.float32)
    base, detail, rough, metallic, baked = np.empty((5,count), np.float32)
    for j, piece in enumerate(g.info['pieces']):
        mask = g.piece == j
        sub = copy.copy(g)
        for key in ('pos','nor','slot','ao','edge'):
            setattr(sub,key,getattr(g,key)[mask])
        for dst, result in zip((col,base,detail,rough,metallic,baked),paint_piece(sub,j)):
            dst[mask] = result
        print(piece, f"{time.monotonic()-start:.1f}s", flush=True)
    height = base + detail * .98
    ao = cavity(g,height,baked)
    assert np.isfinite(height).all() and np.isfinite(col).all()
    g.save('C2',col,height,rough,metallic,ao=ao,max_slope=1.4,name="Zinc and Lime")
    image = cv2.imread(ROOT+'work/reichstag/out/C2_N.png')[g.mask].astype(np.float32)/127.5-1
    slopes = np.hypot(image[:,1],image[:,2]) / image[:,0]
    print('Slope mean and p50/p95', slopes.mean(), np.percentile(slopes,[50,95]))
    print('Luma p95/max', np.percentile(luma(col),95), luma(col).max())
    print('Rough p05/p50/p95', np.percentile(rough,[5,50,95]))
    print('Mean baked/cavity AO', baked.mean(), ao.mean(), 'bare metal', metallic.mean())
    print('Seconds', round(time.monotonic()-start,1), flush=True)


if __name__ == '__main__':
    size = int(sys.argv[1]) if len(sys.argv)>1 else 4096
    if size not in (2048,4096):
        raise SystemExit('Choose 2048 or 4096.')
    run(size)
