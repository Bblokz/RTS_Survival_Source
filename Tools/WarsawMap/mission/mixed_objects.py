"""A source file that changes while the compiler works leaves a trap: an object that read the old text but is newer than the new one.
Unreal then takes it for up to date and links two layouts of one class. This finds such objects and sets their time back, so that the
next build makes them new. Method from Saved/Warsaw/main/mixed.py. Use it only while you hold the build lock."""
import glob, json, os
ROOT = "D:/UE5Projects/RTS_Survival"
OBJECTS = ROOT + "/Intermediate/Build/Win64/x64/UnrealEditor/Development/RTS_Survival"
SOURCE = ROOT + "/Source/RTS_Survival"
HEADERS = (".h", ".inl")


def key(path):
    return os.path.abspath(path).lower()


def changed_since(started, source=SOURCE):
    """Source files written since then: {path: time}."""
    found = {}
    for folder, _, names in os.walk(source):
        for name in names:
            if name.endswith(HEADERS + (".cpp",)):
                path = os.path.join(folder, name)
                try:
                    written = os.path.getmtime(path)
                except OSError:
                    continue
                if written >= started:
                    found[key(path)] = written
    return found


def outdate(started, changed, objects=OBJECTS):
    """Sets back every object of this build that depends on a changed file. An object without its list of includes counts as mixed too."""
    marked = []
    for path in glob.glob(objects + "/*.obj"):
        if os.path.getmtime(path) < started:
            continue  # older than the change: Unreal makes it new anyway
        notes = [n for n in (path[:-4] + ".dep.json", path + ".dep.json") if os.path.exists(n)]
        if notes:
            data = json.load(open(notes[0], encoding="utf-8-sig"))["Data"]
            if not any(key(f) in changed for f in data["Includes"] + [data.get("Source") or ""] if f):
                continue
        os.utime(path, (started - 86400, started - 86400))
        marked.append(os.path.basename(path))
    return marked


def check(started, source=SOURCE, objects=OBJECTS):
    """@return Whether a header changed since the build began, so that its program file does not count."""
    changed = changed_since(started, source)
    if not changed:
        print("no source file changed during the build", flush=True)
        return False
    marked = outdate(started, changed, objects)
    headers = [f for f in changed if f.endswith(HEADERS)]
    print("changed during the build: %d files, %d of them headers; %d objects marked as outdated" % (len(changed), len(headers), len(marked)))
    for f in sorted(changed)[:12]:
        print("  changed", f)
    print("  objects", " ".join(marked[:12]), flush=True)
    return bool(headers)
