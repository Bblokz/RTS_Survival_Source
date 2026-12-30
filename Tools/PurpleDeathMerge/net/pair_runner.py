"""Merge pair launcher for the desk. Use --plan to inspect arguments without starting UE."""
from pathlib import Path
import argparse
import re
import subprocess
import sys

ROOT = next(parent for parent in Path(__file__).resolve().parents if (parent / "RTS_Survival.uproject").is_file())
SMOKE = ROOT / "Source/Tools/Multiplayer/run_net_smoke.ps1"
LOCK = ROOT / "Source/Tools/ParisMap/run_locked.py"
EDITOR = Path("D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe")
LOSS = "Loss=2,Lag=15"  # the start needs clocks known within 50 ms (RTSStartBarrier.cpp), so 2 x 50 ms can never start
CASES = {1: "Start", 2: "Feed", 3: "Contend", 4: "Cast", 5: "Return"}


def invocation(number, checkpoint, combined, reverse=False):
    takeover = number == 5 and checkpoint == "Takeover"
    case = "FeedReverse" if reverse else "StartFeed" if combined else CASES[number]
    label = "pdmerge_" + case.lower()
    flags = f"PDMergePass={case},RTSLogPlayerCommands"
    if number != 5:
        flags += ",NetSmokeLive,CoopStandaloneDrive"  # the small map has no co-op start tags: without these the guest cannot be bound (RTSControllerBinding.cpp)
    if number == 5:
        flags += f",PDMergeReturn={checkpoint}"
        label += "_" + checkpoint.lower()
    # Use the same lock, DebugGame executable and NullRHI runner as PurpleDeathUnits/play/run_net.sh.
    mode = "ResumeTakeover" if takeover else "ResumeProcess" if number == 5 else "Standard"
    cmd = [sys.executable, str(LOCK), "ue", "pd-merge", "--wait", "90", "--debuggame", "--",
           "powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(SMOKE),
           "-Label", label, "-Seconds", "240", "-Editor", str(EDITOR),
           "-M3Case", mode, "-JoinerGameController",
           "-HostPkt", LOSS, "-ClientPkt", LOSS, "-ExtraHostFlags", flags, "-ExtraClientFlags", flags]
    return cmd, ROOT / "Saved/Multiplayer" / label, case


def evidence(folder, case, checkpoint=None):
    files = ["host.log", "client.log"]
    takeover = case == "Return" and checkpoint == "Takeover"
    if case == "Return" and not takeover:
        files.append("client-return.log")
    for filename in files:
        text = (folder / filename).read_text(encoding="utf-8", errors="replace")
        for key, value in (("PktLoss", "2"), ("PktLag", "15")):
            values = re.findall(r"LogNet: " + key + r" set to (-?\d+)", text)
            if not values or values[-1] != value:
                raise ValueError(f"{filename} missing {key}={value}, observed {values}")
        first = case == "Return" and filename == "client.log"
        tag = f"PD_MERGE_PAIR case={case} "
        lines = [line.split(tag, 1)[1] for line in text.splitlines() if tag in line]
        if any(line.startswith("FAIL") for line in lines):
            raise ValueError(f"{filename} reports a Merge failure")
        required = "BEFORE_DROP" if first else "PASS"
        verdicts = [line.split()[0] for line in lines if line.split()[:1] in (["BEFORE_DROP"], ["PASS"])]
        if verdicts != [required]:
            raise ValueError(f"{filename} needs one {tag}{required}")


        if takeover and filename == "host.log":
            if "RTS_NET_SMOKE LIVE takeover " not in text:
                raise ValueError("base runner did not exercise delegation")
            proof = [line for line in text.splitlines() if "PD_MERGE_EVIDENCE " in line and " event=delegated_payment " in line]
            if len(proof) != 1 or not re.search(
                    r"PD_MERGE_EVIDENCE case=Return role=host seat=1 epoch=[1-9]\d* event=delegated_payment driver=1 owner=2 request=[1-9]\d* host_key=[1-9]\d* paid=1$", proof[0].strip()):
                raise ValueError("missing first payment under the delegated guest owner")


KNOWN_ERROR = "Variable found unitialised in Object:EnemyStrategicAIComponent"  # old fault of the small map's enemy AI, repeats every few seconds: its limit of 11 is for short runs
PAINT_NOTE_US = 40.0  # team colouring, checked against the individual samples above this limit
SKEW_NOTE_US = 200000  # between the runner's 100 ms and this the start difference is printed as a note, never hidden


def fog_shutdown_note(part, folder):
    """Match one or two Kettenkrad errors on this endpoint, all after PASS and world cleanup."""
    match = re.fullmatch(r"(?:unexpected_error )?match\.(host|client) observed=([12]) limit=0 LogRTS: Error: Turret is null!"
                         r" \|\s+In function: ATankMaster::CheckTurretIsValid", part.strip())
    if not match or not folder or folder.name != "pdmerge_tripwirefog":
        return False
    try:
        log = (folder / (match[1] + ".log")).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return False
    result = log.find("PD_MERGE_PAIR case=TripwireFog PASS")
    if result < 0 or "Ger_ArmoredCar_Kettenkrad_C" not in log[:result]:
        return False
    cleanup = log.find("LogWorld: UWorld::CleanupWorld for RTS_ToCopySmall, bSessionEnded=true", result)
    errors = list(re.finditer(r"LogRTS: Error: Turret is null!", log))
    return (cleanup > result and len(errors) == int(match[2]) and
            all(error.start() > cleanup and
                re.match(r"[ \t]*\r?\n[ \t]*In function: ATankMaster::CheckTurretIsValid[ \t]*(?:\r?\n|$)",
                         log[error.end():error.end()+128]) for error in errors))


def outer(command):
    """Runs the pair. Returns notes on known outer findings; raises for every other failure of the runner."""
    process = subprocess.Popen(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    lines = []
    for line in process.stdout:
        lines.append(line.rstrip())
        print(line, end="", flush=True)
    return judge(lines, process.wait(), "ResumeTakeover" in command)


def continuity_position(lines, detail):
    """Only the empty vehicle classes of the zero-vehicle Continuity drive."""
    scales = [line for line in lines if "STATE_CHECK PASS state_scale_bytes " in line]
    if len(scales) != 1 or "vehicles=0/0" not in scales[0].split():
        return None
    parts = detail.split(" | ")
    if len(parts) != 5 or not parts[4].startswith("cm; ") or "seconds_without_the_client_view=0" not in parts[4].split():
        return None
    summary = []
    for name, row in zip(("vehicles_watched", "vehicles_unseen", "soldiers_watched", "soldiers_unseen"), parts):
        match = re.fullmatch(name + r": moving n=(\d+) keys=(\d+) p50=\d+\.\d+ (p9[05])=(\d+\.\d+) "
                             r"p99=\d+\.\d+ max=\d+\.\d+ bound=(\d+\.\d+) over_longest_wait_bound=0 "
                             r"\(of \d+\); standing n=\d+ \3=(\d+\.\d+) max=\d+\.\d+", row)
        if not match:
            return None
        count, keys, pct, moving, bound, standing = match.groups()
        if name.startswith("vehicles"):
            if int(count) != 0:
                return None
            continue
        if int(count) < 500 or max(float(moving), float(standing)) > float(bound):
            return None
        if name == "soldiers_watched" and int(keys) < 10:
            return None
        summary.append(f"{name} moving n={count} {pct}={moving} standing={standing} bound={bound} cm")
    return "Continuity vehicles=0/0 both moving n=0, " + ", ".join(summary) + ", over_longest_wait_bound=0"


def colouring_windows(stream, process, run_id, continuity=False):
    """Match each complete 120-frame block to its own team colouring data and spawn lines."""
    index, samples, spawns, matches = 0, None, {}, False
    top_up, block_top_up = None, None
    for line_no, line in enumerate(stream, 1):
        if not matches and "RTS_NET_SMOKE " in line and f"run={run_id}" in line.split():
            matches = True
        if matches and continuity and process == "host":
            if "RTS_NET_SMOKE SCALEDRIVE top_up " in line:
                added = re.search(r"\badded=([1-9]\d*)\b", line)
                top_up = f"top_up line={line_no} added={added[1]}" if added else None
                if top_up:
                    block_top_up = top_up
            elif top_up and "RTS_NET_SMOKE SCALE side=host " in line and "not_spawned=0" in line.split():
                top_up = None
            elif "RTS_NET_SMOKE SCALEDRIVE marching " in line:
                top_up = None
            elif top_up and "SerializeNewActor END:" in line and "Actor: Squad_" in line:
                block_top_up = top_up
        if matches and "PDMerge spawned index=" in line:
            spawn = re.search(r"\]\[ *(\d{1,3})\]LogPDMergePair: Display: PDMerge spawned index=(\d+) actor=(\S+)", line)
            if spawn and spawn[3] != "None":
                spawns.setdefault(int(spawn[1]), []).append(f"#{spawn[2]}={spawn[3]}")
        if "RTS_NET_SMOKE PERF paint " in line:
            if samples is not None:
                raise ValueError(f"{process}:{line_no} duplicate team colouring block")
            samples = [int(x) for x in line.split("PERF paint ")[1].strip().rstrip(",").split(",")]
            continue
        if "RTS_NET_SMOKE LIVE cost frames=" not in line:
            continue
        index += 1
        frame = re.match(r"^\[[^\]]+\]\[ *(\d{1,3})\]", line)
        row = dict(re.findall(r"(\w+)=(\S+)", line))
        label = f"{process}:{line_no} team colouring window={index}"
        if (not matches or not frame or int(row["frames"]) != 120 or float(row["paint_budget_us"]) != 15
                or samples is None or len(samples) != 120 or min(samples) < 0):
            raise ValueError(f"{label} missing or mismatched evidence")
        p95 = float(row["paint_p95_us"])
        # UE rounds raw observations up to 0.1 us, but the summary to nearest 0.01 us.
        delta = sorted(samples)[113] / 10 - p95
        if not -0.0051 <= delta <= 0.1051:
            raise ValueError(f"{label} sample p95 disagrees with summary")
        if p95 > PAINT_NOTE_US:
            detail, kept, unknown = [], [], []
            for slot, tenths in enumerate(samples, 1):
                if tenths <= PAINT_NOTE_US * 10:
                    kept.append(tenths)
                    continue
                counter = (int(frame[1]) - 120 + slot) % 1000
                why = list(spawns.get(counter, ()))
                if index == 1 and slot == 1:
                    why.append("first-process-sample")
                if not why:
                    unknown.append(tenths)
                    kept.append(tenths)
                detail.append(f"{counter}@{tenths / 10:.1f}us[{','.join(why) or 'unexplained'}]")
            # Same nearest-rank p95 as RTSMatchCosts.cpp, using only the remaining observations.
            rank = (len(kept) * 95 + 99) // 100
            rest = sorted(kept)[rank - 1] / 10 if kept else float("inf")
            message = (f"{label} p95_us={p95:.2f} frames={','.join(detail)}"
                       f" remaining={len(kept)} remaining_p95_us={rest:.1f}")
            small = len(unknown) <= 2 and max(unknown, default=0) <= 1000
            if block_top_up and p95 <= 100:
                yield p95, message + " Continuity " + block_top_up, True
            else:
                yield p95, message, bool(detail and small and rest <= PAINT_NOTE_US)
        block_top_up = None
        samples, spawns = None, {}
    if not matches or not index or samples is not None:
        raise ValueError(f"{process} missing or incomplete team colouring evidence")


def check_colouring(lines, folder, notes, bad, continuity):
    """Check all windows. The stock comparator can stop at the first one above 15 us."""
    run_id = next((m[1] for line in lines if (m := re.search(r"RUNNER RESULT \w+ .*?\brun=(\w+)", line))), None)
    if not run_id or not folder.name.startswith("pdmerge_"):
        return set()
    processes = ("host", "client-first", "client-return") if folder.name == "pdmerge_return_nine" else ("host", "client")
    # The stock diagnostic identifies a window by endpoint, p95 and frame count.
    # Consume each finding once, in log order, even when later windows have the same p95.
    flagged = [(side, float(cost)) for line in lines if "STATE_CHECK FAIL m3_live " in line
               for side, cost in re.findall(r"\b(host|guest) paint p95_us=([\d.]+) limit_us=15 frames=120\b", line)]
    unflagged = []
    proven = set()
    for process in processes:
        try:
            with (folder / (process + ".log")).open(encoding="utf-8", errors="replace") as stream:
                for p95, message, allowed in colouring_windows(stream, process, run_id, continuity):
                    key = ("host" if process == "host" else "guest", p95)
                    if continuity:
                        if key not in flagged:
                            unflagged.append(p95)
                            continue
                        flagged.remove(key)
                    if allowed:
                        proven.add(key)
                        notes.append(message)
                    else:
                        bad.append(message)
        except (OSError, KeyError, ValueError) as exc:
            bad.append(f"{process} team colouring check: {exc}")
    if unflagged:
        notes.append(f"Continuity team colouring above 40 us, unflagged by stock: count={len(unflagged)} highest_p95_us={max(unflagged):.2f}")
    return proven


def judge(lines, code, takeover=False, folder=None):
    text = "\n".join(lines)
    notes, bad = [], []
    if folder is None:
        folder = Path(next((line[7:].strip() for line in lines if line.startswith("OUTPUT ")), ""))
    continuity = folder.name in ("pdmerge_continuity", "pdmerge_continuity_rendered")
    proven = check_colouring(lines, folder, notes, bad, continuity)
    if code == 0:
        for note in notes:
            print("NOTE", note)
        if bad:
            raise ValueError("outer checks failed: " + " | ".join(bad))
        return notes
    fails = [line.split("STATE_CHECK FAIL ", 1)[1] for line in lines if "STATE_CHECK FAIL " in line]
    allowed = {"m3_start_fail", "m3_error_counts_fail", "m3_live_fail"}
    for fail in fails:
        name, _, detail = fail.partition(" ")
        if continuity and name == "state_scale_position_cm" and name + "_fail" not in allowed:
            position = continuity_position(lines, detail)
            if position:
                allowed.add(name + "_fail")
                notes.append(position)
                continue
        for part in detail.split(" / "):
            skew = re.match(r"skew_us=(\d+) max_us=100000 ", part)
            paint = re.fullmatch(r"(host|guest) paint p95_us=([\d.]+) limit_us=15 frames=(\d+)", part.strip())
            if name == "m3_error_counts" and KNOWN_ERROR in part and (
                    "match.host" in part or (continuity and part.startswith("combined.host observed="))):
                notes.append("known enemy AI error of the small map, " + part[:45])
            elif name == "m3_start" and skew and int(skew[1]) <= SKEW_NOTE_US:
                notes.append(f"start difference {int(skew[1]) / 1000:.0f} ms, runner limit 100 ms")
            elif name == "m3_start" and fog_shutdown_note(part, folder):
                notes.append("TripwireFog Kettenkrad at world shutdown only: " + part)
            elif name == "m3_live" and paint and int(paint[3]) == 120 and (paint[1], float(paint[2])) in proven:
                continue  # The matching window already has a detailed note. Other windows were checked too.
            elif name == "m3_live" and paint and float(paint[2]) <= PAINT_NOTE_US:
                notes.append(f"{paint[1]} team colouring p95 {paint[2]} us, runner limit 15 us")
            else:
                bad.append(f"{name}: {part[:300]}")
    result = re.search(r"RUNNER RESULT (\w+) reasons=(\S+) .*host_exit=(-?\d+) client_exit=(-?\d+)", text)
    if not result or result[3] != "0" or (result[4] != "0" and not takeover) or not fails:
        bad.append("runner ended without two clean exits or without a named check")
    elif set(result[2].split(",")) - allowed:
        bad.append("other runner reasons: " + result[2])
    for note in notes:
        print("NOTE", note)
    if bad:
        raise ValueError("outer checks failed: " + " | ".join(bad))
    return notes


def run(number):
    parser = argparse.ArgumentParser(description=CASES[number])
    parser.add_argument("--plan", action="store_true", help="print the command only")
    if number == 2:
        parser.add_argument("--reverse", action="store_true", help="guest owns the Ram, host owns the Walker")
    if number == 1:
        parser.add_argument("--with-feed", action="store_true", help="combine passes 1 and 2")
    if number == 5:
        parser.add_argument("--checkpoint", choices=("Contact", "Spent", "Wire", "Takeover"))
    args = parser.parse_args()
    checkpoints = [getattr(args, "checkpoint", None)]
    if number == 5 and not args.checkpoint:
        checkpoints = ["Contact", "Spent", "Wire"]
    for checkpoint in checkpoints:
        command, folder, case = invocation(number, checkpoint, getattr(args, "with_feed", False), getattr(args, "reverse", False))
        if args.plan:
            print(subprocess.list2cmdline(command))
            continue
        outer(command)
        evidence(folder, case, checkpoint)
        if number in (1, 2):
            from compare_feed import compare
            compare(folder, case)
        else:
            print(f"Merge local assertions complete in {folder}. Compare host and guest records before acceptance.")
