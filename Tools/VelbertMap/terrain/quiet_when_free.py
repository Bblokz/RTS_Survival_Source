"""quiet_when_free.py <minutes to try> -- <command>   Runs the command in the quiet lane, but holds nothing while it waits: it only looks. As soon as the map, the graphics card and
all editor slots are free it asks for them together with one minute of patience; if somebody was quicker, it lets go of everything and looks on."""
import msvcrt, os, subprocess, sys, time
LOCKS = "D:/UE5Projects/RTS_Survival/Saved/Paris/locks"
HERE = os.path.dirname(os.path.abspath(__file__))
NAMES = ("map", "gpu", "build", "ue0", "ue1", "ue2", "dbg0", "dbg1", "dbg2")


def free(name, end=".lock"):                                   # a ticket that nobody holds is left over from a stopped job
    path = "%s/%s%s" % (LOCKS, name, end)
    if not os.path.exists(path):
        return True
    try:
        with open(path, "a+") as handle:
            handle.seek(1000000)
            msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            handle.seek(1000000)
            msvcrt.locking(handle.fileno(), msvcrt.LK_UNLCK, 1)
        return True
    except OSError:
        return False


cut = sys.argv.index("--")
end, command = time.time() + float(sys.argv[1]) * 60, sys.argv[cut + 1:]
while time.time() < end:
    if all(free(n) for n in NAMES) and all(free(f, "") for f in os.listdir(LOCKS) if f.startswith("ticket_")):
        code = subprocess.call([sys.executable, HERE + "/../run_locked.py", "quiet", "vel-terrain", "--wait", "1"] + [a for a in sys.argv[2:cut]] + ["--"] + command)
        if code != 75:
            sys.exit(code)
    time.sleep(4)
print("quiet_when_free: the machine was never free for a moment")
sys.exit(75)
