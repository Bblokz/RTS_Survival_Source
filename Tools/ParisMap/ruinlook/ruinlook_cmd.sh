#!/bin/sh
# ruinlook_cmd.sh <script.py> <logname> [-nullrhi | ENV=value ...]: one headless DebugGame commandlet, log in Saved/Paris/ruins2/look/logs.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
S=$1; L=$R/Saved/Paris/ruins2/look/logs/$2.log; shift 2
RHI=-AllowCommandletRendering
for a in "$@"; do case $a in -nullrhi) RHI=-nullrhi;; *) export "$a";; esac; done
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/ParisMap/ruinlook/$S" -unattended -nosplash $RHI -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1 &
P=$!; N=0      # a hanging editor must not keep the slot: only the own process is ended
while kill -0 $P 2>/dev/null; do sleep 1; N=$((N+1)); [ $N -ge ${LIMIT:-3600} ] && { echo "timeout after ${N}s, ending own editor"; taskkill /F /T /PID "$(cat /proc/$P/winpid)"; break; }; done
wait $P; echo "exit $?"
grep -E "RUINLOOK|RUINKIT_|Error: |Traceback|RuntimeError|line [0-9]+, in" $L | grep -v "LogAudio\|LogStreaming: Warning" | cut -c1-700 | tail -n 60
