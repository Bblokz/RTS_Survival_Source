"""limit.py <seconds> <command...>: ends the command it started itself when it takes too long (exit code 124)."""
import os
import signal
import subprocess
import sys
import time


def note_build():
    """One line per run: which build of the game it used. Never stops a run."""
    try:
        root = "D:/UE5Projects/RTS_Survival/"
        log = next(part[8:] for part in sys.argv if part.startswith("-abslog="))
        built = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(os.path.getmtime(root + "Binaries/Win64/UnrealEditor-RTS_Survival.dll")))
        with open("V:/RR_Velbert/mission/logs/run_builds.txt", "a", encoding="utf-8") as notes:
            notes.write("%s DLL %s began %s\n" % (os.path.basename(log), built, time.strftime("%H:%M:%S")))
    except (OSError, StopIteration):
        pass


WRONG_UNIT = 4
CUT_SCRIPT = 5
FLUNG = 6
SCRIPT = "-VelbertScript="


def read_script_file():
    """-VelbertScript=@<file> takes the script from a file: Git Bash cuts one argument near 8190 characters, and a cut script leaves the army without orders."""
    for index, part in enumerate(sys.argv):
        if not part.startswith(SCRIPT):
            continue
        script = part[len(SCRIPT):]
        if script.startswith("@"):
            with open(script[1:], encoding="utf-8") as text:
                script = text.read().strip()
            sys.argv[index] = SCRIPT + script
        if len(script) > 7000 and not script.endswith(";Quit"):
            print("limit: the script of %d characters does not end with Quit, it was cut; not started" % len(script), flush=True)
            sys.exit(CUT_SCRIPT)


def check_units():
    """A script with a unit that does not exist never starts: such a run says nothing and costs a slot."""
    script = next((part[len("-VelbertScript="):] for part in sys.argv if part.startswith("-VelbertScript=")), "")
    try:
        import unit_names
        wrong = unit_names.unknown(script)
    except Exception as problem:
        print("limit: unit names not checked: %s" % problem, flush=True)
        return
    if wrong:
        print("limit: no such unit: %s, not started" % " ".join(wrong), flush=True)
        sys.exit(WRONG_UNIT)


def count_orders(log):
    """Last line of every game log: orders of the script, orders that arrived in the game, and whether the game reached the last one (they run in order)."""
    sent = next((part[len(SCRIPT):] for part in sys.argv if part.startswith(SCRIPT)), "")
    if not log or not sent:
        return
    try:
        with open(log, encoding="utf-8", errors="replace") as text:
            whole = text.read()
        line = next((row for row in whole.splitlines() if "LogInit: Command Line: " in row), "")
        came = line.split(SCRIPT, 1)[1].lstrip('"').split('"', 1)[0] if SCRIPT in line else ""
        number = lambda script: len([order for order in script.split(";") if order.strip()])
        report = "RTS_VELBERT orders sent=%d received=%d whole=%d finished=%d" % (
            number(sent), number(came), sent == came, "RTS_VELBERT script finished" in whole)
        with open(log, "a", encoding="utf-8") as text:
            text.write("\nLogVelbert: Display: " + report + "\n")
        print("limit: " + report, flush=True)
    except OSError as problem:
        print("limit: orders not counted: %s" % problem, flush=True)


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
    if b"event EVelbertEventType::Won" in new[:whole] or b"event EVelbertEventType::Lost" in new[:whole]:
        state["over"] = state.get("over") or time.monotonic()
    # A vehicle of the player thrown off the map (29 December, a new barracks truck): it never drives again, so the run says nothing.
    if any(b"RTS_FELL_OUT_OF_WORLD Ger_" in line and b"put back" in line for line in new[:whole].split(b"\n")):
        state["flung"] = True
    return any(b"script [Spawn" in line and b"No such unit" in line or b"script [Go" in line and b"Unknown checkpoint" in line
               for line in new[:whole].split(b"\n"))


def run():
    log = next((part[8:] for part in sys.argv if part.startswith("-abslog=")), "") if "-game" in sys.argv else ""
    # A log of an earlier run may still be there until the game has made its own.
    state = {"at": 0, "old": head_of(log)}
    ends_early = bool(os.environ.get("UNTIL_OVER")) and any("game_" + name in log for name in ("held", "broken", "defeat"))
    # A group of its own, so that only the game gets the key that asks it to end.
    process = subprocess.Popen(sys.argv[2:], creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if ends_early else 0)
    end = time.monotonic() + float(sys.argv[1])
    while True:
        try:
            return process.wait(max(0.1, min(5.0, end - time.monotonic())))
        except subprocess.TimeoutExpired:
            pass
        if log and is_unit_missing(log, state):
            print("limit: a Spawn or Go line named something that does not exist, game ended", flush=True)
            process.kill()
            return WRONG_UNIT
        if state.get("flung") and not os.environ.get("KEEP_FLUNG"):
            print("limit: a vehicle of the player was thrown off the map, run is invalid, game ended", flush=True)
            process.kill()
            return FLUNG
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


read_script_file()
check_units()
note_build()
result = run()
count_orders(next((part[8:] for part in sys.argv if part.startswith("-abslog=")), ""))
sys.exit(result)
