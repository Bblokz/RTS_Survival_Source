import re,sys,statistics as st
from collections import defaultdict
V=("off","on"); Q=[(v,V[(i+r+j)%2]) for r in range(6) for i in range(2) for j,v in enumerate(("45m","12m"))]
D=defaultdict(list); cur=None
for l in open(sys.argv[1],errors='ignore'):
    m=re.search(r'LogRHI: +[\d.]+% +([\d.]+)ms +(.*)',l)
    if not m: continue
    ms,n=float(m[1]),m[2]; k=re.match(r'SceneCapture CobbleTiming(\d+)',n)
    if k: cur=int(k[1]); continue
    if cur is None: continue
    k=re.match(r'BasePass (\d+) draws?',n)
    if k and int(k[1])>0: D[Q[cur]].append(ms); cur=None
for v in("45m","12m"):
    for x in V: print(v,x,D[v,x] and st.median(D[v,x]),sorted(D[v,x]))
