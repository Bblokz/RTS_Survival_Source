"""Generate the shared 2K shrapnel surface atlas. Run with Python, Pillow, numpy and scipy."""
from pathlib import Path
import numpy as np
import sys
roof="--roof" in sys.argv
from PIL import Image,ImageDraw,ImageFont
from scipy.ndimage import gaussian_filter

out=Path(__file__).parent/'Build'
out.mkdir(exist_ok=True)
n=512
rng=np.random.default_rng(1407)
y,x=np.mgrid[0:n,0:n]/(n-1)
def noise(s):
    v=gaussian_filter(rng.normal(size=x.shape),s,mode='wrap')
    return v/v.std()
def sat(a):
    return np.clip(a,0,1)
def rgb(a):
    return a[...,None]
def star():
    if roof:
        # White, worn field cross with cut corners on the compact shield.
        return ((np.minimum(abs(x-.5),abs(y-.5))<.085)&(np.maximum(abs(x-.5),abs(y-.5))<.32)).astype(float)
    k=np.arange(10)*np.pi/5
    r=np.where(np.arange(10)%2,.153,.37)
    im=Image.new('L',(n,n))
    ImageDraw.Draw(im).polygon(list(zip(n*(.5+r*np.sin(k)),n*(.5-r*np.cos(k)))),255)
    return np.array(im)/255
def number():
    im=Image.new('L',(n,n))
    d=ImageDraw.Draw(im)
    d.text((256,235),'07',anchor='mm',font=ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf',305),fill=255)
    d.rectangle((158,0,167,512),fill=0)
    d.rectangle((300,0,309,512),fill=0)
    return np.array(im)/255
finishes=[
 ((83,96,60),.04,.63), ((52,58,56),.81,.42), ((126,129,119),.93,.32), ((18,20,19),.53,.61),
 ((202,149,67),.87,.31), ((132,81,44),0,.76), ((222,211,172),.02,.58), ((147,49,32),.14,.55),
 ((93,102,61),.05,.58), ((87,96,56),.06,.61), ((55,63,45),.09,.74), ((63,50,43),.52,.68),
 ((86,91,78),.63,.43), ((208,125,32),.06,.52), ((73,78,76),.75,.4), ((117,132,88),.12,.55)]
maps={k:np.zeros((n*4,n*4,3),np.uint8) for k in ('BC','MRA','N')}
for i,(color,metal,rough) in enumerate(finishes):
    broad,medium,fine,grain=noise(36),noise(7),noise(1.7),noise(.18)
    edge=np.minimum.reduce([x,y,1-x,1-y])
    border=np.exp(-np.abs(edge-.035)*49)
    scratch=Image.new('L',(n,n))
    pen=ImageDraw.Draw(scratch)
    for j in range(165):
        a,b=rng.uniform(0,n,2)
        pen.line((a,b,a+rng.normal()*33,b+rng.normal()*12),int(rng.uniform(50,255)),1)
    cuts=np.array(scratch)/255
    corrosion=medium*.53+fine*.46+grain*.25+broad*.42
    wear=sat((corrosion+border*2-1.48)*4+cuts*1.6)
    rust=sat((-corrosion-1.14)*2+.25*border)
    light=1+.082*broad+.06*medium+.065*fine+.065*grain+.32*cuts
    if roof and i in (0,8,9,10,15):
        color=(146,123,80) if i!=10 else (87,76,53)
    base=np.array(color)*rgb(light)
    if i in (8,9):
        mark=star() if i==8 else number()
        paint=rgb(mark*sat(1.24-.34*fine-.23*medium-.18*grain-1.2*cuts))
        base=base*(1-paint)+paint*rgb(light)*([191,49,32] if i==8 and not roof else [218,215,182])
    if i==5:
        lines=noise((.7,34))+.42*noise((2,50))
        base*=rgb(1+.15*lines)
        wear*=.24
        fine=lines
    if i in (2,4,12,14):
        rust*=.13
        wear*=.3
        base*=rgb(1+.055*noise((1,40)))
    alloy=[151,151,139] if i!=5 else [178,131,84]
    base=base*(1-rgb(wear))+rgb(wear*light)*alloy
    base=base*(1-rgb(rust))+rgb(rust*light)*[107,57,31]
    ao=sat(.94-.16*border-.18*rust+.045*broad+.027*medium)
    m=sat((metal+wear*(.90-metal))*(1-rust)) if i!=5 else 0*x
    r=sat(rough+medium*.058+broad*.046+grain*.046+rust*.24-wear*.13)
    h=gaussian_filter(.13*fine+.097*grain-.47*wear-.36*rust-.21*cuts,.48)
    dy,dx=np.gradient(h)
    normal=np.stack([-dx,-dy,np.ones_like(h)],axis=-1)
    normal=normal/np.linalg.norm(normal,axis=-1,keepdims=True)
    for key,data in [('BC',base),('MRA',np.stack([m,r,ao],axis=-1)*255),('N',(normal*.5+.5)*255)]:
        row,col=divmod(i,4)
        maps[key][n*row:n*(row+1),n*col:n*(col+1)]=np.clip(data,0,255).astype('uint8')
for key,data in maps.items():
    if roof:
        if key=='BC':
            Image.fromarray(data).save(out/'T_RoofShrapnel_BC.png')
    else:
        Image.fromarray(data).save(out/('T_Shrapnel_'+key+'.png'))

