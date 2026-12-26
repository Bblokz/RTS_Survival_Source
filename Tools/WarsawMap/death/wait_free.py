"""Waits until nobody holds the named assets of the Purple Death, without an editor or a slot.

usage: python wait_free.py <minutes> <asset name> [<asset name> ...]      exit 0 = free, 1 = still in use"""
import os
import sys
import time

FOLDER = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/Death"


def held_files(folder, names):
    held = []
    for top, _, files in os.walk(folder):
        for name in files:
            if name.rsplit(".", 1)[0] not in names:
                continue
            try:
                open(os.path.join(top, name), "r+b").close()      # writes nothing
            except OSError:
                held.append(name)
    return held


if __name__ == "__main__":
    end = time.time() + 60 * float(sys.argv[1])
    while True:
        held = held_files(FOLDER, sys.argv[2:])
        if not held or time.time() > end:
            break
        time.sleep(20)
    print("in use: %s" % held if held else "free", flush=True)
    sys.exit(1 if held else 0)
