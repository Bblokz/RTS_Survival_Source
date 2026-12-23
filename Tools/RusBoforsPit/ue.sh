#!/bin/bash
# ue.sh <script.py> <log name>   runs a script of this folder headless (no GPU)
MSYS_NO_PATHCONV=1 timeout 118 /d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript -script=D:/UE5Projects/RTS_Survival/Source/Tools/RusBoforsPit/$1 -unattended -nullrhi -nosplash -nosound -DisablePlugins=Fab -abslog=D:/UE5Projects/RTS_Survival/Saved/RusBoforsPit/$2.log >/dev/null 2>&1
echo "exit $?"; grep -E "BPBUILD|BPCHECK|TWCREW|LogPython: Error|Assertion|Compiler.*Error" /d/UE5Projects/RTS_Survival/Saved/RusBoforsPit/$2.log | grep -v "LogInit" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-1700
