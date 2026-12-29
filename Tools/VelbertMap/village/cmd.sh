#!/bin/sh
# cmd.sh <script.py> <log name> [-nullrhi | ENV=value ...]: one headless commandlet (DebugGame); log in V:/RR_Velbert/village/logs
#   python ../run_locked.py ue vel-village --debuggame -- sh cmd.sh vel_build.py build -nullrhi
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
S=$1; L=V:/RR_Velbert/village/logs/$2.log; shift 2
RHI=-AllowCommandletRendering
for a in "$@"; do case $a in -nullrhi) RHI=-nullrhi;; *) export "$a";; esac; done
E=UnrealEditor-Win64-DebugGame-Cmd.exe; [ -n "$DEV" ] && E=UnrealEditor-Cmd.exe          # DEV=1: Development, then run_locked.py without --debuggame
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$E $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/VelbertMap/village/$S" -unattended -nosplash -NoLiveCoding $RHI -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1
echo "exit $?"
grep -E "VEL_VIL|RUINKIT_|RTS_PIN_DEFAULT|WALL_HOLES|Error saving|Error: |Traceback|RuntimeError" $L | grep -v "LogAudio\|LogStreaming: Warning" | cut -c1-600 | tail -n 60
