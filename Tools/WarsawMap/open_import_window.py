"""Import window for Ger_Warschau: python open_import_window.py <minutes, at most 20>   (0 ends it). See run_locked.py. Only the orchestrator opens it."""
import os
import sys
import time

FILE = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/locks/import_window.txt"
minutes = min(20.0, float(sys.argv[1]))
if minutes <= 0:
    if os.path.exists(FILE):
        os.remove(FILE)
    print("import window closed")
else:
    with open(FILE + ".new", "w") as note:
        note.write("%.0f" % (time.time() + minutes * 60))
    os.replace(FILE + ".new", FILE)
    print("import window until", time.strftime("%H:%M:%S", time.localtime(time.time() + minutes * 60)))
