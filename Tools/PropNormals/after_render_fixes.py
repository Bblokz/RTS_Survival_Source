"""Run once after the bakes: corrections from the first in-engine render. Reads *_v1.png copies so it can be rerun."""
import cv2,numpy as np,os,shutil
D=os.path.dirname(os.path.abspath(__file__))
def rd(f):
    f1=f.replace('.png','_v1.png'); os.path.exists(f1) or shutil.copy(f,f1); return cv2.imread(f1).astype(np.float32)/255*2-1
def wr(f,v):
    v=v/np.linalg.norm(v,axis=2,keepdims=True); cv2.imwrite(f,np.clip((v*.5+.5)*255+.5,0,255).astype(np.uint8))
def soft(v,k,s):   # k = strength of the coarse/large grain, s = strength of the sharp features (edges, bolts, seams)
    m=np.hypot(v[...,1],v[...,2]); w=np.clip((cv2.GaussianBlur(m,(0,0),2)-.22)/.2,0,1)[...,None]; r=v.copy(); r[...,1:]*=(k+(s-k)*w); return r
f=D+'/none/out/T_BigGenerator_N.png'; wr(f,soft(rd(f),.15,.45))
f=D+'/none/out/T_PostApoBridges_N.png'; v=rd(f); r=soft(v,.55,.8); h,w=v.shape[:2]; y0,y1,x0,x1=h//2,int(h*.75),int(w*.75),w; r[y0:y1,x0:x1]=v[y0:y1,x0:x1]; wr(f,r)   # masonry stays
f=D+'/atlas/out/T_PostApo_HouseAtlas_Normal.png'; v=rd(f); s=cv2.imread(D+'/atlas/src/T_PostApo_HouseAtlas_Normal.png').astype(np.float32)/255*2-1; h,w=v.shape[:2]; v[:h//2,:w//2]=s[:h//2,:w//2]; wr(f,v)   # window glass keeps the old smooth map

f=D+'/steel/out/T_Metal_Gold_N.png'; v=rd(f); v[...,1:]*=.45; wr(f,v)   # shared with ore, polished marble and copper
