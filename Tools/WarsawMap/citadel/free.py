"""Waits (3 hours at most) until no game or editor holds a file of the Citadel folder: an import would leave old and new mixed. Takes no slot, writes nothing."""
import os
import sys
import time

TOP = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/Citadel"
for turn in range(1080):
    try:
        for folder, _dirs, files in os.walk(TOP):
            for name in files:
                open(os.path.join(folder, name), "r+b").close()
        sys.exit(0)
    except OSError as error:
        if turn % 60 == 0:
            print("held", error.filename, flush=True)
        time.sleep(10)
sys.exit(1)
