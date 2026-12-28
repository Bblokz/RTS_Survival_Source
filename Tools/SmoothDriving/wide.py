"""wide.py <label>: evasion totals, old (0) against new (255) driving, per vehicle and phase."""
import re,sys,glob,collections
O=f"Saved/SmoothDrive/runs/wide_{sys.argv[1]}"
T=collections.defaultdict(lambda: collections.Counter()); by=collections.defaultdict(lambda: collections.defaultdict(list)); odd=[]
for f in sorted(glob.glob(O+"/*.log")):
    n,k,s=re.search(r"(\w+?)_(\d+)_(\d+)\.log",f.replace("\\","/")).groups(); c=T[n,s]; t=open(f,errors="ignore").read()
    if "AVOIDANCE RESULT DONE" not in t: odd.append((f,"NOT DONE")); continue
    c["runs"]+=1
    for m in re.finditer(r"RTS_VEHICLE_AVOIDANCE (RESULT|GOALS) (phase=.*)",t):
        d=dict(re.findall(r"([\w()/]+)=(\S+)",m[2])); p=d["phase"]
        if m[1]=="RESULT":
            a=[float(x) for x in d["overlap_pair_seconds(pp/ee/pe)"].split("/")]; b=max(float(x) for x in d["deepest(pp/ee/pe)"].split("/"))
            c["overlap_s"]+=sum(a); c["deepest"]=max(c["deepest"],b); c["time"]+=int(d["t"]); c["stalled"]+=float(d["stalled_s"]); c["metres"]+=int(d["distance_m"]); c["arrivals"]+=int(d["arrivals"]); c["jumps"]+=int(d["jumps"]); c["tilt"]=max(c["tilt"],float(d["tilt_deg"]))
            by[n,p][s].append(int(d["t"]))
            if sum(a) or b: odd.append((n,k,s,p,d["overlap_pair_seconds(pp/ee/pe)"],d["deepest(pp/ee/pe)"]))
        else:
            for q in("ordered","finished","on_slot","facing"): c[q]+=int(d[q])
for k,c in sorted(T.items()): print(k,{a:round(b,1) for a,b in c.items()})
for k,v in sorted(by.items()): print(k,{s:(round(sum(x)/len(x)),sorted(x)) for s,x in v.items()})
print(*odd,sep="\n")
