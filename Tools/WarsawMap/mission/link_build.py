"""Runs a build. Program files that a stuck editor holds open are renamed first (Windows allows that) and put back when
the build fails. Runs inside the build slot only: no editor of ours is open then."""
import os, subprocess, sys, time
B = "D:/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival"
SOURCE = "D:/UE5Projects/RTS_Survival/Source/RTS_Survival"
OWN = ("Missions/Warsaw", "Environment/Warsaw")


def newest_foreign():
    """The last changed source file outside the Warsaw folders, with its age in seconds."""
    best = (0.0, "")
    for folder, _, names in os.walk(SOURCE):
        if any(own in folder.replace("\\", "/") for own in OWN):
            continue
        for name in names:
            if name.endswith((".h", ".cpp", ".inl")):
                path = os.path.join(folder, name)
                try:
                    best = max(best, (os.path.getmtime(path), path))
                except OSError:
                    pass
    return time.time() - best[0], best[1]


def wait_until_still(minutes, still_seconds=120):
    """A file that changes while the build reads it breaks the build. Gives the lock back when it does not get quiet."""
    deadline = time.time() + 60 * minutes
    while True:
        age, path = newest_foreign()
        if age >= still_seconds:
            print("source is still for %.0f s" % age, flush=True)
            return True
        if time.time() > deadline:
            print("source is not still, last change %s" % path, flush=True)
            return False
        time.sleep(10)


# Only for a caller that asks for it, for example WAR_STILL_MINUTES=10.
if float(os.environ.get("WAR_STILL_MINUTES", 0)) and not wait_until_still(float(os.environ["WAR_STILL_MINUTES"])):
    sys.exit(78)
moved = []
for ext in (".dll", ".pdb"):
    path = B + ext
    if not os.path.exists(path):
        continue
    try:
        open(path, "r+b").close()
    except PermissionError:
        away = path + ".stuck_1224"
        if os.path.exists(away):
            away += time.strftime("_%H%M%S")
        os.rename(path, away)
        moved.append((path, away))
        print("moved aside", away, flush=True)
MIXED = 79  # headers changed during both tries: the program file does not count


def careful_build(command):
    """Builds, and once more when a header changed while the compiler worked. Marks what read an old text, also after a failed build."""
    code = MIXED
    for attempt in (1, 2):
        started = time.time()
        print("compiling since %s, try %d" % (time.strftime("%H:%M:%S"), attempt), flush=True)
        code = subprocess.call(command)
        is_mixed = mixed_objects.check(started)
        if code != 0 or not is_mixed:
            return code
        print("this program file does not count", flush=True)
        if attempt == 1 and not wait_until_still(10):
            break
    return MIXED


if float(os.environ.get("WAR_STILL_MINUTES", 0)):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import mixed_objects
    code = careful_build(sys.argv[1:])
else:
    code = subprocess.call(sys.argv[1:])
for path, away in moved:
    if code != 0 and not os.path.exists(path):
        os.rename(away, path)
        print("put back", path, flush=True)
sys.exit(code)
