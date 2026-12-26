"""One C++ build for everybody who asks at the same time.

    python shared_build.py <dev|dbg> <you> [--wait MINUTES]

    python shared_build.py yield [MINUTES]        call before a single-file compile (Build.bat -SingleFile): returns when no shared
                                                  build waits or runs. Unreal allows one compile per engine, so a stream of small
                                                  checks would keep the shared build out for ever.

Finish and save your set of edits, then call this. If another Warsaw agent is already queued for a build, you wait for that one:
a build that STARTS after your call contains your code. Exit code 0 = your code is in the DLL. On failure the errors are
printed; look at the file names first, another agent's file may be the cause (wait five minutes, call again).
Log: Saved/Warsaw/main/logs/shared_<dev|dbg>.log
"""
import ctypes
import json
import msvcrt
import os
import re
import subprocess
import sys
import time

ROOT = os.environ.get("WAR_BUILD_ROOT", "D:/UE5Projects/RTS_Survival")
TOOLS = ROOT + "/Source/Tools/WarsawMap"
OUT = os.environ.get("WAR_BUILD_OUT", ROOT + "/Saved/Warsaw/main/logs")
BAT = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat"
NAMES = {"dev": "Development", "dbg": "DebugGame"}
BUILD_OWNER = os.environ.get("WAR_BUILD_OWNER", ROOT + "/Saved/Paris/locks/build.owner")


def state_path(cfg):
    return "%s/shared_%s.json" % (OUT, cfg)


def read_state(cfg):
    try:
        with open(state_path(cfg)) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {"started": 0, "code": 1, "errors": []}


def newest_source():
    newest = 0
    for folder, _, files in os.walk(ROOT + "/Source/RTS_Survival"):
        for name in files:
            if name.endswith((".h", ".cpp", ".cs")):
                newest = max(newest, os.path.getmtime(folder + "/" + name))
    return newest


def answer(cfg, asked):
    """The result that counts for a call made at <asked>, or None when a build is still needed."""
    state = read_state(cfg)
    if state["started"] < asked:
        return None
    if state["code"] == 0 or newest_source() <= state["started"]:
        return state
    return None


def build_now(cfg):
    """Runs inside the build slot."""
    started = time.time()
    log = "%s/shared_%s.log" % (OUT, cfg)
    env = {k: v for k, v in os.environ.items() if k != "GIT_INDEX_FILE"}
    fake = os.environ.get("WAR_BUILD_FAKE")
    command = [sys.executable, "-c", fake] if fake else [
        sys.executable, TOOLS + "/mission/link_build.py" if cfg == "dev" else TOOLS + "/shared_build.py"]
    if not fake:
        command += [] if cfg == "dev" else ["--plain"]
        command += [BAT, "RTS_SurvivalEditor", "Win64", NAMES[cfg], "-Project=%s/RTS_Survival.uproject" % ROOT, "-WaitMutex",
                    "-NoHotReloadFromIDE", "-NoEngineChanges", "-NoHotReload", "-Module=RTS_Survival", "-MaxParallelActions=6"]
    with open(log, "w") as f:
        code = subprocess.call(command, stdout=f, stderr=subprocess.STDOUT, env=env)
    with open(log, errors="replace") as f:
        found = [line.strip()[:300] for line in f if re.search(r"error C\d|error:|: Error|fatal error|LNK\d{4}|NoEngineChanges", line)]
    state = {"started": started, "ended": time.time(), "code": code, "errors": list(dict.fromkeys(found))[:20]}
    with open(state_path(cfg) + ".new", "w") as f:
        json.dump(state, f)
    os.replace(state_path(cfg) + ".new", state_path(cfg))
    return code


def somebody_builds(cfg):
    path = "%s/shared_%s.lock" % (OUT, cfg)
    if not os.path.exists(path):
        return False
    with open(path, "a+") as probe:
        try:
            probe.seek(1000000)
            msvcrt.locking(probe.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            return True
        probe.seek(1000000)
        msvcrt.locking(probe.fileno(), msvcrt.LK_UNLCK, 1)
    return False


def give_way(minutes):
    deadline = time.time() + 60 * minutes
    said = False
    while time.time() < deadline and any(somebody_builds(cfg) for cfg in NAMES):
        if not said:
            print("shared_build: a shared build waits or runs, this check waits for it", flush=True)
            said = True
        time.sleep(4)
    return 0


def is_running(pid):
    handle = ctypes.windll.kernel32.OpenProcess(0x1000, False, pid)
    if not handle:
        return False
    code = ctypes.c_ulong()
    ctypes.windll.kernel32.GetExitCodeProcess(handle, ctypes.byref(code))
    ctypes.windll.kernel32.CloseHandle(handle)
    return code.value == 259


def foreign_builder():
    """Who holds the one build lock now, or None."""
    try:
        with open(BUILD_OWNER) as note:
            text = note.read().strip()
    except OSError:
        return None
    pid = re.search(r"pid (\d+)", text)
    return text if pid and is_running(int(pid.group(1))) else None


def wait_for_build_lock(deadline):
    """A queued build keeps every editor of its configuration out, also while it cannot start. So queue only when the lock is free."""
    said = False
    while time.time() < deadline and foreign_builder():
        if not said:
            print("shared_build: the build lock is taken (%s), queueing when it is free" % foreign_builder(), flush=True)
            said = True
        time.sleep(5)


def call_or_step_back(command, name):
    """Runs the queued build. Someone else won the build lock first: leaves the queue again, so that editors can use the free slots."""
    child = subprocess.Popen(command)
    while True:
        try:
            return child.wait(5)
        except subprocess.TimeoutExpired:
            owner = foreign_builder()
        if owner and not owner.startswith(name + " "):
            print("shared_build: %s was first, leaving the queue until it has finished" % owner, flush=True)
            subprocess.call(["taskkill", "/T", "/F", "/PID", str(child.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            return child.wait()


def main():
    args = sys.argv[1:]
    if args and args[0] == "yield":
        return give_way(float(args[1]) if len(args) > 1 else 25)
    if args and args[0] == "--plain":
        return subprocess.call(args[1:])
    if args and args[0] == "--do":
        return build_now(args[1])
    if len(args) < 2 or args[0] not in NAMES:
        print(__doc__)
        return 2
    cfg, asked = args[0], time.time()
    deadline = asked + 60 * float(args[args.index("--wait") + 1] if "--wait" in args else 240)
    os.makedirs(OUT, exist_ok=True)
    leader = open("%s/shared_%s.lock" % (OUT, cfg), "a+")
    result = None
    while result is None and time.time() < deadline:
        try:
            leader.seek(1000000)
            msvcrt.locking(leader.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            time.sleep(3)
            result = answer(cfg, asked)
            continue
        try:
            result = answer(cfg, asked)
            if result is None:
                wait_for_build_lock(deadline)
                print("shared_build: %s queues the %s build" % (args[1], NAMES[cfg]), flush=True)
                inner = [sys.executable, os.path.abspath(__file__), "--do", cfg]
                if os.environ.get("WAR_BUILD_FAKE"):
                    code = subprocess.call(inner)
                else:
                    extra = ["--debuggame"] if cfg == "dbg" else []
                    code = call_or_step_back(
                        [sys.executable, TOOLS + "/run_locked.py", "build", args[1], "--wait", "200"] + extra + ["--"] + inner, args[1])
                state = read_state(cfg)
                if state["started"] >= asked:
                    result = state
                elif code:
                    print("shared_build: no slot (exit %d), trying again" % code, flush=True)
                    time.sleep(20)
        finally:
            leader.seek(1000000)
            msvcrt.locking(leader.fileno(), msvcrt.LK_UNLCK, 1)
    if result is None:
        print("shared_build: gave up waiting")
        return 75
    print("shared_build: %s, build of %s" % ("OK" if result["code"] == 0 else "FAILED", time.strftime("%H:%M:%S", time.localtime(result["started"]))))
    print("\n".join(result["errors"]))
    return result["code"]


if __name__ == "__main__":
    sys.exit(main())
