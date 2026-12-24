"""Undoes what the world builder build of 2026-12-23 09:31 changed in the shared engine's build folder.

That run replaced 1,843 link and compile lists (.rsp). A link list newer than its library makes UnrealBuildTool link that
library again, which would be 911 engine libraries. Compares each list with the saved original: equal content only gets its
old date back, other content that is still from 09:31 is replaced; anything else is left alone. Without --apply it changes
nothing. Run it only while no build runs.
"""
import datetime
import os
import shutil
import subprocess
import sys

ENGINE = r"D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine"
SAVED = r"D:\UE5Projects\RTS_WorldBuilder\Saved\WorldBuilder"
ORIGINALS = SAVED + r"\engine_link_lists_original"
BACKUP = SAVED + r"\engine_link_lists_0931"
LONG = "\\\\?\\"  # some paths are longer than Windows allows without it
FROM, TO = datetime.datetime(2026, 12, 23, 9, 31), datetime.datetime(2026, 12, 23, 9, 33)
BUILD_PROGRAMS = ("cl.exe", "link.exe", "lib.exe", "dotnet.exe", "unrealbuildtool.exe")


def read(path):
    with open(path, "rb") as file:
        return file.read()


def find():
    dates, contents, skipped = [], [], []
    for folder, _, names in os.walk(LONG + ORIGINALS):
        for name in names:
            original = os.path.join(folder, name)
            relative = os.path.relpath(original, LONG + ORIGINALS)
            current = LONG + os.path.join(ENGINE, relative)
            if not os.path.exists(current):
                skipped.append(relative)
            elif read(current) == read(original):
                if os.path.getmtime(current) != os.path.getmtime(original):
                    dates.append((original, current, relative))
            elif FROM <= datetime.datetime.fromtimestamp(os.path.getmtime(current)) <= TO:
                contents.append((original, current, relative))
            else:
                skipped.append(relative)
    return dates, contents, skipped


def main():
    dates, contents, skipped = find()
    print(f"{len(dates)} need only their old date, {len(contents)} also their old content, {len(skipped)} left alone")
    for name in skipped[:10]:
        print("  left alone:", name)
    if "--apply" not in sys.argv:
        print("nothing changed (no --apply)")
        return
    running = subprocess.run(["tasklist", "/FO", "CSV"], capture_output=True, text=True).stdout.lower()
    if any(f'"{program}"' in running for program in BUILD_PROGRAMS):
        sys.exit("a build may be running; nothing changed")
    for original, current, relative in contents:
        kept = LONG + os.path.join(BACKUP, relative)
        os.makedirs(os.path.dirname(kept), exist_ok=True)
        shutil.copy2(current, kept)
        shutil.copy2(original, current)
    for original, current, _ in dates:
        date = os.stat(original)
        os.utime(current, ns=(date.st_atime_ns, date.st_mtime_ns))
    print("done; the replaced files are in", BACKUP)
    print("still different: %d dates, %d contents, %d left alone" % tuple(len(part) for part in find()))


main()
