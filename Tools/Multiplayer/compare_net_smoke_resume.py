"""Resume gates. Call with normalized RTS_NET_SMOKE lines from both processes."""
from collections import defaultdict
import re

CASES = ("Resume", "ResumeRetry", "ResumeTimeout", "ResumeEnd", "ResumeRepair", "ResumeScale", "ResumeRepeat")
HEX = re.compile("[0-9A-F]{64}")
FIXTURE = dict(Squads=2, Vehicles=2, Flights=1, Line=39, Wall=1, Wreck=1, Pool=1,
               Training=1, Research=1, Mine=1)
TAKEOVER = dict(P1Delta=0, P2Train=1, P2Spend=1, P2Move=1, P2Trench=1, P2Destroy=1,
                RunningReturn="MatchRunning", BadProof="Reservation", Replay="Reservation")
COMMON = dict(Mission=1, Unresolved=0, Historical=0, LiveShot=1, Links=1, Views=1, AudioPools=1,
              Listeners=1, PoseErrors=0, EarlyRelease=0, FirstAbsolute=1)


def require(condition, label):
    if not condition:
        raise ValueError(label)


def criteria(case, side):
    values = dict(COMMON)
    if case in ("ResumeTimeout", "ResumeEnd"):
        values.pop("Mission")
    if side == "host":
        values.update(Residual=0, TrainingCount=1, ResearchCount=1, BudgetExcess=0, OldAck=0)
        if case in ("ResumeTimeout", "ResumeEnd"):
            values.update(TAKEOVER)
        if case == "ResumeRetry":
            values.update(SnapshotDrop=1, DeadlineDelta=0)
        if case == "ResumeRepair":
            values.update(MissingPart=1, BadDigest=1, OldOrder=0, UnresolvedFault=1)
        if case == "ResumeScale":
            values.update(Soldiers=300, Vehicles=60)
        else:
            values.update(FIXTURE)
    return {name: str(value) for name, value in values.items()}


def parse(lines, case, run, side):
    groups = defaultdict(list)
    summaries = 0
    count = 0
    for line in lines:
        if line.startswith("RESULT "):
            fields = dict(re.findall(r"(\w+)=(\S+)", line))
            require(line.startswith("RESULT PASS ") and fields["run"] == run and fields["side"] == side
                    and fields["ensures"] == fields["checks_failed"] == "0", "summary")
            summaries += 1
        if not line.startswith("M3 ") or "check=Resume" not in line:
            continue
        row = dict(re.findall(r"(\w+)=(\S+)", line))
        count += 1
        require(not summaries and row["case"] == case and row["run"] == run and row["side"] == side
                and int(row["sequence"]) == count, "identity")
        require(int(row["round"]) > 0 and int(row["generation"]) > 0 and int(row["tick"]) > 0
                and int(row["host_ms"]) >= 0 and row["expected"] == row["observed"], "row")
        groups[int(row["incident"])].append(row)
    require(summaries == 1 and count, "missing result or empty drive")
    return groups


def side_checks(rows, case, side):
    values = {}
    frozen = []
    for row in rows:
        key = row["check"].removeprefix("Resume")
        if key == "Frozen":
            frozen.append(row)
            continue
        require(key not in values, "duplicate " + key)
        values[key] = row
    for name, expected in criteria(case, side).items():
        require(values.pop(name)["observed"] == expected, name)
    if side == "host":
        require(len(frozen) == (100 if case == "ResumeEnd" else 200), "freeze count")
        first = frozen[0]
        require(HEX.fullmatch(first["observed"]) and 30000 * int(first["incident"]) <= int(first["sim_ms"]) < 30000 * int(first["incident"]) + 100, "drop time")
        for i, sample in enumerate(frozen):
            require(abs(int(sample["host_ms"]) - int(first["host_ms"]) - i*100) <= 99
                    and sample["tick"] == first["tick"] and sample["sim_ms"] == first["sim_ms"]
                    and sample["observed"] == first["observed"] and sample["commands"] == "0"
                    and sample["timers"] == first["timers"], "frozen")
        for job in ("TrainingError", "ResearchError"):
            require(abs(int(values.pop(job)["observed"])) <= 1, job)
        if case in ("ResumeTimeout", "ResumeEnd"):
            target = 180000 if case == "ResumeTimeout" else 10000
            require(target <= int(values.pop("TakeoverMs")["observed"]) <= target + 100, "takeover")
    else:
        require(not frozen, "unexpected guest freeze")
    sections = []
    release = values.pop("Release")
    for section in range(6):
        row = values.pop("Section" + str(section))
        require(HEX.fullmatch(row["observed"]) and int(row["rows"]) > 0 and int(row["bytes"]) > 0
                and int(row["sequence"]) < int(release["sequence"]) and row["generation"] == release["generation"]
                and row["round"] == release["round"] and row["tick"] == release["tick"], "section")
        sections.append((row["observed"], int(row["rows"]), int(row["bytes"])))
    require(0 < sum(s[2] for s in sections) <= 8388608 and not values, "staging or extra row")
    require(0 < int(release["elapsed_ms"]) <= 180000 and int(release["generation"]) > 1
            and int(release["round"]) > 1 and int(release["observed"]) >= int(release["target_us"]), "release")
    if side == "host" and case not in ("ResumeTimeout", "ResumeEnd"):
        require(release["tick"] == first["tick"] and int(release["elapsed_ms"]) >= 20000, "same cut")
    return sections, release


def compare_resume(host, client, case, run, loss=False):
    require(case in CASES, "case")
    left, right = (parse(lines, case, run, side) for lines, side in ((host, "host"), (client, "client")))
    count = 3 if case == "ResumeRepeat" else 1
    require(set(left) == set(right) == set(range(1, count+1)), "incidents")
    last = 1
    for index in range(1, count+1):
        a, h = side_checks(left[index], case, "host")
        b, g = side_checks(right[index], case, "client")
        require(a == b and all(h[k] == g[k] for k in ("round", "generation", "tick", "target_us")), "cut")
        require(int(h["generation"]) > last, "generation")
        last = int(h["generation"])
        limit = 100000 if loss else 50000
        require(max(int(h["observed"]), int(g["observed"])) - int(h["target_us"]) <= limit, "skew")
    return True
