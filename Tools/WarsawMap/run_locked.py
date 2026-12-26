"""Machine slots for the Warsaw agents. Same options and same queue as Source/Tools/ParisMap/run_locked.py (all sessions share it).

    python run_locked.py <ue|gpu|build|quiet|map> <owner> [--wait MINUTES] [--gpu] [--debuggame] -- <command> [args...]

    python run_locked.py preview <owner> -- <Blender command>     small Blender preview: at most 1280 px and about 2 minutes

"preview" does not queue for the graphics card behind the Unreal jobs. It has its own lane, one at a time for the Warsaw team, and waits
while the card has under 3 GB free or another session measures frame cost. Never for Unreal, never for Cycles.

Before a job starts it also waits until Windows can still reserve enough memory (commit, not only free RAM); the Paris script does
not look at that. After 10 minutes of waiting it gives up with exit code 75. An editor grows for minutes after its start, so the memory that
young editors of all sessions will still take is subtracted first (on 2026-12-25 three editors passed the old check and Windows ran out).

Import window: assets can only be saved while no game or editor has the map open. "open_import_window.py <minutes>" shuts the door for new
games and picture jobs; running ones end by themselves, and the waiting imports then start. Commandlets (-run=...) always pass. A job that
was not queued yet (picture jobs excepted) waits in front of the queue. One that already holds a slot waits there if it is a picture job, else it ends with exit code 75.

Pictures first: while a Warsaw picture job waits, Warsaw tests without pictures use at most two Development slots together, so that the card
finds a slot. A further test waits in front of the queue, at most 20 minutes. Terrain is exempt.

Only "map" differs: here it is the right to save Ger_Warschau, not Coop_Paris. It then takes a ue slot (--gpu: the graphics card).
"""
import ctypes
import json
import msvcrt
import os
import subprocess
import sys
import time

ROOT = "D:/UE5Projects/RTS_Survival"
PARIS = ROOT + "/Source/Tools/ParisMap/run_locked.py"
MAP_LOCK = ROOT + "/Saved/Warsaw/locks/map.lock"

LOCKS = os.environ.get("WARSAW_TEST_LOCKS", ROOT + "/Saved/Paris/locks")
WARSAW_OWNERS = ("terrain", "death", "poles", "river", "pockets", "citadel", "vault", "escarpment", "landmarks", "tenements", "living-city",
                 "living-river", "cinema")

START_LOCK = ROOT + "/Saved/Warsaw/locks/start.lock"

SWAP = ROOT + "/Saved/Warsaw/locks/swap.json"
IMPORT_WINDOW = ROOT + "/Saved/Warsaw/locks/import_window.txt"  # end of the window, seconds since 1970
LONGEST_WINDOW_S = 20 * 60                                      # a forgotten file never blocks for longer

NEED_COMMIT_GB = {"ue": 13, "gpu": 13, "map": 13, "quiet": 13, "build": 17}  # after the reserve below
EDITOR_GB = 10          # what an editor or a game usually reaches
EDITOR_GROWS_S = 240    # so long after its start it may still be growing


# Shell scripts that open the map themselves; the command line does not show it. mission/job.sh waits step by step, see mission/limit.py.
MAP_SCRIPTS = ("play_script.sh", "gpu_pictures.sh", "ten_test.sh", "ten_test_null.sh", "cost_job.sh")
PICTURE_SCRIPTS = ("gpu_pictures.sh", "ten_test.sh")


def window_left_s():
    try:
        with open(IMPORT_WINDOW) as note:
            left = float(note.read().split()[0]) - time.time()
    except (OSError, ValueError, IndexError):
        return 0.0
    return left if 0.0 < left <= LONGEST_WINDOW_S else 0.0


def opens_a_map(command):
    """Games and editors with a window or a picture script; commandlets only import."""
    if any(part.endswith(MAP_SCRIPTS) for part in command):
        return True
    return any("UnrealEditor" in part for part in command) and not any(part.lower().startswith("-run=") for part in command)


def makes_pictures(command):
    return any(part.lower() == "-renderoffscreen" or part.endswith(PICTURE_SCRIPTS) for part in command)


def queue_entries():
    """(pool, pid, owner) of every running and waiting job in the shared queue; ended processes are left out."""
    entries = []
    for name in os.listdir(LOCKS):
        try:
            if name.endswith(".owner"):
                with open(LOCKS + "/" + name) as note:
                    owner, rest = note.read().split(" pid ", 1)
                entries.append((name[:-6], int(rest.split()[0]), owner))
            elif name.startswith("ticket_"):
                _, pool, _, pid, owner = name.split("_", 4)
                entries.append(("wait " + pool, int(pid), owner))
        except (OSError, ValueError, IndexError):
            continue
    return [entry for entry in entries if is_alive(entry[1])]


def is_alive(pid):
    kernel = ctypes.WinDLL("kernel32")
    kernel.OpenProcess.restype = ctypes.c_void_p
    kernel.CloseHandle.argtypes = (ctypes.c_void_p,)
    handle = kernel.OpenProcess(0x1000, 0, pid)
    if not handle:
        return False
    code = ctypes.c_ulong()
    kernel.GetExitCodeProcess(ctypes.c_void_p(handle), ctypes.byref(code))
    kernel.CloseHandle(handle)
    return code.value == 259


PICTURES_FIRST = set(WARSAW_OWNERS) | {"warsaw-mission", "main"}


PICTURE_NOTES = os.environ.get("WARSAW_TEST_NOTES", ROOT + "/Saved/Warsaw/locks/pictures")


def waiting_picture_jobs():
    """Picture jobs that hold no ticket: the Paris script drops both when a job got the card but no slot within 3 minutes."""
    pids = set()
    for name in os.listdir(PICTURE_NOTES) if os.path.isdir(PICTURE_NOTES) else []:
        if name.isdigit() and is_alive(int(name)):
            pids.add(int(name))
    return pids


def run_with_picture_note(owner, command):
    os.makedirs(PICTURE_NOTES, exist_ok=True)
    path = PICTURE_NOTES + "/%d" % os.getpid()
    with open(path, "w") as note:
        note.write(owner)
    try:
        return subprocess.call(command)
    finally:
        try:
            os.remove(path)
        except OSError:
            pass


def pictures_need_the_slot():
    entries = [entry for entry in queue_entries() if entry[2] in PICTURES_FIRST]
    pictures = {pid for pool, pid, owner in entries if pool in ("gpu", "wait gpu")}
    tests = {pid for pool, pid, owner in entries if pool in ("ue0", "ue1", "ue2", "wait dev") and pid not in pictures}
    return bool(pictures or waiting_picture_jobs()) and len(tests) >= 2


def let_pictures_first():
    deadline = time.time() + 20 * 60
    told = False
    while time.time() < deadline and pictures_need_the_slot():
        if not told:
            print("run_locked: Warsaw pictures are waiting, this test starts when one of two running tests has ended", flush=True)
            told = True
        time.sleep(3 + os.getpid() % 5)


def build_waits_for_slots():
    """A build needs every slot. A picture job that waits in its slot would then block the build, and the imports behind it."""
    return any(pool == "build" for pool, pid, owner in queue_entries())


def wait_for_window(in_slot=False):
    if window_left_s() > 0:
        print("run_locked: import window, games on the map wait up to %d s" % window_left_s(), flush=True)
    while window_left_s() > 0 and not (in_slot and build_waits_for_slots()):
        time.sleep(3)


def take_swap(command):
    """Another Warsaw job may use this place in the graphics queue instead (swap_place.py). Returns its request or None."""
    if any(part == "-nullrhi" or part.startswith("-run=") for part in command):
        return None
    try:
        if time.time() - os.path.getmtime(SWAP) > 20:  # the asker renews the file every 2 s; older means that it has gone
            return None
        with open(SWAP) as note:
            request = json.load(note)
        if not any(request["giver"] in part for part in command):
            return None
        os.replace(SWAP, SWAP + ".taken")
    except (OSError, ValueError, KeyError):
        return None
    print("run_locked: this place goes to %s, queue your job again (exit code 77)" % request["asker"], flush=True)
    return request


def commit_free_gb():
    class Status(ctypes.Structure):
        _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
            (name, ctypes.c_ulonglong) for name in ("total", "free", "page", "pagefree", "virt", "virtfree", "ext")]
    status = Status()
    status.length = ctypes.sizeof(Status)
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
    return status.pagefree / 2 ** 30


class ProcessEntry(ctypes.Structure):
    _fields_ = [("size", ctypes.c_ulong), ("usage", ctypes.c_ulong), ("pid", ctypes.c_ulong), ("heap", ctypes.c_size_t),
                ("module", ctypes.c_ulong), ("threads", ctypes.c_ulong), ("parent", ctypes.c_ulong), ("priority", ctypes.c_long),
                ("flags", ctypes.c_ulong), ("name", ctypes.c_wchar * 260)]


class MemoryCounters(ctypes.Structure):
    _fields_ = [("size", ctypes.c_ulong), ("faults", ctypes.c_ulong)] + [(name, ctypes.c_size_t) for name in (
        "peak_set", "set", "peak_paged", "paged", "peak_nonpaged", "nonpaged", "pagefile", "peak_pagefile")]


def running_editors():
    """(age in seconds, reserved memory in GB) of every Unreal editor or game, of all sessions."""
    kernel = ctypes.WinDLL("kernel32")
    kernel.CreateToolhelp32Snapshot.restype = kernel.OpenProcess.restype = ctypes.c_void_p
    kernel.Process32FirstW.argtypes = kernel.Process32NextW.argtypes = (ctypes.c_void_p, ctypes.c_void_p)
    kernel.CloseHandle.argtypes = (ctypes.c_void_p,)
    kernel.GetProcessTimes.argtypes = (ctypes.c_void_p,) + (ctypes.c_void_p,) * 4
    kernel.K32GetProcessMemoryInfo.argtypes = (ctypes.c_void_p, ctypes.c_void_p, ctypes.c_ulong)
    snapshot = kernel.CreateToolhelp32Snapshot(2, 0)
    entry = ProcessEntry()
    entry.size = ctypes.sizeof(ProcessEntry)
    editors = []
    more = kernel.Process32FirstW(snapshot, ctypes.byref(entry))
    while more:
        if entry.name.startswith("UnrealEditor"):
            handle = kernel.OpenProcess(0x1000, 0, entry.pid)
            if handle:
                times = [ctypes.c_ulonglong() for _ in range(4)]
                memory = MemoryCounters()
                memory.size = ctypes.sizeof(MemoryCounters)
                if kernel.GetProcessTimes(handle, *(ctypes.byref(value) for value in times)) and \
                        kernel.K32GetProcessMemoryInfo(handle, ctypes.byref(memory), memory.size):
                    age = time.time() - (times[0].value / 1e7 - 11644473600)
                    editors.append((age, memory.pagefile / 2 ** 30))
                kernel.CloseHandle(handle)
        more = kernel.Process32NextW(snapshot, ctypes.byref(entry))
    kernel.CloseHandle(snapshot)
    return editors


def growth_reserve_gb():
    """The memory that editors started in the last minutes, by any session, will still take."""
    return sum(max(0.0, EDITOR_GB - size) for age, size in running_editors() if age < EDITOR_GROWS_S)


SETTINGS = ROOT + "/Saved/Warsaw/settings"


def use_own_settings():
    """"scalability N" saves quality and render size into the one GameUserSettings.ini of this PC, the owner's. Every job gets a file of
    its own instead, always with the same start values. The engine reads UE-CmdLineArgs, also behind a shell script."""
    try:
        for name in os.listdir(SETTINGS):  # files of ended jobs
            if name[:-4].isdigit() and not is_alive(int(name[:-4])):
                os.remove(SETTINGS + "/" + name)
        own = SETTINGS + "/%d.ini" % os.getpid()
        with open(SETTINGS + "/template.ini", encoding="utf-8") as template, open(own, "w", encoding="utf-8") as note:
            note.write(template.read())
        os.environ["UE-CmdLineArgs"] = "-GameUserSettingsINI=" + own
    except OSError as error:
        print("run_locked: no own settings file (%s)" % error, flush=True)


def run_in_slot(need, command):
    request = take_swap(command)
    if not request:
        return run_when_memory(need, command)
    os.environ.update(request["env"])
    os.chdir(request["cwd"])
    code = 1
    try:
        code = run_when_memory(need, request["command"])
    finally:
        with open(SWAP + ".done", "w") as note:
            note.write(str(code))
    return 77


def run_when_memory(need, command):
    """Runs inside the slot: the other jobs of the queue have ended by now, so this is the honest moment to look."""
    if opens_a_map(command) and window_left_s() > 0 and "WARSAW_PASS_WINDOW" not in os.environ:
        if not makes_pictures(command):
            print("run_locked: import window, start this again in %d s" % window_left_s(), flush=True)
            return 75
        wait_for_window(in_slot=True)
    deadline = time.time() + 10 * 60
    os.makedirs(os.path.dirname(START_LOCK), exist_ok=True)
    with open(START_LOCK, "a+") as handle:
        while time.time() < deadline:
            try:
                handle.seek(1000000)
                msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            except OSError:
                time.sleep(2)
                continue
            if commit_free_gb() - growth_reserve_gb() >= need:
                running = subprocess.Popen(command)
                try:
                    running.wait(20)  # one start at a time: the next job must see this one as a young editor
                except subprocess.TimeoutExpired:
                    pass
                handle.seek(1000000)
                msvcrt.locking(handle.fileno(), msvcrt.LK_UNLCK, 1)
                return running.wait()
            handle.seek(1000000)
            msvcrt.locking(handle.fileno(), msvcrt.LK_UNLCK, 1)
            time.sleep(8)
    print("run_locked: gave up, only %.0f GB can be reserved, %.0f of them for young editors, %d needed" % (
        commit_free_gb(), growth_reserve_gb(), need), flush=True)
    return 75


def gpu_free_gb():
    try:
        out = subprocess.run(["nvidia-smi", "--query-gpu=memory.free", "--format=csv,noheader,nounits"], capture_output=True, text=True)
        return float(out.stdout.split()[0]) / 1024
    except (OSError, ValueError, IndexError):
        return 0.0


def somebody_measures():
    """A "quiet" job of the shared queue holds the slots of both configurations with one process."""
    pids = []
    for name in ("ue0", "dbg0"):
        try:
            with open(ROOT + "/Saved/Paris/locks/%s.owner" % name) as note:
                pids.append(note.read().split(" pid ")[1].split()[0])
        except (OSError, IndexError):
            return False
    return pids[0] == pids[1]


def run_preview(command, minutes=60):
    deadline = time.time() + minutes * 60
    os.makedirs(os.path.dirname(MAP_LOCK), exist_ok=True)
    with open(os.path.dirname(MAP_LOCK) + "/preview.lock", "a+") as handle:
        while time.time() < deadline:
            try:
                handle.seek(1000000)
                msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            except OSError:
                time.sleep(1)
                continue
            while time.time() < deadline:
                if gpu_free_gb() > 3 and commit_free_gb() > 6 and not somebody_measures():
                    return subprocess.call(command)
                time.sleep(3)
    print("run_locked: no room for a preview", flush=True)
    return 75


def with_memory_check(kind, args):
    cut = args.index("--")
    return args[:cut] + ["--", sys.executable, os.path.abspath(__file__), "--in-slot", str(NEED_COMMIT_GB[kind])] + args[cut + 1:]


def long_wait(args):
    """The graphics card queue takes hours: a picture job waits at least 10 hours instead of losing its place after two."""
    cut = args.index("--")
    options = args[:cut]
    if options[0] not in ("gpu", "quiet") and "--gpu" not in options:
        return args
    if "--wait" not in options:
        return options + ["--wait", "600"] + args[cut:]
    at = options.index("--wait") + 1
    options[at] = str(max(600.0, float(options[at])))
    return options + args[cut:]


def main():
    args = sys.argv[1:]
    if args and args[0] == "--in-slot" or "--" in args and args[0] == "preview":
        use_own_settings()
    if args and args[0] == "--in-slot":
        return run_in_slot(float(args[1]), args[2:])
    if "--" in args and args[0] == "preview":
        return run_preview(args[args.index("--") + 1:])
    if "--" not in args or args[0] not in NEED_COMMIT_GB:
        return subprocess.call([sys.executable, PARIS] + args)
    kind = args[0]
    if "WARSAW_PASS_WINDOW" not in os.environ and (kind == "map" or kind != "gpu" and opens_a_map(args[args.index("--") + 1:])):
        wait_for_window()
    if kind == "ue" and args[1] in PICTURES_FIRST and args[1] != "terrain" and "--debuggame" not in args[:args.index("--")] and opens_a_map(args[args.index("--") + 1:]):
        let_pictures_first()
    if kind == "map":
        os.environ["WARSAW_PASS_WINDOW"] = "1"  # waited in front of the queue; never sent away once it has its slot
    args = long_wait(args)
    args = with_memory_check(kind, args)
    if kind == "gpu" and args[1] in PICTURES_FIRST:
        return run_with_picture_note(args[1], [sys.executable, PARIS] + args)
    if kind != "map":
        return subprocess.call([sys.executable, PARIS] + args)
    cut = args.index("--")
    options = args[:cut]
    minutes = float(options[options.index("--wait") + 1]) if "--wait" in options else 120.0
    deadline = time.time() + minutes * 60
    os.makedirs(os.path.dirname(MAP_LOCK), exist_ok=True)
    handle = open(MAP_LOCK, "a+")
    while True:
        try:
            handle.seek(1000000)
            msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            break
        except OSError:
            if time.time() > deadline:
                print("run_locked: gave up waiting for the Ger_Warschau map", flush=True)
                return 75
            time.sleep(1.5)
    options[0] = "gpu" if "--gpu" in options else "ue"
    if "--gpu" in options:
        options.remove("--gpu")
    try:
        return subprocess.call([sys.executable, PARIS] + options + args[cut:])
    finally:
        handle.close()


if __name__ == "__main__":
    sys.exit(main())
