"""Uses the place of another Warsaw job in the graphics queue:

    python swap_place.py <text in the giver's command> <asker> -- <command> [args...]

Stands where "run_locked.py gpu <asker> --debuggame --" stood, with the same configuration as the giver. Waits until the giver's turn comes,
the command then runs in the giver's slot, and this script ends with its exit code. The giver's job ends with exit code 77 and must queue
again. Only the orchestrator agrees a swap, and only between Warsaw jobs. One swap at a time."""
import json
import os
import sys
import time

import run_locked

SWAP = run_locked.SWAP
cut = sys.argv.index("--")
request = {"giver": sys.argv[1], "asker": sys.argv[2], "command": sys.argv[cut + 1:], "cwd": os.getcwd(),
           "env": {key: value for key, value in os.environ.items() if key.startswith("WARSAW_")}}
if os.path.exists(SWAP) and time.time() - os.path.getmtime(SWAP) < 20:
    sys.exit("another swap is waiting")
for old in (SWAP + ".taken", SWAP + ".done"):
    if os.path.exists(old):
        os.remove(old)
with open(SWAP + ".new", "w") as note:
    json.dump(request, note)
os.replace(SWAP + ".new", SWAP)
print("swap_place: waiting for the turn of", sys.argv[1], flush=True)
while not os.path.exists(SWAP + ".taken"):
    try:
        os.utime(SWAP)
    except OSError:
        pass  # taken in this moment
    time.sleep(2)
print("swap_place: started", time.strftime("%H:%M:%S"), flush=True)
while not os.path.exists(SWAP + ".done"):
    time.sleep(2)
time.sleep(0.5)
with open(SWAP + ".done") as note:
    sys.exit(int(note.read()))
