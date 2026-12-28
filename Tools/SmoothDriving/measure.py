"""measure.py <label> [label2 ...]: small turns, turns on the spot and avoidance totals from the steering traces."""
import re,sys,glob,os,collections
KEYS="phase t name x y yaw speed steer throttle point target_distance target_angle path_left deadzone reverse stuck flocking push pass_side backoff speed_cap gap blocker neighbours off_navmesh".split()
def wrap(a): return (a+180)%360-180
def load(path):
    rows=collections.defaultdict(list); res=[]
    for l in open(path,errors="ignore"):
        if "RTS_STEER " in l:
            v=l.split("RTS_STEER ",1)[1].strip().split(",")
            if len(v)!=len(KEYS): continue
            d=dict(zip(KEYS,v))
            for k in KEYS:
                if k not in("name","blocker"): d[k]=float(d[k])
            rows[d["name"]].append(d)
        elif "RESULT phase=" in l or "GOALS phase=" in l: res.append(dict(re.findall(r"([\w()/]+)=(\S+)",l.split("RTS_VEHICLE_AVOIDANCE",1)[1])))
    return rows,res
def drives(r):
    run=[r[0]]
    for a,b in zip(r,r[1:]):
        if b["t"]-a["t"]<0.35 and a["phase"]==b["phase"]: run.append(b)
        else:
            if len(run)>5: yield run
            run=[b]
    if len(run)>5: yield run
def swings(run,h=4.):
    """[(t0,t1,degrees)]: turns one way of at least h degrees, before the hull turns h back."""
    y=[0.]
    for a,b in zip(run,run[1:]): y.append(y[-1]+wrap(b["yaw"]-a["yaw"]))
    out=[];d=0;ext=0;start=0
    for i,v in enumerate(y):
        if d==0:
            if abs(v-y[start])>=h: d=1 if v>y[start] else -1; ext=i
        elif (v-y[ext])*d>0: ext=i
        elif (y[ext]-v)*d>=h: out.append((start,ext,y[ext]-y[start]));start=ext;ext=i;d=-d
    if d: out.append((start,ext,y[ext]-y[start]))
    return out,y
def measure(path):
    rows,res=load(path); m=collections.Counter(); ev=[]
    for n,r in rows.items():
        for run in drives(r):
            sw,y=swings(run)
            m["minutes"]+=(run[-1]["t"]-run[0]["t"])/60; m["degrees"]+=sum(abs(b-a) for a,b in zip(y,y[1:]))
            for a,b in zip(run,run[1:]):
                dt=b["t"]-a["t"]; m["metres"]+=((a["x"]-b["x"])**2+(a["y"]-b["y"])**2)**.5/100
                rate=abs(wrap(b["yaw"]-a["yaw"]))/max(dt,.01)
                if b["speed"]<60 and rate>8: m["spot_s"]+=dt; m["spot_deg"]+=rate*dt
                m["stuck_s"]+=dt*b["stuck"]; m["still_s"]+=dt*(b["speed"]<25 and rate<=8)
            last=0
            for q in run:
                s=(q["steer"]>.15)-(q["steer"]<-.15)
                if s and last and s!=last: m["flips"]+=1
                last=s or last
            for (a0,a1,d1),(b0,b1,d2) in zip(sw,sw[1:]):
                if min(abs(d1),abs(d2))<=60 and run[b1]["t"]-run[a0]["t"]<6:
                    part=run[a0:b1+1]; av=any(abs(q["push"])>.05 or q["gap"]>=0 or q["backoff"] for q in part)
                    m["wiggle_avoid" if av else "wiggle_alone"]+=1
                    ev.append((n,part,d1,d2,av))
            # spinning: over 300 degrees turned within 200 cm of one place
            i=0
            while i<len(run):
                j=i;tot=0
                while j+1<len(run) and (run[j+1]["x"]-run[i]["x"])**2+(run[j+1]["y"]-run[i]["y"])**2<200**2:
                    tot+=abs(y[j+1]-y[j]); j+=1
                if tot>300: m["spins"]+=1; i=j
                i+=1
    return m,ev,res
NAMES=[("metres","metres driven",0),("wiggle_alone","small back-and-forth turns, alone /100 m",1),("wiggle_avoid","same, near others /100 m",1),("flips","steering flips /100 m",1),("degrees","degrees turned /100 m",1),("spot_s","s turning on the spot /100 m",1),("spins","spins (300 deg in one place)",0),("still_s","s standing still /100 m",1),("stuck_s","s stuck",0)]
if __name__=="__main__":
    labels=sys.argv[1:]; base="Saved/SmoothDrive/runs/"
    files=sorted({os.path.basename(f)[:-4] for l in labels for f in glob.glob(base+l+"/*.log")}); total={l:collections.Counter() for l in labels}
    for f in files+["ALL"]:
        ms=[]
        for l in labels:
            if f=="ALL": ms.append((total[l],[])); continue
            p=f"{base}{l}/{f}.log"; m,ev,res=measure(p) if os.path.exists(p) else (collections.Counter(),[],[]); total[l]+=m; ms.append((m,res))
        print("##",f)
        for k,t,per in NAMES: print(f"  {t:48}"+"".join(f"{(m[k]*100/max(m['metres'],1) if per else m[k]):12.2f}" for m,_ in ms))
        for i in range(max((len(r) for _,r in ms),default=0)):
            for l,(_,r) in zip(labels,ms):
                if i<len(r): print("   ",l,{k:v for k,v in r[i].items() if k in("phase","t","busy","arrivals","overlap_pair_seconds(pp/ee/pe)","deepest(pp/ee/pe)","stalled_s","moving_s","distance_m","jumps","ordered","finished","on_slot","facing","avg_location_error","slowest_arrival_s")})
