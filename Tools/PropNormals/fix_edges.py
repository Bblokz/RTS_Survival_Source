"""Run after bake.py: fades to the old map near the borders so the maps still wrap."""
import cv2,numpy as np,os
D=os.path.dirname(os.path.abspath(__file__))
for n,axes in(('T_Steel_1_N',(0,1)),('T_BF_Trim_NormalDX',(1,))):
    o=cv2.imread(f'{D}/src/{n}.png').astype(np.float32)/255*2-1; f=f'{D}/out/{n}.png'; a=cv2.imread(f).astype(np.float32)/255*2-1; h,w=a.shape[:2]; m=np.ones((h,w),np.float32)
    for ax in axes:
        L=(h,w)[ax]; t=np.minimum(np.arange(L),np.arange(L)[::-1])/48.; t=np.clip(t,0,1); t=t*t*(3-2*t); m*=t[:,None] if ax==0 else t[None]
    r=o+(a-o)*m[...,None]; r/=np.linalg.norm(r,axis=2,keepdims=True); cv2.imwrite(f,np.clip((r*.5+.5)*255+.5,0,255).astype(np.uint8))
