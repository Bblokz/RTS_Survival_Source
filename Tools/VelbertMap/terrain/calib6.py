import sys, numpy as np
from PIL import Image
sys.path.insert(0,'V:/RR_Velbert/terrain/tools_r6')
import ground_measure as gm, ground_preview as gp
def two(a):
    d=a[...,0]-a[...,2]; g=a[...,1]-(a[...,0]+a[...,2])/2
    return 'L %3.0f R-B %5.1f  >=-2: %2.0f%%  >8: %2.0f%%  <-10: %2.0f%%  G-(R+B)/2 %4.1f'%((a@[.2126,.7152,.0722]).mean(), d.mean(),100*(d>=-2).mean(),100*(d>8).mean(),100*(d<-10).mean(),g.mean())
P={'lie1':(-400,-10800),'lie2':(4200,11200),'lie3':(11000,32000)}
U='V:/RR_Velbert/decoy/ue/'
if __name__=='__main__':
    if len(sys.argv)<2:
        for k in P:
            for f in ('real_%s_dark.png','real_zoom%s_dark.png'):
                n=U+(f%k if 'zoom' not in f else f%k[-1]); a=np.asarray(Image.open(n).convert('RGB'),float); print(n.rsplit('/',1)[1],a.shape,two(a[::2,::2]))
    SP={'lie1':(-400,-10800,200),'lie2':(4200,11200,200),'lie3':(11000,32000,200),'start':(-20500,-29600,60),'yard':(-7000,-30000,80),'fob':(-16800,12000,60),'north_road':(29000,-15000,60),'zoom_moor':(14000,15000,60),'valley':(-15000,3000,60),'overview':(0,0,900)}
    ims=[]
    for k,(x,y,w) in SP.items():
        a=255*np.clip(np.asarray(gp.view(x,y,w,800,450)),0,1); print('preview %-10s'%k,two(a),gm.numbers(a),flush=True); ims.append(a)
    S=Image.new('RGB',(1600,450*((len(ims)+1)//2)))
    for i,a in enumerate(ims): S.paste(Image.fromarray(a.astype(np.uint8)),(i%2*800,i//2*450))
    S.save('V:/RR_Velbert/terrain/r3/'+(sys.argv[1] if len(sys.argv)>1 else 'calib')+'.jpg',quality=90)
