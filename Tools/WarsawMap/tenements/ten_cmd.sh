#!/bin/sh
# ten_cmd.sh <script.py> <logname> [-nullrhi | ENV=value ...]: one headless commandlet (DebugGame), log in Saved/Warsaw/tenements/logs.
#   python ../run_locked.py ue|gpu tenements --debuggame -- sh ten_cmd.sh war_kit_build.py kit -nullrhi
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
S=$1; L=$R/Saved/Warsaw/tenements/logs/$2.log; shift 2
RHI=-AllowCommandletRendering
for a in "$@"; do case $a in -nullrhi) RHI=-nullrhi;; *) export "$a";; esac; done
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/WarsawMap/tenements/$S" -unattended -nosplash $RHI -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1
echo "exit $?"
grep -E "WAR_TEN|RUINKIT_|RTS_PIN_DEFAULT|Error: |Traceback|RuntimeError" $L | grep -v "LogAudio\|LogStreaming: Warning" | cut -c1-700 | tail -n 60
