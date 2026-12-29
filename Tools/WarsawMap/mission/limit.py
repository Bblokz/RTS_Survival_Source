"""limit.py <seconds> <command...>: ends the command it started itself when it takes too long (exit code 124).

A game first waits for the end of an import window (see ../run_locked.py): assets can only be saved while no game has the map open."""
import os
import signal
import subprocess
import sys
import time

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


def note_build():
    """One line per run: which build of the game it used. Never stops a run."""
    try:
        root = "D:/UE5Projects/RTS_Survival/"
        log = next(part[8:] for part in sys.argv if part.startswith("-abslog="))
        built = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(os.path.getmtime(root + "Binaries/Win64/UnrealEditor-RTS_Survival.dll")))
        with open(root + "Saved/Warsaw/mission/logs/run_builds.txt", "a", encoding="utf-8") as notes:
            notes.write("%s DLL %s began %s\n" % (os.path.basename(log), built, time.strftime("%H:%M:%S")))
    except (OSError, StopIteration):
        pass


WRONG_UNIT = 4


def check_units():
    """A script with a unit that does not exist never starts: such a run says nothing and costs a slot."""
    script = next((part[len("-WarsawScript="):] for part in sys.argv if part.startswith("-WarsawScript=")), "")
    try:
        import unit_names
        wrong = unit_names.unknown(script)
    except Exception as problem:
        print("limit: unit names not checked: %s" % problem, flush=True)
        return
    if wrong:
        print("limit: no such unit: %s, not started" % " ".join(wrong), flush=True)
        sys.exit(WRONG_UNIT)


def head_of(log):
    """The first line holds the time the log was opened, so a new log has another one, whatever its length."""
    try:
        with open(log, "rb") as text:
            return text.readline(400)
    except OSError:
        return b""


# UNTIL_OVER=1 (battles): the game ends this long after the mission was won or lost; the last count of the units is in the log by then.
AFTER_END_S = 25
ASK_S = 60


def is_unit_missing(log, state):
    """Reads what the log got since the last look; also notes when the mission was won or lost."""
    head = head_of(log)
    if head == state["old"] or not head.endswith(b"\n"):
        return False
    try:
        with open(log, "rb") as text:
            text.seek(state["at"])
            new = text.read()
    except OSError:
        return False
    # The last line may be half written: it is read again next time.
    whole = new.rfind(b"\n") + 1
    state["at"] += whole
    if b"event EWarsawEventType::Won" in new[:whole] or b"event EWarsawEventType::Lost" in new[:whole]:
        state["over"] = state.get("over") or time.monotonic()
    return any(b"script [Spawn" in line and b"No such unit" in line for line in new[:whole].split(b"\n"))


def run():
    log = next((part[8:] for part in sys.argv if part.startswith("-abslog=")), "") if "-game" in sys.argv else ""
    # A log of an earlier run may still be there until the game has made its own.
    state = {"at": 0, "old": head_of(log)}
    ends_early = bool(os.environ.get("UNTIL_OVER")) and any("game_" + name in log for name in ("normal_", "fair_", "hold"))
    # A group of its own, so that only the game gets the key that asks it to end.
    process = subprocess.Popen(sys.argv[2:], creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if ends_early else 0)
    end = time.monotonic() + float(sys.argv[1])
    while True:
        try:
            return process.wait(max(0.1, min(5.0, end - time.monotonic())))
        except subprocess.TimeoutExpired:
            pass
        if log and is_unit_missing(log, state):
            print("limit: a Spawn line answered No such unit, game ended", flush=True)
            process.kill()
            return WRONG_UNIT
        if ends_early and time.monotonic() - state.get("over", time.monotonic()) >= AFTER_END_S:
            print("limit: won or lost, game ended", flush=True)
            # The engine writes its log to the end on this key.
            process.send_signal(signal.CTRL_BREAK_EVENT)
            try:
                process.wait(ASK_S)
            except subprocess.TimeoutExpired:
                process.kill()
            return 0
        if time.monotonic() >= end:
            process.kill()
            return 124


check_units()
note_build()
sys.exit(run())
