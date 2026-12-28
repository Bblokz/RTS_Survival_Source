"""short.py <label> ...: one line per run and label with totals, not rates."""
import sys,glob; sys.path.insert(0,"Source/Tools/SmoothDriving"); sys.argv,L=sys.argv[:1],sys.argv[1:]
import importlib.util,io,contextlib
with contextlib.redirect_stdout(io.StringIO()):
    s=importlib.util.spec_from_file_location("m","Source/Tools/SmoothDriving/measure.py"); m=importlib.util.module_from_spec(s)
    try: s.loader.exec_module(m)
    except (SystemExit,IndexError,ZeroDivisionError,ValueError): pass
print(f"{'run':12}{'label':9}{'metres':>7}{'deg/100m':>9}{'pairs':>6}{'sw<=60':>7}{'spot_s':>7}{'stuck':>6}{'still':>6}{'stall':>6}{'arriv':>6}{'fin':>6}{'time':>5} overlap deepest")
for n in "alone_half alone_mix crowd_half crowd_mix orders_half orders_mix".split():
    for l in L:
        try: rows,res=m.load(f"Saved/SmoothDrive/runs/{l}/{n}.log")
        except FileNotFoundError: continue
        M=D=P=S=spot=stuck=still=0
        for r in rows.values():
            for run in m.drives(r):
                sw,y=m.swings(run)
                S+=sum(abs(a[2])<=60 for a in sw); P+=sum(run[b[1]]["t"]-run[a[0]]["t"]<6 and min(abs(a[2]),abs(b[2]))<=60 for a,b in zip(sw,sw[1:]))
                for a,b in zip(run,run[1:]):
                    dt=b["t"]-a["t"]; d=((b["x"]-a["x"])**2+(b["y"]-a["y"])**2)**.5; t=abs(m.wrap(b["yaw"]-a["yaw"]))
                    M+=d/100; D+=t; spot+=dt*(b["speed"]<60 and t/dt>8); still+=dt*(b["speed"]<15 and t/dt<=8); stuck+=dt*b["stuck"]
        g=[r for r in res if "ordered" in r]; e=[r for r in res if "arrivals" in r]
        ov=[r["overlap_pair_seconds(pp/ee/pe)"] for r in e if r["overlap_pair_seconds(pp/ee/pe)"]!="0.0/0.0/0.0"]; dp=[r["deepest(pp/ee/pe)"] for r in e if r["deepest(pp/ee/pe)"]!="0/0/0"]
        print(f"{n:12}{l:9}{M:7.0f}{D/M*100:9.0f}{P:6}{S:7}{spot:7.0f}{stuck:6.0f}{still:6.0f}{sum(float(r['stalled_s']) for r in e):6.0f}{sum(int(r['arrivals']) for r in e):6}{sum(int(r['finished']) for r in g):6}{sum(int(r['t']) for r in e):5} {ov or 0} {dp or 0}")
