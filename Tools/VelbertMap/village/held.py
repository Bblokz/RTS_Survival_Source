"""Is one of our files open in another program (map import, pictures)? Exit 0 = all free, 1 = held: do not build, a half build deletes the _WallHoles copies. Asks only."""
import glob
import sys

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain']
from vel_save_guard import holders  # noqa: E402


def pids(only=()):
    """only: keys of the pieces that will be written; without it every file of ours."""
    return sorted({p for f in glob.glob('D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Village/**/*.uasset', recursive=True)
                   if not only or f.rsplit('.', 1)[0].endswith(tuple('VEL_' + k for k in only)) for p in holders(f)})


def window(minutes=60):
    """True while main's installation window names this package: only then may a script save in a live folder."""
    import os
    import time
    f = 'V:/RR_Velbert/locks/install_window.txt'
    try:
        return time.time() - os.path.getmtime(f) < minutes * 60 and 'vel-village' in open(f, encoding='utf-8').read().split()
    except OSError:
        return False


if __name__ == '__main__':
    if '--window' in sys.argv:                                                      # exit 0: main's window is open for us
        sys.exit(0 if window() else 1)
    p = pids()
    print('held by', p or 'nobody')
    sys.exit(1 if p else 0)
