"""Machine slots for the Velbert agents. The queue is the one all sessions share; this only adds our map lock and a disk check.

    python run_locked.py <ue|gpu|build|quiet> <you> [--wait MINUTES] [--debuggame] -- <command> [args...]
    python run_locked.py map vel-terrain [--gpu] -- <editor that saves Ger_Velbert>   only for terrain; all others open a copy of the map
    python run_locked.py preview <you> -- <Blender command>      small Blender preview, at most 1280 px and about 2 minutes

Exit code 75 = no slot or no memory in time, queue again. 76 = D: has too little space: stop, delete your own scratch, tell main.
Names of our agents start with "vel-", so that other sessions can see whose job it is.
"""
import msvcrt
import os
import shutil
import subprocess
import sys
import time

QUEUE = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/run_locked.py"
MAP_LOCK = "V:/RR_Velbert/locks/map.lock"
FLOOR_GB = 10
# While this file exists, only the owners named in it may start a job: they save assets that stand on Ger_Velbert.
# Main writes and deletes it. It counts for 60 minutes at most, so that a forgotten file stops nobody for long.
WINDOW = "V:/RR_Velbert/locks/install_window.txt"
WINDOW_MINUTES = 60


def wait_for_window(owner):
    told = False
    while True:
        try:
            age = time.time() - os.path.getmtime(WINDOW)
            with open(WINDOW, encoding="utf-8") as handle:
                allowed = handle.read().split()
        except OSError:
            return
        if owner in allowed or age > WINDOW_MINUTES * 60:
            return
        if not told:
            print("run_locked: installation window for %s; your job starts afterwards" % " ".join(allowed), flush=True)
            told = True
        time.sleep(5)


def main():
    args = sys.argv[1:]
    if "--" not in args or len(args) < 4:
        print(__doc__)
        return 2
    if not args[1].startswith("vel-"):
        print("run_locked: your name must start with vel-")
        return 2
    if args[0] == "map" and args[1] != "vel-terrain":
        print("run_locked: only vel-terrain may hold the map. Open your own copy of Ger_Velbert in the ue or gpu lane.")
        return 2
    free = shutil.disk_usage("D:/").free / 2 ** 30
    if free < FLOOR_GB:
        print("run_locked: only %.1f GB free on D:, the floor is %d. Nothing was started." % (free, FLOOR_GB))
        return 76
    if args[0] not in ("preview", "build"):
        wait_for_window(args[1])
    if args[0] != "map":
        return subprocess.call([sys.executable, QUEUE] + args)
    cut = args.index("--")
    options = args[:cut]
    minutes = float(options[options.index("--wait") + 1]) if "--wait" in options else 120.0
    options[0] = "gpu" if "--gpu" in options else "ue"
    options = [part for part in options if part != "--gpu"]
    deadline = time.time() + minutes * 60
    with open(MAP_LOCK, "a+") as handle:
        while True:
            try:
                handle.seek(1000000)
                msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
                break
            except OSError:
                if time.time() > deadline:
                    print("run_locked: gave up waiting for the Ger_Velbert map")
                    return 75
                time.sleep(1.5)
        try:
            return subprocess.call([sys.executable, QUEUE] + options + args[cut:])
        finally:
            handle.seek(1000000)
            msvcrt.locking(handle.fileno(), msvcrt.LK_UNLCK, 1)


if __name__ == "__main__":
    sys.exit(main())
