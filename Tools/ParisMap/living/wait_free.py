"""Waits until no editor holds a file of the living package (then living_build.py can replace them). usage: wait_free.py [minutes] [folder]"""
import os
import sys
import time

HOME = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Paris/Living"
HOME = sys.argv[2] if len(sys.argv) > 2 else HOME
end = time.time() + 60 * float(sys.argv[1] if len(sys.argv) > 1 else 60)
while True:
    held = []
    for folder, _dirs, files in os.walk(HOME):
        for name in files:
            try:
                open(os.path.join(folder, name), "r+b").close()
            except OSError:
                held.append(name)
    if not held or time.time() > end:
        print("held:", held)
        sys.exit(1 if held else 0)
    time.sleep(3)
