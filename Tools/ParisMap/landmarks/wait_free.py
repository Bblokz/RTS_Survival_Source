"""wait_free.py [part of name] [minutes]: waits until no other process holds this package's files (an open Paris map does).
Run it before run_locked.py, never inside a slot. Exit 1 when they stay held."""
import glob
import sys
import time
BASE = 'D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Paris/Landmarks/'
part, end = (sys.argv + [''])[1], time.time() + 60 * float((sys.argv + ['', '45'])[2] if len(sys.argv) > 2 else 45)
while True:
    held = []
    for f in glob.glob(BASE + '**/*%s*.uasset' % part, recursive=True):
        try:
            open(f, 'r+b').close()
        except OSError:
            held.append(f)
    if not held or time.time() > end:
        break
    time.sleep(3)
print('held', len(held))
sys.exit(1 if held else 0)
