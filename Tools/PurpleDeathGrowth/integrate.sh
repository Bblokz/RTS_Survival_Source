#!/bin/sh
# Copies the growth sources from the scratch folder, builds under the Paris build lock, and puts everything back on a failure.
LOG=D:/UE5Projects/RTS_Survival/Saved/Paris/death/build.log
export MSYS_NO_PATHCONV=1
# Unreal's build tool runs once per engine. Wait for a build of another project here, not while holding the slot.
while powershell -NoProfile -Command "if (Get-CimInstance Win32_Process -Filter \"name='dotnet.exe'\" | Where-Object { \$_.CommandLine -match 'UnrealBuildTool.dll' -and \$_.CommandLine -notmatch 'RTS_Survival/RTS_Survival.uproject' }) { exit 0 } else { exit 1 }"; do sleep 15; done
python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py build paris-death -- python D:/UE5Projects/RTS_Survival/Saved/Paris/death/integrate.py > $LOG 2>&1
CODE=$?
grep -E "error [A-Z]*[0-9]+|: error|fatal error|LNK[0-9]+" $LOG | sort -u | cut -c1-400 | head -60
grep -E "INTEGRATE|hooks|Total exec|Error" $LOG | tail -5
echo "exit $CODE"; exit $CODE
