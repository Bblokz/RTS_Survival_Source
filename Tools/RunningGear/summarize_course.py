"""Means per leg of course logs: summarize_course.py <log> [<log>...]"""
import re, sys
KEYS = ["arrived_s", "path_error_avg", "path_error_max", "goal_error", "yaw_error", "tilt_max", "tilt_rate_rms", "jolt_rms", "springs_carry", "ride_height"]
for log in sys.argv[1:]:
    rows = [dict(re.findall(r"(\w+)=(\S+)", l)) for l in open(log, errors="ignore") if "RTS_RUNNING_GEAR course" in l]
    for leg in "01":
        r = [x for x in rows if x["leg"] == leg]
        print(log.split("/")[-1], "leg", leg, "n", len(r), "arrived", sum(float(x["arrived_s"]) > 0 for x in r),
              " ".join("%s=%.2f(max %.2f)" % (k, sum(float(x[k]) for x in r) / len(r), max(float(x[k]) for x in r)) for k in KEYS))
