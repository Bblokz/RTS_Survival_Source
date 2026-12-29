import sys; sys.path.insert(0,'V:/RR_Velbert/terrain/tools_r6')
import numpy as np
from PIL import Image
from calib6 import gp,gm,two
SP={'grave':(-26500,33500,70),'grave_near':(-28900,33700,35),'hollow_start':(-25800,-22300,60),'hollow':(1700,-25100,60),'camp_lane':(-13500,10500,90),'start':(-19000,-30000,70),'mouth':(31500,-5500,80),'heath':(27000,-6200,60)}
ims=[]
for k,(x,y,w) in SP.items():
    a=255*np.clip(np.asarray(gp.view(x,y,w,960,540)),0,1); print('%-10s'%k,two(a),flush=True); ims.append(a)
S=Image.new('RGB',(1920,540*((len(ims)+1)//2)))
for i,a in enumerate(ims): S.paste(Image.fromarray(a.astype(np.uint8)),(i%2*960,i//2*540))
S.save('V:/RR_Velbert/terrain/r3/'+sys.argv[1]+'.jpg',quality=88)
