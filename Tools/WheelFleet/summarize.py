"""Compare WheelFleet logs in Saved/WheelFleet/runs/<label>."""

import argparse
from itertools import product
import json
from math import ceil, isfinite
from pathlib import Path
import re
from statistics import mean
import subprocess


ROOT = Path(__file__).resolve().parents[3]
VARIANTS = ("regular", "trial")
CLASSES = ("Ger_ArmoredCar_Puma_C", "Ger_ArmoredCar_Puma_SprungWheels_C")
PHASES = ("same_point", "formation", "split", "swap", "shuffle")
COURSE_TANKS = 16
PUMA_WHEELS = 8
PUMA_BONES = {f"W_{side}{axle}" for side, axle in product("LR", range(1, 5))}
# EVehicleMoveEnd::Blocked in RTSVehicleAvoidanceTypes.h.
BLOCKED_MOVE_END = "5"
FIELDS = re.compile(r"([\w/()]+)=(\S+)")
RUNNING_GEAR = "RTS_RUNNING_GEAR "
AVOIDANCE = "RTS_VEHICLE_AVOIDANCE "


class Table:
    def __init__(self, title):
        self.title = title
        self.rows = []

    def add(self, value, limit, observed, passed):
        self.rows.append((value, limit, *observed, "PASS" if passed else "MISS"))

    def at_most(self, value, observed, limit, limit_text=None, *, trial_only=False, strict=False):
        values = observed[1:] if trial_only else observed
        passed = limit is not None and all(
            v is not None and (v < limit if strict else v <= limit) for v in values
        )
        symbol = "<" if strict else "≤"
        self.add(value, limit_text or f"{symbol} {display(limit)}", observed, passed)

    def relative(self, value, observed, allowance, limit_text):
        regular = observed[0]
        limit = regular + allowance(regular) if regular is not None else None
        self.at_most(value, observed, limit, limit_text, trial_only=True)

    def print(self):
        print(f"\n### {self.title}\n")
        print("| Value | Limit | Regular | Trial | PASS/MISS |")
        print("|---|---|---:|---:|---|")
        for row in self.rows:
            print("| " + " | ".join(map(display, row)) + " |")
        return all(row[-1] == "PASS" for row in self.rows)


def display(value):
    if value is None:
        return "—"
    if isinstance(value, float):
        return f"{value:.4f}".rstrip("0").rstrip(".")
    return str(value)


def read_log(path):
    return path.read_text(encoding="utf-8-sig", errors="replace")


def records(log, marker):
    return [dict(FIELDS.findall(line.split(marker, 1)[1])) for line in log.splitlines() if marker in line]


def number(row, field):
    value = float(row[field])
    if not isfinite(value):
        raise ValueError(f"{field} must be finite")
    return value


def count(row, field):
    value = int(row[field])
    if value < 0:
        raise ValueError(f"{field} must be nonnegative")
    return value


def require(condition, message):
    if not condition:
        raise ValueError(message)


def completed(log, marker):
    return marker in log and "Fatal error:" not in log and "Assertion failed:" not in log


def spawned(log, count_expected):
    return re.search(rf"{RUNNING_GEAR}spawned={count_expected} of {count_expected}\b", log)


def course_data(log, class_name, sprung):
    require(completed(log, RUNNING_GEAR + "RESULT DONE") and spawned(log, COURSE_TANKS),
            "course did not finish with 16 vehicles")
    course = records(log, RUNNING_GEAR + "course ")
    tank_ids = {str(tank) for tank in range(COURSE_TANKS)}
    by_leg = []
    for leg in ("0", "1"):
        rows = [row for row in course if row["leg"] == leg and row["class"] == class_name]
        require(len(rows) == COURSE_TANKS and {row["tank"] for row in rows} == tank_ids,
                f"expected 16 {class_name} results for leg {leg}")
        by_leg.append(rows)
    require(len(course) == COURSE_TANKS * 2, "unexpected course rows")
    poses = records(log, RUNNING_GEAR + "wheel_pose ")
    details = records(log, RUNNING_GEAR + "wheel_detail ")
    ground = records(log, RUNNING_GEAR + "wheel_ground ")
    require(len(poses) == COURSE_TANKS and {row["tank"] for row in poses} == tank_ids,
            "expected wheel pose data for every vehicle")
    expected_wheels = set(product(tank_ids, PUMA_BONES))
    require(len(details) == len(expected_wheels)
            and {(row["tank"], row["bone"]) for row in details} == expected_wheels,
            "expected all eight Puma wheels on every vehicle")
    require(len(ground) == 1 and ground[0]["class"] == class_name, "missing pooled landscape measurements")
    ground = ground[0]
    ground_count = count(ground, "ground")
    require(ground_count > 0 and ground_count == sum(count(row, "ground") for row in poses)
            and count(ground, "under_6cm") <= ground_count, "inconsistent landscape sample counts")
    require(all(count(row, "sprung") == sprung for row in poses), "unexpected regular or sprung wheel layout")
    return by_leg, poses, details, ground


def summarize_course(table, folder):
    runs = [course_data(read_log(folder / f"{variant}.log"), class_name, int(variant == "trial"))
            for variant, class_name in zip(VARIANTS, CLASSES)]
    for leg, name in enumerate(("Outbound", "Return")):
        legs = [run[0][leg] for run in runs]
        arrivals = [sum(0 < number(row, "arrived_s") <= 150 for row in rows) for rows in legs]
        table.add(f"{name} arrivals by 150 s", "16 each", arrivals, arrivals == [16, 16])
        times = [mean(number(row, "arrived_s") for row in rows) if arrivals[index] == COURSE_TANKS else None
                 for index, rows in enumerate(legs)]
        regular_time, trial_time = times
        within_arrival_limit = regular_time is not None and trial_time is not None and (
            0.90 * regular_time <= trial_time <= 1.10 * regular_time
        )
        table.add(f"{name} mean arrival (s)", "90–110% of regular", times, within_arrival_limit)
        for metric, field, allowance, text in (
            ("mean path error (cm)", "path_error_avg", lambda base: max(0.25 * base, 15), "≤ regular + max(25%, 15 cm)"),
            ("mean goal error (cm)", "goal_error", lambda base: 50, "≤ regular + 50 cm"),
            ("mean goal yaw error (°)", "yaw_error", lambda base: 3, "≤ regular + 3°"),
        ):
            table.relative(f"{name} {metric}", [mean(number(row, field) for row in rows) for rows in legs], allowance, text)
        tilt = [max(number(row, "tilt_max") for row in rows) for rows in legs]
        table.at_most(f"{name} maximum tilt (°)", tilt, 45, strict=True)

    for name, field in (
        ("Missed pose frames", "missed_poses"),
        ("Missed landscape rays", "missed_ground"),
        ("Missing wheel bones", "missing_bones"),
        ("Steps outside 1/30 s", "wrong_steps"),
    ):
        table.at_most(name, [sum(count(row, field) for row in run[1]) for run in runs], 0)
    for name, field in (("Fewest pose pairs per vehicle", "pose_pairs"), ("Fewest tyre hits per vehicle", "ground")):
        values = [min(count(row, field) for row in run[1]) for run in runs]
        table.add(name, "> 0 each", values, min(values) > 0)
    missed_states = sum(count(row, "missed_states") for row in runs[1][1])
    table.at_most("Missing trial state frames", (None, missed_states), 0, trial_only=True)
    steer_pairs = min(count(row, "steer_pairs") for row in runs[1][1])
    table.add("Fewest trial state pairs per vehicle", "> 0", (None, steer_pairs), steer_pairs > 0)

    grounds = [run[3] for run in runs]
    table.at_most("Mean absolute tyre-to-ground error (cm)",
                  [number(row, "avg_cm") for row in grounds], 2, strict=True, trial_only=True)
    trial_ground = grounds[1]
    below_limit = count(trial_ground, "under_6cm") * 100 >= 95 * count(trial_ground, "ground")
    table.add("95th-percentile absolute tyre-to-ground error (cm)", "< 6",
              [number(row, "p95_cm") for row in grounds], below_limit)
    table.at_most("Largest wheel height step (cm)",
                  [max(number(row, "height_step_cm") for row in run[2]) for run in runs], 8, trial_only=True)

    trial_wheels = runs[1][2]
    steered_wheels = [row for row in trial_wheels if count(row, "steered") == 1]
    require(len(steered_wheels) == COURSE_TANKS * PUMA_WHEELS, "expected eight steered wheels per trial Puma")
    table.at_most("Largest steering step (°)", (None, max(number(row, "steer_step_deg") for row in steered_wheels)),
                  25, trial_only=True)
    straight = min(number(row, "straight_cm") for row in trial_wheels) / 100
    table.add("Fewest straight metres per wheel", "≥ 10 m", (None, straight), straight >= 10)
    roll_error = max(
        100 * abs(number(row, "rolled_cm") - number(row, "straight_cm")) / number(row, "straight_cm")
        for row in trial_wheels
    ) if straight > 0 else None
    table.at_most("Largest straight rolling error per wheel (%)", (None, roll_error), 3, trial_only=True)
    fewest_curve_samples = min(count(row, "curve_samples") for row in steered_wheels)
    table.add("Fewest sustained curve samples per steered wheel", "> 0", (None, fewest_curve_samples),
              fewest_curve_samples > 0)
    table.at_most("Steering samples pointing out of the curve or straight",
                  (None, sum(count(row, "curve_wrong") for row in steered_wheels)), 0, trial_only=True)


def evasion_data(folder, variant, class_name):
    phases = {phase: [] for phase in PHASES}
    unfinished = blocked = 0
    for site in range(1, 7):
        log = read_log(folder / f"{variant}_{site}.log")
        require(spawned(log, 12) and completed(log, AVOIDANCE + "RESULT DONE") and
                f".{class_name} loaded=1" in log, f"{variant} site {site} did not complete as the expected class")
        results = [row for row in records(log, AVOIDANCE + "RESULT ") if "phase" in row]
        goals = records(log, AVOIDANCE + "GOALS ")
        require(tuple(row["phase"] for row in results) == PHASES and tuple(row["phase"] for row in goals) == PHASES,
                f"{variant} site {site} did not report all five phases")
        for row, orders in zip(results, goals):
            require(count(row, "vehicles") == 12 and count(orders, "ordered") == 12
                    and count(orders, "interrupted") == 0 and count(orders, "finished") <= 12,
                    f"{variant} site {site} has incomplete orders")
            phases[row["phase"]].append(row)
            unfinished += 12 - count(orders, "finished")
        blocked += sum(row["move_end"] == BLOCKED_MOVE_END for row in records(log, AVOIDANCE + "miss "))
    return phases, unfinished, blocked


def pair_values(row, field):
    values = [float(value) for value in row[field].split("/")]
    require(len(values) == 3 and all(isfinite(value) and value >= 0 for value in values), f"invalid {field}")
    return values


def summarize_evasion(table, folder):
    runs = [evasion_data(folder, variant, cls) for variant, cls in zip(VARIANTS, CLASSES)]
    table.add("Phases completed", "30 each", [sum(map(len, run[0].values())) for run in runs], True)
    table.relative("Unfinished orders", [run[1] for run in runs], lambda base: 0, "≤ regular")
    table.relative("Blocked orders", [run[2] for run in runs], lambda base: 0, "≤ regular")
    for phase in PHASES:
        phases = [run[0][phase] for run in runs]
        for label, measure in (
            ("time (s)", lambda rows: sum(number(row, "t") for row in rows)),
            ("overlap (pair-s)", lambda rows: sum(sum(pair_values(row, "overlap_pair_seconds(pp/ee/pe)")) for row in rows)),
            ("deepest overlap (cm)", lambda rows: max(max(pair_values(row, "deepest(pp/ee/pe)")) for row in rows)),
        ):
            table.relative(f"{phase} {label}", [measure(rows) for rows in phases], lambda base: base * 0.15,
                           "≤ regular × 1.15")


def perf_data(folder, variant, class_name):
    rounds = {"overview": [], "battle": []}
    for round_number in range(1, 4):
        log = read_log(folder / f"{variant}_{round_number}.log")
        require(completed(log, RUNNING_GEAR + "RESULT DONE") and spawned(log, 512),
                f"{variant} round {round_number} did not complete with 512 vehicles")
        rows = records(log, RUNNING_GEAR + "perf ")
        require(tuple(row["view"] for row in rows) == tuple(rounds),
                f"{variant} round {round_number} needs both camera views")
        for row in rows:
            require(row["class"] == class_name and count(row, "frames") > 0 and number(row, "avg_ms") > 0,
                    f"{variant} round {round_number} contains invalid performance data")
            rounds[row["view"]].append(row)
    return rounds


def summarize_perf(table, folder):
    runs = [perf_data(folder, variant, cls) for variant, cls in zip(VARIANTS, CLASSES)]
    for view in ("overview", "battle"):
        rounds = [run[view] for run in runs]
        alive = [min(count(row, "alive") for row in rows) for rows in rounds]
        table.add(f"{view} fewest vehicles alive", "512 each", alive, alive == [512, 512])
        timings = [mean(number(row, "avg_ms") for row in rows) for rows in rounds]
        table.relative(f"{view} mean frame time (ms)", timings, lambda base: base * 0.05, "≤ regular × 1.05")


def summarize_net(table, folder):
    runs = [{side: read_log(folder / f"{variant}_{side}.log") for side in ("host", "guest")}
            for variant in VARIANTS]
    six_spawned = ["RTS_RUNNING_GEAR net spawned=6 of 6" in run["host"] for run in runs]
    table.add("Host course vehicles spawned", "6 each", [6 if found else None for found in six_spawned], all(six_spawned))
    for side in ("host", "guest"):
        logs = [run[side] for run in runs]
        net_side = "client" if side == "guest" else "host"
        passes = [bool(re.search(rf"RTS_NET_SMOKE RESULT PASS run=\S+ side={net_side}\b", log))
                  and completed(log, "RTS_NET_SMOKE RESULT PASS") for log in logs]
        table.add(f"{side} network smoke", "PASS each", ["Pass" if passed else "Missing or failed" for passed in passes],
                  all(passes))
        driving = [[row for row in records(log, RUNNING_GEAR + "net ")
                    if row.get("side") == side and number(row, "speed") > 50 and number(row, "y") < 20000]
                   for log in logs]
        table.add(f"{side} driving samples", "> 0 each", [len(rows) for rows in driving], all(driving))
        # The existing network probe calculates ground fit from suspension samples.
        gaps = [sorted(number(row, "gap") for row in rows if count(row, "wheels") > 0) for rows in driving]
        table.add(f"{side} estimated wheel gap, mean / p95 (cm)", "trial telemetry present",
                  [f"{mean(values):.2f} / {values[ceil(0.95 * len(values)) - 1]:.2f}" if values else None
                   for values in gaps], bool(gaps[1]))


def summarize_video(table, folder):
    expected = {f"frame_{index:04d}.png" for index in range(360)}
    frames = [{file.name for file in (folder / variant).glob("frame_*.png")} for variant in VARIANTS]
    table.add("Captured frames", "360 consecutive each", [len(files) for files in frames],
              all(files == expected for files in frames))
    probe = subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
         "stream=width,height,avg_frame_rate,nb_frames,duration", "-of", "json", str(folder / "puma_wheels.mp4")],
        capture_output=True, text=True, check=True,
    )
    stream, = json.loads(probe.stdout)["streams"]
    valid = (stream["width"], stream["height"], stream["avg_frame_rate"], stream["nb_frames"]) == (
        1920, 1080, "30/1", "720"
    )
    table.add("Combined MP4, trial then regular", "1920×1080 at 30 fps, 720 frames",
              (None, f'{stream["width"]}×{stream["height"]}, {stream["avg_frame_rate"]} fps, {stream["nb_frames"]} frames'),
              valid)


TESTS = {
    "course": summarize_course,
    "evasion": summarize_evasion,
    "perf": summarize_perf,
    "net": summarize_net,
    "video": summarize_video,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("label", nargs="?", default="puma")
    parser.add_argument("tests", nargs="*", metavar="test", help="course, evasion, perf, net, or video (default: all)")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_-]*", args.label):
        parser.error("invalid run label")
    for name in args.tests:
        if name not in TESTS:
            parser.error(f"unknown test {name!r}")
    folder = ROOT / "Saved" / "WheelFleet" / "runs" / args.label
    passed = True
    for name in args.tests or TESTS:
        table = Table(name.capitalize())
        try:
            TESTS[name](table, folder / name)
        except (OSError, KeyError, ValueError, subprocess.CalledProcessError) as error:
            detail = (error.stderr or str(error)) if isinstance(error, subprocess.CalledProcessError) else str(error)
            table.add("Usable results", "complete logs and measurements", (None, detail.strip().replace("|", "/")), False)
        passed = table.print() and passed
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
