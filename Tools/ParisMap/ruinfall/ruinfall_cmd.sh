#!/bin/sh
# ruinfall_cmd.sh <script.py> <logname> [-nullrhi | ENV=value ...]: one headless commandlet, log in Saved/Paris/ruins2/fall/logs.
# Development binaries (the new classes). Always through run_locked.py (ue with -nullrhi, gpu without). Never the shared editor.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
S=$1; L=$R/Saved/Paris/ruins2/fall/logs/$2.log; shift 2
RHI=-AllowCommandletRendering
for a in "$@"; do case $a in -nullrhi) RHI=-nullrhi;; *) export "$a";; esac; done
mkdir -p $R/Saved/Paris/ruins2/fall/logs
"${UE_CMD:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe}" $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/ParisMap/ruinfall/$S" -unattended -nosplash $RHI -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1
echo "exit $?"
grep -E "RUINFALL|Error: |Traceback|RuntimeError" $L | grep -v "LogAudio\|LogStreaming: Warning" | cut -c1-600 | tail -n 70
