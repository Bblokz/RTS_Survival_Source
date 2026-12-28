import re,glob,sys,math
N="align ease wait oneside nopull gradual release noreverse".split(); R=[]
for l in sys.argv[1:]:
  for f in glob.glob(f"Saved/SmoothDrive/runs/wide_{l}/puma_*.log"):
    k,s=map(int,re.search(r"puma_(\d+)_(\d+)",f).groups()); t=open(f,errors="ignore").read()
    if "AVOIDANCE RESULT DONE" not in t: print("not done",f); continue
    r=re.findall(r"AVOIDANCE RESULT phase=\w+ t=(\d+).*?overlap_pair_seconds\S*=(\S+) .*?stalled_s=([\d.]+).*?distance_m=(\d+).*?jumps=(\d+)",t); g=re.findall(r"finished=(\d+)",t)
    R.append((k,s,sum(float(x[2]) for x in r),sum(int(x[0]) for x in r),sum(int(x[3]) for x in r),sum(int(x) for x in g),sum(x[1]!="0.0/0.0/0.0" for x in r)))
print(len(R),"runs"); m={k:[sum(r[c] for r in R if r[0]==k)/sum(r[0]==k for r in R) for c in(2,3)] for k in range(1,7)}
for s in sorted({r[1] for r in R}): q=[r for r in R if r[1]==s]; print(s,len(q),"stalled",round(sum(r[2] for r in q)/len(q)),"time",round(sum(r[3] for r in q)/len(q)),"fin",sum(r[5] for r in q)/len(q),"overlaps",sum(r[6] for r in q))
for b,n in enumerate(N):
    o=[]
    for i,c in enumerate((2,3)):
        A=[r[c]-m[r[0]][i] for r in R if r[1]>>b&1]; B=[r[c]-m[r[0]][i] for r in R if not r[1]>>b&1]
        if A and B:
            v=lambda x:sum((y-sum(x)/len(x))**2 for y in x)/max(1,len(x)-1)/len(x); o.append(f"{sum(A)/len(A)-sum(B)/len(B):+.0f} +-{math.sqrt(v(A)+v(B)):.0f}")
    print(f"{n:10} on minus off: stalled, time per run:",*o)
