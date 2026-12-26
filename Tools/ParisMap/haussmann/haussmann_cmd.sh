#!/bin/sh
# haussmann_cmd.sh <script.py> <logname> [-nullrhi | ENV=value ...]: one headless commandlet, log in Saved/Paris/haussmann/logs.
# DebugGame binaries. Always through run_locked.py --debuggame (ue with -nullrhi, gpu without). Never the shared editor.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
S=$1; L=$R/Saved/Paris/haussmann/logs/$2.log; shift 2
RHI=-AllowCommandletRendering
for a in "$@"; do case $a in -nullrhi) RHI=-nullrhi;; *) export "$a";; esac; done
mkdir -p $R/Saved/Paris/haussmann/logs
"${UE_CMD:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}" $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/ParisMap/haussmann/$S" -unattended -nosplash $RHI -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1
echo "exit $?"
grep -E "PARIS_HAUS|RUINKIT_|RTS_PIN_DEFAULT|Error: |Traceback|RuntimeError" $L | grep -v "LogAudio\|LogStreaming: Warning" | cut -c1-600 | tail -n 70
