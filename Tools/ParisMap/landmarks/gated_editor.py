"""gated_editor.py <command...>: starts the command only while the owner is not playing and not keeping agents out.
Runs inside the machine lock, so the answer is fresh. Waits at most 5 minutes, then gives up with exit code 76."""
import subprocess
import sys
import time
STATUS = 'D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1'
for _ in range(10):
    words = subprocess.run(['powershell', '-NoProfile', '-File', STATUS], capture_output=True, text=True).stdout.split()
    if words and words[0] in ('AWAY', 'WORKING'):
        sys.exit(subprocess.call(sys.argv[1:]))
    time.sleep(30)
print('owner status', words[:1], '- not started')
sys.exit(76)
