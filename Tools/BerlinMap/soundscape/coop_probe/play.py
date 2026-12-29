"""Called by run.sh with the place taken: checks the memory, starts the game(s), waits for both verdicts, closes only its own games."""
import ctypes
import os
import re
import subprocess
import sys
import time

ROOT = "D:/UE5Projects/RTS_Survival"
LINK = ROOT + "/Saved/BerlinSoundscape/link"
SOLO = sys.argv[1:] == ["solo"]
SIDES = ["solo"] if SOLO else ["host", "guest"]
NEED_GB, LONGEST = (15, 420) if SOLO else (38, 1200)
EDITOR = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe"


def commit_free():
    class Status(ctypes.Structure):
        _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [(n, ctypes.c_ulonglong) for n in ("tp", "ap", "tpf", "apf", "tv", "av", "ae")]
    status = Status()
    status.length = ctypes.sizeof(status)
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
    return status.apf / 2 ** 30


def verdict(side):
    try:
        with open("%s/coop_%s.txt" % (LINK, side)) as f:
            lines = f.read().splitlines()
    except OSError:
        return None
    return next((l for l in lines if l.startswith(("PASS", "FAIL"))), None)


for side in SIDES:
    if os.path.exists("%s/coop_%s.txt" % (LINK, side)):
        os.remove("%s/coop_%s.txt" % (LINK, side))
print("%s commit free %.1f GB" % (time.strftime("%H:%M:%S"), commit_free()), flush=True)
if commit_free() < NEED_GB:
    sys.exit("STOP: less than %d GB, nothing started" % NEED_GB)
if SOLO:
    command = [EDITOR, ROOT + "/RTS_Survival.uproject", "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin", "-game", "-unattended", "-nosplash", "-nullrhi", "-deterministicaudio",
               "-NoLiveCoding", "-DisablePlugins=Fab,BpGeneratorUltimate", "-GameUserSettingsINI=%s/solo_settings.ini" % LINK, "-abslog=%s/coop_solo.log" % LINK]
else:
    command = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ROOT + "/Source/Tools/Multiplayer/coop/berlin/play/play_coop_berlin.ps1",
               "-Check", "-Case", "Full", "-Minutes", "18", "-Sound", "-GameArguments", " -nullrhi"]
output = "%s/coop_play.txt" % LINK
with open(output, "w") as out:
    game = subprocess.Popen(command, stdout=out, stderr=subprocess.STDOUT)
begin = time.time()
while game.poll() is None and time.time() - begin < LONGEST and not all(verdict(s) for s in SIDES):
    time.sleep(2)
for side in SIDES:
    print(side, verdict(side) or "no verdict after %.0f s" % (time.time() - begin), flush=True)
if SOLO:
    if game.poll() is None:
        game.kill()
else:
    with open(output) as f:
        run = re.search(r"play\\([0-9a-f]{32})", f.read())
    if run:
        print("run", run[1])
        subprocess.call(["powershell", "-NoProfile", "-File", ROOT + "/Source/Tools/Multiplayer/coop/berlin/stop_play.ps1", "-Run", run[1]])
    try:
        game.wait(60)
    except subprocess.TimeoutExpired:
        game.kill()
print(time.strftime("%H:%M:%S"), "closed", flush=True)
