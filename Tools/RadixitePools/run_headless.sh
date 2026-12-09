#!/bin/sh
# Runs one python file in a headless commandlet editor (no RHI): asset builds and probes only.
# usage: run_headless.sh <script.py> [logname]   (UE_CMD_EXE=...DebugGame-Cmd.exe to use the DebugGame build)
export MSYS_NO_PATHCONV=1
SCRIPT="$1"; NAME="${2:-headless}"
mkdir -p D:/UE5Projects/RTS_Survival/Saved/RadixitePools/logs
LOG=D:/UE5Projects/RTS_Survival/Saved/RadixitePools/logs/$NAME.log
"${UE_CMD_EXE:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe}" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript -script="$SCRIPT" -unattended -nosplash -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$? log=$LOG"
grep -E "RP_|LogPython: Error|RTS_IMPACT_VFX_AUTHORING|Traceback|Error:" "$LOG" | grep -v "LogInit: Display" | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -${LINES_MAX:-120}
