"""limit.py <seconds> <command...>: ends the command it started itself when it takes too long (exit code 124).

A game first waits for the end of an import window (see ../run_locked.py): assets can only be saved while no game has the map open."""
import os
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import run_locked

# A queued battle that is not wanted any more: Saved/Warsaw/mission/logs/no_battles stands while the defences change.
if os.path.exists("D:/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs/no_battles") and any(
        "game_" + name in part for part in sys.argv for name in ("normal_", "poor_", "hold")):
    print("limit: battles are off, not started", flush=True)
    sys.exit(3)

# A step of a running job must not open the map either while somebody saves it (76 = busy, see one_game.sh).
# WARSAW_MAP_HOLDER is set by the job that made the hold itself.
if os.path.exists("D:/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs/hold_map") and not os.environ.get("WARSAW_MAP_HOLDER") and any(
        "GerMissions/Ger_Warschau" in part for part in sys.argv):
    print("limit: the map is held for a save, not started", flush=True)
    sys.exit(76)

# The same for the salvo measurement while a build with the old battery is in place.
if os.path.exists("D:/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs/no_salvo") and any("game_salvo" in part for part in sys.argv):
    print("limit: no salvo on this build, not started", flush=True)
    sys.exit(3)


if "-game" in sys.argv:
    run_locked.wait_for_window()
process = subprocess.Popen(sys.argv[2:])
try:
    sys.exit(process.wait(float(sys.argv[1])))
except subprocess.TimeoutExpired:
    process.kill()
    sys.exit(124)
