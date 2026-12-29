"""Offline Victory Column atlas. python -B work/column/paint_column.py 4096 ABC"""
import sys, os, time
sys.dont_write_bytecode=True
os.environ.update(OMP_NUM_THREADS="4", OPENBLAS_NUM_THREADS="1", MKL_NUM_THREADS="1")
sys.path.insert(0,os.path.abspath(os.path.join(os.path.dirname(__file__),'../../lib')))
from lmlib import *
cv2.setNumThreads(3)
pi=np.float32(np.pi)
S=smooth
def tint(color,v):
    return rgb(*color)*np.asarray(v,np.float32).reshape(-1,1)
def line(x,w=.055):
    return S(w,.005,abs(x))
def cell(x,d):
    return abs((x+d*.5)%d-d*.5)
def level(x,d):
    return np.floor(x/d)
def rnd(x,y):
    # Deterministic stone-to-stone variation
    return ((x*13+y*39+x*y*3+x*x*7+y*y*11)%53)/52-.5
def joints(u,v,w,d,chip,stagger=.5,wrap=None):
    j=level(v,d)
    u=u+w*((j%2)*stagger)
    k=level(u,w)
    if wrap: k=k%wrap
    dist=np.minimum(cell(u,w),cell(v,d)) + chip*.022
    return S(.065,.007,dist),S(.105,.04,dist),rnd(k,j)
def skin(c,h,q,m):
    return np.column_stack((c,*[np.broadcast_to(v,len(c)) for v in (h,q,m)])).astype('f',copy=False)
def layer(a,b,w):
    return mix(a,b,w)
class Patch(Geo):
    # Keep tile projection and use an area mip for the atlas texel footprint.
    textures={}
    def _lod(self,name,tx):
        if tx>100: return super()._lod(name,tx)
        k=max(1,round(1/self.ppm/tx))
        if (name,k) not in self.textures:
            c,h=super()._lod(name,1e9)
            # Use integer reduction, preserving period in metres
            k=2**int(np.log2(k))
            return self.mip(name,k,c,h,tx)
        return self.textures[name,k]
    def mip(self,name,k,c,h,tx):
        if (name,k) not in self.textures:
            self.textures[name,k]=tuple(cv2.blur(a,(k,k)) if k>1 else a for a in (c,h))
        return self.textures[name,k]
    def __init__(self,g,idx):
        self._mpt=1/g.info['px_per_m']*4096/g.size
        self.ppm=g.info['px_per_m']*g.size/4096
        for key in ('slot','pos','nor','ao','edge','wall','up'):
            setattr(self,key,getattr(g,key)[idx])
        self.x,self.y,self.z=self.pos.T
        self.r=np.hypot(self.x,self.y)
        self.angle=np.arctan2(self.y,self.x)
        self.face=np.maximum(abs(self.x),abs(self.y))
        self.lat=np.where(abs(self.x)>abs(self.y),self.y,self.x)
        self.side=np.minimum(abs(self.x),abs(self.y))
        self.block=self.noise(4.5,33,3)-.5
        self.breaks=self.noise(.83,9,3)-.5
        self.chip=self.noise(.21,15,2)-.5
        self.streak=self.noise(.42,20,3,stretch=(1,1,7))-.5
        self.wear=S(.16,.76,self.edge)*S(.26,.85,self.ao)
        self.dirt=S(.64,.16,self.ao)
        self.speck=self.chip*.17+self.breaks*.19
        self.relief=self.breaks*.005+self.chip*.003
    def tiledata(self,name,d,plane=None):
        c,h=self.tile(name,d,(1.13,.37),plane=plane)
        return luma(c),h
    def pits(self,u,v,hits):
        # Shell spalls with secondary spray and a pale fracture lip
        dist=np.full(len(u),20.,'f')
        for i,(cx,cy,r) in enumerate(hits):
            rng=np.random.default_rng(i+219)
            for k in range(7):
                a,b=rng.normal(size=2)*r*1.6 if k else (0,0)
                reach=r*rng.uniform(.16,.44) if k else r
                dist=np.minimum(dist,np.hypot(u-cx-a,v-cy-b)-reach)
        return dist+self.chip*.21+self.breaks*.135
    def scars(self,p,dist,brick=False):
        cut=S(.022,-.022,dist)
        lip=line(dist-.03,.068)*(.63+self.chip*.65)
        dark=S(-.05,-.16,dist)
        p[:,:3]=mix(p[:,:3],tint((156,119,90) if brick else (183,161,130),1+self.speck-.47*dark+self.chip*.19),np.maximum(lip*.8,cut))
        p[:,3]+=.009*lip-cut*(.033+.025*dark)
        p[:,4]=mix(p[:,4],.93,cut)
        p[:,5]*=1-cut
    def camo(self,u,z):
        # Broad broken stripes sprayed across the assembled monument
        t=z+1.13*u+np.abs((u+z*.43+1.6)%9-4.5)*1.09+self.breaks*.32+self.chip*.16
        k=S(.0,.11,(t+2.6)%8.75-3.9)
        b=S(.0,.11,(t+2.6)%8.75-7.02)
        return mix(mix(rgb(71,78,53),rgb(157,133,91),k),rgb(68,53,41),b)
    def base(self,vs):
        x,y,z,u,s=self.x,self.y,self.z,self.lat,self.side
        f=self.face
        horizontal=abs(self.up)>.65
        U=np.where(horizontal,x,u)
        V=np.where(horizontal,y,z-1.10)
        wall=(z>1.1)&(z<6.10)&(f<8.4)
        tread=(f>9.0)&(s<3.3)
        floor=horizontal&(z<1.11)
        door=(f>8.38)&(s<1.51)&(z<=3.81)&(z>=.59)&(f<8.6)
        surround=(s<1.92)&(z<4.2)&wall
        corner=(s>7.23)&wall
        ash,ah=self.tiledata('granite',6.9)
        lime,lh=self.tiledata('plaster_grey',8.4)
        brick,bh=self.tile('brick_red',8.8)
        cement,ch=self.tiledata('concrete_board',8.1)
        a,b,j=self.block,self.breaks,self.chip
        tone=1+.36*a+self.speck+.9*(ash-.55)+.52*(lime-.53)
        plinth=~wall|(z<1.56)
        reveal=(wall&((z>5.76)|(z<1.58)))|corner|surround
        # run-off from bronze relief panels and iron hinges
        flux=S(1.75,1.43,abs(s-4.6))*S(2.46,2.38,z)*S(.8,2.3,z)
        lintel=S(2.1,1.4,s)*S(3.75,4.27,z)*S(6.7,4.3,z+.8*b+.5*a)
        strike=np.where(x<y,-u,u)
        spall=self.pits(strike,z+.19*np.sign(x+y)-.18*np.sign(x-y),[(-6.68,3.98,.37),(2.14,2.98,.17),(.6,5.25,.17),(6.96,2.2,.22)])
        spall+=np.where(abs(x)>abs(y),.17,0).astype('f')
        for i in vs:
            blockH=[.833333, .625,1.0][i]
            w=[2.075,1.66,2.36][i]
            q,be,st=joints(U+w*.5,V,w,blockH,j)
            t=tone+st*.25-.08*be
            colors=[(146,78,65),(179,164,137),(122,116,94)]
            main=tint(colors[i],t)
            if i==2:
                main=self.camo(u,z)*(t+.73*(cement-.35))[:,None]
            trim=tint([(88,55,49),(110,102,92),(84,81,69)][i],t)
            main=mix(main,trim,reveal*.84)
            main=mix(main,tint([(170,128,100),(73,66,54),(62,57,51)][i],1+b*.3),q*.83)
            h=self.relief+ah*.007+st*.005-.017*q-.006*be
            p=skin(main,h,[.39,.74,.81][i]+b*.13+q*.17,0)
            # damp granite socle, stairs and overhanging cap
            qs,bs,ss=joints(U,np.where(horizontal,V,z-.6),1.46,1.02,j)
            basecol=tint([(66,62,65),(92,79,67),(75,76,71)][i],tone+.3*ss-.42*qs-.14*bs)
            basecol=mix(basecol,tint([(108,97,90),(142,133,115),(111,105,87)][i],tone+.24*ss-.45*qs),floor|tread)
            p=layer(p,skin(basecol,h*.24+ah*.007-qs*.018-bs*.006,.53+.26*floor+.14*b,0),plinth&~surround)
            # re-pointed beds and a raised architectural stringcourse
            strip=np.maximum(line(z-5.73,.09),line(z-1.54,.085))*wall
            p[:,:3]=mix(p[:,:3],tint([(192,144,99),(197,185,158),(119,111,86)][i],tone),strip)
            p[:,3]+=.016*strip
            # Exposed core where a blast has pulled off courses of facing
            wound=1-np.minimum(np.hypot((strike+6.85)/2.75,(z-2.17)/2.35),np.hypot((strike-2.5)/1.44,(z-4.83)/1.25))
            wound+=.46*b+.27*j+.22*be+.29*a+np.where(abs(y)>abs(x),.12,-.07).astype('f')
            edge=wound-[.89,.29,.57][i]
            cut=hblend(ah*.3,bh*.4,.5+edge,.11)*wall
            core=(brick*.86+luma(brick)[:,None]*.14)*1.09
            p=layer(p,skin(core,bh*.017-.04,.88+b*.07,0),cut)
            lip=line(edge+.07,.11)*wall*(1-cut)
            p[:,:3]=mix(p[:,:3],tint((177,152,125),1+self.speck),lip*.91)
            p[:,3]-=.012*lip
            patch=(u>4.9+.3*b)&(z<2.58+.33*b+.2*j)&(u<7.6+.4*j)&wall|(u< -2.05)&(u> -3.72)&(z>4.3+.38*b)&(z<5.53+.42*j)&wall
            fill=patch*hblend(ah,ch,.65+b*.65+j*.47,.12)
            p=layer(p,skin(tint((124,119,105),.99+(cement-.36)*1.6+self.speck),ch*.018-.013,.89,0),fill)
            p[:,:3]=mix(p[:,:3],tint((58,78,64),.8+self.streak*.6),flux*(.23+S(.04,.4,self.streak)*.75))
            p[:,:3]*=(1-lintel*(.25+i*.12))[:,None]
            # Double doors with recessed coffers, iron rails, brass bosses
            panel=np.minimum(cell(s,.75),cell(z-.8,.92))
            rail=S(.139,.063,panel)
            studs=S(.085,.04,np.hypot(s-.21,z-2.13))
            doorcol=tint([(47,54,49),(67,49,39),(51,56,48)][i],1+self.speck+.48*rail-.46*line(s))
            doorcol=mix(doorcol,rgb(158,112,54),studs)
            # Dressed lintel and jambs with weathered cap and a bronze reveal
            casing=np.minimum(1.81-s,4.14-z)
            jamb=S(.01,-.02,-casing)*wall*(1-cut)
            reveal=line(casing-.18,.083)
            head=line(z-4.09,.086)
            trim=tint([(97,76,67),(159,143,117),(105,103,87)][i],tone+.32*head-.52*reveal-.3*q)
            p=layer(p,skin(trim,.019+.023*head-.013*reveal-.011*q,.61,0),jamb)
            p=layer(p,skin(doorcol,rail*.03-line(s)*.02+studs*.03,.52+.2*b,.93*studs+.31*rail*(1-studs)),door)
            self.scars(p,spall+np.where(wall,0.,5.),i==1)
            yield i,p

    def plaques(self,vs):
        u,z=self.side-4.60,self.z-3.60
        d=np.minimum(1.60-abs(u),1.2-abs(z))
        r=np.hypot(u,z)
        ang=np.arctan2(z,u)
        frame=line(d-.12,.105)+line(d-.31,.056)
        rim=line(r-.75,.074)
        # radiating bronze sun, embossed shield and boss
        rays=S(.04,.77,np.cos(ang*np.where(self.lat<0,16,12)))*S(.26,.4,r)*S(.89,.73,r)
        mark=S(.43,.36,r)
        boss=S(.29,0,r)
        bolt=S(.095,.05,np.hypot(abs(u)-1.4,abs(z)-1))
        relief=.029*frame+.024*rim+.019*rays+.024*bolt+.037*mark+.028*boss
        oxide=S(-.25,.25,self.block*.5+self.breaks+self.streak*.6+self.chip*.38+.28*self.dirt-9*relief)
        for i in vs:
            pat=S(.02,.97,oxide+[.06,.27,-.11][i])
            c=mix(tint((102,70,43),1+relief*11+self.speck),tint([(63,89,75),(76,111,101),(66,73,53)][i],1+self.speck),pat)
            if i==2: c=mix(c,rgb(51,53,43),.52-6*relief)
            yield i,skin(c,self.relief+relief-.006*pat,.37+.39*pat,(1-pat)*.87)
    def terrace(self,vs):
        x,y,z,r=self.x,self.y,self.z,self.r
        a,b,j=self.block,self.breaks,self.chip
        u=self.angle*5
        deck=self.up>.65
        q,be,st=joints(x,y,1.53,.92,j)
        tile,th=self.tiledata('ashlar_grey',9.4,(x,y))
        copper,cu=self.tiledata('copper_green',7.9,(x,y))
        band=S(.08,0,cell(r-.07,1.3))
        for i in vs:
            c=tint([(133,111,92),(152,140,120),(102,102,90)][i],1+self.speck+.22*a+.32*st-.33*q-.115*be)
            h=self.relief-.015*q-.009*be
            p=skin(c,h,.75+b*.18,0)
            if i==1:
                seam=line(cell(x,1.26),.086)
                bay=level(x,1.26)
                join=line(cell(y+.58*(bay%3),2.86),.066)
                green=1+1.22*(copper-.44)+self.speck+.26*a+.17*rnd(bay,2)-.33*join
                sheet=tint((68,98,90),green)
                sheet=mix(sheet,tint((134,143,124),green),seam)
                sheet=mix(sheet,tint((60,65,58),green),S(6.65,6.73,r))
                p=layer(p,skin(sheet,cu*.015+.026*seam-.012*join,.62+.24*b,0),deck&(z>11.5))
            else:
                ring=level(r-4,1.2)
                sector=self.angle*32/(2*pi)+.5*(ring%2)
                qr=np.maximum(line(cell(r-4,1.2),.068),line(cell(sector,1)*1.18,.068))
                arc=rnd(np.floor(sector)%32,ring)
                paving=1+(tile-.58)*.84+.25*a+self.speck+.3*arc-.36*qr
                border=(r>6.38)|(r<4.2)
                top=mix(tint((152,123,95),paving),tint((83,54,49),paving),border)
                if i==2:
                    top=self.camo(x,y+z)*(paving*.99)[:,None]
                    top=mix(top,tint((95,94,83),paving),S(.13,.25,a+b*.52+j*.29))
                p=layer(p,skin(top,th*.009-.019*qr+.006*arc,.71+.09*i,0),deck&(z>11.5))
            yield i,p
    def gallery(self,vs):
        x,y,z,r=self.x,self.y,self.z,self.r
        a,b,j=self.block,self.breaks,self.chip
        inside=self.slot==0
        drum=inside&(r<4.75)
        pier=(z<10.61)&(r>5.7)&~inside
        u,v=self.cylinder(0,0,4.6)
        # local column coordinates, sixteen pillars
        axis=np.rint(self.angle*8/pi)*pi/8
        phase=np.arctan2(y-6.3*np.sin(axis),x-6.3*np.cos(axis))
        flute=.5+.5*np.cos(phase*12)
        q=line(cell(z-6.94,.915))
        tile,th=self.tiledata('plaster_grey',8.4)
        chalk=1+(tile-.55)*1.34+self.speck+.32*a
        # glass tesserae laid in chevrons around a gilded lozenge frieze
        t=u*20/(2*pi*4.6)
        tilex=np.floor(t*10)/10
        tiley=level(z-6.6,.147)*.147
        seam=np.maximum(line(cell(t*1.445,.1445),.034),line(cell(z-6.6,.147),.034))
        motif=cell(tilex,1)*2+abs(tiley-2.06)*.58
        gold=((motif>.75)&(motif<1.04))|(motif<.29)|(abs(tiley-2.06)>1.63)
        hue=rnd(np.rint(tilex*10),np.rint(tiley/.147))
        cap=(z>10.59)&(z<10.91)|(z<7.22)&~drum
        corn=(z>10.9)
        border=np.maximum(line(z-11.06,.12),line(z-11.73,.12))
        med=S(.17,.11,np.hypot(cell(self.angle*7,pi*14/32),z-11.4))
        for i in vs:
            c=tint([(174,149,116),(124,113,98),(157,137,103)][i],chalk+.13*flute-.29*q+.22*rnd(np.rint(axis*8/pi),2))
            p=skin(c,self.relief+flute*.014-q*.018,.67+b*.21,0)
            d=tint([(78,48,42),(134,124,101),(66,66,55)][i],chalk-.18*line(cell(self.angle*7,pi*14/32)))
            p=layer(p,skin(d,self.relief-.014*line(cell(self.angle*7,pi*14/32)),.59,0),cap|corn|inside)
            highlight=np.maximum(border,med)
            p=layer(p,skin(tint([(181,136,68),(81,115,103),(131,112,76)][i],chalk),.026+med*.012,.47,.74 if i==0 else 0),highlight*corn)
            tess=mix(rgb(*[(39,83,82),(76,63,59),(90,72,48)][i]),rgb(*[(196,135,58),(160,129,79),(150,132,88)][i]),gold)
            mosaic=skin(tess*(1+.37*hue+.4*a-.36*seam+self.speck)[:,None],.009*hue-.012*seam,.34+.17*b,.67*gold if i!=2 else 0)
            erosion=hblend(th,self.chip,.32+b*.49+self.dirt*.21+a*.27+i*.05,.09)
            mosaic=layer(mosaic,skin(tint((112,105,90),chalk),th*.021-.027,.89,0),erosion)
            p=layer(p,mosaic,drum)
            yield i,p
    def shaft(self,vs):
        x,y,z=self.pos.T
        u,v=self.cylinder(0,0,2.77)
        a,b,j=self.block,self.breaks,self.chip
        limestone,ht=self.tiledata('plaster_grey',2*pi*2.77/2,(u,v))
        brown,hb=self.tiledata('ashlar_brown',2*pi*2.77/2,(u,v))
        drum=np.clip(level(z-13,6),0,3).astype(int)
        hband=(z-13)%6
        cuff=S(.31,.24,cell(z-13,6))
        bed=line(cell(z-13,6)-.37,.074)
        mount=(z<13.4)|(z>=36)
        drip=S(3.,4.51,hband)
        stains=drip*(.12+.54*S(-.1,.38,self.streak+b*.41))
        # localized hits on the southwest arc
        dist=self.pits(u,z,[(-6.07,15.9,.26),(-4.8,20.54,.34),(-6.77,27.56,.23),(-3.74,33.23,.26),(2.6,26,.17)])
        for i in vs:
            q,be,st=joints(u+pi*2.77,z-13,2*pi*2.77/[10,12,8][i],[1.,.75,1.5][i],j,wrap=[10,12,8][i])
            palette=[[(141,113,84),(180,154,117),(158,129,92),(190,166,126)],[(89,84,76),(111,104,97),(76,74,73),(137,128,111)],[(135,129,106),(105,103,84),(133,124,95),(145,130,97)]][i]
            t=1+self.speck+.27*a+1.18*(limestone-.54)+.31*(brown-.44)+.26*st-stains-.27*q-.085*be
            c=np.array(palette,'f')[drum]/255
            if i==2:
                c=mix(c,self.camo(np.sin(self.angle)*2.77-x*.82,z),S(.04,.13,.227+a*.32+b*.25+j*.26-be*.084))
            c=mix(c,rgb(*[(100,69,49),(52,59,57),(65,66,51)][i]),np.maximum(mount,cuff))
            c=mix(c,rgb(*[(196,160,103),(146,129,98),(155,137,92)][i]),bed)
            p=skin(c*t[:,None],self.relief+.013*ht+.003*hb-.018*q-.009*be+.024*cuff+.014*bed,.65+.16*b+.09*q+.07*i,0)
            fix=np.minimum(np.hypot(u+6.6-i*.91,(z-20.37)*1.03),np.hypot(u+3.1,(z-33.12)*1.23))
            fix=S(.98,.86,fix+.65*b+.37*j-.25*be+[.15,.01,.21][i])
            p=layer(p,skin(tint((121,113,99),1+1.6*(limestone-.55)+self.speck),ht*.022-.017,.91,0),fix*hblend(hb,ht,.72+.66*b+.22*j,.12))
            runoff=(stains*[.87,1.36,.98][i])*S(-.02,.37,self.streak)
            p[:,:3]=mix(p[:,:3],rgb(*[(101,64,43),(42,86,75),(96,64,43)][i]),runoff)
            self.scars(p,dist+(.11 if i==1 else .018)+((z<18)&(i==2))*.31)
            yield i,p

    def metal(self,vs):
        z=self.z
        a,b,j=self.block,self.breaks,self.chip
        iron=self.slot==3
        statue=z>38
        rust,rh=self.tiledata('rust_steel',6.3)
        f=(z-17.5)%6
        band=(line(f-.18,.1)+line(f-1.32,.1))*(~statue)
        barrel=(np.cos(self.angle*24)*.5+.5)*(~statue)
        t=1+self.speck+.21*a+rust*.42+.16*barrel-.13
        for i in vs:
            oxide=S(-.25,.25,.35*b+.48*a+.31*j+.36*self.dirt-.25*self.wear+[.02,.16,-.16][i])
            peel=hblend(rh*.32,b,.53+.4*a+.24*j+.23*b-.56*self.dirt+.34*self.wear+.31*band+.20*statue+[.08,-.28,-.15][i],.075)
            pat=tint([(62,83,68),(76,113,101),(75,72,49)][i],t)
            brass=tint([(128,85,46),(143,97,54),(99,64,39)][i],t)
            aged=skin(mix(brass,pat,oxide),rh*.009+self.relief,.4+.29*oxide,.94*(1-oxide))
            if i==2:
                aged=layer(aged,skin(self.camo(np.sin(self.angle)*2.77-self.x*.82,self.z)*t[:,None],rh*.005,.81,0),~statue)
            p=layer(aged,skin(tint((209,148,65),t),.006+self.relief,.29+b*.12,.97),peel)
            p[:,3]+=.017*band+.013*barrel
            # Orange oxide from the railing feet on the coping is added in weather().
            rusted=S(.04,.31,rust-.19+.24*b)
            p=layer(p,skin(mix(rgb(55,57,58),rgb(119,65,41),rusted),rh*.01,.42+rusted*.4,.92*(1-rusted)),iron)
            yield i,p
    def weather(self,p,i):
        z=self.z
        a,b,j=self.block,self.breaks,self.chip
        # soot travels up from the damaged west corner, weaker around top edges
        run=S(.03,.41,self.streak+b*.41)
        eaves=np.maximum(S(4.5,6.1,z)*S(6.7,6.1,z),S(10.3,11.9,z)*S(12.4,11.9,z))
        eaves=np.maximum(eaves,S(34.,36.,z)*S(37.1,36.,z))
        smoke=S(-2.2,-7,self.x+.18*self.y+a*3+b*2.7+self.streak*.63)*S(.5,3.8,z)*S(16,6,z)
        if i==1:
            smoke+=S(.7,-2.4,self.x+2*a+b)*S(17.,24,z)*S(36.,28.,z)*.88
        soot=np.clip(smoke*[.37,.62,.34][i]+eaves*(.15+.34*run)+self.dirt*.12,0,.92)
        damp=np.maximum(S(2.27,.41,z+.77*a+.46*b),self.dirt*.67)*(.62+.4*run+.25*b)
        p[:,:3]=mix(p[:,:3],tint((34,32,31),1+self.speck),soot)
        p[:,:3]=mix(p[:,:3],rgb(48,52,36),damp*.67)
        p[:,4]=mix(p[:,4],.91,soot)-damp*.32
        p[:,5]*=(1-soot)*(1-damp)
        dust=np.clip(self.up,0,1)*S(-.34,.5,b+.37*a+.44*j)*(.24+.27*self.dirt)
        p[:,:3]=mix(p[:,:3],rgb(173,154,127),dust)
        rail=(z>36.53)&(z<37.13)&(self.r>3.32)
        rust=rail*S(.14,.02,cell(self.angle*3.54,2*pi*3.54/24)+j*.17)*(.5+run*.45)
        p[:,:3]=mix(p[:,:3],rgb(115,66,39),rust)
        p[:,4]=mix(p[:,4],.92,dust)
        p[:,5]*=1-dust
        p[:,:3]=mix(p[:,:3],rgb(189,164,128),self.wear*.34*(1-p[:,5]))
        p[:,:3]*=(.83+.17*self.ao-.12*run*self.wall)[:,None]
        p[:,3]+=dust*.011-self.wear*.009
        p[:,4:]=np.clip(p[:,4:],0,1)
        p[:,:3]=np.clip(p[:,:3],.066,.92)
        return p

def main(size,variants):
    import gc
    start=time.monotonic()
    g=Geo('column',size)
    vs=['ABC'.index(v) for v in variants]
    print('loaded',len(g.pos),flush=True)
    sl,z=g.slot,g.pos[:,2]
    region=np.select([sl>=2,(sl==1)&(z<5),z<6.56,(abs(g.up)>.65)&((z<6.64)|(z>10.9)),z<11.91],[0,1,2,3,4],5)
    results={i:np.empty((len(sl),6),'f') for i in vs}
    for reg,method in enumerate(['metal','plaques','base','terrace','gallery','shaft']):
        ids=np.flatnonzero(region==reg)
        for idx in np.array_split(ids,max(1,int(np.ceil(len(ids)/900000)))):
            g1=Patch(g,idx)
            for i,p in getattr(g1,method)(vs):
                results[i][idx]=g1.weather(p,i)
            del g1,p
        print(method,round(time.monotonic()-start,1),flush=True)
    import lmlib
    Patch.textures.clear()
    lmlib._T.clear()
    gc.collect()
    for i in vs:
        p=results.pop(i)
        g.save('ABC'[i],p[:,:3],p[:,3],p[:,4],p[:,5],name=['Swedish Red','Scorched Limestone','Field Grey'][i])
        del p
        print(round(time.monotonic()-start,1),flush=True)
if __name__=='__main__':
    main(int(sys.argv[1]),sys.argv[2] if len(sys.argv)>2 else 'ABC')

