"""Table of the evasion logs <prefix>_<kind>_<n>.log in Saved/RunningGear/logs: summarize_evasion.py [prefix]."""
import glob, re, sys
PREFIX = sys.argv[1] if len(sys.argv) > 1 else "evade"
L = "D:/UE5Projects/RTS_Survival/Saved/RunningGear/logs/" + PREFIX + "_%s_[1-9].log"
PH = ["same_point", "formation", "split", "swap", "shuffle"]
for kind in ("regular", "live"):
    t = {p: [] for p in PH}; fin = {p: 0 for p in PH}; slot = {p: 0 for p in PH}; n = {p: 0 for p in PH}; err = {p: [] for p in PH}
    overlap, stall, tilt = 0.0, 0.0, 0.0
    logs = sorted(glob.glob(L % kind))
    for log in logs:
        for line in open(log, errors="ignore"):
            d = dict(re.findall(r"([\w/()]+)=(\S+)", line))
            if "RTS_VEHICLE_AVOIDANCE RESULT phase" in line:
                t[d["phase"]].append(int(d["t"])); stall += float(d["stalled_s"]); tilt = max(tilt, float(d["tilt_deg"]))
                overlap += sum(map(float, d["overlap_pair_seconds(pp/ee/pe)"].split("/")))
            if "RTS_VEHICLE_AVOIDANCE GOALS" in line:
                p = d["phase"]; n[p] += int(d["ordered"]); fin[p] += int(d["finished"]); slot[p] += int(d["on_slot"]); err[p].append(float(d["avg_location_error"]))
    print(kind, "runs", len(logs), "overlap_pair_s %.1f stalled_s %.0f tilt_max %.1f total_s %d" % (overlap, stall, tilt, sum(sum(v) for v in t.values())))
    for p in PH:
        print("  %-10s mean %5.1f s  %s  finished %d/%d on_slot %d avg_err %.0f" % (p, sum(t[p]) / len(t[p]), t[p], fin[p], n[p], slot[p], sum(err[p]) / len(err[p])))
