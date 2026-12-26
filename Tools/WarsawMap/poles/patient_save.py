"""Saving while games and tests of other sessions run: they keep loaded files open, so a file waits here until nobody else holds it."""
import os
import sys
import time

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from who_holds import holders  # noqa: E402

EAL = unreal.EditorAssetLibrary
WAITING = {}


def disk(path):
    return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + path[len("/Game/"):] + ".uasset"


def others(path):
    return [h for h in holders(disk(path)) if h[0] != os.getpid()] if os.path.exists(disk(path)) else []


def try_save(path):
    f = disk(path); before = os.path.getmtime(f) if os.path.exists(f) else 0.0
    EAL.save_asset(path, only_if_is_dirty=False)
    return os.path.exists(f) and os.path.getmtime(f) > before


def save(path):
    """At once if the file is free, else in finish()."""
    if others(path) or not try_save(path):
        WAITING[path] = unreal.load_asset(path)                 # the reference keeps the unsaved asset alive
    return True


def finish(minutes=0.3):
    """Returns the paths that are still not saved. Short on purpose: long waiting belongs outside the editor , not in a slot."""
    end, told = time.time() + 60 * minutes, 0.0
    while WAITING and time.time() < end:
        for path in list(WAITING):
            if not others(path) and try_save(path):
                del WAITING[path]
        if WAITING and time.time() - told > 60:
            told = time.time(); p = next(iter(WAITING)); unreal.log("POLES %d files wait, %s is held by %s" % (len(WAITING), p.rsplit("/", 1)[1], others(p)))
        time.sleep(0.5)
    return list(WAITING)
