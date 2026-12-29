import re,sys,statistics as st
from collections import defaultdict
V=("live","R2","A","B","C"); Q=[(p,v,V[(i+r+j)%5]) for p in("nanite","raster") for r in range(6) for i in range(5) for j,v in enumerate(("45m","12m"))]
D=defaultdict(list); cur=None; base=None
for l in open(sys.argv[1],errors='ignore'):
    m=re.search(r'LogRHI: +[\d.]+% +([\d.]+)ms +(.*)',l)
    if not m: continue
    ms,n=float(m[1]),m[2]
    k=re.match(r'SceneCapture CobbleTiming(\d+)',n)
    if k: cur=int(k[1]); continue
    if cur is None: continue
    k=re.match(r'BasePass (\d+) draws?',n)
    if k and int(k[1])>0: D[Q[cur]].append(ms); cur=None
print(sum(map(len,D.values())),'values')
for p in("nanite","raster"):
    for v in("45m","12m"):
        b=st.median(D[p,v,"live"]) if D[p,v,"live"] else 0
        for x in V:
            d=D[p,v,x]
            if d: print(p,v,x,'median %.2f (%+.2f)'%(st.median(d),st.median(d)-b),sorted(d))
