#!/bin/bash
# mission_cmd.sh <tag> <editor arguments...>   one headless commandlet in a machine slot; prints the PARIS_ lines
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$1; shift
python $R/Source/Tools/ParisMap/run_locked.py ue paris-mission --wait 20 -- \
 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject "$@" \
 -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -abslog=$R/Saved/Paris/mission/logs/cmd_$T.log > /dev/null 2>&1
echo exit $?
grep -hE "PARIS_|Traceback|Error: .*(Python|Paris)|Fatal" $R/Saved/Paris/mission/logs/cmd_$T.log | tail -40
