#!/bin/sh
# One headless commandlet run of a tower script: sh run_ue.sh <script.py> [wait minutes]
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
UE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
mkdir -p $ROOT/Saved/Paris/tower/logs
NAME=$(basename "$1" .py)
LOG=$ROOT/Saved/Paris/tower/logs/$NAME.log
python $ROOT/Source/Tools/ParisMap/run_locked.py ue paris-tower --wait ${2:-90} -- "$UE" $ROOT/RTS_Survival.uproject -run=pythonscript -script="$1" ${PT_RHI:--nullrhi} -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $? log $LOG"
grep -E "TOWER|Error:|Failed to compile|error: |Traceback|Python: Error" $LOG | tail -${3:-60}
