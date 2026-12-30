"""Level dip at the loop point: 12 ms round the seam against how often such a dip occurs elsewhere in the same loop."""
from kit import *
for s,r in catalog.S.items():
    for slot in r["slots"]:
        if not slot["loop"]: continue
        for f in "ABCDE":
            p=HOME+"new/%s/%s_%s.wav"%(s,f,slot["id"])
            if not os.path.exists(p): continue
            x,_=sf.read(p); y=np.concatenate([x[-SR//2:],x,x[:SR//2]])**2; w=int(.008*SR); W=int(.08*SR)
            c=np.concatenate([[0],np.cumsum(y)]); m=lambda i,w:(c[i+w]-c[i])/w
            i=np.arange(W,len(y)-W-w,w//4); d=10*np.log10((m(i,w)+1e-9)/((m(i-W,W)+m(i+w,W))/2+1e-9))
            near=(np.abs(i+w//2-SR//2)<.013*SR); v=d[near].min(); share=(d[~near]<v).mean()
            if v<-9 and share<.02: print("DIP %s/%s_%s %.0f dB, rarer than %.1f%%"%(s,f,slot["id"],v,100*share))
