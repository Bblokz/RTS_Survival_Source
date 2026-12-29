# Opens the saved map. If another agent imports Escarpment's or Pockets' assets at this moment, it waits for the end of that, at most 5 minutes: an open map holds their files.
import subprocess, time
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
_ask = "(Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { $_.CommandLine -match 'run=pythonscript' -and $_.CommandLine -match 'escarpment|pockets|tenements' }).ProcessId"
_t = time.time()
while time.time() - _t < 300:
    _who = subprocess.run(["powershell", "-NoProfile", "-Command", _ask], capture_output=True, text=True, creationflags=0x08000000).stdout.split()
    if not _who: break
    time.sleep(10)
print("waited %d s for an import" % (time.time() - _t))
pc.open_map()
print("loaded", len(pc.all_actors()), "actors")
