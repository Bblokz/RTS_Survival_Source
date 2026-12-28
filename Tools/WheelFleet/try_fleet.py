"""Drive and photograph all users of the selected WheelFleet gears.

Use --before on the old assets to record a class-by-class reference. Gallery
labels also work with Source/Tools/TrackFleet/contact.py.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
from statistics import mean
import subprocess
import sys
from tempfile import mkdtemp

from build_fleet import ROOT, SAVED, atomic_write, load_fleet_spec

TOOLS = ROOT / "Source/Tools"
TRACK_FLEET = TOOLS / "TrackFleet"
RUNS = SAVED / "runs"
BEFORE = RUNS / "fleet_before.json"
BASH = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Git/bin/bash.exe"
COURSE_CLASSES = 8
COURSE_VEHICLES = 16
MAX_JOBS = 3


@dataclass
class Job:
    label: str
    mode: str
    vehicles: list[str]
    count: int


def load_vehicles(gears):
    fleet = json.loads((SAVED / "facts/fleet.json").read_text(encoding="utf-8"))
    vehicles = {}
    for gear in dict.fromkeys(gears):
        mesh = load_fleet_spec(gear)["meshes"][0]
        group = fleet[mesh.rsplit("/", 1)[-1]]
        if group["mesh"] != mesh:
            raise ValueError(f"{gear}: fleet facts do not match {mesh}")
        for user in group["users"]:
            blueprint = user["blueprint"]
            name = blueprint.rsplit("/", 1)[-1]
            if name != "ArmoredCar_ToCopy":
                vehicles[f"{blueprint}.{name}_C"] = None
    return list(vehicles)


def plan_jobs(name, vehicles, no_pictures):
    jobs = [Job(f"{name}_course{i // COURSE_CLASSES}", "course", vehicles[i:i + COURSE_CLASSES], COURSE_VEHICLES)
            for i in range(0, len(vehicles), COURSE_CLASSES)]
    if not no_pictures:
        for side in ("ger", "rus"):
            units = [v for v in vehicles if v.rsplit("/", 1)[-1].startswith("Rus") == (side == "rus")]
            if units:
                jobs.append(Job(f"{name}_{side}", "gallery", units, len(units)))
    return jobs


def log_rows(log, marker):
    return [dict(re.findall(r"(\w+)=(\S+)", line)) for line in log.splitlines()
            if f"RTS_RUNNING_GEAR {marker}" in line]


def run_job(folder, job):
    listing = folder / f"{job.label}.list.txt"
    listing.write_text("\n".join(job.vehicles) + "\n", encoding="utf-8")
    wrapper_log = folder / f"{job.label}.txt"
    gpu = job.mode == "gallery"
    command = [sys.executable, str(TOOLS / "ParisMap/run_locked.py"), "gpu" if gpu else "ue", "running-gear",
               "--wait", "40", "--", str(BASH), str(TRACK_FLEET / "fleet_run.sh"),
               "gpu" if gpu else "null", job.label, listing.as_posix(), job.mode, str(job.count)]
    if gpu:
        command.append("-RGShots")
    with wrapper_log.open("w", encoding="utf-8") as handle:
        result = subprocess.run(command, cwd=ROOT, stdout=handle, stderr=subprocess.STDOUT)
    wrapper = wrapper_log.read_text(encoding="utf-8", errors="replace")
    if result.returncode or not re.search(r"^exit 0(?:\s|$)", wrapper, re.MULTILINE):
        raise RuntimeError(f"{job.label}: Unreal or its launcher failed. See {wrapper_log}")

    unreal_log = ROOT / "Saved/TrackFleet/logs" / f"{job.label}.log"
    log = unreal_log.read_text(encoding="utf-8-sig", errors="replace")
    if "RTS_RUNNING_GEAR RESULT DONE" not in log or re.search(r"Fatal error|Assertion failed", log):
        raise RuntimeError(f"{job.label}: test did not finish cleanly. See {unreal_log}")
    marker = "standing " if gpu else "course leg="
    rows = log_rows(log, marker)
    reported = {row["class"] for row in rows}
    missing = [v for v in job.vehicles if v.rsplit(".", 1)[-1] not in reported]
    return rows, missing


def collect(folder, jobs):
    course, standing, failures = {}, {}, []
    with ThreadPoolExecutor(max_workers=MAX_JOBS) as pool:
        results = [pool.submit(run_job, folder, job) for job in jobs]
        for job, result in zip(jobs, results):
            try:
                rows, missing = result.result()
            except (OSError, RuntimeError) as error:
                failures.append(str(error))
                continue
            for path in missing:
                failures.append(f"{job.label}: no {job.mode} result for {path}")
            for index, row in enumerate(rows):
                vehicle = row["class"]
                if job.mode == "course":
                    course.setdefault(vehicle, []).append(row)
                else:
                    standing[vehicle] = dict(row, gallery=job.label, gallery_index=index)
    return {"course": course, "standing": standing}, failures


def course_metrics(rows):
    if not rows:
        return ("--",) * 7
    arrived = [float(row["arrived_s"]) for row in rows if float(row["arrived_s"]) > 0]
    loads = [float(row["springs_carry"]) for row in rows]
    averages = [f"{mean(float(row[key]) for row in rows):.{digits}f}" for key, digits in
                (("path_error_avg", 0), ("goal_error", 0), ("tilt_rate_rms", 1), ("jolt_rms", 0))]
    return (f"{len(arrived)}/{len(rows)}", f"{mean(arrived):.1f}" if arrived else "--",
            *averages, f"{min(loads):.2f}..{max(loads):.2f}")


def report(before, after):
    print("Course (before > current)")
    widths = "{:<46} {:<13} {:<15} {:<15} {:<15} {:<15} {:<13} {}"
    print(widths.format("class", "arrived", "mean seconds", "path error", "goal error", "tilt rate", "jolt", "springs carry"))
    for vehicle, rows in sorted(after["course"].items()):
        earlier = course_metrics(before["course"].get(vehicle, []))
        current = course_metrics(rows)
        print(widths.format(vehicle, *(f"{old} > {new}" for old, new in zip(earlier, current))))
    if after["standing"]:
        print("Gallery (before > current)")
    for vehicle, row in after["standing"].items():
        old = before["standing"].get(vehicle, {})
        values = "  ".join(f"{field} {old.get(field, '--')} > {row.get(field, '--')}" for field in
                           ("springs_carry", "height", "tilt", "moved", "anim", "materials"))
        print(f"{row['gallery']} {row['gallery_index']:2} {vehicle}  {values}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name")
    parser.add_argument("gears", nargs="+")
    parser.add_argument("--no-pictures", action="store_true")
    parser.add_argument("--before", action="store_true")
    parser.add_argument("--dry-run", action="store_true", help="print the planned jobs and class lists without launching Unreal")
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_-]*", args.name):
        parser.error("use letters, digits, underscores or hyphens in the run name")
    try:
        vehicles = load_vehicles(args.gears)
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))
    if not vehicles:
        parser.error("no users found for the selected gears")
    if args.dry_run:
        for job in plan_jobs(f"wheel_{args.name}", vehicles, args.no_pictures):
            print(f"{job.label}: {job.mode}, {job.count} vehicles, {len(job.vehicles)} classes")
            print("\n".join(job.vehicles))
        return 0

    RUNS.mkdir(parents=True, exist_ok=True)
    folder = Path(mkdtemp(prefix=f"wheel_{args.name}_", dir=RUNS))
    jobs = plan_jobs(folder.name, vehicles, args.no_pictures)
    print(f"{len(vehicles)} classes in {len(jobs)} jobs. Logs and lists: {folder}", flush=True)
    after, failures = collect(folder, jobs)
    empty = {"course": {}, "standing": {}}
    before = json.loads(BEFORE.read_text(encoding="utf-8")) if BEFORE.is_file() else empty
    report(empty if args.before else before, after)
    if args.before and any(after.values()):
        for mode, rows in after.items():
            before[mode].update(rows)
        atomic_write(BEFORE, lambda path: path.write_text(json.dumps(before, indent=2) + "\n", encoding="utf-8"))
        print(f"Saved reference: {BEFORE}")
    for failure in failures:
        print(failure, file=sys.stderr)
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
