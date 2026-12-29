"""Runs one command while holding a machine slot, so the Paris agents do not fight over the PC.

    python run_locked.py <kind> <owner> [--wait MINUTES] [--gpu] [--debuggame] -- <command> [args...]

kind   ue     a slot for any Unreal process without the graphics card (editor, commandlet, -nullrhi game)
       gpu    the graphics card (Unreal with rendering, Blender EEVEE/Cycles on the GPU); also takes a ue slot and the
              project's older Saved/TeamColorDesigns/.render_lock
       build  a C++ build: waits until all editors of the SAME configuration have closed, because they lock its game DLL.
              Before that it waits for any other build on this engine, because Unreal runs one at a time
       quiet  everything at once (map, graphics card, all slots of both configurations), for a few minutes of measuring;
              the command must not call run_locked.py again, because it would wait for itself
       map    the only right to save Coop_Paris.umap; also takes a ue slot (add --gpu to take the graphics card as well)

Development and DebugGame editors use different game DLLs, so each configuration has its own 3 slots. A command that names
"DebugGame" is recognised; for a wrapper script pass --debuggame. Jobs in one configuration run in the order they came,
and so do jobs for the graphics card.
A job also waits while the PC has too little free memory.
A graphics job that gets no slot or memory within 3 minutes lends the card to the jobs behind it and keeps its place.
Without --wait a job gives up after 120 minutes, one for the graphics card after 900: a place in the queue is lost then.

Locks are operating system file locks: they end with this process, so a crash never leaves one behind.
Exit code = the command's exit code; 75 = the slot did not come free in time.
"""
import ctypes
import glob
import msvcrt
import os
import subprocess
import sys
import time

ROOT = "D:/UE5Projects/RTS_Survival"
LOCKS = os.environ.get("RTS_LOCK_DIR", ROOT + "/Saved/Paris/locks")
OLD_GPU = os.environ.get("RTS_OLD_GPU_LOCK", ROOT + "/Saved/TeamColorDesigns/.render_lock")
SLOTS = {"dev": ["ue0", "ue1", "ue2"], "dbg": ["dbg0", "dbg1", "dbg2"]}
NEED_GB = {"ue": 9, "gpu": 9, "map": 9, "build": 12, "quiet": 9}
GPU_IDLE = float(os.environ.get("RTS_GPU_IDLE", "180"))  # seconds a job may hold the graphics card without a slot
SETTINGS = ROOT + "/Saved/Paris/settings"
HELD = []
TICKET = {}


def free_gb():
    class Status(ctypes.Structure):
        _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
            (name, ctypes.c_ulonglong) for name in ("total", "free", "page", "pagefree", "virt", "virtfree", "ext")]
    status = Status()
    status.length = ctypes.sizeof(Status)
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
    # "pagefree" is what Windows can still hand out (RAM + page file). It can run out while RAM is still free.
    return min(status.free, status.pagefree) / 2 ** 30


def lock_file(path):
    try:
        handle = open(path, "a+")
    except OSError:  # Windows is just deleting this file for another job: counts as held, the next try sees it gone
        return None
    try:
        handle.seek(1000000)
        msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
        return handle
    except OSError:
        handle.close()
        return None


def try_lock(name, owner):
    handle = lock_file("%s/%s.lock" % (LOCKS, name))
    if handle is None:
        return False
    with open("%s/%s.owner" % (LOCKS, name), "w") as note:
        note.write("%s pid %d since %s cfg=%s\n" % (owner, os.getpid(), time.strftime("%H:%M:%S"), CONFIG))
    HELD.append((name, handle))
    return True


def owner_of(name):
    try:
        with open("%s/%s.owner" % (LOCKS, name)) as note:
            return note.read().strip()
    except OSError:
        return "?"


def take_ticket(pool, owner, stamp=None):
    path = "%s/ticket_%s_%020d_%d_%s" % (LOCKS, pool, stamp or time.time_ns(), os.getpid(), owner)
    TICKET[pool] = (path, lock_file(path), owner)


def is_first(pool):
    """Oldest ticket first; Saved/Paris/locks/<pool>_next.txt may name one owner who goes before all others."""
    mine = os.path.basename(TICKET[pool][0])
    try:
        with open("%s/%s_next.txt" % (LOCKS, pool)) as note:
            favoured = note.read().strip()
    except OSError:
        favoured = ""
    paths = sorted(glob.glob("%s/ticket_%s_*" % (LOCKS, pool)), key=lambda q: (not favoured or not q.endswith("_" + favoured), q))
    for path in paths:
        if os.path.basename(path) == mine:
            return True
        handle = lock_file(path)
        if handle is None:
            return False
        handle.close()  # its process is gone
        try:
            os.remove(path)
        except OSError:
            pass
    return True


def slot_in_reach(kind, stamp):
    """A look without taking anything: a slot and memory are free and no earlier job waits for a slot."""
    if free_gb() <= NEED_GB[kind] or old_build_waits():
        return False
    for path in sorted(glob.glob("%s/ticket_%s_*" % (LOCKS, CONFIG))):
        if int(os.path.basename(path).split("_")[2]) >= stamp:
            break
        handle = lock_file(path)
        if handle is None:
            return False
        handle.close()  # its process is gone; is_first() removes the file
    for slot in SLOTS[CONFIG]:
        handle = lock_file("%s/%s.lock" % (LOCKS, slot))
        if handle:
            handle.close()
            return True
    return False


def take_gpu_and_slot(kind, owner, deadline):
    """The card first, then a slot. Without a slot in time the card goes back, and this job returns to its old place."""
    gpu_stamp, slot_stamp = time.time_ns(), None
    while True:
        take_ticket("gpu", owner, gpu_stamp)
        wait_until(lambda: is_first("gpu") and try_lock("gpu", owner), deadline,
                   lambda: "the graphics card, held by " + owner_of("gpu"))
        drop_ticket(["gpu"])
        wait_until(take_old_gpu, deadline, lambda: "another session's " + OLD_GPU)
        slot_stamp = slot_stamp or time.time_ns()
        take_ticket(CONFIG, owner, slot_stamp)
        idle_until, has_slot = time.time() + GPU_IDLE, False
        while time.time() < min(idle_until, deadline):
            has_slot = has_slot or (is_first(CONFIG) and not old_build_waits()
                                    and any(try_lock(slot, owner) for slot in SLOTS[CONFIG]))
            if has_slot and free_gb() > NEED_GB[kind]:
                return
            time.sleep(1.5)
        release()
        reason = "memory" if has_slot else "%s slot" % CONFIG
        print("run_locked: no %s, the graphics card goes to the next job (%.0f GB free, slots: %s)" % (
            reason, free_gb(), "; ".join(owner_of(slot) for slot in SLOTS[CONFIG])), flush=True)
        wait_until(lambda: slot_in_reach(kind, slot_stamp), deadline,
                   lambda: "a %s slot and memory (%.0f GB free), without the graphics card" % (CONFIG, free_gb()))


def drop_ticket(pools=None):
    for pool in list(pools or TICKET):
        path, handle, owner = TICKET.pop(pool)
        if handle:
            handle.close()
        try:
            os.remove(path)
        except OSError:
            pass


def wait_until(test, deadline, why):
    told = time.time() - 100
    while not test():
        if time.time() > deadline:
            print("run_locked: gave up waiting for %s" % why(), flush=True)
            raise SystemExit(75)
        if time.time() - told > 120:
            told = time.time()
            print("run_locked: waiting for %s" % why(), flush=True)
        time.sleep(1.5)


def old_build_waits():
    # Copies of this script from before the two configurations write no cfg; they block both.
    note = owner_of("build")
    return note != "?" and "cfg=" not in note


def other_build():
    """Unreal's build tool allows one build per engine, also for builds outside this script (another project copy)."""
    query = ("Get-CimInstance Win32_Process -Filter \"Name='dotnet.exe' or Name='UnrealBuildTool.exe'\" | "
             "Where-Object { $_.CommandLine -match 'UnrealBuildTool' } | ForEach-Object { $_.ProcessId }")
    found = subprocess.run(["powershell", "-NoProfile", "-Command", query], capture_output=True, text=True).stdout.split()
    if found:
        time.sleep(8)
    return found


def release():
    drop_ticket()
    for name, handle in reversed(HELD):
        if name == "old_gpu":
            try:
                os.rmdir(OLD_GPU)
            except OSError:
                pass
            continue
        try:
            os.remove("%s/%s.owner" % (LOCKS, name))
        except OSError:
            pass
        handle.close()
    HELD.clear()


def old_gpu_stamp():
    """When the folder was made (Windows: st_ctime is the creation time), to tell our own folder from another session's."""
    try:
        return str(os.stat(OLD_GPU).st_ctime_ns)
    except OSError:
        return ""


def take_old_gpu():
    """Call only while holding gpu.lock: then a folder that this script made and noted belongs to a job that was cut off."""
    note = LOCKS + "/old_gpu.made"
    try:
        os.makedirs(os.path.dirname(OLD_GPU), exist_ok=True)
        os.mkdir(OLD_GPU)
    except FileExistsError:
        try:
            with open(note) as f:
                if old_gpu_stamp() and f.read().strip() == old_gpu_stamp():
                    os.rmdir(OLD_GPU)
                    print("run_locked: removed the graphics lock of a job that was cut off", flush=True)
        except OSError:
            pass
        return False
    HELD.append(("old_gpu", None))
    with open(note, "w") as f:
        f.write(old_gpu_stamp())
    return True


def is_running(pid):
    handle = ctypes.windll.kernel32.OpenProcess(0x1000, False, pid)
    if not handle:
        return False
    code = ctypes.c_ulong()
    ctypes.windll.kernel32.GetExitCodeProcess(handle, ctypes.byref(code))
    ctypes.windll.kernel32.CloseHandle(handle)
    return code.value == 259


def use_own_settings():
    """The console command "scalability N" saves quality and render size into the one GameUserSettings.ini of this PC, the owner's.
    So every job gets a settings file of its own, always with the same start values. The engine appends UE-CmdLineArgs to its command line,
    also behind a shell script; a -GameUserSettingsINI= that a script passes itself comes first and wins."""
    if "UE-CmdLineArgs" in os.environ:
        return
    try:
        for name in os.listdir(SETTINGS):  # files of ended jobs
            if name[:-4].isdigit() and not is_running(int(name[:-4])):
                os.remove(SETTINGS + "/" + name)
        own = SETTINGS + "/%d.ini" % os.getpid()
        with open(SETTINGS + "/template.ini", encoding="utf-8") as template, open(own, "w", encoding="utf-8") as note:
            note.write(template.read())
        os.environ["UE-CmdLineArgs"] = "-GameUserSettingsINI=" + own
    except OSError as error:
        print("run_locked: no own settings file (%s)" % error, flush=True)


def main():
    global CONFIG
    args = sys.argv[1:]
    if "--" not in args or len(args) < 4 or args[0] not in NEED_GB:
        print(__doc__)
        return 2
    cut = args.index("--")
    options, command = args[:cut], args[cut + 1:]
    kind, owner = options[0], options[1]
    minutes = float(options[options.index("--wait") + 1]) if "--wait" in options else (900.0 if kind in ("gpu", "quiet") or "--gpu" in options else 120.0)
    CONFIG = "dbg" if "--debuggame" in options or "DebugGame" in " ".join(command) else "dev"
    slots = SLOTS[CONFIG]
    os.makedirs(LOCKS, exist_ok=True)
    if kind != "build":
        use_own_settings()
    deadline = time.time() + minutes * 60

    def holders():
        return "; ".join(owner_of(n) for n in slots)

    try:
        # Always in this order, so two waiting commands can never block each other.
        if kind in ("map", "quiet"):
            wait_until(lambda: try_lock("map", owner), deadline, lambda: "the map, held by " + owner_of("map"))
        if kind == "gpu":
            take_gpu_and_slot(kind, owner, deadline)
            drop_ticket()
            print("run_locked: %s has %s (%s) at %s" % (owner, kind, CONFIG, time.strftime("%H:%M:%S")), flush=True)
            return subprocess.call(command)
        if kind == "quiet" or (kind == "map" and "--gpu" in options):
            take_ticket("gpu", owner)
            wait_until(lambda: is_first("gpu") and try_lock("gpu", owner), deadline,
                       lambda: "the graphics card, held by " + owner_of("gpu"))
            drop_ticket(["gpu"])
            wait_until(take_old_gpu, deadline, lambda: "another session's " + OLD_GPU)
        if kind == "build":
            # Before queueing: a build that only waits for Unreal's own lock would keep every editor out for nothing.
            wait_until(lambda: not other_build(), deadline, lambda: "another build on this engine (maybe outside this queue)")
        if kind == "quiet":
            for pool in SLOTS:
                take_ticket(pool, owner)
                wait_until(lambda: is_first(pool), deadline, lambda: "earlier %s jobs" % pool)
                for slot in SLOTS[pool]:
                    wait_until(lambda: try_lock(slot, owner), deadline, lambda: "slot %s, held by %s" % (slot, owner_of(slot)))
                drop_ticket([pool])
            print("run_locked: %s has the whole machine at %s" % (owner, time.strftime("%H:%M:%S")), flush=True)
            return subprocess.call(command)
        take_ticket(CONFIG, owner)
        wait_until(lambda: is_first(CONFIG), deadline, lambda: "earlier %s jobs; slots held by %s" % (CONFIG, holders()))
        if kind == "build":
            # The build slot last: a build that still waits for its own editors must not keep the other configuration from building.
            for slot in slots:
                wait_until(lambda: try_lock(slot, owner), deadline, lambda: "%s editors to close: %s" % (CONFIG, owner_of(slot)))
            wait_until(lambda: free_gb() > NEED_GB[kind] and try_lock("build", owner), deadline,
                       lambda: "the build slot, held by %s, or memory (%.0f GB free)" % (owner_of("build"), free_gb()))
        else:
            wait_until(lambda: not old_build_waits() and any(try_lock(slot, owner) for slot in slots), deadline,
                       lambda: "a %s slot, held by %s" % (CONFIG, holders()))
        wait_until(lambda: free_gb() > NEED_GB[kind], deadline, lambda: "memory, %.0f GB free" % free_gb())
        drop_ticket()
        print("run_locked: %s has %s (%s) at %s" % (owner, kind, CONFIG, time.strftime("%H:%M:%S")), flush=True)
        return subprocess.call(command)
    finally:
        release()


CONFIG = "dev"
if __name__ == "__main__":
    sys.exit(main())
