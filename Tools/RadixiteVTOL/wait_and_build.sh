#!/usr/bin/env bash
# Waits until the Development or DebugGame editor DLL is free (no editor of that config running, no UBT running),
# builds that config only (never both at once), and prints the result. Usage: wait_and_build.sh [max minutes]
set -u
MAX_MIN="${1:-90}"
LOGDIR=/d/UE5Projects/RTS_Survival/Saved/RadixiteVTOL; mkdir -p "$LOGDIR"
END=$(( $(date +%s) + MAX_MIN * 60 ))
while [ "$(date +%s)" -lt "$END" ]; do
	PROCS=$(tasklist 2>/dev/null)
	if echo "$PROCS" | grep -qi "UnrealBuildTool"; then sleep 20; continue; fi
	CONFIG=""
	if ! echo "$PROCS" | grep -qi "^UnrealEditor.exe"; then CONFIG=Development
	elif ! echo "$PROCS" | grep -qi "UnrealEditor-Win64-Debug"; then CONFIG=DebugGame; fi
	if [ -z "$CONFIG" ]; then sleep 20; continue; fi
	LOG="$LOGDIR/build_$CONFIG.log"
	echo "== building $CONFIG at $(date +%T)"
	powershell.exe -NoProfile -Command "& 'D:\\UnrealEngine\\UE5.5_ReleaseBranch\\UnrealEngine\\Engine\\Build\\BatchFiles\\Build.bat' RTS_SurvivalEditor Win64 $CONFIG '-Project=D:\\UE5Projects\\RTS_Survival\\RTS_Survival.uproject' -WaitMutex -NoHotReloadFromIDE *> '$(cygpath -w "$LOG")'"
	TEXT=$(iconv -f UTF-16 -t UTF-8 "$LOG" 2>/dev/null || cat "$LOG")
	ERRORS=$(echo "$TEXT" | grep -E "error C[0-9]|: error|error LNK|Unable to|cannot open" | sort -u | head -20)
	if [ -z "$ERRORS" ]; then echo "== BUILD OK $CONFIG"; echo "$TEXT" | tail -3; exit 0; fi
	echo "== BUILD ERRORS $CONFIG"; echo "$ERRORS"
	if echo "$ERRORS" | grep -qiE "Vtol|AircraftTestSubsystem|AircraftDeathComponent"; then exit 2; fi
	echo "== (foreign or lock errors; retrying)"; sleep 60
done
echo "== gave up waiting"; exit 3
