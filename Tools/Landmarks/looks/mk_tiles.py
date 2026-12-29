import cv2,numpy as np,os
S='tiles/'; D='tiles2k/'; N=2048
rd=lambda f:cv2.imread(S+f+'.png',-1)
def hfromn(n,gl=False):
    n=n[...,:3][...,::-1].astype(np.float32); n=n/(65535. if n.max()>300 else 255.)*2-1; z=np.clip(n[...,2],.2,1); p=-n[...,0]/z; q=-n[...,1]/z*(-1 if gl else 1); h,w=p.shape; u=np.fft.fftfreq(w)[None]*2*np.pi; v=np.fft.fftfreq(h)[:,None]*2*np.pi; k=u*u+v*v; k[0,0]=1
    F=(-1j*u*np.fft.fft2(p)-1j*v*np.fft.fft2(q))/k; F[0,0]=0; F*=(k>(2*np.pi/w*3)**2); return np.fft.ifft2(F).real.astype(np.float32)
def lum(c): g=cv2.cvtColor(c,6).astype(np.float32); return g-cv2.GaussianBlur(g,(0,0),40)
def crop(a,y0,y1,x0=0,x1=1): h,w=a.shape[:2]; return a[int(y0*h):int(y1*h),int(x0*w):int(x1*w)]
T={'brick_red':('T_BerlinRuin_Brick_D',None),'plaster_grey':('T_BerlinRuin_Plaster_D',None),'rubble_brick':('T_BerlinRuin_Rubble_D',None),'concrete_board':('T_BF_Sooted_Fortress_BaseColor','T_BF_Sooted_Fortress_NormalDX'),'concrete_stained':('T_Concrete_wall_2_basecolor','T_Concrete_wall_2_normal'),'concrete_light':('T_OW_Concrete_D','T_OW_Concrete_N'),'concrete_dark':('T_Prypyat_RidgeConcrete_base_color','T_Prypyat_RidgeConcrete_N'),'granite':('T_OW_Granite_D','T_OW_Granite_N'),'rust_steel':('T_OW_RustSteel_D','T_OW_RustSteel_N'),'earth':('T_OW_Earth_D',None),'rubble_stone':('T_ParisRuin_Rubble_D','T_ParisStoneRelief_Rubble_N'),'stone_core':('T_ParisStoneRelief_Core_D',None),'ashlar_brown':('T_WAR_Esc_Ashlar_D','T_WAR_Esc_Ashlar_N'),'roof_sheet':('T_WAR_Esc_Roof_D','T_WAR_Esc_Roof_N'),'setts':('T_WAR_Esc_Setts_D','T_WAR_Esc_Setts_N'),'copper_green':('T_BerlinBrewery_Copper_D','T_BerlinBrewery_Copper_N!'),'tile_green':('T_BerlinBrewery_Tile_D','T_BerlinBrewery_Tile_N!'),'roof_tile':('T_ThickRoof_basecolor','T_ThickRoof_normal')}
C={'ashlar_cream':('T_ParisRuin_Face_D',(0,.415)),'ashlar_grey':('T_ParisRelief_Face_D',(0,.415)),'zinc':('T_ParisRuin_Face_D',(.44,.60)),'fieldstone':('T_ParisRuin_Core_D',(0,.41)),'timber':('T_ParisRuin_Core_D',(.44,.59)),'brick_brown':('T_ParisRuin_Core_D',(.62,.83))}
out=[]
def put(n,c,h,sx):
    c=c[...,:3]; c=(c/257).astype(np.uint8) if c.dtype==np.uint16 else c; h=h/ max(1e-6,np.percentile(np.abs(h),98)); h=np.clip(h*.45+.5,0,1); cv2.imwrite(D+n+'_c.png',c); cv2.imwrite(D+n+'_h.png',(h*65535).astype(np.uint16)); s=cv2.resize(c,(230,230)); g=cv2.cvtColor(cv2.resize((h*255).astype(np.uint8),(230,230)),8); cv2.putText(s,n+' '+str(sx),(3,12),0,.4,(0,0,0),3); cv2.putText(s,n+' '+str(sx),(3,12),0,.4,(255,255,255),1); out.append(np.vstack([s,g]))
for n,(c,m) in T.items():
    c=cv2.resize(rd(c),(N,N)); h=lum((c[...,:3]/257).astype(np.uint8) if c.dtype==np.uint16 else c[...,:3]) if m is None else hfromn(cv2.resize(rd(m.strip('!')),(N,N)),m.endswith('!')); put(n,c,h,'')
for n,(c,(a,b)) in C.items(): c=crop(rd(c),a,b); put(n,c,lum(c[...,:3]),'%dx%d'%(c.shape[1],c.shape[0]))
while len(out)%8: out.append(out[0]*0)
cv2.imwrite('tiles2k.jpg',np.vstack([np.hstack(out[i:i+8]) for i in range(0,len(out),8)]))
