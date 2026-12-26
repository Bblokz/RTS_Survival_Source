"""Waits until no other editor holds the pocket assets (an editor with Ger_Warschau open does), without taking a slot. free.py [minutes]"""
import glob
import sys
import time

FILES = glob.glob("D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/Pockets/**/*.uasset", recursive=True)


def held():
    out = []
    for f in FILES:
        try:
            open(f, "r+b").close()
        except OSError:
            out.append(f)
    return out


end = time.time() + 60 * float(sys.argv[1] if len(sys.argv) > 1 else 240)
while held() and time.time() < end:
    time.sleep(10)
left = held()
print("free" if not left else "still held: %d files" % len(left))
sys.exit(1 if left else 0)
