"""Waits until no other editor holds the house files, at most N minutes: python wait_free.py 5   (exit 1: still held)
Renaming a file to its own name changes nothing, but fails while an editor has it open."""
import glob
import os
import sys
import time

FILES = glob.glob('D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/Blueprints/BP_WAR_House_*.uasset')
end = time.time() + 60 * float(sys.argv[1] if len(sys.argv) > 1 else 5)
while True:
    held = []
    for f in FILES:
        try:
            os.rename(f, f)
        except OSError:
            held.append(os.path.basename(f))
    if not held or time.time() > end:
        break
    time.sleep(5)
print('files held: %d %s' % (len(held), held[:3]))
sys.exit(1 if held else 0)
