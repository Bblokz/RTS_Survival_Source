#!/bin/bash
# Side/Door clip agent: run one python script headless (DebugGame binary, -nullrhi) behind the memory gate.
#   bash run_side_door_headless.sh <script.py> <log label>
HERE=D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/Anims
LOG=D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/side_door/$2.log
mkdir -p D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/side_door
bash D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/memgate.sh 25 2400 || exit 1
MSYS_NO_PATHCONV=1 timeout 1500 "/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -run=pythonscript "-script=$HERE/$1" -unattended -nopause \
  -nosplash -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate "-abslog=$LOG" > /dev/null 2>&1
echo "exit $?"
grep -a -E "\[CE_|Error: .*Python|Traceback|Error:" "$LOG" | grep -v "LogLinker\|LogStreaming\|LogUObjectGlobals" | head -40
