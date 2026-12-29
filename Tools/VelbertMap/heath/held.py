"""Waits until no process holds a heath asset (an editor with Ger_Velbert open does): python held.py [minutes]. Exit 1 = still held."""
import pathlib
import sys
import time

ROOT = pathlib.Path('D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Heath')
end = time.time() + 60 * float(sys.argv[1] if len(sys.argv) > 1 else 0)
while True:
    held = []
    for p in ROOT.rglob('*.uasset'):
        try:
            open(p, 'r+b').close()                 # opens for writing, writes nothing
        except OSError:
            held.append(p.name)
    if not held or time.time() > end:
        break
    time.sleep(20)
print('held', len(held), held[:5])
sys.exit(bool(held))
