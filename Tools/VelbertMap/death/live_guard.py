"""Nothing of this package is written into its live folder unless main's installation window names vel-death. Trial folders (Trial*, Tests) and other projects are free."""
import os
import time

LIVE = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Death"
OPEN = "V:/RR_Velbert/locks/install_window.txt"
MINUTES = 60


def is_trial(path):
    part = path[len(LIVE):].strip("/").split("/")[0]
    return path.startswith(LIVE + "/") and (part.startswith("Trial") or part == "Tests")


def has_window():
    try:
        with open(OPEN, encoding="utf-8") as f:
            return "vel-death" in f.read().split() and time.time() - os.path.getmtime(OPEN) <= MINUTES * 60
    except OSError:
        return False


def ask(path, content="D:/UE5Projects/RTS_Survival/Content/"):
    """Raises before anything is changed in memory or on disk."""
    other = os.path.normcase(os.path.abspath(content)) != os.path.normcase(os.path.abspath("D:/UE5Projects/RTS_Survival/Content/"))
    if not (other or is_trial(path) or has_window()):
        raise RuntimeError("LIVE FOLDER REFUSED, no installation window for vel-death: " + path)
