"""python try_gears.py <name> <Gear> [Gear...] [--no-pictures]: drives and photographs the test vehicles of some gears, prints them beside the
old tracks (logs/old_a.txt, old_b.txt, old_g.txt). Pictures: contact.py try_<name>_ger|rus. Runs of up to 8 kinds go side by side."""
import json, re, subprocess, sys
R = "D:/UE5Projects/RTS_Survival/"
F, BASH = R + "Saved/TrackFleet/", "C:/Program Files/Git/bin/bash.exe"
name, gears = sys.argv[1], [a for a in sys.argv[2:] if a[0] != "-"]
by_gear = json.load(open(F + "lists_by_gear.json"))
vehicles = list(dict.fromkeys(v for g in gears for v in by_gear[g]))


def start(slot, kind, label, items, mode, count):
    path = F + "list_%s.txt" % label
    open(path, "w").write("\n".join(items) + "\n")
    return subprocess.Popen(["python", R + "Source/Tools/ParisMap/run_locked.py", slot, "running-gear", "--wait", "40", "--", BASH, R + "Source/Tools/TrackFleet/fleet_run.sh",
                             kind, label, path, mode, str(count)] + (["-RGShots"] if mode == "gallery" else []), stdout=open(F + "logs/%s.txt" % label, "w"), stderr=subprocess.STDOUT)


def rows(label, word):
    text = open(F + "logs/%s.txt" % label, errors="replace").read()
    bad = re.findall(r".*(?:Fatal error|Assertion failed).*", text)
    if bad:
        print("!!", label, bad[:2])
    return [dict(re.findall(r"(\w+)=(\S+)", line)) for line in text.splitlines() if word in line]


jobs, courses, photos = [], [], []
for i in range(0, len(vehicles), 8):
    courses.append("try_%s_%d" % (name, i // 8))
    jobs.append(start("ue", "null", courses[-1], vehicles[i:i + 8], "course", 16))
for job in jobs:
    job.wait()
if "--no-pictures" not in sys.argv:
    for side in ("ger", "rus"):     # apart, or they shoot at each other
        items = [v for v in vehicles if v.split("/")[-1].startswith("Rus") == (side == "rus")]
        if items:
            photos.append("try_%s_%s" % (name, side))
            start("gpu", "gpu", photos[-1], items, "gallery", len(items)).wait()


def summary(labels):
    found = {}
    for label in labels:
        for r in rows(label, "course leg="):
            found.setdefault(r["class"], []).append(r)
    return found


old, new = summary(["old_a", "old_b"]), summary(courses)
print("%-44s %-15s %-17s %-13s %-13s %-13s %-11s %s" % ("seconds, all legs, old > new", "arrived", "mean seconds", "path error", "goal error", "tilt rate", "jolt", "springs carry"))
for kind in sorted(new):
    a, b = old.get(kind, []), new[kind]
    mean = lambda rs, k: sum(float(r[k]) for r in rs) / max(1, len(rs))
    there = lambda rs: [r for r in rs if float(r["arrived_s"]) > 0]
    two = lambda k, f="%.0f": (f + " > " + f) % (mean(a, k), mean(b, k))
    print("%-44s %-15s %-17s %-13s %-13s %-13s %-11s %.2f..%.2f" % (kind, "%d/%d > %d/%d" % (len(there(a)), len(a), len(there(b)), len(b)), "%.1f > %.1f" % (mean(there(a), "arrived_s"), mean(there(b), "arrived_s")),
          two("path_error_avg"), two("goal_error"), two("tilt_rate_rms", "%.1f"), two("jolt_rms"), min(float(r["springs_carry"]) for r in b), max(float(r["springs_carry"]) for r in b)))
stood = {r["class"]: r for r in rows("old_g", "standing ")}
for label in photos:
    for number, r in enumerate(rows(label, "standing ")):
        o = stood.get(r["class"], {})
        print("%s %2d %-42s carry %s height %s > %s tilt %s > %s moved %s anim %s mats %s" % (label, number, r["class"], r.get("springs_carry"), o.get("height"), r.get("height"), o.get("tilt"), r.get("tilt"), r.get("moved"), r.get("anim"), r.get("materials")))
