"""stands.py <label> ...: every stand of over 6 s with a running move and no blocker."""
import sys,io,contextlib; L=sys.argv[1:]
KEYS="phase t name x y yaw speed steer throttle point target_distance target_angle path_left deadzone reverse stuck flocking push pass_side backoff speed_cap gap blocker neighbours off_navmesh".split()
for l in L:
  for n in "alone_half alone_mix crowd_half crowd_mix".split():
    open_={}; out=[]
    def close(k):
        a,b=open_.pop(k)
        if b[0]-a[0]>6: out.append(f"{k[4:-4]}@{a[0]:.0f}+{b[0]-a[0]:.0f}s({a[1]:.0f},{a[2]:.0f} thr{b[3]:.2f} ang{b[4]:.0f} stuck{b[5]:.0f} dz{b[6]:.0f})")
    try: f=open(f"Saved/SmoothDrive/runs/{l}/{n}.log",errors="ignore")
    except FileNotFoundError: continue
    for s in f:
        if "RTS_STEER " not in s: continue
        v=dict(zip(KEYS,s.split("RTS_STEER ",1)[1].strip().split(","))); k=v["name"]
        q=tuple(float(v[z]) for z in("t","x","y","throttle","target_angle","stuck","deadzone"))
        if k in open_:
            a,b=open_[k]
            if q[0]-b[0]<1 and abs(q[1]-a[1])<150 and abs(q[2]-a[2])<150 and v["blocker"]=="-" and not q[6]: open_[k]=(a,q); continue
            close(k)
        open_[k]=(q,q)
    for k in list(open_): close(k)
    print(l,n,len(out),*out[:9],sep="\n   " if out else " ")
